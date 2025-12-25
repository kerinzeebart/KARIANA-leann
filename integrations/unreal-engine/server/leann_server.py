#!/usr/bin/env python3
"""
LEANN Server for Unreal Engine Integration

A FastAPI-based REST server that exposes LEANN's semantic search and chat
capabilities for use with Unreal Engine 5.7 plugins.

Features:
- Index UE projects (C++, Blueprints, configs, docs)
- Semantic search across project files
- Context-aware chat with local LLMs (Ollama)
- Real-time index updates

Usage:
    python leann_server.py --project-path /path/to/UE/project --port 8765
"""

import argparse
import asyncio
import json
import logging
import os
import sys
from contextlib import asynccontextmanager
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from fastapi import FastAPI, HTTPException, BackgroundTasks
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel
import uvicorn

# Add LEANN packages to path
sys.path.insert(0, str(Path(__file__).parent.parent.parent.parent / "packages"))

from leann_core.api import LeannBuilder, LeannSearcher, LeannChat
from leann_core.chunker import create_text_chunks

logging.basicConfig(level=logging.INFO)
logger = logging.getLogger(__name__)


# ============================================================================
# Configuration
# ============================================================================

@dataclass
class ServerConfig:
    """Server configuration"""
    project_path: Path
    index_path: Path
    port: int = 8765
    host: str = "127.0.0.1"

    # Embedding settings
    embedding_model: str = "facebook/contriever"
    embedding_mode: str = "sentence-transformers"

    # LLM settings for chat
    llm_type: str = "ollama"
    llm_model: str = "llama3.2:3b"
    llm_base_url: str = "http://localhost:11434"

    # Indexing settings
    chunk_size: int = 512
    chunk_overlap: int = 64

    # UE-specific file patterns
    ue_extensions: list = field(default_factory=lambda: [
        # C++ source files
        ".cpp", ".h", ".hpp", ".inl",
        # Blueprint exports (you'd export these as JSON)
        ".blueprint.json",
        # Config files
        ".ini", ".uproject", ".uplugin",
        # Documentation
        ".md", ".txt", ".rst",
        # Shader files
        ".usf", ".ush",
        # Data assets (exported as JSON)
        ".json",
    ])


# ============================================================================
# Request/Response Models
# ============================================================================

class SearchRequest(BaseModel):
    query: str
    top_k: int = 10
    complexity: int = 64
    file_filter: str | None = None  # e.g., "*.cpp" or "Source/MyGame/*"
    metadata_filters: dict | None = None


class SearchResult(BaseModel):
    id: str
    text: str
    score: float
    file_path: str
    line_start: int | None = None
    line_end: int | None = None
    metadata: dict = {}


class SearchResponse(BaseModel):
    query: str
    results: list[SearchResult]
    total_results: int


class ChatRequest(BaseModel):
    message: str
    top_k: int = 5
    include_context: bool = True
    system_prompt: str | None = None


class ChatResponse(BaseModel):
    response: str
    context_files: list[str]
    sources: list[dict]


class IndexRequest(BaseModel):
    paths: list[str] | None = None  # Specific paths to index, or None for full project
    incremental: bool = True


class IndexStatus(BaseModel):
    status: str
    indexed_files: int
    total_passages: int
    last_updated: str | None
    is_indexing: bool


class ContextRequest(BaseModel):
    """Request context for a specific file or symbol"""
    file_path: str | None = None
    symbol_name: str | None = None
    line_number: int | None = None
    context_lines: int = 50


# ============================================================================
# Server State
# ============================================================================

