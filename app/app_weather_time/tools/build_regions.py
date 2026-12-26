#!/usr/bin/env python3
"""Convert the pinned cn-division npm archive into the board's offline catalog."""

import argparse
import hashlib
import json
import struct
import tarfile
from pathlib import Path


VERSION = "2026.0.1"
ARCHIVE_SHA256 = "cd4019178b137450c50869131c951c5d2a949b8cdb330248e8f440b6757e065c"
MUNICIPALITIES = {11, 12, 31, 50}
REGION_ONLY = ((710000, "台湾省"), (810000, "香港特别行政区"), (820000, "澳门特别行政区"))


def build(provinces):
    rows = {}

    def add(parent, code, name):
        assert 100000 <= code <= 999999 and code not in rows, code
        assert isinstance(name, str) and 0 < len(name.encode("utf-8")) < 64 and "\0" not in name
        rows[code] = (parent, name)

    assert len(provinces) == 31
    counts = [0, 0]
    for province in provinces:
        prov = int(province["c"])
        prov_code = prov * 10000
        add(0, prov_code, province["n"])
        for city in province["ch"]:
            raw = str(city["c"])
            if prov in MUNICIPALITIES:
                parent = prov_code
            elif len(raw) == 4:
                parent = int(raw) * 100
                add(prov_code, parent, city["n"])
                counts[0] += 1
            else:
                # A province-administered county/city is a direct child of the province.
                assert len(raw) == 6
                add(prov_code, int(raw), city["n"])
                counts[1] += 1
                continue
            for county in city["ch"]:
                raw = str(county["c"])
                if len(raw) == 6:
                    add(parent, int(raw), county["n"])
                    counts[1] += 1
                else:
                    assert len(raw) == 12  # Towns/streets are deliberately omitted.
    for code, name in REGION_ONLY:
        add(0, code, name)

    records, names = bytearray(), bytearray()
    for code, (parent, name) in sorted(rows.items(), key=lambda row: (row[1][0], row[0])):
        records.extend(struct.pack("<III", parent, code, len(names)))
        names.extend(name.encode("utf-8") + b"\0")
    print(f"34 root entries; {counts[0]} city-level rows, {counts[1]} county-level rows")
    return b"WTR1" + struct.pack("<I", len(rows)) + records + names


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help=f"cn-division-{VERSION}.tgz")
    args = parser.parse_args()
    if hashlib.sha256(args.archive.read_bytes()).hexdigest() != ARCHIVE_SHA256:
        parser.error("archive checksum does not match the pinned version")
    with tarfile.open(args.archive, "r:gz") as archive:
        data = json.load(archive.extractfile("package/dist/code/pca.json"))
        license_text = archive.extractfile("package/LICENSE").read()
    out = Path(__file__).resolve().parents[1] / "res"
    out.mkdir(exist_ok=True)
    blob = build(data)
    (out / "regions.bin").write_bytes(blob)
    (out / "cn-division-LICENSE.txt").write_bytes(license_text)
    print(f"{len(blob):,} bytes written to regions.bin")


if __name__ == "__main__":
    main()
