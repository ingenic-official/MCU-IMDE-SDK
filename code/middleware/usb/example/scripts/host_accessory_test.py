#!/usr/bin/env python3
"""Windows/Linux host test for the G32S10 Android Open Accessory gadget."""

import argparse
import sys
import time

try:
    import usb.core
    import usb.util
    import usb.backend.libusb1
except ImportError:
    print(
        "PyUSB is required. Run:\n"
        "  py -3 -m pip install pyusb libusb-package",
        file=sys.stderr,
    )
    raise SystemExit(2)

try:
    import libusb_package
except ImportError:
    libusb_package = None


AOA_GET_PROTOCOL = 51
AOA_SEND_STRING = 52
AOA_START = 53
AOA_PROTOCOL_VERSION = 1
AOA_STRING_COUNT = 6
AOA_STRING_MAX_LENGTH = 256
AOA_INVALID_STRING_INDEX = AOA_STRING_COUNT

USB_DIR_OUT = 0x00
USB_DIR_IN = 0x80
USB_TYPE_VENDOR = 0x40
USB_RECIP_DEVICE = 0x00
USB_CLASS_VENDOR_SPEC = 0xFF
USB_SUBCLASS_VENDOR_SPEC = 0xFF
USB_ENDPOINT_TYPE_MASK = 0x03
USB_ENDPOINT_TYPE_BULK = 0x02
LIBUSB_ERROR_PIPE = -9

DEFAULT_VID = 0x18D1
DEFAULT_PID = 0x2D00
DEFAULT_STRINGS = (
    "INGENIC",
    "G32S10 Android Accessory",
    "G32S10 AOA loopback test",
    "1.0",
    "https://www.ingenic.com",
    "g32s10-accessory",
)
DEFAULT_BYTES = 64 * 1024
DEFAULT_STRESS_BYTES = 16 * 1024 * 1024


def get_libusb_backend():
    if sys.platform.startswith("win") and libusb_package is not None:
        backend = libusb_package.get_libusb1_backend()
        if backend is not None:
            print("Using bundled libusb", flush=True)
            return backend

    backend = usb.backend.libusb1.get_backend()
    if backend is not None:
        print("Using system libusb", flush=True)
        return backend

    if libusb_package is not None:
        backend = libusb_package.get_libusb1_backend()
        if backend is not None:
            print("Using bundled libusb", flush=True)
            return backend

    raise RuntimeError(
        "libusb backend unavailable. Install libusb-package. On Windows, "
        "bind the accessory interface to WinUSB with Zadig."
    )


def describe_devices(backend):
    devices = list(usb.core.find(find_all=True, backend=backend))
    if not devices:
        print("libusb sees no USB devices", flush=True)
        return

    print(f"libusb sees {len(devices)} USB device(s):", flush=True)
    for device in devices:
        try:
            manufacturer = device.manufacturer or ""
        except usb.core.USBError:
            manufacturer = ""
        print(
            f"  {device.idVendor:04x}:{device.idProduct:04x} "
            f"bus={device.bus} address={device.address} {manufacturer}",
            flush=True,
        )


def find_device(backend, vid, pid, timeout_s):
    print(f"Looking for USB device {vid:04x}:{pid:04x}...", flush=True)
    deadline = time.monotonic() + timeout_s
    next_report = time.monotonic() + 5.0

    while timeout_s <= 0 or time.monotonic() < deadline:
        device = usb.core.find(idVendor=vid, idProduct=pid, backend=backend)
        if device is not None:
            print(
                f"Found device bus={device.bus} address={device.address}",
                flush=True,
            )
            return device

        if timeout_s > 0 and time.monotonic() >= next_report:
            remaining = max(0, int(deadline - time.monotonic()))
            print(f"Still waiting for accessory ({remaining}s remaining)...",
                  flush=True)
            next_report += 5.0
        time.sleep(0.25)

    describe_devices(backend)
    raise TimeoutError(
        f"USB accessory {vid:04x}:{pid:04x} did not appear"
    )


def aoa_get_protocol(device, timeout_ms):
    response = device.ctrl_transfer(
        USB_DIR_IN | USB_TYPE_VENDOR | USB_RECIP_DEVICE,
        AOA_GET_PROTOCOL,
        0,
        0,
        2,
        timeout=timeout_ms,
    )
    response = bytes(response)
    print(f"GET_PROTOCOL -> {response.hex(' ')}", flush=True)
    expected = bytes((AOA_PROTOCOL_VERSION, 0))
    if response != expected:
        raise RuntimeError(
            f"unexpected AOA protocol response {response.hex()}, "
            f"expected {expected.hex()}"
        )
    return response[0] | (response[1] << 8)


