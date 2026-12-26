# AIC8800 Firmware `.bin` Directory

English | [中文](README.md)
> **Usage:** In `CONFIG_LOAD_FW=1` (flashmode), these `.bin` files must be pre-flashed to the flash partition.
> In `CONFIG_LOAD_FW=0` (filemode), the platform must point `AICBSP_FW_PATH` to the matching family directory.
>
> `CONFIG_LOAD_FW=2` (innermode) does not use this directory; firmware is loaded from embedded arrays under `fw/*.h`.

---

## 1. Directory structure (grouped by family)

```
fw/bin/
├── D80/    # AIC8800D80 family (AIC_CHIP_MODEL=D80)
├── DC/     # AIC8800DC/DL family (AIC_CHIP_MODEL=DC/DC_H/DL/DL_H)
└── DW/     # AIC8800DW family (AIC_CHIP_MODEL=DW/DW_H, reuses DC firmware)
```

> **DW note:** AIC8800DW and AIC8800DC firmware are identical; the Linux driver has no separate AIC8800DW firmware directory.
> DW/DW_H models must use the corresponding firmware under `DC/`. This directory is kept empty only as a family placeholder.

---

## 2. AIC_CHIP_MODEL to family mapping

| AIC_CHIP_MODEL | Compile macros | AIC_LIB_FAMILY | Firmware directory | Notes |
|----------------|----------------|----------------|--------------------|-------|
| `D80` | `CONFIG_AIC8800D80` | D80 | `D80/` | Supports 5G |
| `DC` | `CONFIG_AIC8800DC` | DC | `DC/` | |
| `DC_H` | `CONFIG_AIC8800DC` + `CONFIG_AIC8800DC_H` | DC | `DC/` | sub_id=2, `_h_u02` firmware only |
| `DL` | `CONFIG_AIC8800DC` + `CONFIG_NO_SDIO_FUNC_RELEASE` | DC | `DC/` | |
| `DL_H` | `CONFIG_AIC8800DC` + `CONFIG_AIC8800DC_H` + `CONFIG_NO_SDIO_FUNC_RELEASE` | DC | `DC/` | |
| `DW` | `CONFIG_AIC8800DW` | DW | `DC/` | Reuses DC firmware |
| `DW_H` | `CONFIG_AIC8800DW` + `CONFIG_AIC8800DW_H` | DW | `DC/` | Reuses DC firmware, sub_id=2 |

---

## 3. Firmware file naming

```
fmacfw_<chip>[_h]_u02[_usb|_ipc].bin      # WiFi firmware (normal mode)
lmacfw_rf_<chip>[_u02].bin                # WiFi firmware (RF test mode)
fmacfw_patch_<chip>[_h]_u02.bin           # Patch firmware
fmacfw_patch_tbl_<chip>[_h]_u02.bin       # Patch Table firmware
fmacfw_calib_<chip>[_h]_u02.bin           # Calibration firmware (DC/DW only)
fw_patch_<chip>_u02[_ext0|_ext1].bin      # Patch data
fw_patch_table_<chip>_u02.bin             # Patch Table data
fw_adid_<chip>_u02.bin                    # ADID data
```

**Suffix notes:**
- `_h`: H version (chip sub_id=2, for DC_H/DW_H/DL_H)
- `_u02`: firmware version U02
- `_usb`: USB-bus-specific firmware
- `_ipc`: IPC mode (`CONFIG_FOR_IPCAM`)
- `_ext0`/`_ext1`: extended patch

---

## 4. Firmware actually loaded by each model

### 4.1 D80 family (`AIC_CHIP_MODEL=D80`)

**D80 (non-H version, U02)** — SDIO bus, normal mode:

| Firmware type | File name | Load entry |
|---------------|-----------|------------|
| WiFi firmware | `fmacfw_8800d80_u02.bin` | `aicwf_rwnx_load_firmware()` |
| WiFi RF test firmware | `lmacfw_rf_8800d80_u02.bin` | `aicwf_rwnx_load_firmware(mode=RFTEST)` |
| Patch data | `fw_patch_8800d80_u02.bin` | `aic_fw_ptr_get(FW_PATCH)` (innermode) |
| Patch Table | `fw_patch_table_8800d80_u02.bin` | `aic_fw_ptr_get(FW_PATCH_TABLE)` (innermode) |
| ADID data | `fw_adid_8800d80_u02.bin` | `aic_fw_ptr_get(FW_ADID)` (innermode) |

**D80 H version** — SDIO bus, normal mode:
- WiFi firmware: `fmacfw_8800d80_h_u02.bin` (non-IPC) / `fmacfw_8800d80_h_u02_ipc.bin` (IPC)
- WiFi RF test firmware: `lmacfw_rf_8800d80_u02.bin` (shared with non-H)

**D80 U04 version** (patch update):
- Patch data: `fw_patch_8800d80_u04.bin`
- Patch Table: `fw_patch_table_8800d80_u04.bin`

### 4.2 DC family (`AIC_CHIP_MODEL=DC/DC_H/DL/DL_H`)