class ServerState:
    """Manages server state including index and chat instances"""

    def __init__(self, config: ServerConfig):
        self.config = config
        self.searcher: LeannSearcher | None = None
        self.chat: LeannChat | None = None
        self.is_indexing = False
        self.indexed_files = 0
        self.total_passages = 0
        self.last_updated: str | None = None

    def load_index(self) -> bool:
        """Load existing index if available"""
        index_meta = self.config.index_path / "ue_project.leann.meta.json"
        if index_meta.exists():
            try:
                index_path = str(self.config.index_path / "ue_project.leann")
                self.searcher = LeannSearcher(index_path)

                # Load chat interface
                llm_config = {
                    "type": self.config.llm_type,
                    "model": self.config.llm_model,
                }
                if self.config.llm_type == "ollama":
                    llm_config["base_url"] = self.config.llm_base_url

                self.chat = LeannChat(
                    index_path=index_path,
                    llm_config=llm_config,
                )

                # Load metadata
                with open(index_meta) as f:
                    meta = json.load(f)
                    self.total_passages = meta.get("num_passages", 0)
                    self.last_updated = meta.get("created_at", None)

                logger.info(f"Loaded index with {self.total_passages} passages")
                return True
            except Exception as e:
                logger.error(f"Failed to load index: {e}")
                return False
        return False

    async def build_index(self, paths: list[str] | None = None):
        """Build or update the index"""
        if self.is_indexing:
            raise RuntimeError("Indexing already in progress")

        self.is_indexing = True
        try:
            builder = LeannBuilder(
                backend_name="hnsw",
                embedding_model=self.config.embedding_model,
                embedding_mode=self.config.embedding_mode,
                is_recompute=True,
                is_compact=True,
                graph_degree=32,
            )

            # Collect files to index
            files_to_index = []
            search_paths = paths if paths else [str(self.config.project_path)]

            for search_path in search_paths:
                path = Path(search_path)
                if path.is_file():
                    files_to_index.append(path)
                else:
                    for ext in self.config.ue_extensions:
                        files_to_index.extend(path.rglob(f"*{ext}"))

            # Filter out build/intermediate directories
            exclude_dirs = {"Intermediate", "Binaries", "Saved", "DerivedDataCache", ".git"}
            files_to_index = [
                f for f in files_to_index
                if not any(excluded in f.parts for excluded in exclude_dirs)
            ]

            logger.info(f"Indexing {len(files_to_index)} files...")
            self.indexed_files = 0

            for file_path in files_to_index:
                try:
                    await self._index_file(builder, file_path)
                    self.indexed_files += 1
                except Exception as e:
                    logger.warning(f"Failed to index {file_path}: {e}")

            # Build the index
            index_path = str(self.config.index_path / "ue_project.leann")
            self.config.index_path.mkdir(parents=True, exist_ok=True)
            builder.build_index(index_path)

            # Reload the index
            self.load_index()

            logger.info(f"Index built: {self.indexed_files} files, {self.total_passages} passages")

        finally:
            self.is_indexing = False

    async def _index_file(self, builder: LeannBuilder, file_path: Path):
        """Index a single file with appropriate chunking"""
        content = file_path.read_text(errors="ignore")
        if not content.strip():
            return

        # Determine file type for smart chunking
        suffix = file_path.suffix.lower()
        relative_path = str(file_path.relative_to(self.config.project_path))

        # Create chunks based on file type
        if suffix in [".cpp", ".h", ".hpp", ".inl"]:
            chunks = self._chunk_cpp_file(content, relative_path)
        elif suffix == ".json" and ".blueprint" in file_path.name.lower():
            chunks = self._chunk_blueprint(content, relative_path)
        else:
            # Generic text chunking
            chunk_result = create_text_chunks(
                content,
                chunk_size=self.config.chunk_size,
                chunk_overlap=self.config.chunk_overlap
            )
            # Handle both list and dict return formats
            if isinstance(chunk_result, dict):
                chunk_texts = chunk_result.get("chunks", [])
            else:
                chunk_texts = chunk_result
            chunks = [
                {"text": chunk, "metadata": {"file": relative_path, "type": suffix}}
                for chunk in chunk_texts
            ]

        # Add chunks to builder
        for i, chunk in enumerate(chunks):
            chunk_id = f"{relative_path}::{i}"
            builder.add_text(
                chunk["text"],
                id=chunk_id,
                metadata=chunk["metadata"]
            )

    def _chunk_cpp_file(self, content: str, file_path: str) -> list[dict]:
        """Smart chunking for C++ files - preserves function/class boundaries"""
        chunks = []
        lines = content.split("\n")
        current_chunk = []
        current_start = 0
        brace_depth = 0
        in_class = False
        current_class = ""
        current_function = ""

        for i, line in enumerate(lines):
            current_chunk.append(line)

            # Track braces for scope
            brace_depth += line.count("{") - line.count("}")

            # Detect class/struct definitions
            if "class " in line or "struct " in line:
                in_class = True
                parts = line.split()
                for j, part in enumerate(parts):
                    if part in ("class", "struct") and j + 1 < len(parts):
                        current_class = parts[j + 1].rstrip(":{")
                        break

            # Detect function definitions
            if "(" in line and ")" in line and "{" in line:
                # Likely a function definition
                func_part = line.split("(")[0].strip().split()
                if func_part:
                    current_function = func_part[-1]

            # Create chunk at logical boundaries
            should_chunk = (
                brace_depth == 0 and
                len(current_chunk) > 10 and
                (line.strip() == "" or line.strip().startswith("//"))
            )

            if should_chunk or len(current_chunk) >= 100:
                chunk_text = "\n".join(current_chunk)
                if chunk_text.strip():
                    metadata = {
                        "file": file_path,
                        "type": ".cpp",
                        "line_start": current_start + 1,
                        "line_end": i + 1,
                    }
                    if current_class:
                        metadata["class"] = current_class
                    if current_function:
                        metadata["function"] = current_function

                    chunks.append({"text": chunk_text, "metadata": metadata})

                current_chunk = []
                current_start = i + 1
                if brace_depth == 0:
                    current_class = ""
                    current_function = ""

        # Don't forget the last chunk
        if current_chunk:
            chunk_text = "\n".join(current_chunk)
            if chunk_text.strip():
                chunks.append({
                    "text": chunk_text,
                    "metadata": {
                        "file": file_path,
                        "type": ".cpp",
                        "line_start": current_start + 1,
                        "line_end": len(lines),
                    }
                })

        return chunks

    def _chunk_blueprint(self, content: str, file_path: str) -> list[dict]:
        """Parse and chunk Blueprint export JSON"""
        chunks = []
        try:
            bp_data = json.loads(content)

            # Index the blueprint name and description
            if "Name" in bp_data:
                chunks.append({
                    "text": f"Blueprint: {bp_data['Name']}\n{bp_data.get('Description', '')}",
                    "metadata": {
                        "file": file_path,
                        "type": "blueprint",
                        "blueprint_name": bp_data["Name"],
                    }
                })

            # Index components
            for comp in bp_data.get("Components", []):
                comp_text = f"Component: {comp.get('Name', 'Unknown')}\n"
                comp_text += f"Type: {comp.get('Class', 'Unknown')}\n"
                if "Properties" in comp:
                    for prop, value in comp["Properties"].items():
                        comp_text += f"  {prop}: {value}\n"

                chunks.append({
                    "text": comp_text,
                    "metadata": {
                        "file": file_path,
                        "type": "blueprint_component",
                        "component_name": comp.get("Name", ""),
                    }
                })

            # Index event graphs/functions
            for func in bp_data.get("Functions", []):
                func_text = f"Blueprint Function: {func.get('Name', 'Unknown')}\n"
                func_text += f"Description: {func.get('Description', '')}\n"
                if "Nodes" in func:
                    func_text += "Nodes:\n"
                    for node in func["Nodes"]:
                        func_text += f"  - {node.get('Type', '')}: {node.get('Name', '')}\n"

                chunks.append({
                    "text": func_text,
                    "metadata": {
                        "file": file_path,
                        "type": "blueprint_function",
                        "function_name": func.get("Name", ""),
                    }
                })

        except json.JSONDecodeError:
            # Fall back to text chunking
            chunk_result = create_text_chunks(content, chunk_size=512, chunk_overlap=64)
            if isinstance(chunk_result, dict):
                chunk_texts = chunk_result.get("chunks", [])
            else:
                chunk_texts = chunk_result
            chunks = [
                {"text": chunk, "metadata": {"file": file_path, "type": "blueprint_raw"}}
                for chunk in chunk_texts
            ]

        return chunks


