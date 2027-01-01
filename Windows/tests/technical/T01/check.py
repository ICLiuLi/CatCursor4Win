"""Check the native frame map against the original pose tables and resource IDs."""
import argparse
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

NATIVE = Path("Windows/prototypes/native-devon")
MOTION = NATIVE / "full"
APP_RC = Path("Windows/native/app.rc")
POSE_BYTES = 189 * 4


def require(condition, where, message):
    if not condition:
        raise ValueError(f"{where}: {message}")


def rows_in(root, breed, expected):
    path = MOTION / f"{breed}.motion"
    data = (root / path).read_bytes()
    require(len(data) > 8, path, "truncated DV01 header or payload")
    magic, rows = struct.unpack_from("<4sI", data)
    require(magic == b"DV01" and rows == expected, path, f"expected {expected} DV01 rows, got {rows}")
    try:
        decoder = zlib.decompressobj()
        raw = decoder.decompress(data[8:], rows * POSE_BYTES + 1)
    except zlib.error as error:
        raise ValueError(f"{path}: invalid compressed data: {error}") from error
    require(len(raw) == rows * POSE_BYTES and decoder.eof and not decoder.unused_data,
            path, "truncated, oversized or trailing DV01 payload")
    return rows


def check(root):
    def read(path):
        return (root / path).read_text(encoding="utf-8-sig")

    clips_path = NATIVE / "clips.h"
    clip_text = read(clips_path)
    declarations = re.findall(r"constexpr\s+Clip\s+(\w+)\s*\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\};", clip_text)
    clips = {name: tuple(map(int, fields)) for name, *fields in declarations}
    require(len(clips) == len(declarations) == len(re.findall(r"constexpr\s+Clip\s+", clip_text)),
            clips_path, "duplicate or unreadable clip declaration")
    ball = clips.pop("ball", None)
    profiles_path = NATIVE / "profiles.h"
    profiles = read(profiles_path)
    enum = re.search(r"enum\s+class\s+Breed\s*\{([^}]+)\}", profiles)
    require(enum, profiles_path, "missing Breed enum")
    breeds = [name.strip() for name in enum[1].split(",")]
    require(len(breeds) == len(set(breeds)) and all(re.fullmatch(r"\w+", name) for name in breeds),
            profiles_path, "invalid breed list")
    branch = re.search(r"\breturn\s+(id<[^;]+);", profiles)
    require(branch, profiles_path, "missing breedFor interval")
    # The last branch also has a colon separator. Match the full chain.
    pattern = "".join(r"id<(\d+)\?Breed::" + re.escape(name) + ":" for name in breeds[:-1])
    bounds = re.fullmatch(pattern + r"Breed::" + re.escape(breeds[-1]), branch[1].replace(" ", ""))
    require(bounds, profiles_path, "breedFor order differs from Breed enum")
    ends = tuple(map(int, bounds.groups()))
    build_path = NATIVE / "build.ps1"
    build = read(build_path)
    pack = re.search(r"\$breeds\s*=\s*@\(([^)]+)\)", build)
    require(pack and re.findall(r"'(\w+)'", pack[1]) == breeds, build_path, "pack breed order differs from Breed enum")
    render_path = NATIVE / "renderer.h"
    renderer = re.sub(r"\s+", "", read(render_path))
    resource = re.search(r"resource=(\d+)\+int\(breed\)\*(\d+);", renderer)
    rc = re.search(r"(?m)^\s*(\d+)\s+RCDATA\s+\"[^\"]+/native-full/frames\.bin\"", read(APP_RC))
    extension = re.search(r"\$id\s*=\s*(\d+)\s+foreach\(\$name in \$breeds\[1\.\.\(\$breeds.Count-1\)\]\)", build)
    step = re.search(r"\$id\s*\+=\s*(\d+)", build)
    require(resource and rc and extension and step, build_path, "cannot read resource numbering")
    first_resource, stride = map(int, resource.groups())
    require(first_resource == int(rc[1]) and stride > 0 and
            int(extension[1]) == first_resource + stride and int(step[1]) == stride,
            build_path, "packed resource numbers differ from renderer.h/app.rc")
    require(f"/{breeds[0]}.motion" in build and '/$name.motion' in build, build_path, "motion filenames differ from breed list")

    motion_path = MOTION / "motion.inc"
    motion_text = read(motion_path)
    pattern = r"(?m)^\s*\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*\},\s*//\s*(\w+)\s*$"
    entries = re.findall(pattern, motion_text)
    require(entries and not re.sub(pattern, "", motion_text).strip(), motion_path, "unreadable motion entry")
    names = [name for *_, name in entries]
    require(len(names) == len(set(names)) and set(names) == clips.keys(), motion_path, "clip names differ from clips.h or repeat")

    totals = {breed: {"name": breed, "poseRows": 0, "clips": []} for breed in breeds}
    next_frame = 0
    for *fields, name in entries:
        first, dirs, count, row, variants, side = map(int, fields)
        breed, _, action = name.partition("_")
        where = f"{motion_path} {name}"
        require(breed in totals and action, where, "unknown breed or empty action")
        require((first, dirs, count) == clips[name], where, "first frame, directions or count disagrees with clips.h")
        require(first == next_frame, where, f"frame {'overlap' if first < next_frame else 'gap'}: expected {next_frame}, got {first}")
        require(dirs in (1, 8, 16) and count > 0, where, f"invalid frame dimensions {dirs}×{count}")
        variant_layout = {"pawLeft": (13, 1), "pawRight": (13, -1), "pawBoth": (17, 0)}
        require((variants, side) == variant_layout.get(action, (1, 0)),
                where, f"invalid variant count or side ({variants}, {side})")
        info = totals[breed]
        require(row == info["poseRows"], where, f"expected pose row {info['poseRows']}, got {row}")
        require(breed == breeds[sum(first >= end for end in ends)], where, "frame is outside the breed interval")
        info["clips"].append({"name": name, "first": first, "directions": dirs, "frames": count,
                              "poseBase": row, "variants": variants, "side": side})
        info["poseRows"] += count * variants
        next_frame += dirs * count

    for index, info in enumerate(totals.values()):
        breed = info["name"]
        require(info["clips"], motion_path, f"{breed} has no clips")
        info["firstFrame"] = info["clips"][0]["first"]
        require(info["firstFrame"] == (ends[index - 1] if index else 0), profiles_path, f"{breed} interval starts in the wrong place")
        info["resourceId"] = first_resource + index * stride
        rows_in(root, breed, info["poseRows"])
    require(ball == (next_frame, 1, 32), clips_path, f"yarn must start at {next_frame} and occupy 32 frames")
    require(f"id>={next_frame}&&id<{next_frame + 32}" in renderer and
            f"yarn(g,id-{next_frame})" in renderer and
            renderer.count(f"key.frame<{next_frame}") == 2, render_path, "yarn dispatch disagrees with clips.h")
    return {"clipCount": len(entries), "catFrameCount": next_frame,
            "poseStrideBytes": POSE_BYTES, "breeds": list(totals.values()),
            "yarn": {"first": ball[0], "directions": ball[1], "frames": ball[2]}}


