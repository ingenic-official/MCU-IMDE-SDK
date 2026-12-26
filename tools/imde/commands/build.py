"""Build command."""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess as _sp
import sys
from pathlib import Path

from bootstrap import ensure_cmake, ensure_ninja
from cmake import _cmake_command_path, _cmake_env, _ensure_configured
from context import CLIError, Context, _which
from output import OutputFormatter
from utils import _artifact_payload, _print_json, _run

# Comprehensive build diagnostic patterns — gcc / clang / ld / as / ninja / cmake / binutils
_ERR_PATTERNS = (
    r":\s*(?:fatal\s+)?(?:internal\s+compiler\s+)?error:",   # gcc/clang: file:line:col: error/fatal error/internal compiler error
    r":\s+Error:",                                           # assembler: file:line: Error:
    r"undefined\s+reference\s+to\b",                         # ld: undefined reference to 'symbol'
    r"multiple\s+definition\s+of\b",                         # ld: duplicate symbol
    r"cannot\s+find\s+-l",                                   # ld: missing library
    r"relocation\s+truncated\b",                             # ld: overflow
    r"\bsection\b.*\bwill\s+not\s+fit\b",                    # ld: memory overflow
    r"^FAILED:",                                             # ninja: build step failed
    r"\bld\s+returned\b",                                    # collect2: ld returned 1
    r"CMake\s+Error\b",                                      # cmake: CMake Error at file:line
    r"Configuring\s+incomplete",                             # cmake: incomplete configure
    r"ninja:\s+build\s+stopped",                             # ninja: build stopped
    r"no\s+such\s+file\s+or\s+directory",                    # shell/compiler: file not found
    r"cannot\s+open\s+.*\bfor\s+writing",                    # permission/disk full
)
_WRN_PATTERNS = (
    r":\s*warning:",                                         # gcc/clang: file:line:col: warning:
    r":\s+Warning:",                                         # assembler: file:line: Warning:
    r"CMake\s+Warning\b",                                    # cmake: CMake Warning at file:line
    r"\bWARNING\b",                                          # binutils: WARNING: message
)
_RE_ERROR = re.compile("|".join(_ERR_PATTERNS), re.IGNORECASE)
_RE_WARNING = re.compile("|".join(_WRN_PATTERNS), re.IGNORECASE)
_RE_NOTE = re.compile(r":\s*note:", re.IGNORECASE)


def _run_build(cmd: list[str], cwd: str, env: dict[str, str]) -> str:
    """Run build, streaming output to terminal. Returns captured output."""
    proc = _sp.Popen(
        cmd, cwd=cwd, env=env,
        stdout=_sp.PIPE, stderr=_sp.STDOUT,
        text=True, bufsize=1,
    )
    assert proc.stdout is not None
    out_lines: list[str] = []
    for line in proc.stdout:
        sys.stdout.write(line)
        out_lines.append(line)
    proc.wait()
    captured = "".join(out_lines)
    if proc.returncode != 0:
        ce = _sp.CalledProcessError(proc.returncode, cmd)
        ce.output = captured  # type: ignore[attr-defined]
        raise ce
    return captured


def _extract_diagnostics(output: str) -> tuple[list[str], list[str], list[str]]:
    """Parse build output for error, warning, and note lines."""
    errors: list[str] = []
    warnings: list[str] = []
    notes: list[str] = []
    for line_raw in output.splitlines():
        line = line_raw.strip()
        if not line:
            continue
        if _RE_ERROR.search(line):
            errors.append(line)
        elif _RE_WARNING.search(line):
            warnings.append(line)
        elif _RE_NOTE.search(line):
            notes.append(line)
    # Dedup while preserving order
    seen: set[str] = set()
    errors = [e for e in errors if not (e in seen or seen.add(e))]
    seen.clear()
    warnings = [w for w in warnings if not (w in seen or seen.add(w))]
    seen.clear()
    notes = [n for n in notes if not (n in seen or seen.add(n))]
    return errors, warnings, notes


