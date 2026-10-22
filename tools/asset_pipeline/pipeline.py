"""Asset pipeline: downloads third-party assets and turns them into the
game-ready files in assets/, the same way every time.

    python tools/asset_pipeline/pipeline.py list            # what is listed, and what is missing
    python tools/asset_pipeline/pipeline.py fetch [names]   # download into assets_src/ (skips what is there)
    python tools/asset_pipeline/pipeline.py build [names]   # assets_src/ -> assets/
    python tools/asset_pipeline/pipeline.py all [names]     # fetch, then build

Assets are listed in assets.json next to this script. Downloads are checked
against the size or checksum the source publishes, and their SHA-256 is
recorded in assets.lock.json on first download so later downloads can be
compared with it. Uses only the Python standard library; model processing
runs Blender in the background (see blender/).
"""

import argparse
import hashlib
import json
import re
import shutil
import subprocess
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PIPELINE = Path(__file__).resolve().parent
SOURCES = ROOT / "assets_src"
OUTPUT = ROOT / "assets"
MANIFEST = PIPELINE / "assets.json"
LOCK = PIPELINE / "assets.lock.json"

USER_AGENT = "GameDev-MainProject asset pipeline (https://github.com/NoahRobertson1/GameDev-MainProject)"


def load_json_with_comments(path):
    text = path.read_text(encoding="utf-8")
    text = re.sub(r"^\s*//.*$", "", text, flags=re.MULTILINE)
    return json.loads(text)


def load_lock():
    return json.loads(LOCK.read_text(encoding="utf-8")) if LOCK.exists() else {}


def save_lock(lock):
    LOCK.write_text(json.dumps(lock, indent=4, sort_keys=True) + "\n", encoding="utf-8")


def request(url):
    return urllib.request.Request(url, headers={"User-Agent": USER_AGENT})


def get_json(url):
    with urllib.request.urlopen(request(url), timeout=60) as response:
        return json.load(response)