# ============================================================================
# FastAPI Application
# ============================================================================

state: ServerState | None = None


@asynccontextmanager
async def lifespan(app: FastAPI):
    """Application lifespan handler"""
    global state
    # Load index on startup if available
    if state and state.load_index():
        logger.info("Index loaded successfully")
    else:
        logger.info("No existing index found. Use /index endpoint to create one.")
    yield


app = FastAPI(
    title="LEANN Unreal Engine Server",
    description="Local AI assistant for Unreal Engine projects with semantic search and chat",
    version="1.0.0",
    lifespan=lifespan,
)

# Allow CORS for UE HTTP requests
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_credentials=True,
    allow_methods=["*"],
    allow_headers=["*"],
)


# ============================================================================
# API Endpoints
# ============================================================================

@app.get("/health")
async def health_check():
    """Health check endpoint"""
    return {
        "status": "healthy",
        "index_loaded": state.searcher is not None if state else False,
        "is_indexing": state.is_indexing if state else False,
    }


@app.get("/status", response_model=IndexStatus)
async def get_status():
    """Get current index status"""
    if not state:
        raise HTTPException(status_code=500, detail="Server not initialized")

    return IndexStatus(
        status="ready" if state.searcher else "no_index",
        indexed_files=state.indexed_files,
        total_passages=state.total_passages,
        last_updated=state.last_updated,
        is_indexing=state.is_indexing,
    )


