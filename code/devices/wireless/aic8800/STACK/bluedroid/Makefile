# ============================================================================
# BlueDroid Host Stack - 独立库构建 Makefile (AIC8800 驱动框架的一部分)
#
# 产出 libbluedroid.a: ESP-IDF BlueDroid (BR/EDR + BLE host) 白名单子集 +
# btm/ 平台适配层 (aic/osi, aic/log, aic/hci, aic/compat) + btm/esp/api。
# 与 STACK/nimble 一样独立成库, 不并入 libaic8800_driver.a / libaic_platform.a。
#
# 源清单单一事实源: sources.list (CMakeLists.txt 与 Makefile 共用, 避免双份清单漂移)。
#
# 仿 host/Makefile 与 STACK/nimble/Makefile: 复用 CC/AR/CFLAGS_ARCH, 按 AIC_BUS_TYPE
# 隔离 build 目录, 跨模块头相对驱动根引用 (不硬编码 SDK 路径 / 不用 ARMCC 专有 flag)。
#
# 用法 (通常由顶层 Makefile 的 `make bluedroid` 钩入, 需 AIC_FEATURE_BLUEDROID=1):
#   make -C STACK/bluedroid                          # 本机 gcc 构建
#   make -C STACK/bluedroid CC=mips-sde-elf-gcc AR=mips-sde-elf-ar \
#        CFLAGS_ARCH="..." AIC_BUS_TYPE=SDIO        # 交叉编译
#   make -C STACK/bluedroid clean
# ============================================================================

# --- Windows 下强制使用 Git Bash sh (mkdir -p / rm -rf 等 Unix 命令) ---
ifeq ($(OS),Windows_NT)
  ifneq (,$(wildcard C:/Program Files/Git/usr/bin/sh.exe))
    SHELL := C:/Program Files/Git/usr/bin/sh.exe
  else ifneq (,$(wildcard C:/Program Files/Git/bin/sh.exe))
    SHELL := C:/Program Files/Git/bin/sh.exe
  endif
endif

# --- 平台兼容: MKDIR / RM_RF ---
ifeq ($(OS),Windows_NT)
    ifeq ($(shell uname -s 2>/dev/null),)
        MKDIR = if not exist "$1" mkdir "$1"
        RM_RF = rmdir /s /q $1 2>nul || del /f /q $1 2>nul || true
    else
        MKDIR = mkdir -p $1
        RM_RF = rm -rf $1
    endif
else
    MKDIR = mkdir -p $1
    RM_RF = rm -rf $1
endif

# --- 工具链 (移植时由用户/顶层 Makefile 覆盖) ---
CC          ?= gcc
AR          ?= ar
ARFLAGS      = rcs
CFLAGS_ARCH ?=

# --- 目录定义 ---
BLUEDROID_DIR := $(CURDIR)
# 驱动根 = STACK/bluedroid 上两级 (abspath 规范化, 供跨模块头相对引用)
TOPDIR        := $(abspath $(BLUEDROID_DIR)/../..)

# --- 总线类型 (与 aic_cfg.mk / host 一致; bluedroid 编译与总线无关, 仅用于 build 目录隔离) ---
AIC_BUS_TYPE ?= SDIO
BUILD_DIR := $(BLUEDROID_DIR)/build_$(AIC_BUS_TYPE)
TARGET    := $(BUILD_DIR)/libbluedroid.a

# --- 源清单 (sources.list, 与 CMakeLists.txt 共用) ---
SRC_LIST := $(BLUEDROID_DIR)/sources.list
ifeq (,$(wildcard $(SRC_LIST)))
$(error 源清单不存在: $(SRC_LIST))
endif
# 去掉注释/空行, 一行一个相对路径 ([#] 写法避免 make 把 # 当注释起始)
SRC_REL      := $(shell awk '!/^[[:space:]]*[#]/ && NF {print $$1}' $(SRC_LIST))
BLUEDROID_SRC := $(addprefix $(BLUEDROID_DIR)/,$(SRC_REL))

