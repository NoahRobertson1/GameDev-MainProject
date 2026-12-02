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
runs Blender in the background (see blender/) and sound processing runs
ffmpeg.
"""

import argparse
import array
import hashlib
import io
import json
import math
import os
import re
import shutil
import subprocess
import sys
import urllib.parse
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
        "max_texture": asset.get("textureSize"),  # Pixels along the longer side (none: as the source has them)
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


# ------------------------------------------------------------- built characters
#
# An animated character made by a Blender script in blender/ (`script`), with
# the animations listed in `clips` (game name -> action name), exported by
# blender/export_character.py as one glTF file with its skeleton.

def build_character(asset):
    script = PIPELINE / "blender" / asset["script"]
    if not script.exists():
        raise RuntimeError(f"{asset['name']}: {script} not found")
    target = OUTPUT / "models" / asset["name"]
    settings = {
        "source": str(script),
        "sources_root": str(SOURCES),
        "textures_root": str(SOURCES / "ambientcg"),
        "output_dir": str(target),
        "name": asset["name"],
        "clips": asset["clips"],
        "options": asset.get("options", {}),
        "max_vertices": asset.get("maxVertices", 55000),
        "jpeg_quality": asset.get("jpegQuality", 92),
    }
    settings_file = PIPELINE / "build" / f"{asset['name']}.json"
    settings_file.parent.mkdir(exist_ok=True)
    settings_file.write_text(json.dumps(settings, indent=2), encoding="utf-8")
    user_folder = ensure_mpfb() if asset.get("makehuman") else None
    if target.exists():
        shutil.rmtree(target)  # Only ever pipeline output
    log = run_blender(PIPELINE / "blender" / "export_character.py", [str(settings_file)], user_folder)
    for line in log.splitlines():
        if line.startswith("[export]"):
            print("   ", line[len("[export] "):])


# MakeHuman people (`"makehuman": true`) are made with MPFB, MakeHuman's
# Blender extension, installed with the CC0 asset packs (archive entries
# marked `"makehumanPack": true`) into a Blender user folder of the
# pipeline's own (build/blender_user), so the Blender you work in is left alone.

def ensure_mpfb():
    user_folder = PIPELINE / "build" / "blender_user"
    extension = user_folder / "extensions" / "user_default" / "mpfb"
    data = user_folder / "extensions" / ".user" / "user_default" / "mpfb" / "data"
    package = SOURCES / "archives" / "mpfb.zip"
    packs = [asset["name"] for asset in load_json_with_comments(MANIFEST)["assets"] if asset.get("makehumanPack")]
    missing = [name for name in ["mpfb"] + packs if not archive_folder({"name": name}).exists()]
    if missing:
        raise RuntimeError(f"MakeHuman characters need these entries fetched first: {', '.join(missing)}")
    if not extension.exists():
        print("    installing MPFB into build/blender_user")
        user_folder.mkdir(parents=True, exist_ok=True)
        command = [find_blender(), "--background", "--factory-startup", "--command", "extension", "install-file",
                   "-r", "user_default", "--enable", str(package)]
        result = subprocess.run(command, capture_output=True, text=True, env=blender_environment(user_folder))
        if result.returncode != 0 or not extension.exists():
            print(result.stdout[-4000:])
            raise RuntimeError("could not install MPFB")
    for name in packs:
        marker = data / f".installed_{name}"
        if not marker.exists():
            print(f"    installing the MakeHuman asset pack {name}")
            shutil.copytree(archive_folder({"name": name}), data, dirs_exist_ok=True)
            marker.touch()
    return user_folder


def blender_environment(user_folder):
    environment = dict(os.environ)
    if user_folder is not None:
        environment["BLENDER_USER_RESOURCES"] = str(user_folder)
    return environment


# ------------------------------------------------------------- archives
#
# A zip of source files from `url` (e.g. a CC0 pack on OpenGameArt), unpacked
# into assets_src/archives/<name>/ for other entries (such as built
# characters) to use. Builds nothing by itself.

def archive_folder(asset):
    return SOURCES / "archives" / asset["name"]


def fetch_archive(asset, lock):
    folder = archive_folder(asset)
    archive = folder.with_suffix(".zip")
    if not archive.exists():
        print(f"  {asset['name']}: downloading {Path(asset['url']).name}")
        download(asset["url"], archive)
    else:
        print(f"  {asset['name']}: already downloaded")
    check_lock(lock, f"archives/{archive.name}", archive)
    if not folder.exists():
        with zipfile.ZipFile(archive) as files:
            files.extractall(folder)


def build_archive(asset):
    if not archive_folder(asset).exists():
        raise RuntimeError(f"{asset['name']}: not downloaded (run fetch first)")


def is_fetched_archive(asset):
    return archive_folder(asset).exists()


# ------------------------------------------------------------- Sonniss sounds
#
# One recording from a Sonniss GDC Game Audio Bundle (free; licence in
# ATTRIBUTION.md). The bundles are tens of gigabytes of zips, so only the
# recording itself is read out of its zip, using HTTP range requests; zipfile
# checks it against the CRC-32 stored in the zip. Clips are then cut from it
# (see "Sound clips" below).

SONNISS_BUNDLES = {
    "2016": (6, "Sonniss.com%20-%20GDC%202016-%20Game%20Audio%20Bundle%20Part%20{part}of{parts}.zip"),
    "2017": (9, "Sonniss.com%20-%20GDC%202017%20-%20Game%20Audio%20Bundle%20Part%20{part}of{parts}.zip"),
    "2018": (8, "Sonniss.com%20-%20GDC%202018%20-%20Game%20Audio%20Bundle%20Part%20{part}of{parts}.zip"),
    "2020": (14, "Sonniss.com%20-%20GDC%202020%20-%20Game%20Audio%20Bundle%20Part{part}of{parts}.zip"),
    "2023": (14, "Sonniss.com-GDC2023-GameAudioBundle{part}of{parts}.zip"),
    "2024": (9, "Sonniss.com-GDC2024-GameAudioBundle{part}of{parts}.zip"),
}


class RangeReader(io.RawIOBase):
    """A remote file read with HTTP range requests, so zipfile can seek in it."""

    def __init__(self, url):
        self.url = url
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": USER_AGENT}, method="HEAD"),
                                    timeout=60) as response:
            self.size = int(response.headers["Content-Length"])
        self.position = 0
        self.buffer_start = 0
        self.buffer = b""

    def readable(self):
        return True

    def seekable(self):
        return True

    def tell(self):
        return self.position

    def seek(self, offset, whence=io.SEEK_SET):
        base = {io.SEEK_SET: 0, io.SEEK_CUR: self.position, io.SEEK_END: self.size}[whence]
        self.position = base + offset
        return self.position

    def read(self, count=-1):
        if count is None or count < 0:
            count = self.size - self.position
        count = min(count, self.size - self.position)
        if count <= 0:
            return b""
        offset = self.position - self.buffer_start
        if not (0 <= offset and offset + count <= len(self.buffer)):
            end = min(self.size, self.position + max(count, 4 << 20)) - 1
            headers = {"User-Agent": USER_AGENT, "Range": f"bytes={self.position}-{end}"}
            with urllib.request.urlopen(urllib.request.Request(self.url, headers=headers), timeout=120) as response:
                # A server ignoring Range would send the whole (multi-gigabyte) file.
                if response.status != 206:
                    raise RuntimeError(f"{self.url}: range request refused (HTTP {response.status})")
                self.buffer = response.read(end - self.position + 1)
            self.buffer_start = self.position
            offset = 0
        data = self.buffer[offset:offset + count]
        self.position += len(data)
        return data

    def readinto(self, target):
        data = self.read(len(target))
        target[:len(data)] = data
        return len(data)


def sonniss_source(asset):
    # The 2017 and 2018 zips wrap everything in a folder named after the zip; it is dropped here.
    parts = asset["member"].split("/")
    if parts[0].startswith("Sonniss.com"):
        parts = parts[1:]
    return SOURCES / "sonniss" / asset["bundle"] / Path(*parts)


def fetch_sonniss(asset, lock):
    target = sonniss_source(asset)
    key = f"sonniss/{asset['bundle']}/{target.name}"
    if target.exists():
        print(f"  {asset['name']}: already downloaded")
        check_lock(lock, key, target)
        return
    parts, pattern = SONNISS_BUNDLES[asset["bundle"]]
    url = "https://downloads.sonniss.com/" + pattern.format(part=asset["part"], parts=parts)
    archive = zipfile.ZipFile(RangeReader(url))
    info = archive.getinfo(asset["member"])
    print(f"  {asset['name']}: reading {target.name} ({info.file_size / 1e6:.1f} MB) from GDC {asset['bundle']} part {asset['part']}")
    target.parent.mkdir(parents=True, exist_ok=True)
    partial = target.with_name(target.name + ".partial")
    with archive.open(info) as source, open(partial, "wb") as file:
        shutil.copyfileobj(source, file, 4 << 20)  # zipfile raises if the CRC-32 does not match
    partial.replace(target)
    print("    CRC-32 matches the bundle's zip")
    check_lock(lock, key, target)


def build_sonniss(asset):
    source = sonniss_source(asset)
    if not source.exists():
        raise RuntimeError(f"{asset['name']}: {source.name} is missing (run fetch first)")
    build_sound(asset, lambda clip: source)


def is_fetched_sonniss(asset):
    return sonniss_source(asset).exists()


# ------------------------------------------------------------- Zipped sound packs
#
# A CC0 audio pack from kenney.nl (a zip of OGG files), or any other zip of
# sounds ("zip-sound": its "source" names the folder under assets_src/ it is
# kept in, e.g. "opengameart"). Each clip names its file in the pack with
# "file".

def kenney_zip(asset):
    name = urllib.parse.unquote(Path(urllib.parse.urlparse(asset["url"]).path).name)
    return SOURCES / asset.get("source", "kenney") / name


def fetch_kenney(asset, lock):
    archive = kenney_zip(asset)
    if not archive.exists():
        print(f"  {asset['name']}: downloading {archive.name}")
        download(asset["url"], archive)
    else:
        print(f"  {asset['name']}: already downloaded")
    check_lock(lock, f"{archive.parent.name}/{archive.name}", archive)
    with zipfile.ZipFile(archive) as files:
        files.extractall(archive.with_suffix(""))


def build_kenney(asset):
    folder = kenney_zip(asset).with_suffix("")
    if not folder.exists():
        raise RuntimeError(f"{asset['name']}: {folder.name} is missing (run fetch first)")
    build_sound(asset, lambda clip: folder / clip["file"])


def is_fetched_kenney(asset):
    return kenney_zip(asset).exists()


# ------------------------------------------------------------- Sound clips
#
# ffmpeg cuts clips out of a recording and writes them to
# assets/sounds/<output>/<clipName>_NN.ogg (Ogg Vorbis, 48 kHz). Per asset
# (each clip may override): "channels" (1 = mono, for sounds placed in the
# world), "peak" (dBFS each clip is normalised to; -6 by default, leaving
# headroom for the encoder's overshoot), "fadeIn"/"fadeOut"
# (seconds). A clip is either explicit, {"start", "length"} (seconds), or
# {"auto": {"from", "to", "count", "length", "threshold", "minGap"}}: up to
# `count` clips starting at the sharpest onsets (envelope rising past
# `threshold` dB below the range's loudest moment, at least `minGap` seconds
# apart), so footstep or impact takes split themselves. {"loop": true} on an
# explicit clip crossfades its end into its start so it repeats seamlessly.

SOUND_RATE = 48000
ANALYSIS_RATE = 8000


def find_ffmpeg():
    candidates = [shutil.which("ffmpeg"), str(Path.home() / "AppData/Local/Microsoft/WinGet/Links/ffmpeg.exe")]
    for candidate in candidates:
        if candidate and Path(candidate).exists():
            return candidate
    raise RuntimeError("ffmpeg not found: install it (winget install Gyan.FFmpeg) or add it to PATH")


def run_ffmpeg(arguments, capture_stdout=False):
    command = [find_ffmpeg(), "-hide_banner", "-nostdin", "-loglevel", "info"] + arguments
    result = subprocess.run(command, capture_output=True)
    if result.returncode != 0:
        print(result.stderr.decode("utf-8", "replace")[-3000:], file=sys.stderr)
        raise RuntimeError("ffmpeg failed")
    return result.stdout if capture_stdout else result.stderr.decode("utf-8", "replace")


def detect_onsets(source, settings):
    """Clip start times (seconds) at the clearest onsets in [from, to)."""
    start, end = settings.get("from", 0.0), settings.get("to")
    arguments = ["-ss", str(start)] + (["-t", str(end - start)] if end is not None else [])
    raw = run_ffmpeg(arguments + ["-i", str(source), "-ac", "1", "-ar", str(ANALYSIS_RATE), "-f", "s16le", "-"],
                     capture_stdout=True)
    samples = array.array("h")
    samples.frombytes(raw[:len(raw) // 2 * 2])
    hop = ANALYSIS_RATE // 200  # 5 ms
    envelope = [max(1, max(abs(v) for v in samples[i:i + hop])) for i in range(0, len(samples) - hop, hop)]
    decibels = [20.0 * math.log10(v / 32768.0) for v in envelope]
    threshold = max(decibels) + settings.get("threshold", -30.0)
    min_gap = settings.get("minGap", 0.3)
    length = settings["length"]
    onsets = []
    for i in range(1, len(decibels)):
        time = i * 0.005
        if decibels[i] > threshold >= decibels[i - 1] and (not onsets or time - onsets[-1][0] >= min_gap):
            onsets.append((time, max(decibels[i:i + 40])))
    # Keep clips whole inside the range, then the loudest `count` of them, in time order.
    usable = [o for o in onsets if o[0] + length <= len(decibels) * 0.005]
    best = sorted(sorted(usable, key=lambda o: -o[1])[:settings.get("count", len(usable))])
    return [start + time for time, _ in best]


def duration(source):
    log = run_ffmpeg(["-i", str(source), "-f", "null", "-"])
    hours, minutes, seconds = re.search(r"Duration: (\d+):(\d+):([\d.]+)", log).groups()
    return int(hours) * 3600 + int(minutes) * 60 + float(seconds)


def peak_level(source, start, length):
    # In floating point (volumedetect works in 16 bits and stops at 0 dB) and at
    # the output rate, since resampling can raise peaks between the original samples.
    log = run_ffmpeg(["-ss", f"{start:.4f}", "-t", f"{length:.4f}", "-i", str(source), "-af",
                      f"aresample={SOUND_RATE},aformat=sample_fmts=flt,astats=measure_perchannel=none:measure_overall=Peak_level",
                      "-f", "null", "-"])
    match = re.search(r"Peak level dB:\s*(-?[\d.]+|-inf)", log)
    return float(match.group(1)) if match and match.group(1) != "-inf" else 0.0


def write_clip(source, target, start, length, options):
    if options.get("filter") or options.get("tempo"):
        # Shape the sound first (EQ, compression; "tempo": faster or slower at
        # the same pitch, the clip that much shorter or longer), then cut and
        # normalise the result, so the peak is measured after the change.
        tempo = float(options.get("tempo", 1.0))
        chain = ",".join(part for part in (options.get("filter"), f"atempo={tempo}" if tempo != 1.0 else None) if part)
        span = length + (options.get("loopBlend", 2.0) if options.get("loop") else 0.0)
        shaped = target.with_suffix(".shaped.wav")
        target.parent.mkdir(parents=True, exist_ok=True)
        run_ffmpeg(["-y", "-ss", f"{start:.4f}", "-t", f"{span:.4f}", "-i", str(source), "-af", chain,
                    "-ar", str(SOUND_RATE), "-c:a", "pcm_f32le", str(shaped)])
        try:
            write_clip(shaped, target, 0.0, length / tempo,
                       {key: value for key, value in options.items() if key not in ("filter", "tempo")})
        finally:
            shaped.unlink()
        return
    channels = options.get("channels", 1)
    fade_in = options.get("fadeIn", 0.004)
    fade_out = min(options.get("fadeOut", 0.05), length * 0.5)
    gain = options.get("peak", -6.0) - peak_level(source, start, length)
    if options.get("loop"):
        # The recording continues past the clip: blend that continuation over the
        # clip's opening so its end leads straight back into its start.
        blend = options.get("loopBlend", 2.0)
        graph = (f"[0:a]asplit=2[main][next];"
                 f"[main]atrim=0:{length},asetpts=PTS-STARTPTS,asplit=2[m1][m2];"
                 f"[m1]atrim=0:{blend},afade=t=in:d={blend}[head];"
                 f"[m2]atrim={blend},asetpts=PTS-STARTPTS[rest];"
                 f"[next]atrim={length}:{length + blend},asetpts=PTS-STARTPTS,afade=t=out:d={blend}[tail];"
                 f"[head][tail]amix=inputs=2:normalize=0[joined];"
                 f"[joined][rest]concat=n=2:v=0:a=1,volume={gain:.2f}dB[out]")
        span = length + blend
    else:
        fades = (f"afade=t=in:d={fade_in}," if fade_in > 0 else "")
        fades += f"afade=t=out:st={length - fade_out:.4f}:d={fade_out}," if fade_out > 0 else ""
        graph = f"[0:a]atrim=0:{length},asetpts=PTS-STARTPTS,{fades}volume={gain:.2f}dB[out]"
        span = length
    target.parent.mkdir(parents=True, exist_ok=True)
    run_ffmpeg(["-y", "-ss", f"{start:.4f}", "-t", f"{span:.4f}", "-i", str(source), "-filter_complex", graph,
                "-map", "[out]", "-ac", str(channels), "-ar", str(SOUND_RATE), "-c:a", "libvorbis", "-q:a",
                str(options.get("quality", 5)), str(target)])


def build_sound(asset, source_for_clip):
    target = OUTPUT / "sounds" / asset.get("output", asset["name"])
    prefix = asset.get("clipName", asset["name"])
    defaults = {key: asset[key] for key in ("channels", "peak", "fadeIn", "fadeOut", "quality", "filter") if key in asset}
    count = 0
    if target.exists():
        for old in target.glob(f"{prefix}_*.ogg"):
            old.unlink()  # Only ever pipeline output
    for clip in asset["clips"]:
        options = defaults | {key: value for key, value in clip.items() if key not in ("auto", "start", "length", "file")}
        source = source_for_clip(clip)
        if "auto" in clip:
            settings = clip["auto"]
            preroll = settings.get("preroll", 0.01)
            starts = [max(0.0, onset - preroll) for onset in detect_onsets(source, settings)]
            length = settings["length"]
        else:
            starts = [clip.get("start", 0.0)]
            length = clip["length"] if "length" in clip else duration(source) - starts[0]
        for start in starts:
            count += 1
            write_clip(source, target / f"{prefix}_{count:02d}.ogg", start, length, options)
    print(f"  {asset['name']}: {count} clip{'s' if count != 1 else ''} -> {target.relative_to(ROOT)}")


KINDS = {
    "ambientcg-texture": (fetch_ambientcg, build_ambientcg, is_fetched_ambientcg),
    "polyhaven-model": (fetch_polyhaven, build_polyhaven, is_fetched_polyhaven),
    "built-model": (fetch_built, build_built, is_fetched_built),
    "built-character": (fetch_built, build_character, is_fetched_built),
    "archive": (fetch_archive, build_archive, is_fetched_archive),
    "sonniss-sound": (fetch_sonniss, build_sonniss, is_fetched_sonniss),
    "kenney-sound": (fetch_kenney, build_kenney, is_fetched_kenney),
    "zip-sound": (fetch_kenney, build_kenney, is_fetched_kenney),
}


def find_blender():
    """Blender is needed only for model processing."""
    candidates = [shutil.which("blender")]
    candidates += sorted(Path("C:/Program Files/Blender Foundation").glob("Blender */blender.exe"), reverse=True)
    for candidate in candidates:
        if candidate and Path(candidate).exists():
            return str(candidate)
    raise RuntimeError("Blender not found: add it to PATH or install it under C:/Program Files/Blender Foundation")


def run_blender(script, arguments, user_folder=None):
    # --python-exit-code: a Python error must fail the run (Blender's exit code is 0 otherwise).
    # `user_folder`: a Blender user folder of the pipeline's own (with MPFB installed).
    command = [find_blender(), "--background", "--factory-startup", "--python-exit-code", "1", "--python", str(script), "--"] + arguments
    result = subprocess.run(command, capture_output=True, text=True, env=blender_environment(user_folder))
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
