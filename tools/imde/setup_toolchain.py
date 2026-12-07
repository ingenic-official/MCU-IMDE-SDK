#!/usr/bin/env python3
"""
Detect platform, download the matching toolchain archive, and print env setup.
"""

from __future__ import annotations

import argparse
import contextlib
import ftplib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.error
import urllib.request
import urllib.parse
import zipfile
from pathlib import Path
from typing import TextIO

from discovery import discover_project_dir, discover_repo_root
from download_network import ftp_url_candidates, is_fallback_worthy
from manifest import Manifest, load_manifest
from context import detect_platform as _detect_platform
from ftp_credentials import ftp_password, ftp_username

SCRIPT_PATH = Path(__file__).resolve()
DISCOVERED_PROJECT_DIR = discover_project_dir(SCRIPT_PATH)
DISCOVERED_REPO_ROOT = discover_repo_root(DISCOVERED_PROJECT_DIR)

# Cache the manifest to avoid redundant loads within a single invocation.
_MANIFEST_CACHE: Manifest | None = None


def _get_manifest() -> Manifest:
    global _MANIFEST_CACHE
    if _MANIFEST_CACHE is None:
        _MANIFEST_CACHE = load_manifest(DISCOVERED_PROJECT_DIR / "imde.json")
    return _MANIFEST_CACHE


class SetupError(Exception):
    """User-facing setup failure."""


def _is_relative_to(path: Path, root: Path) -> bool:
    try:
        path.relative_to(root)
        return True
    except ValueError:
        return False


def _ensure_child_path(path: Path, root: Path, label: str, *, allow_equal: bool = False) -> Path:
    resolved_path = path.resolve()
    resolved_root = root.resolve()
    if resolved_path == resolved_root and not allow_equal:
        raise SetupError(f"{label} must not be the root directory: {resolved_path}")
    if resolved_path != resolved_root and not _is_relative_to(resolved_path, resolved_root):
        raise SetupError(f"{label} must be under {resolved_root}: {resolved_path}")
    return resolved_path


def _validate_leaf_name(value: str, label: str) -> str:
    path = Path(value)
    if (
        value in ("", ".", "..")
        or "/" in value
        or "\\" in value
        or path.name != value
        or path.drive
        or path.root
    ):
        raise SetupError(f"{label} must be a plain directory/file name: {value}")
    return value


def _sha256_of_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def detect_platform_key() -> str:
    pk = _detect_platform()
    if pk not in ("windows", "linux", "macos", "macos-arm64"):
        raise SetupError(f"Unsupported platform: {sys.platform}")
    return pk


def expected_compiler_name(platform_key: str) -> str:
    compiler_prefix = _get_manifest().compiler_prefix
    return f"{compiler_prefix}-gcc.exe" if platform_key == "windows" else f"{compiler_prefix}-gcc"


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Setup IMDE cross toolchain under a fixed local directory."
    )
    parser.add_argument(
        "--repo-root",
        default=str(DISCOVERED_PROJECT_DIR),
        help="Project root used to resolve relative paths.",
    )
    parser.add_argument(
        "--dest-root",
        default=None,
        help="Toolchain root directory (relative to repo root by default).",
    )
    parser.add_argument(
        "--toolchain-name",
        help="Override platform default toolchain folder name.",
    )
    parser.add_argument(
        "--archive-name",
        help="Override archive filename. If omitted, use <toolchain-name>.<ext>.",
    )
    parser.add_argument(
        "--base-url",
        default="ftp://ingenic_mcu@ftp.ingenic.com.cn/Ingenic-MCU/IMDE",
        help="Base URL hosting toolchain archives; expected layout <base>/<platform>/<archive>.",
    )
    parser.add_argument(
        "--url-template",
        help="Full template URL with placeholders: {platform}, {toolchain_name}, {archive_name}.",
    )
    parser.add_argument(
        "--skip-download",
        action="store_true",
        help="Skip network download and only verify existing local toolchain.",
    )
    parser.add_argument(
        "--force-reinstall",
        action="store_true",
        help="Reinstall even if target toolchain directory already exists.",
    )
    parser.add_argument(
        "--shell",
        choices=("auto", "powershell", "bash", "zsh", "cmd"),
        default="auto",
        help="Shell syntax for environment setup output.",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="Emit machine-readable JSON output.",
    )
    return parser.parse_args()


