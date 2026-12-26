# USB Accessory AOA Test

English | [中文](README.md)
[Back to USB examples](../README.md)

`host_accessory_test.py` verifies the Android Open Accessory (AOA) gadget's control protocol, string boundaries, invalid-request handling, bulk data channel, and reconnect capability.

## Test scope

| Item | Verification |
| --- | --- |
| AOA protocol | `GET_PROTOCOL` returns protocol version 1 |
| Strings | Six `SEND_STRING` requests, including the 256-byte Serial boundary |
| Start | `START` and firmware START callback |
| Invalid requests | STALL returned for `wValue != 0`, `wIndex >= 6`, or length > 256 |
| Bulk loopback | Byte-by-byte OUT/IN comparison |
| Stress | Default 4 rounds, 16 MiB per round |
| Renegotiation | Run full AOA negotiation and bulk loopback again |
| Physical reconnect | Prompt to unplug/replug, then re-enumerate, negotiate, and loop back |

## Firmware configuration

First follow [USB Examples](../README.md) and set `IM_USB_EXAMPLE_SELECTION` in [main/main.c](../main/main.c) to:

```c
#define IM_USB_EXAMPLE_SELECTION    IM_USB_EXAMPLE_GADGET_ACCESSORY
```

Build from the SDK root:

```sh
tools/imde/bin/imde use-defconfig \
  code/middleware/usb/example/defconfigs/usb_gadget_accessory_defconfig
tools/imde/bin/imde -D SDK_APP_DIR=code/middleware/usb/example configure
tools/imde/bin/imde build
```

Flash artifact:

```text
build/artifacts/spl_with_zero.bin
```

The firmware echoes received bulk data unchanged and prints the six strings sent by the host after each `START`.

## Windows environment

Install PyUSB and libusb:

```powershell
py -3 -m pip install pyusb libusb-package
```

On first connection, use Zadig to bind the accessory's vendor interface (class/subclass `0xff/0xff`) to WinUSB.

## Run the test

Basic test:

```powershell
cd <SDK root>
python .\code\middleware\usb\example\scripts\host_accessory_test.py
```

The default parameters already include invalid requests, the 256-byte boundary, and 4 rounds of 16 MiB stress.

Long stress and physical reconnect:

```powershell
python .\code\middleware\usb\example\scripts\host_accessory_test.py `
  --stress-bytes 67108864 `
  --stress-rounds 4 `
  --io-timeout 10000 `
  --reconnect
```

This command runs 4 rounds of 64 MiB each (256 MiB total). `--reconnect` prompts you to unplug and replug the USB device after stress.

## Arguments

| Argument | Default | Description |
| --- | --- | --- |
| `--vid` | `0x18d1` | USB Vendor ID |
| `--pid` | `0x2d00` | USB Product ID |
| `--bytes` | `65536` | Initial loopback byte count |
| `--stress-bytes` | `16777216` | Stress bytes per round; 0 skips |
| `--stress-rounds` | `4` | Number of stress rounds; 0 skips |
| `--io-timeout` | `5000` | USB transfer timeout in ms |
| `--no-renegotiate` | disabled | Skip second AOA negotiation |
| `--skip-invalid` | disabled | Skip invalid control request checks |
| `--reconnect` | disabled | Enable physical unplug/replug reconnect test |

## Log criteria

Invalid requests should return `Pipe error`, indicating the control endpoint correctly executed STALL:

```text
SEND_STRING wValue != 0: rejected as expected ([Errno 32] Pipe error)
SEND_STRING wIndex >= 6: rejected as expected ([Errno 32] Pipe error)
SEND_STRING length > 256: rejected as expected ([Errno 32] Pipe error)
```

Normal negotiation should include:

```text
GET_PROTOCOL -> 01 00
SEND_STRING index=0 ... sent=...
...
SEND_STRING index=5 length=256 sent=256
START sent=0
```

Final output should be:

```text
PASS: AOA GET_PROTOCOL, six SEND_STRING requests, 256-byte string boundary,
START, bulk echo, invalid-request rejection, bulk stress, re-negotiation,
physical reconnect verified
```

For physical reconnect, also check the firmware serial log for disconnect, re-enumeration, and reconnect:

```text
accessory: bulk link disconnected
USB new device is high-speed
accessory: bulk link connected
```

## Performance notes

The test uses `4095`-byte synchronous loopback: one OUT write and one IN read per chunk. The statistics are not USB High-Speed maximum throughput; they are also affected by Python, PyUSB, host scheduling, and round-trip latency. Long stress primarily verifies stability, data integrity, and reconnect capability.
