"""Edit the INGE environment embedded in a current G32S10 SPL image.

The INGE block in SPL header bytes 0x40..0x13b is the source of truth.  This
module does not create or depend on an auxiliary parameter block and never
changes executable SPL bytes.
"""
from __future__ import annotations

import hashlib
import os
import struct
import tempfile
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple


SLOT_BYTES = 0x8000
HEADER_BYTES = 0x200
ENV_OFFSET = 0x40
ENV_BYTES = 0xFC
ENV_END = ENV_OFFSET + ENV_BYTES
ENV_MAGIC = b"INGE"
RTOS_HEADER_OFFSET = 0x114
RTOS_MAGIC = 0x534F5452
NAND_PAGE_BYTES = 2048
NAND_PAGES_PER_BLOCK = 64
NAND_PAGE_ADDRESS_MAX = 0xFFFFFF
CE_MASK = 0x1FE0
SUPPORTED_EXTAL_HZ = 24_000_000
MAX_PLL_HZ = 1_200_000_000
DESCRIPTOR_COUNT = 11
DESCRIPTOR_BYTES = 20
TIMING_OFFSET = 0x10
DESCRIPTOR_OFFSET = 0x20
DESCRIPTOR_END = DESCRIPTOR_OFFSET + DESCRIPTOR_COUNT * DESCRIPTOR_BYTES
APLL_REG = 0x10000010
MPLL_REG = 0x10000014
SFCCDR_REG = 0x10000058
CPCSR_REG = 0x100000D4
CPCCR_REG = 0x10000000
CPCCR1_REG = 0x1000002C
UNUSED_ADDRESS = 0xFFFFFFFF

# (M, N, OD1, OD2) presets mirrored from include/clk.h in the SPL source tree.
APLL_PRESETS: Dict[int, Tuple[int, int, int, int]] = {
    50_000_000: (25, 2, 6, 1),
    64_000_000: (8, 1, 3, 1),
    72_000_000: (9, 1, 3, 1),
    80_000_000: (10, 1, 3, 1),
    88_000_000: (11, 1, 3, 1),
    96_000_000: (12, 1, 3, 1),
    112_000_000: (14, 1, 3, 1),
    120_000_000: (15, 1, 3, 1),
    144_000_000: (18, 1, 3, 1),
    160_000_000: (20, 1, 3, 1),
    192_000_000: (24, 1, 3, 1),
    200_000_000: (25, 1, 3, 1),
    240_000_000: (30, 1, 3, 1),
    256_000_000: (32, 1, 3, 1),
    288_000_000: (36, 1, 3, 1),
    300_000_000: (75, 2, 3, 1),
    336_000_000: (28, 1, 2, 1),
    360_000_000: (30, 1, 2, 1),
    396_000_000: (33, 1, 2, 1),
    420_000_000: (35, 1, 2, 1),
    450_000_000: (75, 1, 4, 1),
    456_000_000: (38, 1, 2, 1),
    480_000_000: (40, 1, 2, 1),
    500_000_000: (125, 2, 3, 1),
    504_000_000: (42, 1, 2, 1),
    540_000_000: (45, 1, 2, 1),
    576_000_000: (48, 1, 2, 1),
    600_000_000: (50, 1, 2, 1),
    636_000_000: (53, 1, 2, 1),
    660_000_000: (55, 1, 2, 1),
    680_000_000: (85, 1, 3, 1),
    696_000_000: (58, 1, 2, 1),
    720_000_000: (60, 1, 2, 1),
    756_000_000: (63, 1, 2, 1),
    768_000_000: (64, 1, 2, 1),
    792_000_000: (66, 1, 2, 1),
    800_000_000: (100, 1, 3, 1),
    840_000_000: (70, 1, 2, 1),
    850_000_000: (425, 6, 2, 1),
    864_000_000: (72, 1, 2, 1),
    900_000_000: (75, 1, 2, 1),
    936_000_000: (78, 1, 2, 1),
    960_000_000: (80, 1, 2, 1),
    996_000_000: (83, 1, 2, 1),
    1_000_000_000: (125, 1, 3, 1),
    1_020_000_000: (85, 1, 2, 1),
    1_100_000_000: (275, 3, 2, 1),
    1_200_000_000: (100, 1, 2, 1),
}