def resolve_path(repo_root: Path, raw_path: str) -> Path:
    path = Path(raw_path)
    if path.is_absolute():
        return path.resolve()
    return (repo_root / path).resolve()


def toolchain_has_compiler(toolchain_dir: Path, platform_key: str) -> bool:
    return (toolchain_dir / "bin" / expected_compiler_name(platform_key)).is_file()


def _detect_installed_version(toolchain_dir: Path, platform_key: str) -> str | None:
    compiler = toolchain_dir / "bin" / expected_compiler_name(platform_key)
    if not compiler.is_file():
        return None
    try:
        cp = subprocess.run(
            [str(compiler), "--version"],
            capture_output=True,
            text=True,
            timeout=10,
            check=False,
        )
    except (OSError, subprocess.SubprocessError):
        return None

    output = "\n".join(part for part in (cp.stdout, cp.stderr) if part)
    version_patterns = (
        re.compile(r"\br\d+(?:\.\d+)+(?:[-._a-zA-Z0-9]*)?\b"),
        re.compile(r"\b\d+(?:\.\d+)+(?:[-._a-zA-Z0-9]*)?\b"),
    )
    for pattern in version_patterns:
        for line in output.splitlines():
            match = pattern.search(line)
            if match:
                return match.group(0)
    return None


def build_download_url(
    platform_key: str,
    toolchain_name: str,
    archive_name: str,
    base_url: str | None,
    url_template: str | None,
) -> str:
    if url_template:
        return url_template.format(
            platform=platform_key,
            toolchain_name=toolchain_name,
            archive_name=archive_name,
        )
    if not base_url:
        raise SetupError("Missing download source: provide --base-url or --url-template.")
    return f"{base_url.rstrip('/')}/{platform_key}/{archive_name}"


def download_with_progress(
    url: str, dest: Path, stream: TextIO, expected_sha256: str | None = None,
    *, retries: int = 3,
) -> None:
    last_err: Exception | None = None
    candidates = ftp_url_candidates(url, _get_manifest())
    for attempt in range(1, retries + 1):
        try:
            for index, candidate in enumerate(candidates):
                try:
                    with contextlib.suppress(FileNotFoundError):
                        dest.unlink()
                    _download_inner(candidate, dest, stream)
                    break
                except (urllib.error.URLError, OSError) as exc:
                    last_err = exc
                    if index + 1 < len(candidates) and is_fallback_worthy(exc):
                        stream.write(
                            "\n  FTP host unreachable; retrying via fallback address...\n"
                        )
                        stream.flush()
                        continue
                    raise
            break
        except (urllib.error.URLError, OSError) as exc:
            if attempt < retries:
                wait = 2 ** (attempt - 1)
                stream.write(f"\n  Retrying in {wait}s (attempt {attempt}/{retries})...\n")
                stream.flush()
                time.sleep(wait)
    else:
        with contextlib.suppress(FileNotFoundError):
            dest.unlink()
        raise SetupError(f"Download failed after {retries} attempts: {last_err}") from last_err

    if expected_sha256:
        actual = _sha256_of_file(dest)
        expected = expected_sha256.strip()
        if actual.lower() != expected.lower():
            with contextlib.suppress(FileNotFoundError):
                dest.unlink()
            raise SetupError(f"SHA-256 mismatch: expected {expected}, got {actual}")


