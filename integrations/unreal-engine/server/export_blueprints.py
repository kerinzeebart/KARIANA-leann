#!/usr/bin/env python3
"""
Unreal Engine Blueprint Exporter for LEANN

This script exports Blueprint information to JSON format for indexing.
It can be run via Unreal's Python scripting or as a standalone script
that parses .uasset files.

Usage in Unreal Editor (with Python plugin enabled):
    import unreal
    exec(open('/path/to/export_blueprints.py').read())

Or as standalone (parses .uasset headers):
    python export_blueprints.py --project-path /path/to/UE/project
"""

import argparse
import json
import os
import re
import struct
from dataclasses import dataclass, field, asdict
from pathlib import Path


@dataclass
class BlueprintNode:
    """Represents a node in a Blueprint graph"""
    name: str
    node_type: str
    class_name: str
    pins: list[dict] = field(default_factory=list)
    position: tuple[float, float] = (0, 0)
    comment: str = ""


@dataclass
class BlueprintFunction:
    """Represents a Blueprint function/event graph"""
    name: str
    description: str = ""
    is_event: bool = False
    inputs: list[dict] = field(default_factory=list)
    outputs: list[dict] = field(default_factory=list)
    nodes: list[BlueprintNode] = field(default_factory=list)


@dataclass
class BlueprintComponent:
    """Represents a Blueprint component"""
    name: str
    class_name: str
    parent: str = ""
    properties: dict = field(default_factory=dict)


@dataclass
class BlueprintExport:
    """Complete Blueprint export data"""
    name: str
    path: str
    parent_class: str = ""
    description: str = ""
    components: list[BlueprintComponent] = field(default_factory=list)
    functions: list[BlueprintFunction] = field(default_factory=list)
    variables: list[dict] = field(default_factory=list)
    interfaces: list[str] = field(default_factory=list)


def try_import_unreal():
    """Try to import the Unreal Python module"""
    try:
        import unreal
        return unreal
    except ImportError:
        return None


def export_blueprint_unreal(asset_path: str) -> BlueprintExport | None:
    """
    Export Blueprint using Unreal Python API.
    This runs inside the Unreal Editor.
    """
    unreal = try_import_unreal()
    if not unreal:
        return None

    # Load the Blueprint asset
    bp = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not bp:
        return None

    # Get the Blueprint class
    bp_class = bp.get_class()
    if not bp_class:
        return None

    export = BlueprintExport(
        name=bp.get_name(),
        path=asset_path,
    )

    # Get parent class
    if hasattr(bp, 'parent_class') and bp.parent_class:
        export.parent_class = bp.parent_class.get_name()

    # Export components
    if hasattr(bp, 'simple_construction_script') and bp.simple_construction_script:
        scs = bp.simple_construction_script
        if hasattr(scs, 'get_all_nodes'):
            for node in scs.get_all_nodes():
                component = node.component_template
                if component:
                    comp_export = BlueprintComponent(
                        name=component.get_name(),
                        class_name=component.get_class().get_name(),
                    )

                    # Get key properties
                    if hasattr(component, 'relative_location'):
                        comp_export.properties['location'] = str(component.relative_location)
                    if hasattr(component, 'relative_rotation'):
                        comp_export.properties['rotation'] = str(component.relative_rotation)
                    if hasattr(component, 'relative_scale3d'):
                        comp_export.properties['scale'] = str(component.relative_scale3d)

                    export.components.append(comp_export)

    # Export functions and event graphs
    if hasattr(bp, 'function_graphs'):
        for graph in bp.function_graphs:
            func = BlueprintFunction(
                name=graph.get_name(),
            )

            # Get graph nodes
            if hasattr(graph, 'nodes'):
                for node in graph.nodes:
                    node_export = BlueprintNode(
                        name=node.get_name(),
                        node_type=node.get_class().get_name(),
                        class_name=node.get_class().get_name(),
                    )

                    # Get node position
                    if hasattr(node, 'node_pos_x') and hasattr(node, 'node_pos_y'):
                        node_export.position = (node.node_pos_x, node.node_pos_y)

                    # Get node comment
                    if hasattr(node, 'node_comment'):
                        node_export.comment = node.node_comment

                    func.nodes.append(node_export)

            export.functions.append(func)

    # Export event graphs
    if hasattr(bp, 'event_graphs'):
        for graph in bp.event_graphs:
            func = BlueprintFunction(
                name=graph.get_name(),
                is_event=True,
            )

            if hasattr(graph, 'nodes'):
                for node in graph.nodes:
                    node_export = BlueprintNode(
                        name=node.get_name(),
                        node_type=node.get_class().get_name(),
                        class_name=node.get_class().get_name(),
                    )
                    func.nodes.append(node_export)

            export.functions.append(func)

    # Export variables
    if hasattr(bp, 'new_variables'):
        for var in bp.new_variables:
            var_export = {
                'name': var.var_name,
                'type': str(var.var_type) if hasattr(var, 'var_type') else 'Unknown',
                'category': var.category if hasattr(var, 'category') else '',
            }
            export.variables.append(var_export)

    return export


