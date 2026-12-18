#!/usr/bin/env python3
"""Headless PNG regression runner for the Spark samples.

Runs Headless executables from their resource directories, then compares PNGs.

Usage:
  python tests/regression/run_regression.py --exe-dir <build>/samples \
      --work-dir <build>/regression --baseline tests/regression/baselines.json
  python tests/regression/run_regression.py ... --update   # regenerate baselines
"""

import argparse
import hashlib
import json
import pathlib
import shutil
import struct
import subprocess
import sys
import zlib

SAMPLES = [
    "s00_clear",
    "s01_triangle",
    "s02_indexed_quad",
    "s03_textured_quad",
    "s04_render_to_texture",
    "s05_depth_tested_cube",
    "s07_scene",
    "s08_gltf_scene",
]
WIDTH = 240
HEIGHT = 180
FRAME = 2


def read_png(path):
    data = pathlib.Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG file")
    pos = 8
    idat = b""
    width = height = bit_depth = color_type = None
    while pos < len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        kind = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + length]
        if kind == b"IHDR":
            width, height, bit_depth, color_type = struct.unpack(">IIBB", chunk[:10])
        elif kind == b"IDAT":
            idat += chunk
        pos += 12 + length
    if bit_depth != 8 or color_type != 6:
        raise ValueError("expected an 8-bit RGBA PNG")
    raw = zlib.decompress(idat)
    stride = width * 4
    if len(raw) != height * (stride + 1):
        raise ValueError("unexpected PNG data size")
    rows = []
    previous = bytearray(stride)
    offset = 0
    for _ in range(height):
        filter_type = raw[offset]
        offset += 1
        line = bytearray(raw[offset : offset + stride])
        offset += stride
        for i in range(stride):
            a = line[i - 4] if i >= 4 else 0
            b = previous[i]
            c = previous[i - 4] if i >= 4 else 0
            if filter_type == 1:
                line[i] = (line[i] + a) & 255
            elif filter_type == 2:
                line[i] = (line[i] + b) & 255
            elif filter_type == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif filter_type == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                predictor = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + predictor) & 255
            elif filter_type != 0:
                raise ValueError("unsupported PNG filter")
        rows.append(bytes(line))
        previous = line
    return width, height, b"".join(rows)


def write_png(path, width, height, rgba):
    stride = width * 4
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw.extend(rgba[y * stride : (y + 1) * stride])

    def chunk(kind, payload):
        return (
            struct.pack(">I", len(payload))
            + kind
            + payload
            + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)
        )

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    pathlib.Path(path).write_bytes(
        b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    )