# --- 头文件路径 (对齐 CMakeLists.txt 的 PACKAGE_INC_PATHS) ---
INC_DIRS := \
    $(BLUEDROID_DIR)/btm/aic/include \
    $(BLUEDROID_DIR)/btm/esp/include \
    $(BLUEDROID_DIR)/btm/esp/api/include/api \
    $(BLUEDROID_DIR)/idf_common/include \
    $(BLUEDROID_DIR)/idf_common/osi/include \
    $(BLUEDROID_DIR)/idf_common/hci_log/include \
    $(BLUEDROID_DIR)/idf_common/api/include/api \
    $(BLUEDROID_DIR)/idf_common/btc/include \
    $(BLUEDROID_DIR)/idf_common/btc/profile/esp/include \
    $(BLUEDROID_DIR)/idf_common/btc/profile/esp/blufi/include \
    $(BLUEDROID_DIR)/hci/include \
    $(BLUEDROID_DIR)/common/include \
    $(BLUEDROID_DIR)/stack/include \
    $(BLUEDROID_DIR)/stack/l2cap/include \
    $(BLUEDROID_DIR)/stack/btm/include \
    $(BLUEDROID_DIR)/stack/gatt/include \
    $(BLUEDROID_DIR)/stack/gap/include \
    $(BLUEDROID_DIR)/stack/sdp/include \
    $(BLUEDROID_DIR)/stack/smp/include \
    $(BLUEDROID_DIR)/stack/rfcomm/include \
    $(BLUEDROID_DIR)/device/include \
    $(BLUEDROID_DIR)/btc/include \
    $(BLUEDROID_DIR)/btc/profile/std/include \
    $(BLUEDROID_DIR)/bta/include \
    $(BLUEDROID_DIR)/bta/sys/include \
    $(BLUEDROID_DIR)/bta/dm/include \
    $(BLUEDROID_DIR)/bta/gatt/include \
    $(BLUEDROID_DIR)/bta/sdp/include \
    $(BLUEDROID_DIR)/bta/jv/include \
    $(BLUEDROID_DIR)/bta/hh/include \
    $(TOPDIR)/port/inc \
    $(TOPDIR)/platform/bt \
    $(TOPDIR)/host/driver/utils/inc \
    $(TOPDIR)/host/driver/drv_api/inc \
    $(TOPDIR)/lib/include/utils/inc \
    $(TOPDIR)/lib/include/drv_api/inc
# 说明: host/driver/* 供驱动源码树使用; lib/include/* 是 release/diff 包形态下的公开头镜像,
#       两条都保留使本 Makefile 在源码树与发布包内均可编译 (同 STACK/nimble/Makefile)。
# btm/aic/include 与 btm/esp/include 必须排在 -I 最前: 前者提供 AIC 的 osi/ 契约头,
# 后者提供平台无关的 freertos/ 与 esp_* shim (idf_common/osi/include 下同名头会拉入
# ESP FreeRTOS)。esp/include/sys/*.h 仅保留 queue.h, 不得遮蔽工具链 newlib
# (sys/lock.h、sys/errno.h、sys/fcntl.h 已删除, 否则 _LOCK_RECURSIVE_T/errno 未定义)。
CFLAGS_INC := $(addprefix -I,$(INC_DIRS))

# --- 编译选项 (对齐 STACK/nimble/Makefile: gnu99 + 宽松 warning) ---
CFLAGS += $(CFLAGS_ARCH) -fsigned-char
CFLAGS += -std=gnu99
CFLAGS += -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable
CFLAGS += -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast
CFLAGS += -Wno-incompatible-pointer-types
CFLAGS += -Wno-address-of-packed-member -Wno-unused-label -Wno-type-limits
CFLAGS += -Wno-overflow -Wno-format-security -Wno-switch
CFLAGS += -Wno-misleading-indentation -Wno-implicit-function-declaration
CFLAGS += -Wno-maybe-uninitialized
# 栈要求的 ESP 兼容打桩 (对齐 CMakeLists.txt 的 --preinclude 做法)
CFLAGS += -include $(BLUEDROID_DIR)/btm/esp/include/bluedroid_compat.h
CFLAGS += $(CFLAGS_INC)

# 保持目录结构避免同名 .c 冲突
OBJS := $(patsubst $(BLUEDROID_DIR)/%,$(BUILD_DIR)/%.o,$(BLUEDROID_SRC))
DEPS := $(OBJS:.o=.d)

# ============================================================================
# 规则
# ============================================================================
.PHONY: all clean info

all: $(TARGET)

$(TARGET): $(OBJS) | $(BUILD_DIR)
	$(AR) $(ARFLAGS) $@ $^
	@echo "=== Build complete: $(TARGET) ==="
	@echo "    BlueDroid objects: $(words $(OBJS))"

$(BUILD_DIR)/%.c.o: $(BLUEDROID_DIR)/%.c
	@$(call MKDIR,$(dir $@))
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR):
	@$(call MKDIR,$@)

clean:
	$(RM_RF) $(BUILD_DIR)

info:
	@echo "CC                 = $(CC)"
	@echo "AR                 = $(AR)"
	@echo "TARGET             = $(TARGET)"
	@echo "AIC_BUS_TYPE       = $(AIC_BUS_TYPE)"
	@echo "BlueDroid sources  = $(words $(OBJS))"
	@echo "Include dirs       = $(words $(INC_DIRS))"

-include $(DEPS)
