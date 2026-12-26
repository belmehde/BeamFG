"""Assemble a local Fix14 installation from the exact upstream release."""
from pathlib import Path
import argparse, hashlib, json, shutil, subprocess, sys, tempfile

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("upstream", type=Path)
parser.add_argument("--renderer", type=Path, help="Reuse a hash-verified Fix14 renderer")
args = parser.parse_args()
up = args.upstream.resolve()
dest = here.parent / "dist" / "FrameGenNG-OptiFG"
manifest = json.loads((here / "hashes.json").read_text())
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
    for item in ("FrameGenNG.ps1", "Install.cmd", "Uninstall.cmd", "hashes.json", "LICENSE", "NOTICE"):
        shutil.copy2(here / item, stage)
    shutil.copytree(here / "ui", stage / "ui")
    shutil.copytree(up / "licenses", stage / "licenses")
    shutil.copy2(up / "THIRD_PARTY_NOTICES.md", stage)
    for name, digest in manifest.items():
        out = stage / "payload" / name
        out.parent.mkdir(parents=True, exist_ok=True)
        if name == "Bin64/dxgi.dll":
            continue
        src = (up if name.endswith(".dll") else here) / "payload" / name
        verify(src, digest)
        shutil.copy2(src, out)
    dll = stage / "payload/Bin64/dxgi.dll"
    if args.renderer:
        verify(args.renderer, manifest["Bin64/dxgi.dll"])
        shutil.copy2(args.renderer, dll)
    else:
        subprocess.run([sys.executable, here / "source/port.py", original, dll], check=True)
    verify(dll, manifest["Bin64/dxgi.dll"])
    shutil.copy2(here.parent / "README.md", stage)
    shutil.copy2(here / "RUNTIMES.md", stage)
    stage.rename(dest)
print(shutil.make_archive(str(dest.parent / "BeamFG-v1.0.0-beta"), "zip", dest.parent, dest.name))
