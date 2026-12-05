#!/usr/bin/env python3

import argparse
import hashlib
import os
import re
import shutil
import stat
import sys
import tarfile
import tempfile
import zipfile
from pathlib import Path


VERSION = "1.28.0"
ZIP_PACKAGE_NAME = f"micropython-{VERSION}.zip"
ZIP_PACKAGE_SHA256 = "56f5693b048d15c76b476531ce3df657c49794b9c4237597354c8f9dec14b4ad"
TAR_PACKAGE_NAME = f"micropython-{VERSION}.tar.gz"
TAR_PACKAGE_SHA256 = "b4d8f79e8d3de372445323ec9a144eca31a5c526d825c5cd41382284acd0115e"
PACKAGE_SHA256_BY_NAME = {
    ZIP_PACKAGE_NAME: ZIP_PACKAGE_SHA256,
    TAR_PACKAGE_NAME: TAR_PACKAGE_SHA256,
}
SCRIPT_DIR = Path(__file__).resolve().parent
DEFAULT_SOURCE_DIR = SCRIPT_DIR / "micropython"
DEFAULT_PACKAGE = SCRIPT_DIR / ZIP_PACKAGE_NAME
REQUIRED_FILES = (
    "py/py.cmake",
    "py/mkrules.cmake",
    "py/mpconfig.h",
    "shared/libc/abort_.c",
    "extmod/modtime.c",
    "shared/readline/readline.c",
    "shared/runtime/sys_stdio_mphal.c",
    "shared/runtime/pyexec.c",
    "shared/runtime/stdout_helpers.c",
    "shared/timeutils/timeutils.c",
    "LICENSE",
)
VERSION_DEFINITIONS = {
    "MICROPY_VERSION_MAJOR": 1,
    "MICROPY_VERSION_MINOR": 28,
    "MICROPY_VERSION_MICRO": 0,
    "MICROPY_VERSION_PRERELEASE": 0,
}
VERSION_PATTERN = re.compile(r"^#define\s+(MICROPY_VERSION_[A-Z]+)\s+(\d+)\s*$")


class PreparationError(Exception):
    pass


def parse_args():
    parser = argparse.ArgumentParser(
        description="Check or restore the pinned MicroPython source tree."
    )
    parser.add_argument(
        "--source-dir",
        type=Path,
        default=Path(os.environ.get("MICROPYTHON_SOURCE_DIR", DEFAULT_SOURCE_DIR)),
        help="MicroPython source directory (default: component/micropython)",
    )
    parser.add_argument(
        "--package",
        type=Path,
        default=Path(os.environ.get("MICROPYTHON_PACKAGE", DEFAULT_PACKAGE)),
        help="offline micropython-1.28.0.zip or .tar.gz package",
    )
    checksum_group = parser.add_mutually_exclusive_group()
    checksum_group.add_argument(
        "--sha256",
        default=os.environ.get("MICROPYTHON_PACKAGE_SHA256"),
        help="expected package SHA256; defaults to the pinned value",
    )
    checksum_group.add_argument(
        "--checksum-file",
        type=Path,
        help="file containing the expected package SHA256",
    )
    parser.add_argument(
        "--check-only",
        action="store_true",
        help="only validate an existing source directory",
    )
    return parser.parse_args()


def path_exists(path):
    return path.exists() or path.is_symlink()


def source_validation_errors(source_dir):
    errors = []
    if not path_exists(source_dir):
        return [f"source directory does not exist: {source_dir}"]
    if not source_dir.is_dir() or source_dir.is_symlink():
        return [f"source path is not a real directory: {source_dir}"]

    for relative_path in REQUIRED_FILES:
        path = source_dir / relative_path
        if path.is_symlink():
            errors.append(f"required file is a symbolic link: {relative_path}")
        elif not path.is_file():
            errors.append(f"required file is missing: {relative_path}")

    version_file = source_dir / "py/mpconfig.h"
    if version_file.is_file() and not version_file.is_symlink():
        definitions = {}
        try:
            for line in version_file.read_text(encoding="utf-8").splitlines():
                match = VERSION_PATTERN.match(line)
                if match:
                    definitions[match.group(1)] = int(match.group(2))
        except (OSError, UnicodeError) as exc:
            errors.append(f"cannot read version file: {exc}")
        else:
            for name, expected in VERSION_DEFINITIONS.items():
                actual = definitions.get(name)
                if actual != expected:
                    errors.append(
                        f"unexpected {name}: expected {expected}, got {actual}"
                    )

    return errors