def _download_inner(url: str, dest: Path, stream: TextIO) -> None:
    parsed = urllib.parse.urlsplit(url)
    if parsed.scheme.lower() == "ftp":
        _download_ftp(parsed, dest, stream)
        return
    with urllib.request.urlopen(url, timeout=60) as response:
        total = int(response.headers.get("Content-Length", 0))
        block_size = 8192
        downloaded = 0
        with open(dest, "wb") as f:
            while True:
                chunk = response.read(block_size)
                if not chunk:
                    break
                f.write(chunk)
                downloaded += len(chunk)
                if total > 0:
                    percent = downloaded * 100 // total
                    bar = "=" * (percent // 2)
                    stream.write(f"\r  [{bar:<50}] {percent}% {downloaded}/{total} bytes")
                    stream.flush()
                else:
                    stream.write(f"\r  {downloaded} bytes downloaded")
                    stream.flush()
        stream.write("\n")
        stream.flush()


def _download_ftp(parsed: urllib.parse.SplitResult, dest: Path, stream: TextIO) -> None:
    """Download directly with ftplib so Windows HTTP proxies cannot rewrite FTP."""
    host = parsed.hostname or ""
    if not host:
        raise SetupError("Invalid FTP URL: missing host")
    username = ftp_username() or parsed.username or "anonymous"
    password = ftp_password()
    path = urllib.parse.unquote(parsed.path or "")
    if not path or path.endswith("/"):
        raise SetupError(f"Invalid FTP download path: {parsed.geturl()}")
    directory, _, filename = path.rpartition("/")
    ftp = ftplib.FTP()
    try:
        ftp.connect(host, parsed.port or 21, timeout=60)
        ftp.login(username, password)
        if directory:
            ftp.cwd(directory)
        try:
            total = ftp.size(filename) or 0
        except ftplib.all_errors:
            # Some FTP servers disable SIZE while still allowing RETR.
            total = 0
        downloaded = 0

        with dest.open("wb") as output:
            def write_chunk(chunk: bytes) -> None:
                nonlocal downloaded
                output.write(chunk)
                downloaded += len(chunk)
                if total:
                    percent = downloaded * 100 // total
                    bar = "=" * (percent // 2)
                    stream.write(f"\r  [{bar:<50}] {percent}% {downloaded}/{total} bytes")
                else:
                    stream.write(f"\r  {downloaded} bytes downloaded")
                stream.flush()

            ftp.retrbinary(f"RETR {filename}", write_chunk, blocksize=8192)
        stream.write("\n")
        stream.flush()
    except ftplib.all_errors as exc:
        raise OSError(f"FTP download failed: {exc}") from exc
    finally:
        with contextlib.suppress(ftplib.all_errors):
            ftp.quit()


def _ftp_authenticated_url(url: str) -> str:
    """Add the configured FTP password without storing it in the manifest."""
    parsed = urllib.parse.urlsplit(url)
    if parsed.scheme.lower() != "ftp":
        return url
    password = ftp_password()
    username = ftp_username() or parsed.username or "anonymous"
    host = parsed.hostname or ""
    if not host:
        raise SetupError(f"Invalid FTP URL: {url}")
    netloc = urllib.parse.quote(username, safe="") + ":" + urllib.parse.quote(password, safe="") + "@" + host
    if parsed.port:
        netloc += f":{parsed.port}"
    return urllib.parse.urlunsplit((parsed.scheme, netloc, parsed.path, parsed.query, parsed.fragment))


def _archive_target(extract_dir: Path, member_name: str) -> Path:
    normalized = member_name.replace("\\", "/")
    parts = [part for part in normalized.split("/") if part]
    if not parts or any(part == ".." for part in parts):
        raise SetupError(f"Unsafe archive member path: {member_name}")
    candidate = Path(normalized)
    if candidate.is_absolute() or candidate.drive:
        raise SetupError(f"Unsafe archive member path: {member_name}")
    return _ensure_child_path(
        extract_dir.joinpath(*parts), extract_dir, "Archive member", allow_equal=True
    )


def _check_tar_member(extract_dir: Path, member: tarfile.TarInfo) -> None:
    target = _archive_target(extract_dir, member.name)
    if member.issym() or member.islnk():
        link_name = member.linkname.replace("\\", "/")
        link_path = Path(link_name)
        if link_path.is_absolute() or link_path.drive or ".." in link_path.parts:
            raise SetupError(f"Unsafe archive link target: {member.name} -> {member.linkname}")
        _ensure_child_path(
            target.parent / link_path, extract_dir, "Archive link target", allow_equal=True
        )


def _extract_with_progress(archive_path: Path, extract_dir: Path, stream: TextIO) -> None:
    if archive_path.name.endswith(".zip"):
        with zipfile.ZipFile(archive_path, "r") as zf:
            members = zf.infolist()
            for i, member in enumerate(members, 1):
                _archive_target(extract_dir, member.filename)
                zf.extract(member, extract_dir)
                percent = i * 100 // len(members) if members else 100
                bar = "=" * (percent // 2)
                stream.write(f"\r  [{bar:<50}] {percent}% {i}/{len(members)} files")
                stream.flush()
        stream.write("\n")
        stream.flush()
        return
    if archive_path.name.endswith(".tar.bz2"):
        with tarfile.open(archive_path, "r:bz2") as tf:
            members = tf.getmembers()
            for member in members:
                _check_tar_member(extract_dir, member)
            for i, member in enumerate(members, 1):
                if sys.version_info >= (3, 12):
                    tf.extract(member, extract_dir, filter="data")
                else:
                    tf.extract(member, extract_dir)
                percent = i * 100 // len(members) if members else 100
                bar = "=" * (percent // 2)
                stream.write(f"\r  [{bar:<50}] {percent}% {i}/{len(members)} files")
                stream.flush()
        stream.write("\n")
        stream.flush()
        return
    elif archive_path.name.endswith(".tar.gz") or archive_path.name.endswith(".tgz"):
        with tarfile.open(archive_path, "r:gz") as tf:
            members = tf.getmembers()
            for member in members:
                _check_tar_member(extract_dir, member)
            for i, member in enumerate(members, 1):
                if sys.version_info >= (3, 12):
                    tf.extract(member, extract_dir, filter="data")
                else:
                    tf.extract(member, extract_dir)
                percent = i * 100 // len(members) if members else 100
                bar = "=" * (percent // 2)
                stream.write(f"\r  [{bar:<50}] {percent}% {i}/{len(members)} files")
                stream.flush()
        stream.write("\n")
        stream.flush()
        return
    raise SetupError(f"Unsupported archive type: {archive_path.name}")


def _fix_toolchain_permissions(toolchain_dir: Path) -> None:
    """Ensure all files under toolchain are executable (Unix only)."""
    if os.name == "nt":
        return
    for f in toolchain_dir.rglob("*"):
        if f.is_file():
            st = f.stat()
            if not (st.st_mode & 0o111):
                f.chmod(st.st_mode | 0o755)


def find_extracted_toolchain_root(extract_dir: Path, platform_key: str) -> Path:
    expected = expected_compiler_name(platform_key)

    # Common case: archive extracts into one top-level folder.
    children = sorted((p for p in extract_dir.iterdir() if p.is_dir()), key=lambda p: p.name)
    matched: list[Path] = []
    for child in children:
        if (child / "bin" / expected).is_file():
            matched.append(child)
    if matched:
        if len(matched) > 1:
            print(
                f"warning: multiple toolchain directories found, using: {matched[0]}",
                file=sys.stderr,
            )
        return matched[0]

    # Some archives may extract directly into extract_dir.
    if (extract_dir / "bin" / expected).is_file():
        return extract_dir

    # Fallback: recursive search.
    for candidate in extract_dir.rglob(expected):
        if candidate.parent.name == "bin" and candidate.parent.parent.is_dir():
            return candidate.parent.parent
    raise SetupError("Downloaded archive does not contain expected compiler binary.")


def _powershell_quote(value: str) -> str:
    return "'" + value.replace("'", "''") + "'"


def _format_idempotent_path_setup(shell_name: str, bin_value: str) -> str:
    if shell_name == "powershell":
        quoted_bin = _powershell_quote(bin_value)
        return (
            f"$__imde_toolchain_bin = {quoted_bin}\n"
            "if (-not (($env:PATH -split ';') -contains $__imde_toolchain_bin)) {\n"
            '    $env:PATH = "$__imde_toolchain_bin;$env:PATH"\n'
            "}\n"
            "Remove-Variable __imde_toolchain_bin -ErrorAction SilentlyContinue"
        )
    if shell_name in ("bash", "zsh"):
        return (
            'case ":${PATH:-}:" in\n'
            f'  *:"{bin_value}":*) ;;\n'
            f'  *) export PATH="{bin_value}:${{PATH:-}}" ;;\n'
            "esac"
        )
    if shell_name == "cmd":
        return f"set PATH={bin_value};%PATH%"
    raise SetupError(f"Unsupported shell: {shell_name}")


def format_toolchain_env_snippet(
    shell_name: str, toolchain_dir: Path, env_var: str
) -> str:
    value = str(toolchain_dir)
    bin_value = str(toolchain_dir / "bin")
    if shell_name == "powershell":
        root_line = f'$env:{env_var} = "{value}"'
    elif shell_name in ("bash", "zsh"):
        root_line = f'export {env_var}="{value}"'
    elif shell_name == "cmd":
        root_line = f"set {env_var}={value}"
    elif shell_name != "powershell":
        raise SetupError(f"Unsupported shell: {shell_name}")
    return f"{root_line}\n{_format_idempotent_path_setup(shell_name, bin_value)}"


def format_env_command(shell_name: str, toolchain_dir: Path) -> str:
    return format_toolchain_env_snippet(
        shell_name, toolchain_dir, _get_manifest().toolchain_env_var
    )


def _write_env_files(toolchain_dir: Path) -> None:
    """Write small env snippets so env.sh/env.ps1 can auto-source them."""
    imde_dir = Path(__file__).resolve().parent
    env_var = _get_manifest().toolchain_env_var
    (imde_dir / ".toolchain_env.sh").write_text(
        format_toolchain_env_snippet("bash", toolchain_dir, env_var) + "\n",
        encoding="utf-8",
    )
    (imde_dir / ".toolchain_env.ps1").write_text(
        format_toolchain_env_snippet("powershell", toolchain_dir, env_var) + "\n",
        encoding="utf-8",
    )


def _remove_existing_toolchains(dest_root: Path, keep: Path) -> list[Path]:
    """Remove all installed toolchain directories before a replacement install."""
    removed: list[Path] = []
    if not dest_root.is_dir():
        return removed
    for candidate in dest_root.iterdir():
        if candidate.is_dir() and candidate.resolve() != keep.resolve():
            if candidate.name.startswith(".imde-toolchain-"):
                # A previous interrupted Windows install may leave a staging
                # directory here. It is not an installed toolchain; remove it
                # when possible, but do not make an in-use temp file fatal.
                try:
                    shutil.rmtree(candidate)
                    removed.append(candidate)
                except OSError as exc:
                    if os.name == "nt" and getattr(exc, "winerror", None) == 32:
                        continue
                    raise
                continue
            try:
                shutil.rmtree(candidate)
            except OSError as exc:
                if os.name == "nt" and getattr(exc, "winerror", None) == 32:
                    raise SetupError(
                        f"Cannot remove old toolchain '{candidate}': a file is in use. "
                        "Close programs using tools/toolchains and retry."
                    ) from exc
                raise
            removed.append(candidate)
    if keep.exists():
        shutil.rmtree(keep)
        removed.append(keep)
    return removed


def _remove_other_toolchains(dest_root: Path, keep: Path) -> list[Path]:
    removed: list[Path] = []
    if not dest_root.is_dir():
        return removed
    for candidate in dest_root.iterdir():
        if candidate.is_dir() and candidate.resolve() != keep.resolve():
            shutil.rmtree(candidate)
            removed.append(candidate)
    return removed


def detect_shell(default_platform: str) -> str:
    if default_platform == "windows":
        return "powershell"
    return "bash"


def main() -> int:
    args = parse_args()
    repo_root = Path(args.repo_root).resolve()
    manifest = _get_manifest()
    platform_key = detect_platform_key()
    shell_name = args.shell if args.shell != "auto" else detect_shell(platform_key)

    toolchain_name = _validate_leaf_name(
        args.toolchain_name or manifest.toolchain_package_name(platform_key),
        "Toolchain name",
    )
    archive_ext = manifest.toolchain_archive_ext(platform_key)
    archive_name = _validate_leaf_name(
        args.archive_name or f"{toolchain_name}.{archive_ext}", "Archive name"
    )

    dest_root = resolve_path(repo_root, args.dest_root or manifest.default_toolchain_dest_root)
    target_dir = _ensure_child_path(dest_root / toolchain_name, dest_root, "Toolchain directory")
    dest_root.mkdir(parents=True, exist_ok=True)
    log_stream = sys.stderr if args.json else sys.stdout

    installed = toolchain_has_compiler(target_dir, platform_key)
    required_version = manifest.toolchain_version(platform_key)
    installed_version = _detect_installed_version(target_dir, platform_key) if installed else None
    version_matches = not required_version or installed_version == required_version
    if installed and required_version and not version_matches:
        print(
            "Toolchain version "
            f"{installed_version or 'unknown'} installed, manifest requires {required_version}. "
            "Reinstalling...",
            file=log_stream,
        )
    if installed and not args.force_reinstall and version_matches:
        removed_toolchains = _remove_other_toolchains(dest_root, target_dir)
        if removed_toolchains:
            print(
                "Removed extra toolchain installation(s): "
                + ", ".join(str(path) for path in removed_toolchains),
                file=log_stream,
            )
        env_command = format_env_command(shell_name, target_dir)
        payload = {
            "ok": True,
            "platform": platform_key,
            "toolchainDir": str(target_dir),
            "downloaded": False,
            "installedVersion": installed_version,
            "requiredVersion": required_version,
            "envCommand": env_command,
        }
        if args.json:
            print(json.dumps(payload, indent=2, ensure_ascii=False))
        else:
            print(f"Toolchain ready: {target_dir}")
            print(env_command)
        _write_env_files(target_dir)
        return 0

    if args.skip_download:
        if installed and not version_matches:
            raise SetupError(
                f"Toolchain version mismatch (installed: {installed_version or 'unknown'}, "
                f"required: {required_version}) and --skip-download is set. "
                "Use --force-reinstall or remove --skip-download to update."
            )
        raise SetupError(
            "Toolchain is not installed and --skip-download is set. "
            "Install manually or provide --base-url/--url-template."
        )

    removed_toolchains = _remove_existing_toolchains(dest_root, target_dir)
    if removed_toolchains:
        print(
            "Removed old toolchain installation(s): "
            + ", ".join(str(path) for path in removed_toolchains),
            file=log_stream,
        )

    download_url = build_download_url(
        platform_key=platform_key,
        toolchain_name=toolchain_name,
        archive_name=archive_name,
        base_url=args.base_url,
        url_template=args.url_template or manifest.toolchain_url_template,
    )

    # Keep staging on the destination volume. Windows cannot rename a directory
    # across volumes, but staging beside the destination keeps it out of the
    # toolchain cleanup scan and makes the final install an atomic rename.
    with tempfile.TemporaryDirectory(prefix=".imde-toolchain-", dir=str(dest_root.parent)) as tmp:
        tmp_dir = Path(tmp)
        archive_path = tmp_dir / archive_name
        extract_dir = tmp_dir / "extract"
        extract_dir.mkdir(parents=True, exist_ok=True)

        print(f"Downloading: {download_url}", file=log_stream)
        download_with_progress(download_url, archive_path, log_stream, manifest.toolchain_sha256)
        print(f"Extracting : {archive_path}", file=log_stream)
        _extract_with_progress(archive_path, extract_dir, log_stream)
        extracted_root = find_extracted_toolchain_root(extract_dir, platform_key)

        shutil.move(str(extracted_root), str(target_dir))
        _fix_toolchain_permissions(target_dir)

    env_command = format_env_command(shell_name, target_dir)
    installed_version = _detect_installed_version(target_dir, platform_key)
    payload = {
        "ok": True,
        "platform": platform_key,
        "toolchainDir": str(target_dir),
        "downloaded": True,
        "downloadUrl": download_url,
        "installedVersion": installed_version,
        "requiredVersion": required_version,
        "envCommand": env_command,
    }
    if args.json:
        print(json.dumps(payload, indent=2, ensure_ascii=False))
    else:
        print(f"Installed  : {target_dir}")
        print(env_command)
    _write_env_files(target_dir)
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except SetupError as exc:
        print(f"error: {exc}", file=sys.stderr)
        raise SystemExit(2) from exc