@app.post("/index")
async def build_index(request: IndexRequest, background_tasks: BackgroundTasks):
    """Build or update the project index"""
    if not state:
        raise HTTPException(status_code=500, detail="Server not initialized")

    if state.is_indexing:
        raise HTTPException(status_code=409, detail="Indexing already in progress")

    # Run indexing in background
    background_tasks.add_task(state.build_index, request.paths)

    return {"message": "Indexing started", "paths": request.paths or ["full project"]}


@app.post("/search", response_model=SearchResponse)
async def search(request: SearchRequest):
    """Semantic search across the project"""
    if not state or not state.searcher:
        raise HTTPException(status_code=400, detail="Index not loaded. Build index first.")

    try:
        # Build metadata filters
        filters = request.metadata_filters or {}
        if request.file_filter:
            # Convert glob pattern to contains filter
            if "*" in request.file_filter:
                pattern = request.file_filter.replace("*", "")
                filters["file"] = {"contains": pattern}
            else:
                filters["file"] = {"==": request.file_filter}

        # Perform search
        results = state.searcher.search(
            query=request.query,
            top_k=request.top_k,
            complexity=request.complexity,
            recompute_embeddings=True,
            metadata_filters=filters if filters else None,
        )

        # Format results
        search_results = []
        for r in results:
            metadata = r.metadata or {}
            search_results.append(SearchResult(
                id=r.id,
                text=r.text,
                score=float(r.score),
                file_path=metadata.get("file", "unknown"),
                line_start=metadata.get("line_start"),
                line_end=metadata.get("line_end"),
                metadata=metadata,
            ))

        return SearchResponse(
            query=request.query,
            results=search_results,
            total_results=len(search_results),
        )

    except Exception as e:
        logger.error(f"Search error: {e}")
        raise HTTPException(status_code=500, detail=str(e))


@app.post("/chat", response_model=ChatResponse)
async def chat(request: ChatRequest):
    """Chat with AI about the project"""
    if not state or not state.chat:
        raise HTTPException(status_code=400, detail="Index not loaded. Build index first.")

    try:
        # Build custom system prompt for UE context
        ue_system_prompt = request.system_prompt or """You are an expert Unreal Engine 5 developer assistant.
You have access to the project's source code and can help with:
- Understanding existing code and architecture
- Debugging issues
- Implementing new features
- Best practices for UE5 development
- Blueprint and C++ integration

Always provide specific, actionable advice based on the project's actual code."""

        # Get relevant context
        context_results = state.searcher.search(
            query=request.message,
            top_k=request.top_k,
            complexity=64,
            recompute_embeddings=True,
        )

        # Build context string
        context_parts = []
        context_files = []
        sources = []

        for r in context_results:
            file_path = r.metadata.get("file", "unknown") if r.metadata else "unknown"
            context_files.append(file_path)
            sources.append({
                "file": file_path,
                "score": float(r.score),
                "preview": r.text[:200] + "..." if len(r.text) > 200 else r.text,
            })
            context_parts.append(f"--- {file_path} ---\n{r.text}")

        context = "\n\n".join(context_parts)

        # Build the full prompt
        full_prompt = f"""{ue_system_prompt}

Here is relevant context from the project:

{context}

User question: {request.message}

Provide a helpful, specific answer based on the project context above."""

        # Get response from LLM
        response = state.chat.ask(
            question=full_prompt,
            top_k=0,  # We already retrieved context
        )

        return ChatResponse(
            response=response,
            context_files=list(set(context_files)),
            sources=sources,
        )

    except Exception as e:
        logger.error(f"Chat error: {e}")
        raise HTTPException(status_code=500, detail=str(e))