def _get_term_width() -> int:
    return shutil.get_terminal_size(fallback=(120, 24)).columns


def _size_tool(ctx: Context) -> str | None:
    tool_name = f"{ctx.manifest.compiler_prefix}-size"
    extra = None
    if ctx.toolchain_root is not None:
        toolchain_bin = ctx.toolchain_root / "bin"
        if toolchain_bin.is_dir():
            extra = [toolchain_bin]
    path = _which(tool_name, extra)
    if path is None and sys.platform.startswith("win"):
        path = _which(f"{tool_name}.exe", extra)
    return path


def _parse_size_sections(output: str) -> list[dict[str, int | str]]:
    sections: list[dict[str, int | str]] = []
    for line in output.splitlines():
        parts = line.split()
        if len(parts) != 3 or not parts[1].startswith("0x") or not parts[2].startswith("0x"):
            continue
        try:
            section_size = int(parts[1], 16)
            address = int(parts[2], 16)
        except ValueError:
            continue
        # Preserve allocated/loadable sections and omit debug/non-alloc sections.
        if address <= 0 or section_size <= 0:
            continue
        sections.append({"name": parts[0], "size": section_size, "address": address})
    return sections


def _parse_size_totals(output: str) -> dict[str, int]:
    for line in reversed(output.splitlines()):
        parts = line.split()
        if len(parts) < 4:
            continue
        try:
            text, data, bss = (int(value) for value in parts[:3])
        except ValueError:
            continue
        return {"text": text, "data": data, "bss": bss}
    return {}


def _format_size(value: int) -> str:
    if value >= 1024 * 1024:
        return f"{value / (1024 * 1024):.2f} MiB"
    if value >= 1024:
        return f"{value / 1024:.2f} KiB"
    return f"{value} B"


def _elf_memory_payload(ctx: Context, elf_path: Path) -> dict[str, object] | None:
    size_tool = _size_tool(ctx)
    if size_tool is None or not elf_path.is_file():
        return None
    try:
        totals_cp = _run(
            [size_tool, "-B", str(elf_path)],
            cwd=ctx.project_dir,
            capture=True,
            verbose=ctx.verbose,
        )
        sections_cp = _run(
            [size_tool, "-A", "-x", str(elf_path)],
            cwd=ctx.project_dir,
            capture=True,
            verbose=ctx.verbose,
        )
    except (OSError, _sp.CalledProcessError):
        return None
    totals = _parse_size_totals(totals_cp.stdout)
    if not totals:
        return None
    return {
        "elf": str(elf_path),
        "totals": totals,
        "sections": _parse_size_sections(sections_cp.stdout),
    }


def _memory_payload(ctx: Context, artifacts: dict[str, dict[str, object]]) -> dict[str, object] | None:
    elf_info = artifacts.get("elf")
    if isinstance(elf_info, dict) and elf_info.get("path"):
        memory = _elf_memory_payload(ctx, Path(str(elf_info["path"])))
        if memory is not None:
            return memory
    for info in artifacts.values():
        if not isinstance(info, dict):
            continue
        path = info.get("path")
        if not path:
            continue
        candidate = Path(str(path))
        if candidate.suffix.lower() == ".elf" and "prelink" not in candidate.stem:
            return _elf_memory_payload(ctx, candidate)
    return None


def _print_memory_usage(f: OutputFormatter, memory: dict[str, object]) -> None:
    totals = memory.get("totals")
    sections = memory.get("sections")
    if not isinstance(totals, dict):
        return
    f.blank()
    f.section("Memory Usage")
    for label in ("text", "data", "bss"):
        value = totals.get(label)
        if isinstance(value, int):
            print(f"    {label:<8} {_format_size(value):>12}", file=f.file)

    if not isinstance(sections, list) or not sections:
        return
    f.blank()
    f.section("ELF Sections")
    print(f"    {'Section':<18} {'Size':>12}  Address", file=f.file)
    for section in sections:
        if not isinstance(section, dict):
            continue
        name = str(section.get("name", ""))
        size = section.get("size")
        address = section.get("address")
        if not isinstance(size, int) or not isinstance(address, int):
            continue
        print(f"    {name:<18} {_format_size(size):>12}  0x{address:08x}", file=f.file)


