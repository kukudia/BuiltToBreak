#!/usr/bin/env python3
"""BTBScreenshotDiff: fixed-camera screenshot regression with a schema, self-test and diff image.

Exit codes: 0 pass, 2 visual regression, 4 usage or unreadable input.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

SCHEMA_VERSION = 1


def load_rgb(path: Path) -> Image.Image:
    image = Image.open(path)
    return image.convert("RGB")


def compare(expected: Path, actual: Path, out_dir: Path, pixel_threshold: int,
            max_changed_fraction: float, max_mean_error: float) -> dict:
    left = load_rgb(expected)
    right = load_rgb(actual)
    if left.size != right.size:
        raise ValueError(f"size mismatch: expected {left.size}, actual {right.size}")

    diff = ImageChops.difference(left, right)
    gray = diff.convert("L")
    changed = gray.point(lambda value: 255 if value > pixel_threshold else 0)
    histogram = changed.histogram()
    changed_pixels = sum(histogram[1:])
    total_pixels = left.size[0] * left.size[1]
    changed_fraction = changed_pixels / total_pixels if total_pixels else 0.0
    mean_error = sum(value * count for value, count in enumerate(gray.histogram())) / total_pixels
    max_error = max(index for index, count in enumerate(gray.histogram()) if count) if total_pixels else 0
    psnr = 99.0 if mean_error == 0 else 20.0 * math.log10(255.0 / math.sqrt(
        sum((value ** 2) * count for value, count in enumerate(gray.histogram())) / total_pixels))

    out_dir.mkdir(parents=True, exist_ok=True)
    diff_path = out_dir / "diff.png"
    amplified = gray.point(lambda value: min(255, value * 6))
    amplified.save(diff_path)

    passed = changed_fraction <= max_changed_fraction and mean_error <= max_mean_error
    return {
        "schemaVersion": SCHEMA_VERSION,
        "tool": "BTBScreenshotDiff",
        "expected": str(expected),
        "actual": str(actual),
        "width": left.size[0],
        "height": left.size[1],
        "changedPixels": changed_pixels,
        "totalPixels": total_pixels,
        "changedFraction": changed_fraction,
        "meanAbsError": mean_error,
        "maxAbsError": max_error,
        "psnr": psnr,
        "thresholds": {
            "pixelThreshold": pixel_threshold,
            "maxChangedFraction": max_changed_fraction,
            "maxMeanAbsError": max_mean_error,
        },
        "diffImage": str(diff_path),
        "passed": passed,
    }


def self_test(root: Path) -> int:
    root.mkdir(parents=True, exist_ok=True)
    base = Image.new("RGB", (160, 90), (18, 34, 52))
    draw = ImageDraw.Draw(base)
    for x in range(20, 140, 10):
        draw.rectangle((x, 20, x + 4, 70), fill=(90, 180, 220))
    expected = root / "self-expected.png"
    base.save(expected)

    tiny = base.copy()
    ImageDraw.Draw(tiny).rectangle((4, 4, 8, 8), fill=(250, 60, 40))
    tiny_path = root / "self-tiny.png"
    tiny.save(tiny_path)
    tiny_result = compare(expected, tiny_path, root / "self-tiny-diff", 8, 0.01, 2.0)

    broken = base.copy()
    ImageDraw.Draw(broken).rectangle((0, 0, 159, 89), fill=(10, 10, 10))
    broken_path = root / "self-broken.png"
    broken.save(broken_path)
    broken_result = compare(expected, broken_path, root / "self-broken-diff", 8, 0.01, 2.0)

    ok = tiny_result["passed"] and not broken_result["passed"]
    summary = {
        "schemaVersion": SCHEMA_VERSION,
        "tool": "BTBScreenshotDiff.selfTest",
        "tinyChangePassed": tiny_result["passed"],
        "brokenChangeFailed": not broken_result["passed"],
        "tiny": tiny_result,
        "broken": broken_result,
        "passed": ok,
    }
    (root / "self-test.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(json.dumps({"selfTest": ok, "output": str(root / "self-test.json")}))
    return 0 if ok else 2


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--expected", type=Path)
    parser.add_argument("--actual", type=Path)
    parser.add_argument("--out-dir", type=Path, default=Path("Saved/BTBTools/ScreenshotDiff"))
    parser.add_argument("--pixel-threshold", type=int, default=8)
    parser.add_argument("--max-changed-fraction", type=float, default=0.01)
    parser.add_argument("--max-mean-error", type=float, default=2.0)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return self_test(args.out_dir)
    if not args.expected or not args.actual:
        parser.error("--expected and --actual are required unless --self-test is used")
    try:
        result = compare(args.expected, args.actual, args.out_dir, args.pixel_threshold,
                         args.max_changed_fraction, args.max_mean_error)
    except Exception as exc:  # noqa: BLE001 - CLI boundary
        print(f"screenshot diff failed: {exc}", file=sys.stderr)
        return 4
    (args.out_dir / "score.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps({key: result[key] for key in
                      ("changedFraction", "meanAbsError", "psnr", "passed", "diffImage")}))
    return 0 if result["passed"] else 2


if __name__ == "__main__":
    sys.exit(main())