def aoa_send_string(device, index, value, timeout_ms):
    if index < 0 or index >= AOA_STRING_COUNT:
        raise ValueError(f"invalid AOA string index {index}")

    data = value.encode("utf-8")
    if len(data) > AOA_STRING_MAX_LENGTH:
        raise ValueError(
            f"AOA string {index} is {len(data)} bytes, "
            f"maximum is {AOA_STRING_MAX_LENGTH}"
        )

    sent = device.ctrl_transfer(
        USB_DIR_OUT | USB_TYPE_VENDOR | USB_RECIP_DEVICE,
        AOA_SEND_STRING,
        0,
        index,
        data,
        timeout=timeout_ms,
    )
    print(f"SEND_STRING index={index} length={len(data)} sent={sent}",
          flush=True)
    if sent != len(data):
        raise RuntimeError(
            f"short AOA string transfer for index {index}: "
            f"{sent}/{len(data)}"
        )


def aoa_start(device, timeout_ms):
    sent = device.ctrl_transfer(
        USB_DIR_OUT | USB_TYPE_VENDOR | USB_RECIP_DEVICE,
        AOA_START,
        0,
        0,
        0,
        timeout=timeout_ms,
    )
    print(f"START sent={sent}", flush=True)


def expect_control_stall(device, request_type, request, value, index, data,
                         timeout_ms, label):
    try:
        device.ctrl_transfer(
            request_type,
            request,
            value,
            index,
            data,
            timeout=timeout_ms,
        )
    except usb.core.USBError as exc:
        message = str(exc).lower()
        if (getattr(exc, "errno", None) != LIBUSB_ERROR_PIPE and
                "pipe" not in message and "stall" not in message):
            raise RuntimeError(
                f"{label}: expected a pipe stall, got {exc}"
            ) from exc
        print(f"{label}: rejected as expected ({exc})", flush=True)
        return

    raise RuntimeError(f"{label}: device accepted an invalid request")


def verify_invalid_control_requests(device, timeout_ms):
    print("--- Invalid AOA request checks ---", flush=True)
    expect_control_stall(
        device,
        USB_DIR_OUT | USB_TYPE_VENDOR | USB_RECIP_DEVICE,
        AOA_SEND_STRING,
        1,
        0,
        b"invalid-wValue",
        timeout_ms,
        "SEND_STRING wValue != 0",
    )
    expect_control_stall(
        device,
        USB_DIR_OUT | USB_TYPE_VENDOR | USB_RECIP_DEVICE,
        AOA_SEND_STRING,
        0,
        AOA_INVALID_STRING_INDEX,
        b"invalid-wIndex",
        timeout_ms,
        "SEND_STRING wIndex >= 6",
    )
    expect_control_stall(
        device,
        USB_DIR_OUT | USB_TYPE_VENDOR | USB_RECIP_DEVICE,
        AOA_SEND_STRING,
        0,
        0,
        bytes(AOA_STRING_MAX_LENGTH + 1),
        timeout_ms,
        "SEND_STRING length > 256",
    )

    # A rejected control request must not leave EP0 unusable.
    time.sleep(0.2)
    aoa_get_protocol(device, timeout_ms)


def negotiate_accessory(device, strings, timeout_ms, label):
    print(f"--- AOA negotiation: {label} ---", flush=True)
    protocol = aoa_get_protocol(device, timeout_ms)
    print(f"AOA protocol version {protocol}", flush=True)

    for index, value in enumerate(strings):
        aoa_send_string(device, index, value, timeout_ms)

    aoa_start(device, timeout_ms)