def parse_uasset_header(file_path: Path) -> dict | None:
    """
    Parse basic information from .uasset file header.
    This is a lightweight parser for when Unreal Editor isn't available.
    """
    try:
        with open(file_path, 'rb') as f:
            # Check magic number
            magic = f.read(4)
            if magic != b'\xC1\x83\x2A\x9E':  # UE4/5 magic
                return None

            # Read header info
            f.seek(0)
            data = f.read(min(4096, file_path.stat().st_size))

            # Try to extract string names from the file
            strings = []
            i = 0
            while i < len(data) - 4:
                # Look for length-prefixed strings
                if data[i:i+1] == b'\x00' and i > 0:
                    # Try to read preceding characters as a string
                    start = i
                    while start > 0 and data[start-1:start].isalnum():
                        start -= 1
                    if i - start > 3:
                        try:
                            s = data[start:i].decode('utf-8', errors='ignore')
                            if s and len(s) > 2:
                                strings.append(s)
                        except Exception:
                            pass
                i += 1

            # Also look for FString-style strings (length + chars)
            text_strings = re.findall(rb'[\x20-\x7E]{4,}', data)
            for s in text_strings:
                try:
                    decoded = s.decode('utf-8', errors='ignore')
                    if decoded and len(decoded) > 3:
                        strings.append(decoded)
                except Exception:
                    pass

            return {
                'file': str(file_path),
                'name': file_path.stem,
                'strings': list(set(strings))[:50],  # Limit to 50 unique strings
            }

    except Exception as e:
        print(f"Error parsing {file_path}: {e}")
        return None


def find_blueprints(project_path: Path) -> list[Path]:
    """Find all Blueprint assets in a project"""
    blueprints = []

    content_path = project_path / "Content"
    if not content_path.exists():
        # Try direct path
        content_path = project_path

    for uasset in content_path.rglob("*.uasset"):
        # Check if it has a corresponding .umap (level) file
        umap = uasset.with_suffix('.umap')
        if umap.exists():
            continue  # Skip levels

        # Check file name patterns for Blueprints
        name = uasset.stem
        if (name.startswith("BP_") or
            name.endswith("_BP") or
            "Blueprint" in name or
            name.startswith("W_") or  # Widget blueprints
            name.startswith("ABP_")):  # Animation blueprints
            blueprints.append(uasset)

    return blueprints


def export_project_standalone(project_path: Path, output_dir: Path):
    """
    Export project Blueprints in standalone mode (outside Unreal Editor).
    Uses limited header parsing.
    """
    blueprints = find_blueprints(project_path)
    print(f"Found {len(blueprints)} Blueprint assets")

    output_dir.mkdir(parents=True, exist_ok=True)

    for bp_path in blueprints:
        try:
            info = parse_uasset_header(bp_path)
            if info:
                # Create a basic export structure
                relative_path = bp_path.relative_to(project_path)
                export = {
                    'Name': bp_path.stem,
                    'Path': str(relative_path),
                    'Type': 'Blueprint',
                    'Description': f"Blueprint asset at {relative_path}",
                    'Keywords': info.get('strings', []),
                    'Components': [],
                    'Functions': [],
                }

                # Try to infer blueprint type from name
                name = bp_path.stem
                if name.startswith("BP_"):
                    export['Type'] = 'Actor Blueprint'
                elif name.startswith("W_") or name.startswith("WBP_"):
                    export['Type'] = 'Widget Blueprint'
                elif name.startswith("ABP_"):
                    export['Type'] = 'Animation Blueprint'
                elif name.startswith("BPI_"):
                    export['Type'] = 'Blueprint Interface'
                elif name.startswith("E_"):
                    export['Type'] = 'Enumeration'
                elif name.startswith("S_"):
                    export['Type'] = 'Struct'

                # Write export
                output_file = output_dir / f"{bp_path.stem}.blueprint.json"
                with open(output_file, 'w') as f:
                    json.dump(export, f, indent=2)

                print(f"Exported: {bp_path.stem}")

        except Exception as e:
            print(f"Error exporting {bp_path}: {e}")