class EnvError(ValueError):
    """The image or requested ENV edit is not supported."""


@dataclass(frozen=True)
class Descriptor:
    set_addr: int
    poll_addr: int
    value: int
    poll_h_mask: int
    poll_l_mask: int


@dataclass(frozen=True)
class Timing:
    smp: int
    ce: Tuple[int, int, int]
    ce_bits: int
    raw: int


@dataclass
class SplImage:
    path: Optional[Path]
    data: bytearray
    declared_bytes: int
    slot_bytes: int
    medium: str
    env: bytearray
    descriptors: List[Descriptor]
    timing: Timing
    pll_hz: int
    cpccr: int
    source_hz: int
    divider: int
    sclk_hz: float
    apll_mnod: int
    apll_preset_hz: int
    env_neutral_sha256: str
    executable_sha256: str
    rtos_bytes: int
    source_hz_matches_preset: bool


def require(ok: bool, message: str) -> None:
    if not ok:
        raise EnvError(message)


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def align_up(value: int, alignment: int) -> int:
    return (value + alignment - 1) // alignment * alignment


def env_neutral_sha256(raw: bytes, declared_bytes: int) -> str:
    """Hash the SPL with ENV zeroed; header CRC and all code bytes remain."""
    work = bytearray(raw[:declared_bytes])
    work[ENV_OFFSET:ENV_END] = bytes(ENV_BYTES)
    return digest(bytes(work))


def executable_sha256(raw: bytes, declared_bytes: int) -> str:
    """Hash the executable area only; header metadata is normalized."""
    work = bytearray(raw[:declared_bytes])
    return digest(bytes(work[HEADER_BYTES:]))


def parse_u32(text: str, field: str) -> int:
    try:
        value = int(text, 0)
    except (TypeError, ValueError):
        raise EnvError(f"{field} must be an integer or 0x-prefixed value") from None
    require(0 <= value <= 0xFFFFFFFF, f"{field} is outside the 32-bit range")
    return value


def parse_smp(text: str) -> int:
    value = parse_u32(text, "SMP")
    require(value <= 31, "SMP must be in 0..31")
    return value


def parse_cpu_frequency(text: str) -> int:
    value = parse_u32(text, "CPU frequency")
    require(value > 0, "CPU frequency must be greater than zero")
    return value


def parse_ce(text: str) -> Tuple[int, int, int]:
    pieces = text.split(",")
    require(len(pieces) == 3, "CE must use hold,setup,deselect (three register codes)")
    try:
        values = tuple(int(piece.strip(), 0) for piece in pieces)
    except ValueError:
        raise EnvError("CE codes must be integers or 0x-prefixed values") from None
    hold, setup, deselect = values
    require(0 <= hold <= 3, "CE hold code must be in 0..3")
    require(0 <= setup <= 3, "CE setup code must be in 0..3")
    require(0 <= deselect <= 15, "CE deselect code must be in 0..15")
    return hold, setup, deselect


def ce_bits(values: Sequence[int]) -> int:
    hold, setup, deselect = values
    return (hold << 11) | (setup << 9) | (deselect << 5)


def ce_tuple(bits: int) -> Tuple[int, int, int]:
    return ((bits >> 11) & 3, (bits >> 9) & 3, (bits >> 5) & 0xF)


def apll_mnod(preset: Tuple[int, int, int, int]) -> int:
    m, n, od1, od2 = preset
    return (m << 20) | (n << 14) | (od1 << 11) | (od2 << 8)


def apll_rate(preset: Tuple[int, int, int, int]) -> int:
    m, n, od1, od2 = preset
    return SUPPORTED_EXTAL_HZ * m // (n * od1 * od2)


