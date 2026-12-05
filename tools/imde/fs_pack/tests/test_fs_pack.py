from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

_IMDE_DIR = Path(__file__).resolve().parents[2]
if str(_IMDE_DIR) not in sys.path:
    sys.path.insert(0, str(_IMDE_DIR))

from fs_pack.fat import _compute_geometry, build_fat_image, inspect_fat_image
from fs_pack.yaffs2 import build_yaffs2_image, inspect_yaffs2_image


class FilesystemPackTests(unittest.TestCase):
    def _fixture(self, root: Path) -> None:
        (root / "nested").mkdir()
        (root / "empty").mkdir()
        (root / "nested" / "hello.txt").write_text("hello\n", encoding="utf-8")
        (root / "nested" / "资源文件-with-a-long-name.bin").write_bytes(bytes(range(256)) * 10)
        (root / "zero.bin").write_bytes(b"")

    def test_fat_geometry_and_inspection(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            temp = Path(temp_dir)
            source = temp / "source"
            source.mkdir()
            self._fixture(source)
            image = temp / "fs.fat"
            report = build_fat_image(
                source,
                image,
                image_size=8 * 1024 * 1024,
                sector_size=4096,
            )
            self.assertEqual(report["fileCount"], 3)
            self.assertEqual(report["directoryCount"], 2)
            inspected = inspect_fat_image(image)
            self.assertTrue(inspected["valid"])
            self.assertEqual(inspected["imageSize"], 8 * 1024 * 1024)
            self.assertEqual(inspected["volumeLabel"], "IMDE")

    def test_fat_root_directory_accounts_for_all_lfn_records(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            temp = Path(temp_dir)
            source = temp / "source"
            source.mkdir()
            for index in range(150):
                (source / f"entry-with-long-name-{index:04d}.txt").write_text(str(index))
            image = temp / "many.fat"
            build_fat_image(
                source,
                image,
                image_size=16 * 1024 * 1024,
                sector_size=4096,
            )
            data = image.read_bytes()
            bytes_per_sector = struct.unpack_from("<H", data, 11)[0]
            reserved = struct.unpack_from("<H", data, 14)[0]
            fat_count = data[16]
            root_entries = struct.unpack_from("<H", data, 17)[0]
            fat_size = struct.unpack_from("<H", data, 22)[0]
            root_offset = (reserved + fat_count * fat_size) * bytes_per_sector
            short_entries = 0
            for offset in range(root_offset, root_offset + root_entries * 32, 32):
                record = data[offset : offset + 32]
                if record[0] == 0:
                    break
                if record[11] not in (0x0F, 0x08):
                    short_entries += 1
            self.assertEqual(short_entries, 150)

    def test_fat_type_boundary_is_deterministic(self) -> None:
        geometry = _compute_geometry(2 * 1024**3, 32768, 32768, 512)
        self.assertEqual(geometry.fat_type, "FAT16")
        self.assertLess(geometry.total_clusters, 65525)
        self.assertGreaterEqual(geometry.total_clusters, 4085)

    def test_yaffs2_round_trip_layout(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            temp = Path(temp_dir)
            source = temp / "source"
            source.mkdir()
            self._fixture(source)
            image = temp / "fs.yaffs2"
            build_yaffs2_image(source, image, page_size=2048)
            inspected = inspect_yaffs2_image(image)
            self.assertTrue(inspected["valid"])
            self.assertEqual(inspected["pageSize"], 2048)
            self.assertGreater(inspected["pages"], 0)

            data = image.read_bytes()
            headers: dict[int, str] = {}
            contents: dict[int, bytearray] = {}
            page_size = 2048
            for page_index in range(len(data) // page_size):
                page = data[page_index * page_size : (page_index + 1) * page_size]
                sequence, raw_obj_id, chunk_id, n_bytes = struct.unpack_from("<IIII", page, 2032)
                self.assertEqual(sequence, 0x1000)
                object_id = raw_obj_id & 0x0FFFFFFF
                if chunk_id & 0x80000000:
                    headers[object_id] = page[10:266].split(b"\x00", 1)[0].decode("utf-8")
                else:
                    contents.setdefault(object_id, bytearray()).extend(page[:n_bytes])

            self.assertIn("nested", headers.values())
            self.assertIn("zero.bin", headers.values())
            hello_id = next(object_id for object_id, name in headers.items() if name == "hello.txt")
            self.assertEqual(bytes(contents[hello_id]), b"hello\n")


if __name__ == "__main__":
    unittest.main()
