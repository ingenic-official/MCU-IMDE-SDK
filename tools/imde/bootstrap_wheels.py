"""Wheel parsing, matching, and safe archive extraction."""

from __future__ import annotations

import os
import shutil
import sys
import sysconfig
import tarfile
import zipfile
from pathlib import Path
from typing import Any


def extension_tag() -> str:
    suffix = sysconfig.get_config_var("EXT_SUFFIX") or ""
    if suffix.startswith("."):
        suffix = suffix[1:]
    if suffix.endswith(".pyd"):
        suffix = suffix[:-4]
    return suffix or f"py{sys.version_info.major}{sys.version_info.minor}"


def parse_wheel_tags(wheel_name: str) -> dict[str, Any]:
    """Parse a wheel filename into structured components.

    Wheel filenames follow PEP 491: {distribution}-{version}(-{build tag})?
    -{python tag}-{abi tag}-{platform tag}.whl
    """
    result: dict[str, Any] = {
        "distribution": None, "version": None, "build_tag": None,
        "python_tags": [], "abi_tags": [], "platform_tags": [], "valid": False,
    }
    if not wheel_name.lower().endswith(".whl"):
        return result
    stem = wheel_name[:-4]
    parts = stem.split("-")
    if len(parts) < 5:
        return result
    result["platform_tags"] = parts[-1].split(".")
    result["abi_tags"] = parts[-2].split(".")
    result["python_tags"] = parts[-3].split(".")
    prefix_parts = parts[:-3]
    if len(prefix_parts) < 2:
        return result
    if len(prefix_parts) >= 3 and prefix_parts[-1].isdigit() and prefix_parts[-2][:1].isdigit():
        result["build_tag"] = prefix_parts[-1]
        result["version"] = prefix_parts[-2]
        result["distribution"] = "-".join(prefix_parts[:-2])
    else:
        result["version"] = prefix_parts[-1]
        result["distribution"] = "-".join(prefix_parts[:-1])
    result["valid"] = bool(result["distribution"] and result["version"])
    return result


def is_relative_to(path: Path, root: Path) -> bool:
    try:
        path.relative_to(root)
        return True
    except ValueError:
        return False


def safe_extract_zip(archive_path: Path, target_dir: Path) -> None:
    target_root = target_dir.resolve()
    with zipfile.ZipFile(archive_path, "r") as zf:
        for member in zf.infolist():
            normalized = member.filename.replace("\\", "/")
            parts = [part for part in normalized.split("/") if part]
            if not parts or any(part == ".." for part in parts):
                raise RuntimeError(f"Unsafe archive member path: {member.filename}")
            candidate = target_root.joinpath(*parts).resolve()
            if candidate != target_root and not is_relative_to(candidate, target_root):
                raise RuntimeError(f"Unsafe archive member path: {member.filename}")
        zf.extractall(target_root)


def safe_extract_tar(archive_path: Path, target_dir: Path) -> None:
    target_root = target_dir.resolve()
    target_dir.mkdir(parents=True, exist_ok=True)
    with tarfile.open(archive_path, "r:gz") as tf:
        for member in tf.getmembers():
            normalized = member.name.replace("\\", "/")
            if member.islnk() or member.issym():
                link_target = member.linkname.replace("\\", "/")
                link_path = Path(link_target)
                if link_path.is_absolute() or link_path.drive:
                    raise RuntimeError(f"Unsafe archive link: {member.name} -> {member.linkname}")
                resolved = (target_root.joinpath(*(normalized.split("/"))).parent / link_path).resolve()
                if not is_relative_to(resolved, target_root):
                    raise RuntimeError(f"Unsafe archive link: {member.name} -> {member.linkname}")
                continue
            if member.isdir():
                continue
            parts = [part for part in normalized.split("/") if part]
            if not parts or any(part == ".." for part in parts):
                raise RuntimeError(f"Unsafe archive member path: {member.name}")
            candidate = target_root.joinpath(*parts).resolve()
            if candidate != target_root and not is_relative_to(candidate, target_root):
                raise RuntimeError(f"Unsafe archive member path: {member.name}")
        for member in tf.getmembers():
            normalized = member.name.replace("\\", "/")
            if member.isdir():
                target_root.joinpath(*(normalized.split("/"))).mkdir(parents=True, exist_ok=True)
                continue
            if member.islnk() or member.issym():
                continue
            parts = [part for part in normalized.split("/") if part]
            dest = target_root.joinpath(*parts)
            dest.parent.mkdir(parents=True, exist_ok=True)
            with tf.extractfile(member) as src, open(dest, "wb") as dst:
                shutil.copyfileobj(src, dst)


