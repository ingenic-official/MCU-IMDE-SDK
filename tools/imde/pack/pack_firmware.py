#!/usr/bin/env python3
"""
Pack a runnable firmware image by prepending the configured SPL binary.

If no SPL binary is configured, the payload is copied to the requested output.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

_SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(_SCRIPT_DIR.parent))
from config.config_utils import read_config_value


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Prepend an SPL binary before the application payload."
    )
    parser.add_argument(
        "--payload",
        required=True,
        help="Path to the application payload binary.",
    )
    parser.add_argument(
        "--output",
        required=True,
        help="Path to the packed output image.",
    )
    parser.add_argument(
        "--config",
        help="Optional defconfig or .config file containing CONFIG_SPL_BIN_FILE.",
    )
    parser.add_argument(
        "--spl",
        help="SPL binary to prepend; overrides CONFIG_SPL_BIN_FILE.",
    )
    parser.add_argument(
        "--sdk-root",
        default=".",
        help="SDK root used to resolve relative SPL paths.",
    )
    return parser.parse_args()


def resolve_existing_path(raw_path: str, sdk_root: Path) -> Path:
    candidate = Path(raw_path)
    candidates = []

    if candidate.is_absolute():
        candidates.append(candidate)
    else:
        candidates.append(sdk_root / candidate)

    for path in candidates:
        if path.is_file():
            return path.resolve()

    candidate_lines = "\n".join(f"  - {path}" for path in candidates)
    raise FileNotFoundError(
        "Unable to resolve SPL binary. Tried:\n"
        f"{candidate_lines}\n"
        "Set CONFIG_SPL_BIN_FILE to an absolute path or a path relative to SDK root."
    )


def main() -> int:
    args = parse_args()

    sdk_root = Path(args.sdk_root).resolve()
    payload_path = Path(args.payload).resolve()
    output_path = Path(args.output).resolve()

    if not payload_path.is_file():
        print(f"error: payload not found: {payload_path}", file=sys.stderr)
        return 1

    spl_bin_file = args.spl
    if spl_bin_file is None and args.config is not None:
        config_path = Path(args.config).resolve()
        if not config_path.is_file():
            print(f"error: config not found: {config_path}", file=sys.stderr)
            return 1
        spl_bin_file = read_config_value(config_path, "CONFIG_SPL_BIN_FILE")

    if not spl_bin_file:
        payload_bytes = payload_path.read_bytes()
        output_path.parent.mkdir(parents=True, exist_ok=True)
        output_path.write_bytes(payload_bytes)
        print("SPL     : <none>")
        print(f"Payload : {payload_path}")
        print(f"Output  : {output_path}")
        print(f"Sizes   : spl=0 payload={len(payload_bytes)} total={len(payload_bytes)}")
        return 0

    try:
        spl_path = resolve_existing_path(spl_bin_file, sdk_root)
    except FileNotFoundError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    output_path.parent.mkdir(parents=True, exist_ok=True)

    spl_bytes = spl_path.read_bytes()
    payload_bytes = payload_path.read_bytes()
    output_path.write_bytes(spl_bytes + payload_bytes)

    print(f"SPL     : {spl_path}")
    print(f"Payload : {payload_path}")
    print(f"Output  : {output_path}")
    print(
        f"Sizes   : spl={len(spl_bytes)} payload={len(payload_bytes)} total={len(spl_bytes) + len(payload_bytes)}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