def validate_source(source_dir):
    errors = source_validation_errors(source_dir)
    if errors:
        raise PreparationError(
            "invalid MicroPython source directory:\n"
            + "\n".join(f"  - {error}" for error in errors)
        )


def read_expected_sha256(args, package):
    if args.checksum_file:
        try:
            content = args.checksum_file.read_text(encoding="ascii")
        except (OSError, UnicodeError) as exc:
            raise PreparationError(
                f"cannot read checksum file {args.checksum_file}: {exc}"
            ) from exc
        checksum = content.split()[0] if content.split() else ""
    elif args.sha256:
        checksum = args.sha256
    else:
        checksum = PACKAGE_SHA256_BY_NAME.get(package.name)
        if checksum is None:
            raise PreparationError(
                f"no pinned SHA256 for package {package.name!r}; "
                "pass --sha256 or --checksum-file"
            )

    checksum = checksum.strip().lower()
    if not re.fullmatch(r"[0-9a-f]{64}", checksum):
        raise PreparationError("expected SHA256 must contain exactly 64 hex digits")
    return checksum


def calculate_sha256(path):
    digest = hashlib.sha256()
    try:
        with path.open("rb") as package_file:
            for chunk in iter(lambda: package_file.read(1024 * 1024), b""):
                digest.update(chunk)
    except OSError as exc:
        raise PreparationError(f"cannot read package {path}: {exc}") from exc
    return digest.hexdigest()


def verify_package(package, expected_sha256):
    if not package.is_file() or package.is_symlink():
        raise PreparationError(f"package is not a regular file: {package}")
    actual_sha256 = calculate_sha256(package)
    if actual_sha256 != expected_sha256:
        raise PreparationError(
            f"package SHA256 mismatch: expected {expected_sha256}, "
            f"got {actual_sha256}"
        )


def member_parts(member_name):
    if not member_name or member_name.startswith(("/", "\\")):
        raise PreparationError(f"unsafe archive member path: {member_name!r}")
    if "\\" in member_name:
        raise PreparationError(f"unsafe archive member path: {member_name!r}")

    parts = member_name.split("/")
    if parts and parts[-1] == "":
        parts.pop()
    if not parts or parts[0] != "micropython":
        raise PreparationError(
            f"archive member is outside the micropython/ root: {member_name!r}"
        )
    if any(not part or part in (".", "..") for part in parts):
        raise PreparationError(f"unsafe archive member path: {member_name!r}")
    normalized = "/".join(parts)
    if member_name not in (normalized, normalized + "/"):
        raise PreparationError(f"non-canonical archive member path: {member_name!r}")
    return parts