def safe_extract_tar_bz2(archive_path: Path, target_dir: Path) -> None:
    """Same as safe_extract_tar but for bzip2-compressed archives."""
    target_root = target_dir.resolve()
    target_dir.mkdir(parents=True, exist_ok=True)
    with tarfile.open(archive_path, "r:bz2") as tf:
        for member in tf.getmembers():
            normalized = member.name.replace("\\", "/")
            if member.islnk() or member.issym():
                link_target = member.linkname.replace("\\", "/")
                link_path = Path(link_target)
                if link_path.is_absolute() or link_path.drive:
                    raise RuntimeError(f"Unsafe archive link: {member.name} -> {member.linkname}")
                resolved = (target_root.joinpath(*(normalized.split("/"))).parent / link_path).resolve()
                if not is_relative_to(resolved, target_root):
                    raise RuntimeError(f"Unsafe archive link: {member.name} -> {member.linkname}")
                continue
            if member.isdir():
                continue
            parts = [part for part in normalized.split("/") if part]
            if not parts or any(part == ".." for part in parts):
                raise RuntimeError(f"Unsafe archive member path: {member.name}")
            candidate = target_root.joinpath(*parts).resolve()
            if candidate != target_root and not is_relative_to(candidate, target_root):
                raise RuntimeError(f"Unsafe archive member path: {member.name}")
        for member in tf.getmembers():
            normalized = member.name.replace("\\", "/")
            if member.isdir():
                target_root.joinpath(*(normalized.split("/"))).mkdir(parents=True, exist_ok=True)
                continue
            if member.islnk() or member.issym():
                continue
            parts = [part for part in normalized.split("/") if part]
            dest = target_root.joinpath(*parts)
            dest.parent.mkdir(parents=True, exist_ok=True)
            with tf.extractfile(member) as src, open(dest, "wb") as dst:
                shutil.copyfileobj(src, dst)


def _safe_extract_native(archive_path: Path, target_dir: Path) -> None:
    """Use system tar/unzip on macOS to preserve signatures/symlinks/permissions."""
    import subprocess as _sp
    target_dir.mkdir(parents=True, exist_ok=True)
    name = archive_path.name.lower()
    if name.endswith(".tar.bz2"):
        _sp.run(["tar", "-xjf", str(archive_path), "-C", str(target_dir),
                 "--strip-components=1"], check=True)
    elif name.endswith(".tar.gz") or name.endswith(".tgz"):
        _sp.run(["tar", "-xzf", str(archive_path), "-C", str(target_dir),
                 "--strip-components=1"], check=True)
    elif name.endswith(".zip"):
        _sp.run(["unzip", "-q", str(archive_path), "-d", str(target_dir)], check=True)
    else:
        raise RuntimeError(f"Unsupported archive type: {archive_path.name}")


def safe_extract_archive(archive_path: Path, target_dir: Path) -> None:
    # macOS: use system tar/unzip to preserve code signatures and extended attributes
    if sys.platform == "darwin":
        return _safe_extract_native(archive_path, target_dir)
    name = archive_path.name.lower()
    if name.endswith(".zip"):
        safe_extract_zip(archive_path, target_dir)
    elif name.endswith(".tar.bz2"):
        safe_extract_tar_bz2(archive_path, target_dir)
    elif name.endswith(".tar.gz") or name.endswith(".tgz"):
        safe_extract_tar(archive_path, target_dir)
    else:
        raise RuntimeError(f"Unsupported archive type: {archive_path.name}")


