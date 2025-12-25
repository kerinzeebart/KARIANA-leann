# LEANN Integration for Unreal Engine 5.7

A complete integration for using LEANN (Low-Storage Embedding ANNealing Index) as a local AI assistant within Unreal Engine 5.7. This enables semantic code search and context-aware AI chat for your UE projects, all running locally on your machine.

## Features

- **Semantic Code Search**: Find relevant code by meaning, not just keywords
- **AI Chat with Context**: Ask questions about your project and get answers based on actual code
- **Blueprint Awareness**: Index and search Blueprint logic (via JSON exports)
- **Local & Private**: Everything runs on your machine - no data leaves your computer
- **Real-time Updates**: Re-index as your project evolves

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                   Unreal Engine 5.7 Editor                  │
│                                                             │
│  ┌─────────────────────────────────────────────────────┐   │
│  │              LEANN Assistant Panel                   │   │
│  │  ┌─────────────────┐  ┌─────────────────────────┐   │   │
│  │  │ Semantic Search │  │      AI Chat            │   │   │
│  │  │                 │  │                         │   │   │
│  │  │ [Query input]   │  │ You: How does the       │   │   │
│  │  │                 │  │ player movement work?   │   │   │
│  │  │ Results:        │  │                         │   │   │
│  │  │ - PlayerChar.cpp│  │ LEANN: The player       │   │   │
│  │  │ - Movement.h    │  │ movement is handled...  │   │   │
│  │  └─────────────────┘  └─────────────────────────┘   │   │
│  └──────────────────────────┬──────────────────────────┘   │
│                             │ HTTP REST API                 │
└─────────────────────────────┼───────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────┐
│                    LEANN Local Server                       │
│                   (Python + FastAPI)                        │
│                                                             │
│  ┌──────────────┐  ┌───────────────┐  ┌─────────────────┐  │
│  │    Index     │  │    Search     │  │      Chat       │  │
│  │   Builder    │  │    Engine     │  │   (Ollama LLM)  │  │
│  └──────────────┘  └───────────────┘  └─────────────────┘  │
│                             │                               │
│               ┌─────────────┴────────────┐                  │
│               │   Your Project Index     │                  │
│               │   - C++ Source Files     │                  │
│               │   - Header Files         │                  │
│               │   - Blueprint Exports    │                  │
│               │   - Config Files         │                  │
│               │   - Documentation        │                  │
│               └──────────────────────────┘                  │
└─────────────────────────────────────────────────────────────┘
```

## Prerequisites

1. **Unreal Engine 5.7** (or compatible version)
2. **Python 3.10+** with `uv` package manager
3. **Ollama** (for local LLM chat) - [Install Ollama](https://ollama.ai)
4. **LEANN** (this repository)

## Quick Start

### Step 1: Install LEANN

```bash
# Clone and install LEANN
cd /path/to/KARIANA-leann
uv sync
```

### Step 2: Install Ollama and a Model

```bash
# Install Ollama (macOS/Linux)
curl -fsSL https://ollama.ai/install.sh | sh

# Pull a model (recommended: llama3.2:3b for good balance of speed/quality)
ollama pull llama3.2:3b

# Or for better quality (requires more RAM):
ollama pull llama3.2:8b
```

### Step 3: Start the LEANN Server

```bash
cd /path/to/KARIANA-leann/integrations/unreal-engine/server

# Start server pointing to your UE project
python leann_server.py \
  --project-path "/path/to/your/UE/Project" \
  --port 8765 \
  --auto-index
```

The server will:
1. Scan your project for C++, headers, configs, and documentation
2. Build a semantic index
3. Start listening for requests on `http://127.0.0.1:8765`

### Step 4: Install the UE Plugin

1. Copy the `plugin` folder to your UE project's `Plugins` directory:
   ```bash
   cp -r /path/to/KARIANA-leann/integrations/unreal-engine/plugin \
         /path/to/your/UE/Project/Plugins/LeannAssistant
   ```

2. Regenerate project files:
   ```bash
   # Windows
   GenerateProjectFiles.bat

   # macOS/Linux
   ./GenerateProjectFiles.sh
   ```

3. Build your project in your IDE (Visual Studio, Rider, Xcode)

4. Launch Unreal Editor

### Step 5: Use the Assistant

1. Open the LEANN Assistant panel: **Window > LEANN Assistant** or press `Ctrl+Shift+L`
2. Click **Build Index** if not already indexed
3. Start searching or chatting!

## Usage Guide

### Semantic Search

The search panel lets you find code by meaning:

```
Query: "player health damage calculation"
→ Finds code related to health systems, damage handling, etc.

Query: "network replication actor"
→ Finds networking and replication code

Query: "save game progress"
→ Finds save/load systems
```

**Tips:**
- Use natural language - no special syntax needed
- Click file paths in results to open them in the editor
- Filter by file pattern: add `*.h` for headers only

