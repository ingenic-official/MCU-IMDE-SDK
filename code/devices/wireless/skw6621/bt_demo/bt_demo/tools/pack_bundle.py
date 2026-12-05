"""Package the matching SDK/application siblings and optional bin/ firmware."""
from pathlib import Path, PurePosixPath
import argparse
import hashlib
import io
import re
import sys
import tarfile

sys.dont_write_bytecode = True
from pack_demo import collect_files, is_within


def sdk_files(sdk):
    manifest = sdk / "SHA256SUMS"
    if not manifest.is_file():
        raise ValueError("Use a complete binary SDK with SHA256SUMS: " + str(sdk))
    expected = {}
    for line in manifest.read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  (.+)", line)
        if match is None:
            raise ValueError("Invalid SDK checksum entry")
        checksum, name = match.groups()
        relative = PurePosixPath(name)
        if (relative.is_absolute() or ".." in relative.parts or "\\" in name
                or name in expected or name == "SHA256SUMS"):
            raise ValueError("Unsafe or duplicate SDK checksum entry: " + name)
        path = sdk / name
        if (not path.is_file() or path.is_symlink()
                or hashlib.sha256(path.read_bytes()).hexdigest() != checksum):
            raise ValueError("SDK checksum mismatch: " + name)
        if relative.parts[0] not in {"include", "lib", "cmake", "docs", "README.md"}:
            raise ValueError("Unexpected SDK file: " + name)
        if path.suffix.lower() in {".c", ".cpp", ".o", ".obj", ".exe", ".pyc"}:
            raise ValueError("Implementation or build artifact in SDK: " + name)
        expected[name] = path
    actual = {p.relative_to(sdk).as_posix() for p in sdk.rglob("*") if p.is_file()}
    if actual != set(expected) | {"SHA256SUMS"}:
        raise ValueError("SDK file set differs from SHA256SUMS")
    for name in ("README.md", "lib/libbtstack_swt.a", "cmake/BTstackSdkConfig.cmake",
                 "cmake/BTstackSdkMetadata.cmake", "include/config.sha256", "include/headers.sha256",
                 "include/port/btstack_port.h", "include/port/btstack_config.h",
                 "include/port/swtbt_stack_log.h", "include/driver/swtbt_hci.h",
                 "include/btstack/src/btstack.h",
                 "docs/01_部署与构建.md", "docs/02_协议栈接口与应用开发.md",
                 "docs/03_驱动日志与平台适配.md", "docs/04_API清单.md"):
        if name not in expected:
            raise ValueError("Incomplete binary SDK: " + name)
    if (sdk / "lib/libbtstack_swt.a").read_bytes()[:8] != b"!<arch>\n":
        raise ValueError("SDK library is not a static archive")
    metadata = (sdk / "cmake/BTstackSdkMetadata.cmake").read_text(encoding="utf-8")
    if not re.search(r'set\(BTSTACK_SDK_API_NAMESPACE "swtbt_stack"\)', metadata) or '"REBUILD_REQUIRED"' in metadata:
        raise ValueError("SDK namespace mismatch: rebuild the swtbt_stack target library and reinstall its matching headers first")
    config_hash = hashlib.sha256((sdk / "include/port/btstack_config.h").read_bytes()).hexdigest()
    config_match = re.search(r'set\(BTSTACK_SDK_CONFIG_SHA256 "([0-9a-f]{64})"\)', metadata)
    snapshot_match = re.match(r"([0-9a-f]{64})(?:\s|$)", (sdk / "include/config.sha256").read_text(encoding="utf-8"))
    if (config_match is None or snapshot_match is None or config_match.group(1) != config_hash
            or snapshot_match.group(1) != config_hash):
        raise ValueError("SDK configuration does not match its metadata")
    library_match = re.search(r'set\(BTSTACK_SDK_LIBRARY_SHA256 "([0-9a-f]{64})"\)', metadata)
    if library_match and library_match.group(1) != hashlib.sha256((sdk / "lib/libbtstack_swt.a").read_bytes()).hexdigest():
        raise ValueError("SDK library does not match its metadata")
    headers = set()
    for line in (sdk / "include/headers.sha256").read_text(encoding="utf-8").splitlines():
        match = re.fullmatch(r"([0-9a-f]{64})  ((?:btstack/src|port|driver)/.+\.h)", line)
        if match is None:
            raise ValueError("Invalid SDK header checksum entry")
        checksum, name = match.groups()
        if ".." in PurePosixPath(name).parts or "\\" in name or name in headers:
            raise ValueError("Unsafe or duplicate SDK header entry: " + name)
        if "include/" + name not in expected or hashlib.sha256((sdk / "include" / name).read_bytes()).hexdigest() != checksum:
            raise ValueError("SDK header checksum mismatch: " + name)
        headers.add(name)
    if not headers or headers != {p.relative_to(sdk / "include").as_posix() for p in (sdk / "include").rglob("*.h")}:
        raise ValueError("SDK header set differs from headers.sha256")
    return [expected[name] for name in sorted(expected)] + [manifest]


