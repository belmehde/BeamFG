"""Build the BeamFG release package from pinned FrameGenNG inputs."""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("upstream", nargs="?", type=Path, default=root / "upstream",
                    help="Pinned FrameGenNG source/payload directory")
parser.add_argument("--renderer", type=Path, help="Reuse a hash-verified BeamFG renderer")
args = parser.parse_args()
up = args.upstream.resolve()
version = (root / "VERSION").read_text(encoding="utf-8").strip()
dest = root / "dist" / "FrameGenNG-OptiFG"
manifest = json.loads((root / "hashes.json").read_text(encoding="utf-8"))
if dest.exists():
    raise SystemExit(f"Move the previous build first: {dest}")

def verify(path, expected):
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise SystemExit(f"Unexpected SHA-256 for {path}")

original = up / "payload/Bin64/dxgi.dll"
verify(original, "ffe960e404546ed28f6b846c6fe1e4c1ec5cdbacb15ffd0abde4b1b309c368d1")
dest.parent.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
    stage = Path(tmp) / dest.name
    stage.mkdir()
    for item in ("FrameGenNG.ps1", "Install.cmd", "Uninstall.cmd"):
        shutil.copy2(root / "installer" / item, stage)
    for item in ("hashes.json", "LICENSE", "NOTICE", "README.md",
                 "CHANGELOG.md", "RUNTIMES.md", "THIRD_PARTY_NOTICES.md"):
        shutil.copy2(root / item, stage)
    shutil.copytree(root / "ui", stage / "ui")
    shutil.copytree(root / "licenses", stage / "licenses")
    for name, digest in manifest.items():
        out = stage / "payload" / name
        out.parent.mkdir(parents=True, exist_ok=True)
        if name == "Bin64/dxgi.dll":
            continue
        src = (up if name.endswith(".dll") else root) / "payload" / name
        verify(src, digest)
        shutil.copy2(src, out)
    dll = stage / "payload/Bin64/dxgi.dll"
    if args.renderer:
        verify(args.renderer, manifest["Bin64/dxgi.dll"])
        shutil.copy2(args.renderer, dll)
    else:
        subprocess.run([sys.executable, root / "src/port.py", original, dll], check=True)
    for name, digest in manifest.items():
        verify(stage / "payload" / name, digest)
    stage.rename(dest)

archive = Path(shutil.make_archive(str(dest.parent / f"BeamFG-v{version}"),
                                   "zip", dest.parent, dest.name))
checksum = hashlib.sha256(archive.read_bytes()).hexdigest()
archive.with_suffix(archive.suffix + ".sha256").write_text(
    f"{checksum}  {archive.name}\n", encoding="ascii")
print(archive)