def export_project_unreal(output_dir: Path):
    """
    Export project Blueprints using Unreal Python API.
    Run this inside Unreal Editor.
    """
    unreal = try_import_unreal()
    if not unreal:
        print("Unreal module not available. Run this script inside Unreal Editor.")
        return

    output_dir.mkdir(parents=True, exist_ok=True)

    # Get all Blueprint assets
    asset_registry = unreal.AssetRegistryHelpers.get_asset_registry()

    # Find all Blueprint assets
    filter = unreal.ARFilter(
        class_names=['Blueprint', 'WidgetBlueprint', 'AnimBlueprint'],
        recursive_classes=True,
    )

    assets = asset_registry.get_assets(filter)
    print(f"Found {len(assets)} Blueprint assets")

    for asset_data in assets:
        try:
            asset_path = str(asset_data.object_path)
            export = export_blueprint_unreal(asset_path)

            if export:
                # Convert to dict for JSON serialization
                export_dict = {
                    'Name': export.name,
                    'Path': export.path,
                    'ParentClass': export.parent_class,
                    'Description': export.description,
                    'Components': [asdict(c) for c in export.components],
                    'Functions': [
                        {
                            'Name': f.name,
                            'Description': f.description,
                            'IsEvent': f.is_event,
                            'Inputs': f.inputs,
                            'Outputs': f.outputs,
                            'Nodes': [asdict(n) for n in f.nodes],
                        }
                        for f in export.functions
                    ],
                    'Variables': export.variables,
                    'Interfaces': export.interfaces,
                }

                # Write export
                output_file = output_dir / f"{export.name}.blueprint.json"
                with open(str(output_file), 'w') as f:
                    json.dump(export_dict, f, indent=2)

                print(f"Exported: {export.name}")

        except Exception as e:
            unreal.log_error(f"Error exporting {asset_data.asset_name}: {e}")


def generate_ue_python_script(output_path: Path):
    """Generate a Python script that can be run inside Unreal Editor"""
    script = '''
# Run this script inside Unreal Editor with Python enabled
# Editor -> Developer Tools -> Output Log -> Cmd: py "/path/to/this/script.py"

import unreal
import json
import os

def export_all_blueprints(output_dir):
    """Export all Blueprints to JSON for LEANN indexing"""
    os.makedirs(output_dir, exist_ok=True)

    asset_registry = unreal.AssetRegistryHelpers.get_asset_registry()

    # Get all Blueprint assets
    all_assets = asset_registry.get_all_assets()

    exported = 0
    for asset_data in all_assets:
        class_name = str(asset_data.asset_class)
        if 'Blueprint' not in class_name:
            continue

        try:
            asset_path = str(asset_data.object_path)
            bp = unreal.EditorAssetLibrary.load_asset(asset_path)

            if not bp:
                continue

            export_data = {
                'Name': bp.get_name(),
                'Path': asset_path,
                'Class': class_name,
                'Components': [],
                'Functions': [],
                'Variables': [],
            }

            # Export components if available
            if hasattr(bp, 'simple_construction_script') and bp.simple_construction_script:
                for node in bp.simple_construction_script.get_all_nodes():
                    if node.component_template:
                        comp = node.component_template
                        export_data['Components'].append({
                            'Name': comp.get_name(),
                            'Class': comp.get_class().get_name(),
                        })

            # Export functions
            if hasattr(bp, 'function_graphs'):
                for graph in bp.function_graphs:
                    func_data = {
                        'Name': graph.get_name(),
                        'NodeCount': len(graph.nodes) if hasattr(graph, 'nodes') else 0,
                    }
                    export_data['Functions'].append(func_data)

            # Export variables
            if hasattr(bp, 'new_variables'):
                for var in bp.new_variables:
                    export_data['Variables'].append({
                        'Name': str(var.var_name),
                    })

            # Write to file
            output_file = os.path.join(output_dir, f"{bp.get_name()}.blueprint.json")
            with open(output_file, 'w') as f:
                json.dump(export_data, f, indent=2)

            exported += 1

        except Exception as e:
            unreal.log_warning(f"Could not export {asset_data.asset_name}: {e}")

    unreal.log(f"Exported {exported} Blueprints to {output_dir}")
    return exported

# Run the export
# Change this path to your desired output location
OUTPUT_DIR = "/tmp/blueprint_exports"
export_all_blueprints(OUTPUT_DIR)
'''

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with open(output_path, 'w') as f:
        f.write(script)
    print(f"Generated Unreal Python script: {output_path}")


def main():
    parser = argparse.ArgumentParser(
        description="Export Unreal Engine Blueprints for LEANN indexing"
    )
    parser.add_argument(
        "--project-path",
        type=str,
        help="Path to UE project (for standalone mode)",
    )
    parser.add_argument(
        "--output-dir",
        type=str,
        default="./blueprint_exports",
        help="Output directory for JSON exports",
    )
    parser.add_argument(
        "--generate-ue-script",
        type=str,
        help="Generate a Python script to run inside Unreal Editor",
    )
    parser.add_argument(
        "--unreal-mode",
        action="store_true",
        help="Run in Unreal Editor mode (requires Unreal Python)",
    )

    args = parser.parse_args()

    output_dir = Path(args.output_dir)

    if args.generate_ue_script:
        generate_ue_python_script(Path(args.generate_ue_script))
        return

    if args.unreal_mode:
        export_project_unreal(output_dir)
    elif args.project_path:
        project_path = Path(args.project_path)
        if not project_path.exists():
            print(f"Error: Project path does not exist: {project_path}")
            return
        export_project_standalone(project_path, output_dir)
    else:
        print("Please specify --project-path for standalone mode or --unreal-mode for Unreal Editor")


if __name__ == "__main__":
    main()