**DC (sub_id=0, U01)**:
- WiFi firmware: `fmacfw_patch_8800dc.bin`
- WiFi RF test: `lmacfw_rf_8800dc.bin` or `fmacfw_rf_patch_8800dc.bin`

**DC (sub_id=1, U02)**:
- WiFi firmware: `fmacfw_patch_8800dc_u02.bin`
- WiFi RF test: `lmacfw_rf_8800dc.bin`
- Patch Table: `fmacfw_patch_tbl_8800dc_u02.bin`
- Calibration firmware: `fmacfw_calib_8800dc_u02.bin`

**DC_H (sub_id=2, H version)**:
- WiFi firmware: `fmacfw_patch_8800dc_h_u02.bin`
- WiFi RF test: `lmacfw_rf_8800dc.bin`
- Patch Table: `fmacfw_patch_tbl_8800dc_h_u02.bin`
- Calibration firmware: `fmacfw_calib_8800dc_h_u02.bin`

### 4.3 DW family (`AIC_CHIP_MODEL=DW/DW_H`)

> DW and DC firmware are identical; loading logic shares `chipid == PRODUCT_ID_AIC8800DC || chipid == PRODUCT_ID_AIC8800DW`.
> Use the corresponding firmware under `DC/`.

---

## 5. Effect of bus and IPC mode on firmware selection

D80 H WiFi firmware depends on bus/IPC mode (see `aic_fw_port.c` `aicwf_rwnx_load_firmware()`):

| Bus | CONFIG_FOR_IPCAM | Firmware file |
|-----|------------------|---------------|
| SDIO | undefined | `fmacfw_8800d80_h_u02.bin` |
| SDIO | defined | `fmacfw_8800d80_h_u02_ipc.bin` |
| USB | undefined | `fmacfw_8800d80_h_u02_usb.bin` |
| USB | defined | `fmacfw_8800d80_h_u02_usb_ipc.bin` |

> Non-H D80 (U02) firmware does not distinguish bus/IPC and always uses `fmacfw_8800d80_u02.bin`.

---

## 6. Origin and synchronization

- **Origin**: Linux/Android driver `USB/driver_fw/fw/aic8800D80/` and `USB/driver_fw/fw/aic8800DC/`
- **Sync rule**: when the baseline driver updates firmware, fully overwrite firmware files per section 3.4 of `docs/平台驱动更新原则.md`
- **Generator**: `.h` array files are generated from `.bin` by `tools/py/bin2hdr_py3.py` (used by innermode)

---

## 7. File list

### D80/ (14 files)

```
fmacfw_8800d80_h_u02.bin           # D80 H SDIO firmware
fmacfw_8800d80_h_u02_ipc.bin       # D80 H SDIO IPC firmware
fmacfw_8800d80_u02.bin             # D80 U02 SDIO firmware
fmacfw_8800d80_u02_ipc.bin         # D80 U02 SDIO IPC firmware
lmacfw_rf_8800d80_u02.bin          # D80 RF test firmware
fw_adid_8800d80_u02.bin            # ADID data
fw_patch_8800d80_u02.bin           # Patch data
fw_patch_8800d80_u02_ext0.bin      # Patch extension 0
fw_patch_8800d80_u02_ext1.bin      # Patch extension 1
fw_patch_8800d80_u04.bin           # U04 patch data
fw_patch_table_8800d80_u02.bin     # U02 Patch Table
fw_patch_table_8800d80_u04.bin     # U04 Patch Table
fw_ble_scan_ad_filter.bin          # BLE scan filter
calibmode_8800d80.bin              # Calibration-mode firmware
```

### DC/ (16 files)

```
fmacfw_patch_8800dc_u02.bin        # DC U02 firmware
fmacfw_patch_8800dc_h_u02.bin      # DC H U02 firmware
fmacfw_patch_8800dc_ipc_u02.bin    # DC U02 IPC firmware
fmacfw_patch_tbl_8800dc_u02.bin    # DC U02 Patch Table
fmacfw_patch_tbl_8800dc_h_u02.bin  # DC H Patch Table
fmacfw_patch_tbl_8800dc_ipc_u02.bin # DC IPC Patch Table
fmacfw_calib_8800dc_u02.bin        # DC U02 calibration firmware
fmacfw_calib_8800dc_h_u02.bin      # DC H calibration firmware
lmacfw_rf_8800dc.bin               # DC RF test firmware
fw_adid_8800dc_u02.bin             # ADID data (U02)
fw_adid_8800dc_u02h.bin            # ADID data (U02H)
fw_patch_8800dc_u02.bin            # Patch data
fw_patch_8800dc_u02_ext0.bin       # Patch extension 0
fw_patch_8800dc_u02h.bin           # Patch data (U02H)
fw_patch_table_8800dc_u02.bin      # Patch Table
fw_patch_table_8800dc_u02h.bin     # Patch Table (U02H)
```

### DW/ (empty; reuses DC/)

```
# DW and DC firmware are identical; use files under DC/
```