def open_bulk_endpoints(device):
    try:
        device.set_configuration()
    except usb.core.USBError as exc:
        print(f"set_configuration: {exc}", flush=True)

    configuration = device.get_active_configuration()
    interface = usb.util.find_descriptor(
        configuration,
        bInterfaceClass=USB_CLASS_VENDOR_SPEC,
        bInterfaceSubClass=USB_SUBCLASS_VENDOR_SPEC,
    )
    if interface is None:
        raise RuntimeError(
            "AOA vendor interface class/subclass 0xff/0xff not found"
        )

    interface_number = interface.bInterfaceNumber
    try:
        if device.is_kernel_driver_active(interface_number):
            device.detach_kernel_driver(interface_number)
    except (NotImplementedError, usb.core.USBError):
        pass

    usb.util.claim_interface(device, interface_number)
    ep_out = usb.util.find_descriptor(
        interface,
        custom_match=lambda endpoint:
            (endpoint.bmAttributes & USB_ENDPOINT_TYPE_MASK) ==
            USB_ENDPOINT_TYPE_BULK and
            (endpoint.bEndpointAddress & USB_DIR_IN) == 0,
    )
    ep_in = usb.util.find_descriptor(
        interface,
        custom_match=lambda endpoint:
            (endpoint.bmAttributes & USB_ENDPOINT_TYPE_MASK) ==
            USB_ENDPOINT_TYPE_BULK and
            (endpoint.bEndpointAddress & USB_DIR_IN) != 0,
    )
    if ep_in is None or ep_out is None:
        usb.util.release_interface(device, interface_number)
        raise RuntimeError(
            f"AOA bulk endpoints not found: "
            f"IN={ep_in} OUT={ep_out}"
        )

    print(
        f"Interface {interface_number}: "
        f"OUT=0x{ep_out.bEndpointAddress:02x} "
        f"maxPacket={ep_out.wMaxPacketSize}, "
        f"IN=0x{ep_in.bEndpointAddress:02x} "
        f"maxPacket={ep_in.wMaxPacketSize}",
        flush=True,
    )
    return interface_number, ep_in, ep_out


def make_pattern(length, seed):
    return bytes(((index * 37) + seed) & 0xFF for index in range(length))


def write_all(endpoint, data, timeout_ms):
    offset = 0
    while offset < len(data):
        written = endpoint.write(data[offset:], timeout=timeout_ms)
        if written <= 0:
            raise TimeoutError(
                f"bulk OUT stalled after {offset}/{len(data)} bytes"
            )
        offset += written


def read_exact(endpoint, length, timeout_ms):
    data = bytearray()
    while len(data) < length:
        chunk = endpoint.read(length - len(data), timeout=timeout_ms)
        if not chunk:
            raise TimeoutError(
                f"bulk IN returned no data after {len(data)}/{length} bytes"
            )
        data.extend(chunk)
    return bytes(data)


def verify_echo(ep_in, ep_out, length, timeout_ms, label):
    print(f"Echo test {label}: {length} bytes", flush=True)
    offset = 0
    next_report = 1024 * 1024
    start_time = time.monotonic()
    while offset < length:
        max_packet = int(ep_out.wMaxPacketSize)
        chunk_length = min(4095, length - offset)
        # Force a short packet so the gadget's larger OUT request completes
        # without relying on an implicit zero-length packet.
        if chunk_length > 1 and (chunk_length % max_packet) == 0:
            chunk_length -= 1
        payload = make_pattern(chunk_length, (offset + 0x5A) & 0xFF)
        write_all(ep_out, payload, timeout_ms)
        received = read_exact(ep_in, chunk_length, timeout_ms)
        if received != payload:
            for index, (actual, expected) in enumerate(
                    zip(received, payload)):
                if actual != expected:
                    raise RuntimeError(
                        f"echo mismatch at offset {offset + index}: "
                        f"expected=0x{expected:02x} "
                        f"actual=0x{actual:02x}"
                    )
            raise RuntimeError(
                f"echo length mismatch at offset {offset}: "
                f"{len(received)}/{chunk_length}"
            )
        offset += chunk_length
        if offset >= next_report:
            elapsed = max(time.monotonic() - start_time, 0.001)
            rate = offset / elapsed / (1024 * 1024)
            print(
                f"  {label}: {offset}/{length} bytes, "
                f"{rate:.2f} MiB/s",
                flush=True,
            )
            while next_report <= offset:
                next_report += 1024 * 1024

    elapsed = max(time.monotonic() - start_time, 0.001)
    print(
        f"{label}: PASS {length} bytes in {elapsed:.3f}s "
        f"({length / elapsed / (1024 * 1024):.2f} MiB/s)",
        flush=True,
    )


def boundary_strings():
    strings = list(DEFAULT_STRINGS)
    strings[5] = "S" * AOA_STRING_MAX_LENGTH
    return strings


def run_stress(ep_in, ep_out, bytes_per_round, rounds, timeout_ms):
    if bytes_per_round <= 0 or rounds <= 0:
        print("Stress test skipped", flush=True)
        return

    total = bytes_per_round * rounds
    print(
        f"--- Bulk stress: {rounds} rounds x {bytes_per_round} bytes "
        f"= {total} bytes ---",
        flush=True,
    )
    start_time = time.monotonic()
    for round_index in range(rounds):
        verify_echo(
            ep_in,
            ep_out,
            bytes_per_round,
            timeout_ms,
            f"stress round {round_index + 1}/{rounds}",
        )
    elapsed = max(time.monotonic() - start_time, 0.001)
    print(
        f"Bulk stress PASS: {total} bytes in {elapsed:.3f}s "
        f"({total / elapsed / (1024 * 1024):.2f} MiB/s)",
        flush=True,
    )