def package(output=None):
    demo = Path(__file__).resolve().parents[1]
    bundle = demo.parent
    if demo.name != "bt_demo" or not (bundle / "swtbt_sdk").is_dir():
        raise ValueError("Expected sibling directories bt_demo/ and swtbt_sdk/")
    directories = {p.name for p in bundle.iterdir() if p.is_dir()}
    if not {"bt_demo", "swtbt_sdk"} <= directories or not directories <= {"bt_demo", "swtbt_sdk", "bin"}:
        raise ValueError("Delivery root must contain bt_demo and swtbt_sdk, with an optional bin directory")
    files = collect_files(demo) + sdk_files(bundle / "swtbt_sdk")
    if (bundle / "bin").is_dir():
        files += sorted(path for path in (bundle / "bin").rglob("*") if path.is_file())
    if (bundle / "README.md").is_file():
        files.append(bundle / "README.md")
    if any(p.is_symlink() or not is_within(p.resolve(), bundle.resolve()) for p in files):
        raise ValueError("Delivery files must be regular files inside the bundle")
    output = (output or bundle.parent / "anson_doc/bt_demo.tar.gz").resolve()
    if is_within(output, bundle) or not output.name.endswith(".tar.gz"):
        raise ValueError("Archive must end in .tar.gz and be outside the delivery root")
    output.parent.mkdir(parents=True, exist_ok=True)
    files = sorted(files)
    manifest = "".join(hashlib.sha256(p.read_bytes()).hexdigest() + "  " +
                       p.relative_to(bundle).as_posix() + "\n" for p in files).encode("utf-8")
    manifest_name = bundle.name + "/SHA256SUMS"
    with tarfile.open(output, "w:gz", format=tarfile.PAX_FORMAT) as archive:
        for path in files:
            info = archive.gettarinfo(str(path), arcname=bundle.name + "/" + path.relative_to(bundle).as_posix())
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            info.mode = 0o755 if path.suffix == ".sh" else 0o644
            with path.open("rb") as stream:
                archive.addfile(info, stream)
        info = tarfile.TarInfo(manifest_name)
        info.size, info.mode = len(manifest), 0o644
        archive.addfile(info, io.BytesIO(manifest))
    with tarfile.open(output, "r:gz") as archive:
        names = archive.getnames()
        if len(names) != len(set(names)):
            raise ValueError("Duplicate archive entries")
        for path in files:
            name = bundle.name + "/" + path.relative_to(bundle).as_posix()
            if archive.extractfile(name).read() != path.read_bytes():
                raise ValueError("Archive verification failed: " + name)
        if archive.extractfile(manifest_name).read() != manifest:
            raise ValueError("Archive manifest verification failed")
    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    output.with_name(output.name + ".sha256").write_text(digest + "  " + output.name + "\n", encoding="ascii")
    print(f"PASS: complete SDK + application delivery, {len(files)} files verified")
    print(output)
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, help="Complete delivery .tar.gz; default ../../anson_doc/bt_demo.tar.gz")
    package(parser.parse_args().archive)