### AI Chat

Ask questions about your project:

```
You: How does the inventory system work?
LEANN: Based on the codebase, the inventory system is implemented in
UInventoryComponent (Source/MyGame/Inventory/InventoryComponent.h).
It uses a TArray of FInventorySlot structs to store items...

You: How can I add a new item type?
LEANN: To add a new item type, you'll need to:
1. Create a new subclass of UItemBase in Source/MyGame/Items/
2. Register it in the ItemDatabase data asset...
```

### Indexing Blueprints

Blueprints need to be exported to JSON for indexing:

1. **Using the Export Script** (recommended):
   ```bash
   # Generate a Python script to run in Unreal Editor
   python export_blueprints.py --generate-ue-script /tmp/export_bp.py

   # In Unreal Editor: File > Execute Python Script > Select /tmp/export_bp.py
   ```

2. **Manual Export**:
   - Right-click Blueprints in Content Browser
   - Select "Asset Actions > Export"
   - Choose JSON format
   - Save to `YourProject/Content/BlueprintExports/`

3. **Re-index** to include Blueprints:
   ```bash
   curl -X POST http://127.0.0.1:8765/index
   ```

## Configuration

### Server Configuration

```bash
python leann_server.py \
  --project-path "/path/to/UE/Project" \
  --index-path "/path/to/store/index" \     # Default: ProjectPath/.leann
  --port 8765 \                              # Server port
  --host 127.0.0.1 \                         # Only local access
  --embedding-model facebook/contriever \   # Embedding model
  --llm-model llama3.2:3b \                  # Ollama model for chat
  --auto-index                               # Index on startup
```

### Plugin Configuration

Edit in the LEANN Assistant panel:
- **Server URL**: Change if using different port/host
- **Search Top-K**: Number of search results (default: 10)
- **Chat Top-K**: Context passages for chat (default: 5)

## API Reference

The server exposes these endpoints:

| Endpoint | Method | Description |
|----------|--------|-------------|
| `/health` | GET | Health check |
| `/status` | GET | Index status |
| `/index` | POST | Trigger index build |
| `/search` | POST | Semantic search |
| `/chat` | POST | AI chat |
| `/context` | POST | Get file/symbol context |
| `/files` | GET | List indexed files |

### Example API Usage

```bash
# Search
curl -X POST http://127.0.0.1:8765/search \
  -H "Content-Type: application/json" \
  -d '{"query": "player movement", "top_k": 5}'

# Chat
curl -X POST http://127.0.0.1:8765/chat \
  -H "Content-Type: application/json" \
  -d '{"message": "How does jumping work?", "top_k": 5}'
```

## File Types Indexed

| Extension | Description |
|-----------|-------------|
| `.cpp`, `.h`, `.hpp`, `.inl` | C++ source files |
| `.blueprint.json` | Exported Blueprint data |
| `.ini` | Configuration files |
| `.uproject`, `.uplugin` | Project/plugin files |
| `.md`, `.txt`, `.rst` | Documentation |
| `.usf`, `.ush` | Shader files |
| `.json` | Data files |

## Troubleshooting

### Server won't start

```bash
# Check if port is in use
lsof -i :8765

# Try a different port
python leann_server.py --port 8766
```

### Plugin can't connect

1. Ensure server is running
2. Check firewall settings
3. Verify URL in plugin settings

### Indexing is slow

- First index takes longer (embedding computation)
- Subsequent indexes use cached data
- Consider reducing project scope with `--paths` argument

### Chat responses are slow

- Try a smaller model: `llama3.2:1b`
- Ensure Ollama is running: `ollama serve`
- Check available RAM for model loading

### Search results aren't relevant

- Rebuild index after major code changes
- Try more specific queries
- Increase `complexity` parameter for better accuracy

## Advanced: Custom System Prompts

You can customize the AI's personality for chat:

```bash
curl -X POST http://127.0.0.1:8765/chat \
  -H "Content-Type: application/json" \
  -d '{
    "message": "Explain the combat system",
    "system_prompt": "You are a senior Unreal Engine developer specializing in gameplay systems. Be concise and focus on C++ implementation details."
  }'
```

## Development

### Building the Plugin from Source

```bash
# Navigate to your UE project
cd /path/to/UE/Project

# Generate project files
./GenerateProjectFiles.sh

# Build
# For Visual Studio: Open .sln and build
# For Xcode: Open .xcworkspace and build
```

### Extending the Plugin

Key files:
- `SLeannAssistantPanel.cpp` - UI implementation
- `LeannHttpClient.cpp` - API communication
- `LeannAssistantModule.cpp` - Module registration

## License

MIT License - See the main LEANN repository for details.

## Contributing

Contributions welcome! Please see the main LEANN repository for guidelines.