def extract_tar_package(package, stage_root):
    seen_paths = set()
    directory_modes = []
    root_seen = False

    try:
        archive = tarfile.open(package, mode="r:gz")
    except (OSError, tarfile.TarError) as exc:
        raise PreparationError(f"cannot open package {package}: {exc}") from exc

    with archive:
        try:
            members = archive.getmembers()
            for member in members:
                parts = member_parts(member.name)
                relative_name = "/".join(parts)
                if relative_name in seen_paths:
                    raise PreparationError(
                        f"duplicate archive member path: {member.name!r}"
                    )
                seen_paths.add(relative_name)

                if relative_name == "micropython":
                    if not member.isdir():
                        raise PreparationError("archive root micropython/ is not a directory")
                    root_seen = True
                    directory_modes.append((parts, member.mode))
                    continue

                if member.isdir():
                    directory_modes.append((parts, member.mode))
                    continue
                if not member.isreg():
                    raise PreparationError(
                        f"archive contains unsupported non-regular entry: {member.name!r}"
                    )

                target = stage_root.joinpath(*parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                source_file = archive.extractfile(member)
                if source_file is None:
                    raise PreparationError(f"cannot read archive member: {member.name!r}")
                with source_file, target.open("xb") as target_file:
                    shutil.copyfileobj(source_file, target_file, length=1024 * 1024)
                target.chmod(member.mode & 0o777)
        except (OSError, tarfile.TarError) as exc:
            raise PreparationError(f"cannot extract package: {exc}") from exc

    if not root_seen:
        raise PreparationError("archive does not contain the micropython/ root directory")

    for parts, mode in reversed(directory_modes):
        target = stage_root.joinpath(*parts)
        target.mkdir(parents=True, exist_ok=True)
        target.chmod(mode & 0o777)


def extract_zip_package(package, stage_root):
    seen_paths = set()
    directory_modes = []
    root_seen = False

    try:
        archive = zipfile.ZipFile(package, mode="r")
    except (OSError, zipfile.BadZipFile) as exc:
        raise PreparationError(f"cannot open package {package}: {exc}") from exc

    with archive:
        try:
            for member in archive.infolist():
                parts = member_parts(member.filename)
                relative_name = "/".join(parts)
                if relative_name in seen_paths:
                    raise PreparationError(
                        f"duplicate archive member path: {member.filename!r}"
                    )
                seen_paths.add(relative_name)

                mode = (member.external_attr >> 16) & 0o177777
                is_directory = member.is_dir() or member.filename.endswith("/")
                if relative_name == "micropython":
                    if not is_directory:
                        raise PreparationError("archive root micropython/ is not a directory")
                    root_seen = True
                    directory_modes.append((parts, mode))
                    continue

                if is_directory:
                    directory_modes.append((parts, mode))
                    continue
                file_type = stat.S_IFMT(mode)
                if file_type not in (0, stat.S_IFREG):
                    raise PreparationError(
                        f"archive contains unsupported non-regular entry: {member.filename!r}"
                    )

                target = stage_root.joinpath(*parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                with archive.open(member, mode="r") as source_file, target.open("xb") as target_file:
                    shutil.copyfileobj(source_file, target_file, length=1024 * 1024)
                target.chmod((mode & 0o777) or 0o644)
        except (OSError, RuntimeError, zipfile.BadZipFile) as exc:
            raise PreparationError(f"cannot extract package: {exc}") from exc

    if not root_seen:
        raise PreparationError("archive does not contain the micropython/ root directory")

    for parts, mode in reversed(directory_modes):
        target = stage_root.joinpath(*parts)
        target.mkdir(parents=True, exist_ok=True)
        target.chmod((mode & 0o777) or 0o755)


def extract_package(package, stage_root):
    package_name = package.name.lower()
    if package_name.endswith(".zip"):
        extract_zip_package(package, stage_root)
    elif package_name.endswith(".tar.gz") or package_name.endswith(".tgz"):
        extract_tar_package(package, stage_root)
    else:
        raise PreparationError(
            f"unsupported package format for {package.name!r}; "
            "use .zip or .tar.gz"
        )


def restore_source(source_dir, package):
    source_dir.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(
        prefix=".micropython-prepare-", dir=source_dir.parent
    ) as temporary_dir:
        stage_root = Path(temporary_dir) / "micropython"
        stage_root.mkdir()
        extract_package(package, Path(temporary_dir))
        validate_source(stage_root)
        if path_exists(source_dir):
            raise PreparationError(
                f"source directory appeared during preparation; left unchanged: {source_dir}"
            )
        stage_root.rename(source_dir)


def main():
    args = parse_args()
    source_dir = args.source_dir.expanduser().resolve()
    package = args.package.expanduser().resolve()

    try:
        if path_exists(source_dir):
            validate_source(source_dir)
            print(f"MicroPython {VERSION} source is ready: {source_dir}")
            return 0

        if args.check_only:
            raise PreparationError(f"source directory does not exist: {source_dir}")

        expected_sha256 = read_expected_sha256(args, package)
        verify_package(package, expected_sha256)
        print(f"Verified package SHA256: {expected_sha256}")
        restore_source(source_dir, package)
        print(f"Restored MicroPython {VERSION} source: {source_dir}")
        return 0
    except PreparationError as exc:
        print(f"MicroPython source preparation failed: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
