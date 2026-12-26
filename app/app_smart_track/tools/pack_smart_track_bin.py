#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Pack the combined smart-track TNPU model, motor INI and AE INI into one self-describing
MOBL image. Burn the image at the start of the Burner partition named
smart_track; smart_track_model_loader.c reads it with im_sfc_nor_read().

Image layout (little endian, shared with smart_track_model_loader.h):
  header:  magic(4, "MOBL") version_major(1) version_minor(0) reserved[2]
           entry_count(4)
  entries: entry_count * { name[32] offset(4) size(4) crc32(4) }
  data:    entry payloads concatenated, offset relative to the partition start

Usage (defaults resolve inside the SDK tree):
  python3 app/app_smart_track/tools/pack_smart_track_bin.py
  python3 app/app_smart_track/tools/pack_smart_track_bin.py --output /tmp/smart_track_model.bin
"""
import argparse
import os
import struct
import zlib

MAGIC = 0x4C424F4D  # "MOBL"
VERSION_MAJOR = 1
VERSION_MINOR = 0
NAME_MAX = 32
HEADER_SIZE = 12
ENTRY_SIZE = 44

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
SDK_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", "..", ".."))
MODEL_DIR = os.path.join(
    SDK_ROOT, "components", "algorithm", "g32s10", "TNPU", "multi_obj_det",
    "model")

DEFAULT_MODEL = os.path.join(MODEL_DIR, "s10_multi_person_ges_reid.mgk")
DEFAULT_MOTOR = os.path.join(SCRIPT_DIR, "..", "res", "config", "motor.ini")
# The AE tuning table of the product board's sensor. The filesystem build keeps a
# per-board INI on /fs; this copy is the one that ships inside the image.
DEFAULT_AE = os.path.join(SCRIPT_DIR, "..", "res", "config",
                          "smart_track_ae_gc032a.ini")
DEFAULT_OUTPUT = os.path.join(SDK_ROOT, "build", "artifacts",
                              "smart_track_model.bin")


def build_entry(name, offset, data):
    name_bytes = name.encode("utf-8")[:NAME_MAX].ljust(NAME_MAX, b"\x00")
    return struct.pack("<32sIII", name_bytes, offset, len(data),
                       zlib.crc32(data) & 0xFFFFFFFF)


def main():
    parser = argparse.ArgumentParser(
        description="Pack the combined smart-track model, motor.ini and AE INI into "
                    "smart_track_model.bin")
    parser.add_argument("--model", default=DEFAULT_MODEL,
                        help="combined ReID/person/gesture model s10_multi_person_ges_reid.mgk")
    parser.add_argument("--motor", default=DEFAULT_MOTOR,
                        help="motor INI file packed as the motor_cfg entry")
    parser.add_argument("--ae", default=DEFAULT_AE,
                        help="AE INI file packed as the ae_cfg entry")
    parser.add_argument("--output", default=DEFAULT_OUTPUT,
                        help="output image path")
    args = parser.parse_args()

    entries = [
        ("combined", args.model),
        ("motor_cfg", args.motor),
        ("ae_cfg", args.ae),
    ]

    datas = []
    for name, path in entries:
        with open(path, "rb") as f:
            datas.append(f.read())
        print("[%-11s] %-28s %8d bytes" % (name, os.path.relpath(path, SDK_ROOT),
                                           len(datas[-1])))

    header = struct.pack("<IBB2sI", MAGIC, VERSION_MAJOR, VERSION_MINOR,
                         b"\x00\x00", len(entries))

    entry_blob = b""
    body = b""
    offset = HEADER_SIZE + ENTRY_SIZE * len(entries)
    for (name, _), data in zip(entries, datas):
        entry_blob += build_entry(name, offset, data)
        body += data
        offset += len(data)

    output_dir = os.path.dirname(os.path.abspath(args.output))
    os.makedirs(output_dir, exist_ok=True)
    with open(args.output, "wb") as f:
        f.write(header)
        f.write(entry_blob)
        f.write(body)

    total = offset
    print("write %s: header=%d entries=%d body=%d total=%d (0x%x)"
          % (os.path.relpath(args.output, SDK_ROOT), HEADER_SIZE,
             ENTRY_SIZE * len(entries), len(body), total, total))


if __name__ == "__main__":
    main()