def _print_section(f: OutputFormatter, title: str, items: list[str], color: str, icon: str) -> None:
    tw = min(_get_term_width(), 120)
    sep = f"\033[1m{color}{'═' * (tw - 2)}\033[0m"
    f.blank()
    print(f"  {sep}", file=f.file)
    print(f"  \033[1m{color}  {title} · {len(items)} issue{'s' if len(items) != 1 else ''}\033[0m\n", file=f.file)
    for item in items:
        print(f"  {color}{icon}\033[0m {item}", file=f.file)
    print(f"  {sep}", file=f.file)
    f.blank()


def _print_summary(f: OutputFormatter, errors: list[str], warnings: list[str], notes: list[str]) -> None:
    if errors:
        _print_section(f, "Errors", errors, "\033[31m", "✗")
        if notes:
            _print_section(f, "Notes", notes, "\033[90m", "·")
    if warnings:
        _print_section(f, "Warnings", warnings, "\033[33m", "⚠")


def cmd_build(ctx: Context, args: argparse.Namespace) -> int:
    if args.no_configure and not ctx.cmake_cache.is_file():
        raise CLIError("Build dir is not configured. Run `configure` first or drop --no-configure.")
    ensure_cmake(ctx)
    ensure_ninja(ctx)
    if not args.no_configure:
        _ensure_configured(ctx)

    default_build_dir = (ctx.project_dir / ctx.manifest.default_build_dir).resolve()
    if ctx.use_preset and ctx.build_dir.resolve() == default_build_dir:
        cmd = [
            _cmake_command_path(ctx),
            "--build",
            "--preset",
            ctx.build_preset,
        ]
        if args.target:
            cmd.extend(["--target", args.target])
    else:
        cmd = [
            _cmake_command_path(ctx),
            "--build",
            str(ctx.build_dir),
        ]
        if args.target:
            cmd.extend(["--target", args.target])
    if args.no_parallel:
        pass
    elif args.jobs:
        cmd.extend(["--parallel", str(args.jobs)])
    else:
        cmd.append("--parallel")
    f = OutputFormatter()

    try:
        captured = _run_build(cmd, cwd=str(ctx.project_dir), env=_cmake_env(ctx))
    except _sp.CalledProcessError as ce:
        captured = getattr(ce, "output", "")
        errs, warns, notes = _extract_diagnostics(captured)
        _print_summary(f, errs, warns, notes)
        raise

    # Build succeeded — still extract warnings
    errs, warns, notes = _extract_diagnostics(captured)
    _print_summary(f, errs, warns, notes)

    artifact_payload = _artifact_payload(ctx)
    artifacts = artifact_payload["artifacts"]
    memory = _memory_payload(ctx, artifacts)

    if not ctx.json_output:
        produced = [(k, v) for k, v in artifacts.items() if v.get("exists")]
        if produced:
            f.info(f"\n  {f.ok('✓')} {f.bold('Build succeeded')}")
            if memory is not None:
                _print_memory_usage(f, memory)
            f.section("Artifacts")
            for name, info in produced:
                size = info.get("size", 0)
                size_str = f"{size / 1024:.1f} KB" if size else ""
                f.item(f"{name:<20} {f.dim(str(info['path']))}  {size_str}")
        else:
            f.info(f"\n  {f.ok('✓')} {f.bold('Build succeeded')}  {f.dim('(no artifacts found)')}")
        f.blank()
    else:
        artifact_payload["memory"] = memory
        _print_json(artifact_payload)
    return 0