def make_executable(path: Path) -> None:
    if os.name != "nt":
        real = path.resolve() if path.is_symlink() else path
        real.chmod(real.stat().st_mode | 0o755)
    if sys.platform == "darwin":
        _clear_quarantine(path)


def clear_quarantine(path: Path) -> None:
    _clear_quarantine(path)


def adhoc_sign_binaries(target_dir: Path) -> None:
    """Ad-hoc re-sign individual binaries after tar extraction broke bundle signatures."""
    if sys.platform != "darwin":
        return
    import subprocess as _sp
    for f in target_dir.rglob("*"):
        if f.is_file() and f.suffix == "":
            _sp.run(["codesign", "-s", "-", "-f", str(f)],
                    capture_output=True, check=False)

def _clear_quarantine(path: Path) -> None:
    """Remove macOS quarantine/com.apple.quarantine attributes blocking downloaded binaries."""
    if sys.platform != "darwin":
        return
    import subprocess as _sp
    _sp.run(["/usr/bin/xattr", "-cr", str(path)], capture_output=True, check=False)


def find_binary_in_dir(root: Path, binary_name: str) -> Path | None:
    if not root.is_dir():
        return None

    preferred = root / "CMake.app" / "Contents" / "bin" / binary_name
    if binary_name == "cmake" and preferred.is_file():
        return preferred

    candidates = sorted(root.rglob(binary_name), key=lambda p: str(p))
    if binary_name == "cmake":
        candidates.sort(key=lambda p: ("/Contents/MacOS/" in p.as_posix(), str(p)))
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    return None


def current_python_tags() -> list[str]:
    tags: list[str] = []
    major, minor = sys.version_info.major, sys.version_info.minor
    tags.append(f"cp{major}{minor}")
    tags.append(f"pp{major}{minor}")
    tags.append(f"py{major}{minor}")
    tags.append(f"py{major}")
    tags.append(f"cp{major}{minor}m")
    return tags


def bundle_matches_current_python(bundle_prefix: str, wheel_name: str) -> bool:
    parsed = parse_wheel_tags(wheel_name)
    if not parsed["valid"]:
        return False
    if not wheel_name.lower().startswith(bundle_prefix.lower()):
        return False
    current_tags = current_python_tags()
    wheel_py_tags = [t.lower() for t in parsed["python_tags"]]
    return any(tag.lower() in wheel_py_tags for tag in current_tags)


def find_matching_wheel(wheel_dir: Path, prefix: str) -> Path | None:
    if not wheel_dir.is_dir() or not prefix:
        return None
    for wheel in sorted(wheel_dir.glob("*.whl")):
        if bundle_matches_current_python(prefix, wheel.name):
            return wheel
    return None


def format_bundle_mismatch_message(bundle_id: str, wheel_dir: Path, prefix: str) -> str:
    major, minor = sys.version_info.major, sys.version_info.minor
    impl = "CPython"
    if hasattr(sys, "pypy_version_info"):
        impl = "PyPy"
    elif "anaconda" in sys.version.lower() or "conda" in sys.version.lower():
        impl = "Anaconda"
    msg = (
        f"Bundled dependency `{bundle_id}` is configured but no matching wheel "
        f"was found for {impl} {major}.{minor}."
    )
    if wheel_dir.is_dir():
        available: list[str] = []
        for wheel in sorted(wheel_dir.glob("*.whl")):
            parsed = parse_wheel_tags(wheel.name)
            if parsed["valid"]:
                py_tags = ", ".join(parsed["python_tags"])
                available.append(f"{wheel.name} (python tags: {py_tags})")
            elif wheel.name.lower().startswith(prefix.lower()):
                available.append(wheel.name)
        if available:
            msg += f" Available wheels: {'; '.join(available)}."
    return msg