def self_test(root, breeds):
    files = [NATIVE / name for name in ("clips.h", "profiles.h", "renderer.h", "build.ps1")]
    files += [APP_RC, MOTION / "motion.inc", *(MOTION / (name + ".motion") for name in breeds)]

    def replace(root, path, old, new):
        file = root / path
        text = file.read_text(encoding="utf-8-sig")
        require(old in text, path, f"cannot construct fixture: {old}")
        file.write_text(text.replace(old, new, 1), encoding="utf-8")

    def move_walk(copy, pos):
        replace(copy, NATIVE / "clips.h", "black_run{384,16,20}", f"black_run{{{pos},16,20}}")
        replace(copy, MOTION / "motion.inc", "{384,16,20,", f"{{{pos},16,20,")

    def truncate(copy):
        file = copy / MOTION / "black.motion"
        file.write_bytes(file.read_bytes()[:-8])

    cases = [
        ("frame overlap", "black_run", lambda p: move_walk(p, 383)),
        ("frame gap", "black_run", lambda p: move_walk(p, 385)),
        ("variant range", "black_pawLeft", lambda p: replace(p, MOTION / "motion.inc", "45,13,1", "45,14,1")),
        ("pack order", "build.ps1", lambda p: replace(p, NATIVE / "build.ps1", "'black','orange'", "'orange','black'")),
        ("truncated motion", "black.motion", truncate),
        ("yarn collision", "yarn", lambda p: replace(p, NATIVE / "clips.h", "ball{23939,1,32}", "ball{23938,1,32}")),
    ]
    failures = []
    for label, expected, mutate in cases:
        with tempfile.TemporaryDirectory(prefix="catcursor-motion-validation-") as folder:
            copy = Path(folder)
            for file in files:
                (copy / file).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(root / file, copy / file)
            mutate(copy)
            result = subprocess.run([sys.executable, str(Path(__file__).resolve()), str(copy)],
                                    text=True, encoding="utf-8", capture_output=True)
            require(result.returncode == 1 and expected in result.stderr, label, f"wrong result: {result.stderr}")
            failures.append({"case": label, "exitCode": result.returncode, "diagnostic": result.stderr.strip()})
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    try:
        manifest = check(args.root)
        if args.self_test:
            manifest["negativeCases"] = self_test(args.root, [info["name"] for info in manifest["breeds"]])
        print(json.dumps(manifest, indent=2))
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