def download(url, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    partial = destination.with_name(destination.name + ".partial")
    with urllib.request.urlopen(request(url), timeout=120) as response, open(partial, "wb") as file:
        shutil.copyfileobj(response, file)
    partial.replace(destination)


def file_hash(path, algorithm):
    digest = hashlib.new(algorithm)
    with open(path, "rb") as file:
        for block in iter(lambda: file.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def check_lock(lock, key, path):
    """Records the file's SHA-256 the first time; afterwards it must match."""
    sha256 = file_hash(path, "sha256")
    known = lock.get(key)
    if known is None:
        lock[key] = sha256
        print(f"    recorded SHA-256 {sha256}")
    elif known != sha256:
        raise RuntimeError(f"{path.name}: SHA-256 {sha256} does not match the recorded {known}")


# ------------------------------------------------------------- AmbientCG textures
#
# A 1K/2K JPG material set. Copies the colour, OpenGL normal, roughness and
# ambient occlusion maps to assets/textures/<name>/<name>_<map>.jpg.

AMBIENTCG_MAPS = {"Color": "color", "NormalGL": "normal_gl", "Roughness": "roughness", "AmbientOcclusion": "ao"}


def ambientcg_zip(asset):
    return SOURCES / "ambientcg" / asset["id"] / f"{asset['id']}_{asset['resolution']}.zip"


def fetch_ambientcg(asset, lock):
    archive = ambientcg_zip(asset)
    if archive.exists():
        print(f"  {asset['name']}: already downloaded")
        check_lock(lock, f"ambientcg/{archive.name}", archive)
        return
    info = get_json(f"https://ambientcg.com/api/v2/full_json?id={asset['id']}&include=downloadData")
    found = info["foundAssets"][0]
    download_info = None
    for category in found["downloadFolders"]["default"]["downloadFiletypeCategories"].values():
        for entry in category["downloads"]:
            if entry["attribute"] == asset["resolution"]:
                download_info = entry
    if download_info is None:
        raise RuntimeError(f"{asset['id']}: no {asset['resolution']} download listed")

    print(f"  {asset['name']}: downloading {download_info['fileName']} ({download_info['size'] / 1e6:.1f} MB)")
    download(download_info["fullDownloadPath"], archive)
    size = archive.stat().st_size
    if size != download_info["size"]:
        archive.unlink()
        raise RuntimeError(f"{archive.name}: {size} bytes, AmbientCG lists {download_info['size']}")
    print("    size matches AmbientCG's listing")
    check_lock(lock, f"ambientcg/{archive.name}", archive)
    with zipfile.ZipFile(archive) as files:
        files.extractall(archive.parent)


def build_ambientcg(asset):
    if asset.get("sourceOnly"):
        print(f"  {asset['name']}: source only (used by a model build script)")
        return
    source = ambientcg_zip(asset).parent
    target = OUTPUT / "textures" / asset["name"]
    target.mkdir(parents=True, exist_ok=True)
    for suffix, map_name in AMBIENTCG_MAPS.items():
        image = source / f"{asset['id']}_{asset['resolution']}_{suffix}.jpg"
        if not image.exists():
            raise RuntimeError(f"{asset['name']}: {image.name} is missing (run fetch first)")
        shutil.copyfile(image, target / f"{asset['name']}_{map_name}.jpg")
    print(f"  {asset['name']}: copied {len(AMBIENTCG_MAPS)} maps to {target.relative_to(ROOT)}")


def is_fetched_ambientcg(asset):
    return ambientcg_zip(asset).exists()


# ------------------------------------------------------------ Poly Haven models
#
# A model in .blend or glTF form at a chosen texture resolution, with its
# textures. Every file is checked against Poly Haven's published MD5. Blender
# (blender/export_model.py) then writes one glTF per level of detail to
# assets/models/<name>/; see "outputs" in assets.json.

def polyhaven_dir(asset):
    return SOURCES / "polyhaven" / asset["id"]


def polyhaven_main_file(asset):
    extension = "blend" if asset["format"] == "blend" else "gltf"
    return polyhaven_dir(asset) / f"{asset['id']}_{asset['resolution']}.{extension}"


def fetch_polyhaven(asset, lock):
    main = polyhaven_main_file(asset)
    files = get_json(f"https://api.polyhaven.com/files/{asset['id']}")
    entry = files[asset["format"]][asset["resolution"]][asset["format"]]
    wanted = [(main.name, entry)] + [(path, info) for path, info in entry.get("include", {}).items()]
    print(f"  {asset['name']}: {len(wanted)} files")
    for relative, info in wanted:
        target = polyhaven_dir(asset) / relative
        if target.exists() and file_hash(target, "md5") == info["md5"]:
            continue
        print(f"    downloading {relative} ({info['size'] / 1e6:.1f} MB)")
        download(info["url"], target)
        if file_hash(target, "md5") != info["md5"]:
            target.unlink()
            raise RuntimeError(f"{relative}: MD5 does not match Poly Haven's")
    print("    all files match Poly Haven's MD5 checksums")
    check_lock(lock, f"polyhaven/{main.name}", main)


def build_polyhaven(asset):
    main = polyhaven_main_file(asset)
    if not main.exists():
        raise RuntimeError(f"{asset['name']}: {main.name} is missing (run fetch first)")
    export_with_blender(asset, main)


def export_with_blender(asset, source):
    target = OUTPUT / "models" / asset["name"]
    settings = {
        "source": str(source),
        "textures_root": str(SOURCES / "ambientcg"),
        "output_dir": str(target),
        "outputs": asset["outputs"],
        "max_vertices": asset.get("maxVertices", 55000),
        "jpeg_quality": asset.get("jpegQuality", 92),
    }
    settings_file = PIPELINE / "build" / f"{asset['name']}.json"
    settings_file.parent.mkdir(exist_ok=True)
    settings_file.write_text(json.dumps(settings, indent=2), encoding="utf-8")
    if target.exists():
        shutil.rmtree(target)  # Only ever pipeline output
    log = run_blender(PIPELINE / "blender" / "export_model.py", [str(settings_file)])
    for line in log.splitlines():
        if line.startswith("[export]"):
            print("   ", line[len("[export] "):])


def is_fetched_polyhaven(asset):
    return polyhaven_main_file(asset).exists()


# ------------------------------------------------------------- built models
#
# A model made from code by a Blender script in blender/ (e.g. the farmhouse),
# using AmbientCG textures fetched by other entries (listed in "textures").

def fetch_built(asset, lock):
    print(f"  {asset['name']}: nothing to download (made by blender/{asset['script']})")


def build_built(asset):
    script = PIPELINE / "blender" / asset["script"]
    if not script.exists():
        raise RuntimeError(f"{asset['name']}: {script} not found")
    export_with_blender(asset, script)


def is_fetched_built(asset):
    return True


KINDS = {
    "ambientcg-texture": (fetch_ambientcg, build_ambientcg, is_fetched_ambientcg),
    "polyhaven-model": (fetch_polyhaven, build_polyhaven, is_fetched_polyhaven),
    "built-model": (fetch_built, build_built, is_fetched_built),
}


def find_blender():
    """Blender is needed only for model processing."""
    candidates = [shutil.which("blender")]
    candidates += sorted(Path("C:/Program Files/Blender Foundation").glob("Blender */blender.exe"), reverse=True)
    for candidate in candidates:
        if candidate and Path(candidate).exists():
            return str(candidate)
    raise RuntimeError("Blender not found: add it to PATH or install it under C:/Program Files/Blender Foundation")


def run_blender(script, arguments):
    # --python-exit-code: a Python error must fail the run (Blender's exit code is 0 otherwise).
    command = [find_blender(), "--background", "--factory-startup", "--python-exit-code", "1", "--python", str(script), "--"] + arguments
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout[-4000:])
        print(result.stderr[-4000:], file=sys.stderr)
        raise RuntimeError(f"Blender failed running {script.name}")
    return result.stdout


def selected(manifest, names):
    assets = manifest["assets"]
    if not names:
        return assets
    unknown = set(names) - {asset["name"] for asset in assets}
    if unknown:
        raise RuntimeError(f"not in assets.json: {', '.join(sorted(unknown))}")
    return [asset for asset in assets if asset["name"] in names]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["list", "fetch", "build", "all"])
    parser.add_argument("names", nargs="*", help="asset names from assets.json (default: all)")
    args = parser.parse_args()

    manifest = load_json_with_comments(MANIFEST)
    lock = load_lock()
    try:
        assets = selected(manifest, args.names)
        if args.command == "list":
            for asset in assets:
                fetched = KINDS[asset["kind"]][2](asset)
                print(f"  {asset['name']:<16} {asset['kind']:<20} {'fetched' if fetched else 'MISSING':<8} {asset.get('usedFor', '')}")
            return 0
        if args.command in ("fetch", "all"):
            print("Fetching")
            for asset in assets:
                KINDS[asset["kind"]][0](asset, lock)
            save_lock(lock)
        if args.command in ("build", "all"):
            print("Building")
            for asset in assets:
                KINDS[asset["kind"]][1](asset)
    except (RuntimeError, OSError) as error:
        save_lock(lock)
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
