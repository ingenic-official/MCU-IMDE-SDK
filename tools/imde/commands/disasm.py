"""Generate disassembly files from an existing ELF."""

from __future__ import annotations

import argparse
import os
import subprocess
import tempfile
from pathlib import Path

from context import CLIError, Context, _which
from output import OutputFormatter
from utils import _artifact_payload, _print_json


_FORMATS = {
    "disasm": (".disasm", ("-d", "-S")),
    "dump": (".dump", ("-d",)),
}


def _is_elf(path: Path) -> bool:
    try:
        with path.open("rb") as stream:
            return stream.read(4) == b"\x7fELF"
    except OSError:
        return False


def _resolve_elf(ctx: Context, raw_elf: str | None) -> Path:
    if raw_elf:
        candidate = Path(raw_elf).expanduser()
        if not candidate.is_absolute():
            candidate = ctx.project_dir / candidate
        candidate = candidate.resolve()
    else:
        artifact = _artifact_payload(ctx)["artifacts"].get("elf")
        if not isinstance(artifact, dict) or not artifact.get("path"):
            raise CLIError(
                "No primary firmware ELF found. Build the project first or pass "
                "an explicit ELF path."
            )
        candidate = Path(str(artifact["path"])).resolve()

    if not candidate.is_file():
        raise CLIError(f"ELF file not found: {candidate}")
    if not _is_elf(candidate):
        raise CLIError(f"Input file is not an ELF image: {candidate}")
    return candidate


def _resolve_objdump(ctx: Context) -> str:
    name = f"{ctx.manifest.compiler_prefix}-objdump"
    extra: list[Path] | None = None
    if ctx.toolchain_root is not None:
        toolchain_bin = ctx.toolchain_root / "bin"
        if toolchain_bin.is_dir():
            extra = [toolchain_bin]
    path = _which(name, extra)
    if path is None and os.name == "nt":
        path = _which(f"{name}.exe", extra)
    if path is None:
        raise CLIError(
            f"Cross objdump `{name}` was not found. Run `imde doctor` or "
            "`imde setup-toolchain`."
        )
    return path


def _generate(objdump: str, elf: Path, output: Path, flags: tuple[str, ...]) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    temp_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            dir=output.parent,
            prefix=f".{output.name}.",
            delete=False,
        ) as temp_file:
            temp_path = Path(temp_file.name)
            cp = subprocess.run(
                [objdump, *flags, str(elf)],
                stdout=temp_file,
                stderr=subprocess.PIPE,
                text=True,
            )
        if cp.returncode != 0:
            message = cp.stderr.strip() or f"exit {cp.returncode}"
            raise CLIError(f"objdump failed for {elf}: {message}")
        os.replace(temp_path, output)
        temp_path = None
    finally:
        if temp_path is not None:
            temp_path.unlink(missing_ok=True)


def cmd_disasm(ctx: Context, args: argparse.Namespace) -> int:
    elf = _resolve_elf(ctx, args.elf)
    objdump = _resolve_objdump(ctx)

    if args.output_dir:
        output_dir = Path(args.output_dir).expanduser()
        if not output_dir.is_absolute():
            output_dir = ctx.project_dir / output_dir
        output_dir = output_dir.resolve()
    else:
        output_dir = elf.parent

    selected = tuple(_FORMATS) if args.format == "all" else (args.format,)
    outputs: list[dict[str, object]] = []
    for format_name in selected:
        suffix, flags = _FORMATS[format_name]
        output = output_dir / f"{elf.stem}{suffix}"
        _generate(objdump, elf, output, flags)
        outputs.append(
            {
                "format": format_name,
                "path": str(output),
                "size": output.stat().st_size,
            }
        )

    payload = {
        "schemaVersion": 1,
        "ok": True,
        "elf": str(elf),
        "objdump": objdump,
        "outputs": outputs,
    }
    if ctx.json_output:
        _print_json(payload)
        return 0

    f = OutputFormatter()
    f.header("Disassembly")
    f.kv("ELF", f.dim(str(elf)))
    f.kv("objdump", f.dim(objdump))
    f.section("Outputs")
    for item in outputs:
        size = int(item["size"])
        f.item(f"{item['format']:<8} {item['path']}  {size / 1024:.1f} KB")
    f.blank()
    return 0