def custom_apll_rate(mnod: int, fraction: int = 0) -> int:
    m = (mnod >> 20) & 0xFFF
    n = (mnod >> 14) & 0x3F
    od1 = (mnod >> 11) & 0x7
    od2 = (mnod >> 8) & 0x7
    divisor = n * od1 * od2
    require(m and divisor, "APLL descriptor has a zero multiplier or divider")
    if mnod & (1 << 7):
        fraction = 0
    numerator = SUPPORTED_EXTAL_HZ * m * (1 << 24) + fraction * m
    denominator = divisor * (1 << 24)
    return (numerator + denominator // 2) // denominator


def find_apll_preset(mnod: int, pll_hz: Optional[int] = None) -> Optional[int]:
    if pll_hz in APLL_PRESETS and apll_mnod(APLL_PRESETS[pll_hz]) == mnod:
        return pll_hz
    matches = [hz for hz, preset in APLL_PRESETS.items()
               if apll_mnod(preset) == mnod]
    return matches[0] if len(matches) == 1 else None


def atomic_write(path: Path, data: bytes) -> None:
    parent = path.parent.resolve()
    require(parent.is_dir(), f"Output parent directory does not exist: {parent}")
    require(not path.is_symlink(), "Output must not be a symbolic link")
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(
            dir=str(parent), prefix="." + path.name + ".", suffix=".tmp", delete=False
        ) as stream:
            temporary = Path(stream.name)
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        require(temporary.read_bytes() == data, "Output readback mismatch")
        if path.exists():
            require(path.is_file(), "Output must be a regular file")
        os.replace(str(temporary), str(path))
    finally:
        if temporary is not None and temporary.exists():
            temporary.unlink()


def write_output(path: Path, data: bytes, force: bool) -> None:
    if path.exists() and not force:
        raise EnvError(f"Output already exists: {path}; use --force to replace it")
    atomic_write(path, data)


def parse_descriptors(env: bytes) -> List[Descriptor]:
    result = []
    terminated = False
    for index in range(DESCRIPTOR_COUNT):
        descriptor = Descriptor(
            *struct.unpack_from("<5I", env, DESCRIPTOR_OFFSET + index * DESCRIPTOR_BYTES)
        )
        if terminated:
            # The generator writes valid rows and the first terminator row.
            # Rows after that row are not consumed by env_change().
            require(descriptor is not None, "Invalid ENV descriptor row")
            result.append(descriptor)
            continue
        if descriptor.set_addr == UNUSED_ADDRESS or descriptor.poll_addr == UNUSED_ADDRESS:
            terminated = True
        result.append(descriptor)
    return result


def pack_descriptors(descriptors: Sequence[Descriptor]) -> bytes:
    require(len(descriptors) == DESCRIPTOR_COUNT, "ENV descriptor count changed")
    return b"".join(
        struct.pack("<5I", row.set_addr, row.poll_addr, row.value,
                    row.poll_h_mask, row.poll_l_mask)
        for row in descriptors
    )


def find_descriptor(descriptors: Sequence[Descriptor], address: int) -> Optional[int]:
    for index, row in enumerate(descriptors):
        if row.set_addr == address and row.set_addr != UNUSED_ADDRESS:
            return index
    return None


def validate_descriptors(descriptors: Sequence[Descriptor]) -> None:
    require(len(descriptors) == DESCRIPTOR_COUNT, "Invalid ENV descriptor count")
    seen = set()
    terminated = False
    sfccdr_rows = 0
    for index, row in enumerate(descriptors):
        if terminated:
            continue
        if row.set_addr == UNUSED_ADDRESS or row.poll_addr == UNUSED_ADDRESS:
            require(row == Descriptor(UNUSED_ADDRESS, UNUSED_ADDRESS, 0, 0, 0),
                    f"Malformed descriptor terminator at row {index}")
            terminated = True
            continue
        # CPCCR and CPCCR1 are intentionally written in two stages: first the
        # divider fields, then the source-selection fields.
        key = (row.set_addr, row.poll_addr)
        require(row.set_addr in (CPCCR_REG, CPCCR1_REG) or key not in seen,
                f"Duplicate ENV write address {row.set_addr:#x}")
        seen.add(key)
        require(row.poll_addr < 0xFFFF_0000,
                f"Descriptor {index} has an invalid poll address")
        if row.set_addr == SFCCDR_REG:
            sfccdr_rows += 1
            require(row.poll_addr == SFCCDR_REG,
                    "SFCCDR descriptor must poll the same register")
            require(row.poll_h_mask == 0 and row.poll_l_mask == 0x10000000,
                    "Unexpected SFCCDR poll mask")
            require(row.value >> 30 == 0,
                    "Legacy MPLL/source-mux SPL is not supported; "
                    "use the current APLL Fast Boot ENV")
        if row.poll_addr == CPCSR_REG:
            require(row.poll_h_mask & ~0xFC00001F == 0,
                    "CPCSR descriptor uses unknown status bits")
        if row.set_addr in (APLL_REG, MPLL_REG):
            require(row.value & 1 == 1, "PLL descriptor must enable the PLL")
    require(terminated, "ENV has no descriptor terminator")
    require(sfccdr_rows == 1, "ENV must contain exactly one SFCCDR descriptor")


def detect_medium(data: bytes) -> str:
    require(len(data) >= HEADER_BYTES, "Image is shorter than the SPL header")
    if data[:8] == bytes.fromhex("060504030255aa55"):
        if data[8] == 0 and data[10:12] == b"\x02\x02":
            return "nand"
        if data[8:12] == bytes.fromhex("aa000000"):
            return "nor"
    raise EnvError(
        "Expected an unsigned non-XIP G32S10 NOR or NAND SPL image "
        "(full firmware or SPL slot)"
    )


def crc7(data: bytes) -> int:
    """BootROM NAND body CRC7, matching scripts/tool/spl_head_config.c."""
    value = 0
    for byte in data:
        value ^= byte
        for _ in range(8):
            value <<= 1
            if value & 0x100:
                value ^= 0x112
    return (value >> 1) & 0x7F


def split_image(data: bytes) -> Tuple[bytearray, int, int, str]:
    image = bytearray(data)
    medium = detect_medium(image)
    declared = struct.unpack_from("<I", image, 0x10)[0]
    require(HEADER_BYTES <= declared <= SLOT_BYTES,
            "Declared SPL length is outside 0x200..0x8000")
    require(len(image) >= declared, "Image is shorter than its declared SPL length")
    if len(image) == declared:
        return image, declared, 0, medium
    require(len(image) >= SLOT_BYTES, "Image is not an SPL, slot, or combined firmware")
    require(image[declared:SLOT_BYTES] == b"\xff" * (SLOT_BYTES - declared),
            "SPL slot padding before the RTOS is not 0xff")
    if len(image) == SLOT_BYTES:
        return image, declared, SLOT_BYTES, medium
    require(len(image) >= SLOT_BYTES + RTOS_HEADER_OFFSET + 8,
            "Combined firmware is shorter than the RTOS V1 header")
    require(image[SLOT_BYTES + 0x80] == 0x6F,
            "No JAL reset instruction at RTOS slot +0x80")
    magic, version = struct.unpack_from("<2I", image, SLOT_BYTES + RTOS_HEADER_OFFSET)
    require(magic == RTOS_MAGIC and version == 1,
            "Combined firmware has an unexpected RTOS V1 header")
    return image, declared, SLOT_BYTES, medium


def parse_image(path: Optional[Path], data: bytes) -> SplImage:
    image, declared, slot_bytes, medium = split_image(data)
    require(image[0x14:0x18] == bytes(4),
            "Signed/encrypted/secure headers are not supported by the ENV editor")
    env = bytes(image[ENV_OFFSET:ENV_END])
    require(env[:4] == ENV_MAGIC, "SPL has no INGE fast-boot environment")
    env_length = struct.unpack_from("<I", env, 4)[0]
    # Header generators have used either the SPL length or the ENV structure
    # size (252) here. The authoritative image size is header[0x10].
    require(env_length in (ENV_BYTES, declared),
            "Unsupported INGE ENV length field")
    pll_hz, cpccr = struct.unpack_from("<2I", env, 8)
    require(pll_hz > 0 and pll_hz <= MAX_PLL_HZ, "ENV PLL is outside the supported range")
    descriptors = parse_descriptors(env)
    validate_descriptors(descriptors)
    raw_timing = struct.unpack_from("<I", env, TIMING_OFFSET)[0]
    timing = Timing((raw_timing >> 16) & 31,
                    ce_tuple(raw_timing & CE_MASK),
                    raw_timing & CE_MASK,
                    raw_timing)
    apll_index = find_descriptor(descriptors, APLL_REG)
    sfccdr_index = find_descriptor(descriptors, SFCCDR_REG)
    require(apll_index is not None and sfccdr_index is not None,
            "ENV must contain APLL and SFCCDR descriptors")
    apll = descriptors[apll_index].value
    sfccdr = descriptors[sfccdr_index].value
    preset = find_apll_preset(apll & 0xFFFFFF00, pll_hz)
    source_hz = preset if preset is not None else custom_apll_rate(apll)
    divider = (sfccdr & 0xFF) + 1
    require(divider <= 256, "SFCCDR divider exceeds 256")
    if medium == "nand":
        require(data[9] == crc7(bytes(image[HEADER_BYTES:declared])),
                "NAND SPL body CRC7 mismatch")
        image_blocks = align_up(declared, NAND_PAGE_BYTES * NAND_PAGES_PER_BLOCK)
        require(image_blocks // NAND_PAGE_BYTES <= NAND_PAGE_ADDRESS_MAX,
                "NAND SPL exceeds the 24-bit page address limit")
    rtos_bytes = len(image) - slot_bytes if slot_bytes else 0
    return SplImage(
        path=path.resolve() if path is not None else None,
        data=image,
        declared_bytes=declared,
        slot_bytes=slot_bytes,
        medium=medium,
        env=bytearray(env),
        descriptors=descriptors,
        timing=timing,
        pll_hz=pll_hz,
        cpccr=cpccr,
        source_hz=source_hz,
        divider=divider,
        sclk_hz=source_hz / (2 * divider),
        apll_mnod=apll,
        apll_preset_hz=preset or 0,
        env_neutral_sha256=env_neutral_sha256(image, declared),
        executable_sha256=executable_sha256(image, declared),
        rtos_bytes=rtos_bytes,
        source_hz_matches_preset=preset == pll_hz,
    )


def decode_image(path: Path) -> SplImage:
    return parse_image(path, path.read_bytes())


def public_image(image: SplImage) -> dict:
    return {
        "input": str(image.path) if image.path is not None else None,
        "medium": image.medium.upper(),
        "slot_bytes": image.slot_bytes or None,
        "declared_bytes": image.declared_bytes,
        "rtos_bytes": image.rtos_bytes,
        "image_sha256": digest(bytes(image.data)),
        "env_neutral_spl_sha256": image.env_neutral_sha256,
        "executable_spl_sha256": image.executable_sha256,
        "env": {
            "offset": hex(ENV_OFFSET),
            "bytes": ENV_BYTES,
            "pll_hz": image.pll_hz,
            "cpccr": f"0x{image.cpccr:08x}",
            "timing_raw": f"0x{image.timing.raw:08x}",
            "smp": image.timing.smp,
            "ce": list(image.timing.ce),
            "ce_bits": f"0x{image.timing.ce_bits:04x}",
            "sfc_source_hz": image.source_hz,
            "cpu_hz": _cpu_frequency_hz(image.source_hz, image.descriptors),
            "apll_mnod": f"0x{image.apll_mnod:08x}",
            "apll_preset_hz": image.apll_preset_hz or None,
            "pll_metadata_matches_hardware": image.source_hz_matches_preset,
            "sfccdr": f"0x{image.descriptors[find_descriptor(image.descriptors, SFCCDR_REG)].value:08x}",
            "divider": image.divider,
            "sclk_hz": image.sclk_hz,
        },
        "descriptors": [
            {
                "index": index,
                "set_address": f"0x{row.set_addr:08x}",
                "poll_address": f"0x{row.poll_addr:08x}",
                "value": f"0x{row.value:08x}",
                "poll_h_mask": f"0x{row.poll_h_mask:08x}",
                "poll_l_mask": f"0x{row.poll_l_mask:08x}",
            }
            for index, row in enumerate(image.descriptors)
        ],
        "editable": [
            "SFCCDR divider",
            "DEV_CONF SMP",
            "DEV_CONF CE",
            "APLL/CPU frequency via standard preset",
            "descriptor fields",
            "raw ENV fields",
        ],
        "immutable": [
            "SPL executable",
            "SPL slot padding",
            "RTOS",
            "header length/version/secure fields",
        ],
    }


def validate_timing(timing: int) -> None:
    require(0 <= timing <= 0xFFFFFFFF, "DEV_CONF timing is outside the 32-bit range")
    # DEV_CONF also carries controller template bits. Local SMP/CE edits
    # preserve those bits; --timing is the explicit full-word replacement.
    require(timing & 0x1F >= 7,
            "DEV_CONF low template bits must keep the current CEDL/HOLDDL/WPDL floor")


def _final_cpccr(descriptors: Sequence[Descriptor]) -> Optional[int]:
    rows = [row for row in descriptors if row.set_addr == CPCCR_REG]
    return rows[-1].value if rows else None


def _cpu_divider(descriptors: Sequence[Descriptor]) -> int:
    """Return the final CPCCR CPU divider after confirming its source is APLL."""
    cpccr = _final_cpccr(descriptors)
    require(cpccr is not None, "ENV has no CPCCR descriptor for the CPU clock")
    require(((cpccr >> 28) & 0x3) == 1,
            "CPU clock source is not APLL; --cpu-freq cannot be applied")
    return (cpccr & 0xF) + 1


def _cpu_frequency_hz(apll_hz: int, descriptors: Sequence[Descriptor]) -> Optional[int]:
    """Derive CPU frequency only when the ENV selects APLL as its CPU source."""
    cpccr = _final_cpccr(descriptors)
    if cpccr is None or ((cpccr >> 28) & 0x3) != 1:
        return None
    return apll_hz // ((cpccr & 0xF) + 1)


def apply_updates(
    image: SplImage,
    *,
    divider: Optional[int] = None,
    smp: Optional[int] = None,
    ce: Optional[Sequence[int]] = None,
    cpu_frequency: Optional[int] = None,
    descriptor: Optional[Tuple[int, str, int]] = None,
    timing: Optional[int] = None,
    field: Optional[Tuple[int, int]] = None,
) -> Tuple[bytearray, SplImage]:
    env = bytearray(image.env)
    descriptors = parse_descriptors(env)
    raw_timing = struct.unpack_from("<I", env, TIMING_OFFSET)[0]

    if cpu_frequency is not None:
        require(cpu_frequency > 0, "CPU frequency must be greater than zero")
        target_apll_hz = cpu_frequency * _cpu_divider(descriptors)
        preset = APLL_PRESETS.get(target_apll_hz)
        require(preset is not None,
                "CPU frequency and current CPU divider do not match a standard APLL preset")
        apll_index = find_descriptor(descriptors, APLL_REG)
        require(apll_index is not None, "ENV has no APLL descriptor")
        row = descriptors[apll_index]
        descriptors[apll_index] = Descriptor(
            row.set_addr, row.poll_addr, apll_mnod(preset) | 1,
            row.poll_h_mask, row.poll_l_mask,
        )
        env[8:12] = struct.pack("<I", target_apll_hz)

    if descriptor is not None:
        index, name, value = descriptor
        require(0 <= index < DESCRIPTOR_COUNT, "Descriptor index must be in 0..10")
        require(name in ("set_addr", "poll_addr", "value", "poll_h_mask", "poll_l_mask"),
                "Unknown descriptor field")
        row = descriptors[index]
        if index == 0:
            require(name != "set_addr",
                    "Descriptor 0 must remain the APLL write row")
            require(name != "value" or (value & 1) == 1,
                    "Descriptor 0 is the APLL enable row; value must keep PLL enabled")
        descriptors[index] = Descriptor(
            value if name == "set_addr" else row.set_addr,
            value if name == "poll_addr" else row.poll_addr,
            value if name == "value" else row.value,
            value if name == "poll_h_mask" else row.poll_h_mask,
            value if name == "poll_l_mask" else row.poll_l_mask,
        )

    if divider is not None:
        require(1 <= divider <= 256, "divider must be in 1..256")
        index = find_descriptor(descriptors, SFCCDR_REG)
        require(index is not None, "ENV has no SFCCDR descriptor")
        row = descriptors[index]
        descriptors[index] = Descriptor(
            row.set_addr, row.poll_addr, (row.value & ~0xFF) | (divider - 1),
            row.poll_h_mask, row.poll_l_mask,
        )

    if smp is not None:
        require(0 <= smp <= 31, "SMP must be in 0..31")
        raw_timing = (raw_timing & ~(31 << 16)) | (smp << 16)
    if ce is not None:
        raw_timing = (raw_timing & ~CE_MASK) | ce_bits(ce)
    if timing is not None:
        raw_timing = timing
    validate_timing(raw_timing)

    env[TIMING_OFFSET:TIMING_OFFSET + 4] = struct.pack("<I", raw_timing)
    env[DESCRIPTOR_OFFSET:DESCRIPTOR_END] = pack_descriptors(descriptors)

    if field is not None:
        offset, value = field
        require(0 <= offset <= ENV_BYTES - 4 and offset % 4 == 0,
                "ENV field offset must be four-byte aligned within the ENV")
        require(offset not in (0x00, 0x04),
                "Magic and SPL-length ENV words are not editable")
        if 0x20 <= offset < 0x20 + ENV_BYTES - DESCRIPTOR_OFFSET:
            raise EnvError("Use --descriptor for descriptor rows; raw ENV field edits cannot overlap them")
        struct.pack_into("<I", env, offset, value)

    validate_edited_env(env)
    new_data = bytearray(image.data)
    new_data[ENV_OFFSET:ENV_END] = env
    result = parse_image(image.path, new_data)
    require(result.declared_bytes == image.declared_bytes,
            "ENV edit changed the declared length")
    require(result.medium == image.medium, "ENV edit changed the medium")
    require(result.executable_sha256 == image.executable_sha256,
            "ENV edit changed the SPL executable")
    require(result.rtos_bytes == image.rtos_bytes,
            "ENV edit changed the RTOS bytes")
    require(result.env_neutral_sha256 == image.env_neutral_sha256,
            "ENV edit changed bytes outside the INGE ENV")
    return new_data, result


def validate_edited_env(env: bytes) -> None:
    require(env[:4] == ENV_MAGIC, "Edited ENV magic changed")
    # This field has appeared both as the compiled SPL length and as the
    # 252-byte ENV size; parse_image handles both forms.
    require(struct.unpack_from("<I", env, 4)[0] > 0,
            "Edited ENV has a zero SPL length")
    pll_hz, cpccr = struct.unpack_from("<2I", env, 8)
    require(pll_hz > 0 and pll_hz <= MAX_PLL_HZ,
            "Edited ENV PLL is outside the supported range")
    require(cpccr & 0xF0000000 == 0x90000000,
            "Edited ENV CPCCR is not the current Fast Boot template")
    validate_timing(struct.unpack_from("<I", env, TIMING_OFFSET)[0])
    validate_descriptors(parse_descriptors(env))


def parse_descriptor_edit(text: str) -> Tuple[int, str, int]:
    pieces = text.split(":", 2)
    require(len(pieces) == 3, "Descriptor edit must be INDEX:FIELD:VALUE")
    index = parse_u32(pieces[0], "Descriptor index")
    require(index < DESCRIPTOR_COUNT, "Descriptor index must be in 0..10")
    name = pieces[1].strip()
    require(name in ("set_addr", "poll_addr", "value", "poll_h_mask", "poll_l_mask"),
            "Descriptor field must be set_addr, poll_addr, value, poll_h_mask, or poll_l_mask")
    return index, name, parse_u32(pieces[2], "Descriptor value")


def parse_field_edit(text: str) -> Tuple[int, int]:
    pieces = text.split(":", 1)
    require(len(pieces) == 2, "ENV field edit must be OFFSET:VALUE")
    return parse_u32(pieces[0], "ENV offset"), parse_u32(pieces[1], "ENV value")