def compare(expected, actual, tolerance):
    if len(expected) != len(actual):
        return len(actual), 255, "pixel buffer length differs"
    max_error = 0
    exceeded = 0
    for i, (a, b) in enumerate(zip(expected, actual)):
        error = abs(a - b)
        if error > max_error:
            max_error = error
        if error > tolerance:
            exceeded += 1
    return exceeded, max_error, ""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe-dir", required=True, help="directory containing sample build subdirectories")
    parser.add_argument("--work-dir", required=True, help="writable directory for output and failure artifacts")
    parser.add_argument("--baseline", required=True, help="baseline manifest JSON")
    parser.add_argument("--configuration", default="Debug")
    parser.add_argument("--timeout", type=float, default=120.0, help="seconds per sample")
    parser.add_argument("--update", action="store_true", help="regenerate baselines (requires human approval before commit)")
    args = parser.parse_args()

    exe_dir = pathlib.Path(args.exe_dir).resolve()
    work_dir = pathlib.Path(args.work_dir).resolve()
    work_dir.mkdir(parents=True, exist_ok=True)
    baseline_path = pathlib.Path(args.baseline)
    baseline_dir = baseline_path.parent / "baselines"
    manifest = {}
    if baseline_path.exists():
        manifest = json.loads(baseline_path.read_text(encoding="utf-8"))
    if args.update:
        baseline_dir.mkdir(parents=True, exist_ok=True)

    failures = []
    for sample in SAMPLES:
        print(f"[regression] {sample}")
        output_path = work_dir / f"{sample}.png"
        output_path.unlink(missing_ok=True)
        name = f"spark_{sample}" + (".exe" if sys.platform == "win32" else "")
        root = exe_dir / sample
        candidates = {root / name, root / args.configuration / name}
        matches = [path for path in candidates if path.is_file()]
        if len(matches) != 1:
            failures.append({"sample": sample, "reason": "missing or ambiguous executable",
                             "candidates": sorted(map(str, candidates))})
            continue
        executable = matches[0]
        command = [str(executable), "--capture-frame", str(FRAME), "--width", str(WIDTH),
                   "--height", str(HEIGHT), "--output", str(output_path)]
        try:
            process = subprocess.run(command, cwd=executable.parent, capture_output=True,
                                     text=True, errors="replace", timeout=args.timeout)
        except (OSError, subprocess.TimeoutExpired) as error:
            failures.append({"sample": sample, "reason": str(error), "command": command,
                             "output": str(getattr(error, "output", ""))[-2000:],
                             "stderr": str(getattr(error, "stderr", ""))[-2000:]})
            continue
        if process.returncode != 0 or not output_path.is_file():
            failures.append({"sample": sample, "reason": f"exit code {process.returncode} or missing PNG",
                             "command": command, "stdout": process.stdout[-2000:], "stderr": process.stderr[-2000:]})
            continue

        try:
            width, height, pixels = read_png(output_path)
        except Exception as error:  # noqa: BLE001 - regression tool reports and continues
            failures.append({"sample": sample, "reason": f"invalid PNG: {error}"})
            continue

        if (width, height) != (WIDTH, HEIGHT):
            failures.append({"sample": sample, "reason": "unexpected capture size", "actual": [width, height]})
            continue
        digest = hashlib.sha256(pixels).hexdigest()
        entry = {
            "width": width,
            "height": height,
            "frame": FRAME,
            "tolerance": 0,
            "sha256": digest,
            "file": f"baselines/{sample}.png",
        }
        if args.update:
            shutil.copyfile(output_path, baseline_dir / f"{sample}.png")
            manifest[sample] = entry
            continue

        expected_entry = manifest.get(sample)
        if expected_entry is None:
            failures.append({"sample": sample, "reason": "no baseline entry"})
            continue
        if (width, height) != (expected_entry["width"], expected_entry["height"]):
            failures.append(
                {
                    "sample": sample,
                    "reason": "size mismatch",
                    "expected": [expected_entry["width"], expected_entry["height"]],
                    "actual": [width, height],
                }
            )
            continue
        expected_path = baseline_path.parent / expected_entry["file"]
        try:
            _, _, expected_pixels = read_png(expected_path)
        except Exception as error:  # noqa: BLE001 - report a broken baseline as a failure
            failures.append({"sample": sample, "reason": f"invalid baseline PNG: {error}", "expected": str(expected_path)})
            continue
        exceeded, max_error, detail = compare(expected_pixels, pixels, expected_entry.get("tolerance", 0))
        if exceeded:
            actual_path = work_dir / f"{sample}_actual.png"
            diff_path = work_dir / f"{sample}_diff.png"
            shutil.copyfile(output_path, actual_path)
            diff = bytes(min(255, abs(a - b) * 8) for a, b in zip(expected_pixels, pixels))
            write_png(diff_path, width, height, diff)
            failures.append(
                {
                    "sample": sample,
                    "reason": detail or "pixel mismatch",
                    "maxChannelError": max_error,
                    "pixelsOutsideTolerance": exceeded,
                    "expected": str(expected_path),
                    "actual": str(actual_path),
                    "diff": str(diff_path),
                    "sha256": digest,
                }
            )

    if args.update and not failures:
        baseline_path.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        print(f"[regression] baselines updated: {baseline_path}")
        return 0

    report_path = work_dir / "regression_report.json"
    report_path.write_text(json.dumps(failures, indent=2) + "\n", encoding="utf-8")
    if failures:
        print(f"[regression] FAILED: {len(failures)} case(s); report: {report_path}")
        return 1
    print("[regression] PASS: all samples match their baselines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
