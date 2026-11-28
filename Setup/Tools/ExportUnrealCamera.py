"""Run with UnrealEditor-Cmd -run=pythonscript -script=<this file>.

Use a temporary project in Build/UnrealCameraExport with the original
MatineeCam_SM.uasset and MatineeCam_D.uasset copied into its Content folder.
"""
import hashlib
import json
from pathlib import Path
import unreal

project = Path(unreal.Paths.project_dir()).resolve()
output = project.parents[1] / 'EngineResources/Models/Camera'
output.mkdir(parents=True, exist_ok=True)

def export(asset_path, filename, exporter):
    asset = unreal.load_asset(asset_path)
    if not asset:
        raise RuntimeError('Cannot load ' + asset_path)
    task = unreal.AssetExportTask()
    task.object = asset
    task.filename = str(filename)
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    task.exporter = exporter
    if not unreal.Exporter.run_asset_export_task(task):
        raise RuntimeError('Export failed: ' + str(filename))

# Keep intermediate files in Build. The internal OBJ preserves vertex normals.
export('/Game/MatineeCam_SM', project / 'MatineeCam_SM.obj', unreal.StaticMeshExporterOBJ())
export('/Game/MatineeCam_D', output / 'MatineeCam_D.png', unreal.TextureExporterPNG())
lines = ['# Original Unreal Engine MatineeCam_SM, LOD 0',
         'mtllib MatineeCam_SM.mtl', 'usemtl MatineeCam_mat']
counts = dict(vertices=0, normals=0, uvs=0, triangles=0)
for line in (project / 'MatineeCam_SM_Internal.obj').read_text().splitlines():
    parts = line.split()
    if not parts:
        continue
    if parts[0] in ('v', 'vn'):
        # UE exporter: (X,Z,Y). Kurisu OBJ importer: (-Z,X,Y).
        # Store (Y,Z,-X), preserving UE local coordinates after import.
        x, y, z = map(float, parts[1:4])
        line = f'{parts[0]} {z:.6f} {y:.6f} {-x:.6f}'
        counts['vertices' if parts[0] == 'v' else 'normals'] += 1
    elif parts[0] == 'vt':
        counts['uvs'] += 1
    elif parts[0] == 'f':
        counts['triangles'] += 1
    else:
        continue
    lines.append(line)
(output / 'MatineeCam_SM.obj').write_text('\n'.join(lines) + '\n', encoding='utf-8')
(output / 'MatineeCam_SM.mtl').write_text(
    'newmtl MatineeCam_mat\nKd 1 1 1\nmap_Kd MatineeCam_D.png\n', encoding='utf-8')
metadata = {
    'mesh': '/Engine/EditorMeshes/MatineeCam_SM',
    'texture': '/Engine/EditorResources/MatineeCam_D',
    'geometry': counts,
    'source_sha256': {name: hashlib.sha256((project / 'Content' / name).read_bytes()).hexdigest()
                      for name in ('MatineeCam_SM.uasset', 'MatineeCam_D.uasset')},
    'coordinates': 'Original UE centimeters, +X forward, +Y right, +Z up after Kurisu OBJ import',
}
(output / 'Source.json').write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8')
unreal.log('KURISU_CAMERA_EXPORT_SUCCESS ' + json.dumps(counts))
