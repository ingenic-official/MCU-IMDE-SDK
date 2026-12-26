"""Preview and interactively edit the ENV in an existing Fast Boot SPL.

usage: imde edit-spl [-h] -i INPUT -o OUTPUT [--cpu-freq HZ] [--divider DIVIDER] [--smp SMP] [--ce CE] [--timing TIMING] [--descriptor INDEX:FIELD:VALUE] [--field OFFSET:VALUE] [--force] [--json]

Edit an existing Fast Boot SPL ENV. Show the original and target values, ask y/n, then write and read back the output SPL. Relative input/output paths use the SDK project directory.

options:
  -h, --help            show this help message and exit
  -i INPUT, --input INPUT
                        Input SPL or firmware path.
  -o OUTPUT, --output OUTPUT
                        Output SPL or firmware path.
  --cpu-freq HZ
                        CPU clock in Hz; standard APLL preset. CPU divider is preserved, so SFC clock also changes.
  --divider DIVIDER     SFC divider, 1..256.
  --smp SMP             Sampling-delay code, 0..31.
  --ce CE               CE codes: hold,setup,deselect (for example 0,0,0).
  --timing TIMING       Raw DEV_CONF word; exclusive with --smp/--ce.
  --descriptor INDEX:FIELD:VALUE
                        Edit a descriptor: set_addr/poll_addr/value/poll_h_mask/poll_l_mask; repeatable.
  --field OFFSET:VALUE  Edit a raw four-byte ENV field outside descriptors; repeatable.
  --force               Allow output replacement; confirmation is still required.
  --json                JSON result; preview and confirmation go to stderr.

Complete example (run from the SDK root):
imde edit-spl --input code/soc/g32s10/spl/g32s10-spl-sfcnor-efuse-792-uart0.bin --output spl-custom.bin --divider 8 --smp 7 --ce "0,0,0"
imde edit-spl --input code/soc/g32s10/spl/g32s10-spl-sfcnor-efuse-792-uart0.bin --output spl-600m.bin --cpu-freq 600000000

Answer y to write, or n to cancel. --force permits replacing an
existing output file and still requires y/n confirmation.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import struct
import sys

from context import CLIError, Context
from output import OutputFormatter
from spl_env import (
    EnvError,
    SplImage,
    APLL_REG,
    CPCCR_REG,
    apply_updates,
    decode_image,
    parse_ce,
    parse_cpu_frequency,
    parse_descriptor_edit,
    parse_field_edit,
    parse_smp,
    public_image,
    write_output,
)


def _integer(value: str) -> int:
    try:
        return int(value, 0)
    except ValueError as exc:
        raise argparse.ArgumentTypeError("expected an integer or 0x-prefixed value") from exc


def register_edit_spl(subparsers: argparse._SubParsersAction) -> None:
    parser = subparsers.add_parser(
        "edit-spl",
        help="Preview and edit SPL ENV after y/n confirmation.",
        description=(
            "Edit an existing Fast Boot SPL ENV. Show the original and target "
            "values, ask y/n, then write and read back the output SPL. "
            "Relative input/output paths use the SDK project directory."
        ),
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=(
            "Complete example (run from the SDK root):\n"
            "imde edit-spl --input code/soc/g32s10/spl/g32s10-spl-sfcnor-efuse-792-uart0.bin "
            "--output spl-custom.bin --divider 8 --smp 7 --ce \"0,0,0\"\n\n"
            "Set the CPU clock with a standard APLL preset (example: 600 MHz):\n"
            "imde edit-spl --input code/soc/g32s10/spl/g32s10-spl-sfcnor-efuse-792-uart0.bin "
            "--output spl-600m.bin --cpu-freq 600000000\n\n"
            "Answer y to write, or n to cancel. --force permits replacing an\n"
            "existing output file and still requires y/n confirmation."
        ),
    )
    parser.add_argument("-i", "--input", required=True, help="Input SPL or firmware path.")
    parser.add_argument("-o", "--output", required=True, help="Output SPL or firmware path.")
    parser.add_argument(
        "--cpu-freq", dest="cpu_frequency",
        type=parse_cpu_frequency, metavar="HZ",
        help="CPU clock in Hz; standard APLL preset, preserving CPU divider. SFC clock changes unless divider is adjusted.",
    )
    parser.add_argument("--divider", type=_integer, help="SFC divider, 1..256.")
    parser.add_argument("--smp", help="Sampling-delay code, 0..31.")
    parser.add_argument("--ce", help="CE codes: hold,setup,deselect (for example 0,0,0).")
    parser.add_argument("--timing", type=_integer, help="Raw DEV_CONF word; exclusive with --smp/--ce.")
    parser.add_argument(
        "--descriptor", action="append", default=[], metavar="INDEX:FIELD:VALUE",
        help="Edit a descriptor: set_addr/poll_addr/value/poll_h_mask/poll_l_mask; repeatable.",
    )
    parser.add_argument(
        "--field", action="append", default=[], metavar="OFFSET:VALUE",
        help="Edit a raw four-byte ENV field outside descriptors; repeatable.",
    )
    parser.add_argument("--force", action="store_true", help="Allow output replacement; confirmation is still required.")
    parser.add_argument("--json", action="store_true", dest="cmd_json", help="JSON result; preview and confirmation go to stderr.")
    parser.set_defaults(handler=cmd_edit_spl)


def _path(ctx: Context, value: str, *, output: bool = False) -> Path:
    path = Path(value).expanduser()
    if not path.is_absolute():
        path = ctx.project_dir / path
    # Preserve a final output symlink so the backend can reject it rather than
    # resolving it to another file before checking.
    return path.parent.resolve() / path.name if output else path.resolve()


def _values(image: SplImage) -> dict[str, str]:
    env = public_image(image)["env"]
    sclk_hz = env["sclk_hz"]
    sclk_text = (
        str(int(sclk_hz)) if sclk_hz.is_integer()
        else f"{sclk_hz:.3f}".rstrip("0").rstrip(".")
    )
    return {
        "divider": str(env["divider"]),
        "SMP": str(env["smp"]),
        "CE (hold/setup/deselect)": "/".join(str(v) for v in env["ce"]),
        "DEV_CONF": env["timing_raw"],
        "SFCCDR": env["sfccdr"],
        "SFC SCLK (Hz)": sclk_text,
        "CPU frequency (Hz)": (
            str(env["cpu_hz"]) if env["cpu_hz"] is not None else "not APLL sourced"
        ),
        "PLL metadata (Hz)": str(env["pll_hz"]),
        "APLL register": env["apll_mnod"],
        "CPCCR": env["cpccr"],
    }


def _preview(before: SplImage, after: SplImage, args: argparse.Namespace,
             descriptors: list[tuple[int, str, int]], fields: list[tuple[int, int]]) -> list[dict[str, str]]:
    old, new = _values(before), _values(after)
    requested: set[str] = set()
    if args.divider is not None:
        requested.update(("divider", "SFCCDR", "SFC SCLK (Hz)"))
    if args.cpu_frequency is not None:
        requested.update(("CPU frequency (Hz)", "PLL metadata (Hz)", "APLL register", "SFC SCLK (Hz)"))
    if args.smp is not None:
        requested.update(("SMP", "DEV_CONF"))
    if args.ce is not None:
        requested.update(("CE (hold/setup/deselect)", "DEV_CONF"))
    if args.timing is not None:
        requested.update(("DEV_CONF", "SMP", "CE (hold/setup/deselect)"))
    rows = [{"parameter": key, "original": value, "target": new[key]}
            for key, value in old.items() if key in requested or value != new[key]]
    for index, name in dict.fromkeys((i, n) for i, n, _ in descriptors):
        rows.append({"parameter": f"descriptor[{index}].{name}",
                     "original": f"0x{getattr(before.descriptors[index], name):08x}",
                     "target": f"0x{getattr(after.descriptors[index], name):08x}"})
    for offset in dict.fromkeys(offset for offset, _ in fields):
        rows.append({"parameter": f"ENV+0x{offset:02x}",
                     "original": f"0x{struct.unpack_from('<I', before.env, offset)[0]:08x}",
                     "target": f"0x{struct.unpack_from('<I', after.env, offset)[0]:08x}"})
    return rows


def _confirm(stream) -> bool:
    while True:
        print("Apply these ENV changes? [y/n]: ", end="", file=stream, flush=True)
        answer = sys.stdin.readline()
        if not answer:
            print(file=stream)
            return False
        answer = answer.strip().lower()
        if answer in ("y", "n"):
            print(file=stream)
            return answer == "y"
        print("Please enter y or n.", file=stream, flush=True)


def cmd_edit_spl(ctx: Context, args: argparse.Namespace) -> int:
    try:
        input_path, output_path = _path(ctx, args.input), _path(ctx, args.output, output=True)
        cpu_frequency = args.cpu_frequency
        smp = parse_smp(args.smp) if args.smp is not None else None
        ce = parse_ce(args.ce) if args.ce is not None else None
        if args.timing is not None and (smp is not None or ce is not None):
            raise EnvError("--timing cannot be combined with --smp or --ce")
        descriptors = [parse_descriptor_edit(value) for value in args.descriptor]
        fields = [parse_field_edit(value) for value in args.field]
        if all(v is None for v in (cpu_frequency, args.divider, smp, ce, args.timing)) and not descriptors and not fields:
            raise EnvError("No ENV changes requested; specify --cpu-freq, --divider, --smp, --ce, --timing, --descriptor or --field")
        source = decode_image(input_path)
        if cpu_frequency is not None:
            protected_rows = {
                index for index, row in enumerate(source.descriptors)
                if row.set_addr in (CPCCR_REG, APLL_REG)
            }
            # Protect existing clock rows and edits redirecting other rows to them.
            if any(
                index in protected_rows
                or (name == "set_addr" and value in (CPCCR_REG, APLL_REG))
                for index, name, value in descriptors
            ):
                raise EnvError("--cpu-freq cannot be combined with --descriptor edits to APLL or CPCCR rows")
            if any(offset == 0x08 for offset, _ in fields):
                raise EnvError("--cpu-freq cannot be combined with --field 0x08:... (PLL metadata)")
        data, planned = source.data, source
        for edit in descriptors:
            data, planned = apply_updates(planned, descriptor=edit)
        data, planned = apply_updates(
            planned, cpu_frequency=cpu_frequency, divider=args.divider,
            smp=smp, ce=ce, timing=args.timing,
        )
        for field in fields:
            data, planned = apply_updates(planned, field=field)
        if output_path.is_symlink():
            raise EnvError("Output must not be a symbolic link")
        if not output_path.parent.is_dir():
            raise EnvError(f"Output parent directory does not exist: {output_path.parent}")
        if output_path.exists():
            if not output_path.is_file():
                raise EnvError(f"Output must be a regular file: {output_path}")
            if not args.force:
                raise EnvError(f"Output already exists: {output_path}; use --force to replace it")
        rows = _preview(source, planned, args, descriptors, fields)
        stream = sys.stderr if ctx.json_output else sys.stdout
        formatter = OutputFormatter(file=stream)
        formatter.header("Edit SPL ENV")
        formatter.kv("Input", input_path)
        formatter.kv("Output", output_path)
        formatter.kv("Medium", source.medium.upper())
        if output_path.exists():
            formatter.item("The existing output file will be replaced.")
        print(f"  {'Parameter':<36} {'Original':<24} Target", file=stream)
        for row in rows:
            print(f"  {row['parameter']:<36} {row['original']:<24} {row['target']}", file=stream)
        if not _confirm(stream):
            formatter.info("Cancelled; no output written.")
            if ctx.json_output:
                print(json.dumps({"schemaVersion": 1, "ok": True, "cancelled": True,
                                  "input": str(input_path), "output": str(output_path)}, indent=2))
            return 0
        if input_path.read_bytes() != source.data:
            raise EnvError("Input SPL changed after preview; run edit-spl again to review the new values")
        write_output(output_path, bytes(data), args.force)
        actual = decode_image(output_path)
        if actual.data != data:
            raise EnvError("Output readback does not match the planned SPL image")
        if ctx.json_output:
            print(json.dumps({"schemaVersion": 1, "ok": True, "cancelled": False,
                              "input": str(input_path), "output": str(output_path),
                              "before": public_image(source)["env"], "after": public_image(actual)["env"],
                              "changes": rows}, ensure_ascii=False, indent=2))
        else:
            formatter.header("Written SPL ENV (read back from output)")
            for name, value in _values(actual).items():
                formatter.kv(name, value)
            for row in rows:
                if row["parameter"].startswith(("descriptor[", "ENV+")):
                    formatter.kv(row["parameter"], row["target"])
            formatter.kv("Output", output_path)
            formatter.success("SPL ENV edited successfully.")
        return 0
    except (EnvError, OSError) as exc:
        raise CLIError(str(exc), code="edit_spl_error") from exc