@app.post("/context")
async def get_context(request: ContextRequest):
    """Get context for a specific file or symbol"""
    if not state or not state.searcher:
        raise HTTPException(status_code=400, detail="Index not loaded")

    query_parts = []
    filters = {}

    if request.file_path:
        filters["file"] = {"contains": request.file_path}
        query_parts.append(f"file {request.file_path}")

    if request.symbol_name:
        query_parts.append(request.symbol_name)

    query = " ".join(query_parts) if query_parts else "project overview"

    results = state.searcher.search(
        query=query,
        top_k=10,
        complexity=64,
        recompute_embeddings=True,
        metadata_filters=filters if filters else None,
    )

    return {
        "query": query,
        "results": [
            {
                "id": r.id,
                "text": r.text,
                "score": float(r.score),
                "metadata": r.metadata,
            }
            for r in results
        ]
    }


@app.get("/files")
async def list_indexed_files():
    """List all indexed files"""
    if not state or not state.searcher:
        raise HTTPException(status_code=400, detail="Index not loaded")

    # Get unique files from metadata
    files = set()
    try:
        # Search with a generic query to get samples
        results = state.searcher.search(
            query="",
            top_k=1000,
            complexity=32,
            recompute_embeddings=True,
        )
        for r in results:
            if r.metadata and "file" in r.metadata:
                files.add(r.metadata["file"])
    except Exception:
        pass

    return {"files": sorted(files), "count": len(files)}


# ============================================================================
# Main Entry Point
# ============================================================================

def main():
    parser = argparse.ArgumentParser(description="LEANN Server for Unreal Engine")
    parser.add_argument("--project-path", type=str, required=True, help="Path to UE project")
    parser.add_argument("--index-path", type=str, default=None, help="Path to store index")
    parser.add_argument("--port", type=int, default=8765, help="Server port")
    parser.add_argument("--host", type=str, default="127.0.0.1", help="Server host")
    parser.add_argument("--embedding-model", type=str, default="facebook/contriever")
    parser.add_argument("--llm-model", type=str, default="llama3.2:3b", help="Ollama model")
    parser.add_argument("--auto-index", action="store_true", help="Auto-index on startup")

    args = parser.parse_args()

    project_path = Path(args.project_path).resolve()
    if not project_path.exists():
        print(f"Error: Project path does not exist: {project_path}")
        sys.exit(1)

    index_path = Path(args.index_path) if args.index_path else project_path / ".leann"

    global state
    config = ServerConfig(
        project_path=project_path,
        index_path=index_path,
        port=args.port,
        host=args.host,
        embedding_model=args.embedding_model,
        llm_model=args.llm_model,
    )
    state = ServerState(config)

    print(f"""
╔══════════════════════════════════════════════════════════════╗
║           LEANN Server for Unreal Engine 5.7                ║
╠══════════════════════════════════════════════════════════════╣
║  Project: {str(project_path)[:48]:<48} ║
║  Index:   {str(index_path)[:48]:<48} ║
║  Server:  http://{args.host}:{args.port:<39} ║
╠══════════════════════════════════════════════════════════════╣
║  Endpoints:                                                  ║
║    GET  /health  - Health check                             ║
║    GET  /status  - Index status                             ║
║    POST /index   - Build/update index                       ║
║    POST /search  - Semantic search                          ║
║    POST /chat    - AI chat                                  ║
║    POST /context - Get file/symbol context                  ║
║    GET  /files   - List indexed files                       ║
╚══════════════════════════════════════════════════════════════╝
    """)

    if args.auto_index:
        print("Auto-indexing enabled. Will index project on startup...")
        asyncio.run(state.build_index())

    uvicorn.run(app, host=args.host, port=args.port, log_level="info")


if __name__ == "__main__":
    main()