def parse_args():
    parser = argparse.ArgumentParser(
        description="AOA protocol and bulk-loopback test for G32S10"
    )
    parser.add_argument("--vid", type=lambda value: int(value, 0),
                        default=DEFAULT_VID)
    parser.add_argument("--pid", type=lambda value: int(value, 0),
                        default=DEFAULT_PID)
    parser.add_argument("--bytes", type=int, default=DEFAULT_BYTES)
    parser.add_argument("--stress-bytes", type=int,
                        default=DEFAULT_STRESS_BYTES,
                        help="bytes per stress round; 0 skips stress")
    parser.add_argument("--stress-rounds", type=int, default=4,
                        help="number of stress rounds; 0 skips stress")
    parser.add_argument("--open-timeout", type=float, default=60.0,
                        help="seconds to wait for the device; 0 waits forever")
    parser.add_argument("--io-timeout", type=int, default=5000,
                        help="USB control/bulk timeout in milliseconds")
    parser.add_argument("--no-renegotiate", action="store_true",
                        help="skip the second GET_PROTOCOL/string/START cycle")
    parser.add_argument("--skip-invalid", action="store_true",
                        help="skip invalid control-request checks")
    parser.add_argument("--reconnect", action="store_true",
                        help="prompt for physical unplug/replug after stress")
    return parser.parse_args()


def main():
    args = parse_args()
    if args.bytes <= 0 or args.stress_bytes < 0 or args.stress_rounds < 0:
        print("--bytes must be positive; stress values must be non-negative",
              file=sys.stderr)
        return 2

    interface_number = None
    device = None
    try:
        backend = get_libusb_backend()
        device = find_device(backend, args.vid, args.pid, args.open_timeout)

        if not args.skip_invalid:
            verify_invalid_control_requests(device, args.io_timeout)

        negotiate_accessory(
            device, boundary_strings(), args.io_timeout,
            "initial (256-byte serial)"
        )
        interface_number, ep_in, ep_out = open_bulk_endpoints(device)
        verify_echo(ep_in, ep_out, args.bytes, args.io_timeout, "initial")
        run_stress(
            ep_in,
            ep_out,
            args.stress_bytes,
            args.stress_rounds,
            args.io_timeout,
        )

        if not args.no_renegotiate:
            negotiate_accessory(
                device, DEFAULT_STRINGS, args.io_timeout, "re-negotiation"
            )
            verify_echo(
                ep_in,
                ep_out,
                min(args.bytes, 4096),
                args.io_timeout,
                "after re-negotiation",
            )

        if args.reconnect:
            input(
                "Unplug the USB device, plug it back in, wait for Windows "
                "to enumerate it, then press Enter..."
            )
            try:
                usb.util.release_interface(device, interface_number)
            except (NotImplementedError, ValueError, usb.core.USBError):
                pass
            interface_number = None
            usb.util.dispose_resources(device)
            device = find_device(
                backend, args.vid, args.pid, args.open_timeout
            )
            negotiate_accessory(
                device, DEFAULT_STRINGS, args.io_timeout,
                "after physical reconnect"
            )
            interface_number, ep_in, ep_out = open_bulk_endpoints(device)
            verify_echo(
                ep_in,
                ep_out,
                min(args.bytes, 4096),
                args.io_timeout,
                "after physical reconnect",
            )
    except (TimeoutError, RuntimeError, ValueError,
            usb.core.USBError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr, flush=True)
        return 1
    finally:
        if device is not None:
            if interface_number is not None:
                try:
                    usb.util.release_interface(device, interface_number)
                except (NotImplementedError, usb.core.USBError):
                    pass
            usb.util.dispose_resources(device)

    checks = [
        "AOA GET_PROTOCOL",
        "six SEND_STRING requests",
        "256-byte string boundary",
        "START",
        "bulk echo",
    ]
    if not args.skip_invalid:
        checks.append("invalid-request rejection")
    if args.stress_bytes > 0 and args.stress_rounds > 0:
        checks.append("bulk stress")
    if not args.no_renegotiate:
        checks.append("re-negotiation")
    if args.reconnect:
        checks.append("physical reconnect")
    print(f"PASS: {', '.join(checks)} verified", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
