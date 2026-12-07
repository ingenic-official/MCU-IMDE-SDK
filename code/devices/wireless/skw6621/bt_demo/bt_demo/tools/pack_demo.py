"""Package ONLY application demo sources, independently of the binary SDK.
Run from any directory: python /path/to/bt_demo/tools/pack_demo.py
"""
from pathlib import Path, PurePosixPath
import argparse
import hashlib
import io
import tarfile


def is_within(path, parent):
    """Path containment compatible with Python versions before 3.9."""
    try:
        path.relative_to(parent)
        return True
    except ValueError:
        return False


def collect_files(demo):
    for name in ("include", "lib", "licenses", "swtbt_sdk"):
        if (demo / name).exists():
            raise ValueError(f"SDK files must be outside the demo: {demo / name}")
    files = []
    for path in sorted(demo.rglob("*")):
        if not path.is_file():
            continue
        if path == demo / "SHA256SUMS":
            continue
        parts = path.relative_to(demo).parts
        if "__pycache__" in parts or any(part.startswith("build") for part in parts[:-1]):
            continue
        if path.suffix.lower() in {".a", ".lib", ".o", ".obj", ".exe", ".pyc"}:
            continue
        files.append(path)
    return files


def package(output=None):
    demo = Path(__file__).resolve().parents[1]
    output_root = demo.parent.parent
    files = collect_files(demo)
    output = (output or output_root / "anson_doc/bt_demo_app.tar.gz").resolve()
    if is_within(output, demo) or not output.name.endswith(".tar.gz"):
        raise ValueError("Archive must end in .tar.gz and be outside the demo directory")
    output.parent.mkdir(parents=True, exist_ok=True)
    manifest_name = demo.name + "/SHA256SUMS"
    manifest = "".join(hashlib.sha256(path.read_bytes()).hexdigest() + "  " +
                       path.relative_to(demo).as_posix() + "\n" for path in files).encode("utf-8")
    with tarfile.open(output, "w:gz", format=tarfile.PAX_FORMAT) as archive:
        for path in files:
            info = archive.gettarinfo(str(path), arcname=demo.name + "/" + path.relative_to(demo).as_posix())
            info.mode = 0o644
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            with path.open("rb") as stream:
                archive.addfile(info, stream)
        info = tarfile.TarInfo(manifest_name)
        info.size, info.mode = len(manifest), 0o644
        archive.addfile(info, io.BytesIO(manifest))
    with tarfile.open(output, "r:gz") as archive:
        for item in archive.getmembers():
            name = PurePosixPath(item.name)
            assert not name.is_absolute() and ".." not in name.parts and item.isfile()
            assert name.suffix.lower() not in {".a", ".lib", ".o", ".obj", ".exe"}
        for path in files:
            assert archive.extractfile(demo.name + "/" + path.relative_to(demo).as_posix()).read() == path.read_bytes()
        assert archive.extractfile(manifest_name).read() == manifest
    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    output.with_name(output.name + ".sha256").write_text(
        digest + "  " + output.name + "\n", encoding="ascii")
    print(f"PASS: {len(files)} demo files verified; no SDK headers/libraries/licenses included")
    print(output)
    print("SHA256: " + digest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, help="Application-only .tar.gz; defaults to ../../anson_doc/bt_demo_app.tar.gz")
    package(parser.parse_args().archive)
