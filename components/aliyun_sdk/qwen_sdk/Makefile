QWEN_SDK_VERSION	:= $(shell cat version.txt | tr -d '[:space:]')
GIT_COMMIT_ID		?= $(shell git rev-parse --short HEAD 2>/dev/null)
UNIX_TIME 			?= $(shell date +%s)
TIMESTAMP			?= $(shell echo $(UNIX_TIME) | cut -c 3-8)
VALID_GOALS 		?= $(filter-out all clean,$(MAKECMDGOALS))

# 非 clean 和 all 时
ifeq (,$(filter clean all,$(MAKECMDGOALS)))
PLATFORM ?= $(word 1, $(VALID_GOALS))
PACKAGE_MODE := $(if $(word 2,$(VALID_GOALS)),$(word 2,$(VALID_GOALS)),0)
endif

# .PHONY: all clean
# all:
# 	@total_targets=$(words $(MAKECMDGOALS)); \
# 	if [ "$$total_targets" -ne 1 ]; then \
# 		echo "cmd numbers : $$total_targets, Too Many cmds"; \
# 		exit 2; \
# 	fi
# 	@success_count=0; \
# 	total_count=$(words $(PLATFORMS_ALL)); \
# 	current_count=0; \
# 	start_total_time=$$(date +%s); \
# 	echo "自动编译 toolchain 目录下的所有平台: $(PLATFORMS_ALL), Windows: $(WINDOWS_TARGETS), Mac : $(MAC_TARGETS)"; \
# 	\
# 	$(foreach plat,$(PLATFORMS_ALL), \
# 		current_count=$$((current_count + 1)); \
# 		echo "================================================="; \
# 		echo "           [$$current_count/$$total_count] 开始编译平台: $(plat)"; \
# 		start_plat_time=$$(date +%s); \
# 		if $(MAKE) $(plat); then \
# 			success_count=$$((success_count + 1)); \
# 			end_plat_time=$$(date +%s); \
# 			echo "平台 $(plat) 编译成功, 耗时: $$((end_plat_time - start_plat_time)) 秒."; \
# 		else \
# 			end_plat_time=$$(date +%s); \
# 			echo "!!!!!! 平台 $(plat) 编译失败, 耗时: $$((end_plat_time - start_plat_time)) 秒. !!!!!!"; \
# 		fi; \
# 	) \
# 	\
# 	end_total_time=$$(date +%s); \
# 	echo "================================================="; \
# 	echo "           所有平台编译完成"; \
# 	echo "编译结果: $$success_count / $$total_count 成功."; \
# 	echo "总耗时: $$((end_total_time - start_total_time)) 秒."; \
# 	echo "=================================================";
	
clean:
	$(eval PLATFORM=$(word 1, $(VALID_GOALS)))
	@if [ -z "$(PLATFORM)" ]; then \
		echo "清理所有构建文件..."; \
		find $(CURDIR) -maxdepth 1 -type d -name 'build*' -print -exec rm -r {} +; \
		find $(CURDIR) -maxdepth 1 -type f -name 'qwen_sdk_*.tar.gz' -print -exec rm {} +; \
	fi
	$(eval BUILD_DIR="build_$(PLATFORM)")
	@if [ -d "$(BUILD_DIR)" ]; then \
		echo "Removing existing ./$(BUILD_DIR) folder..."; \
		rm -rf $(BUILD_DIR); \
	fi
	@echo "clean done!!!";

# 屏蔽core打印
.PHONY: core
core:
	@:
# 通配响应所有未被实现的规则
%:
	@:

ifneq ($(PLATFORM),)
$(PLATFORM):
# 判断是否运行在Windows系统上
ifdef OS
	$(eval CMAKE_PARAMS += -G "MinGW Makefiles")
endif
# 拉取依赖的三方库
	@if [ -d .git ]; then \
		git submodule update --init third_party/cJSON; \
		git submodule update --init third_party/tinycrypt; \
		git submodule update --init third_party/mbedtls; \
		git submodule update --init toolchain; \
	else \
		git clone https://gitee.com/a18721166848/cJSON.git third_party/cJSON 2>/dev/null; \
		git clone https://gitee.com/a18721166848/mbedtls.git third_party/mbedtls 2>/dev/null; \
		git clone https://gitee.com/a18721166848/tinycrypt.git third_party/tinycrypt 2>/dev/null; \
		echo ""; \
	fi;

	@echo "Makefile PLATFORM:[$(PLATFORM)]"
	$(eval TOOLCHAIN := $(shell find toolchain/$(PLATFORM) -type f -name "*.tar.xz" | sed 's/\.tar\.xz$$//' | xargs -n 1 basename))
ifeq ($(PLATFORM), ac7911)
	$(eval BIN_PATH=$(CURDIR)/toolchain/$(PLATFORM)/$(TOOLCHAIN)/pi32v2/bin)
else ifeq ($(PLATFORM), ac792x)
	$(eval BIN_PATH=$(CURDIR)/toolchain/$(PLATFORM)/$(TOOLCHAIN)/pi32v2/bin)
else ifeq ($(PLATFORM), jl7014)
	$(eval BIN_PATH=$(CURDIR)/toolchain/$(PLATFORM)/$(TOOLCHAIN)/pi32v2/bin)
else ifeq ($(PLATFORM), aiw626x)
else ifeq ($(PLATFORM), lm600)
	$(eval BIN_PATH=$(CURDIR)/toolchain/$(PLATFORM)/$(TOOLCHAIN)/nuclei/linux/libexec/gcc/riscv-nuclei-elf/10.2.0)
else ifeq ($(PLATFORM), av100)
	$(eval LIB_PATH=$(CURDIR)/toolchain/$(PLATFORM)/$(TOOLCHAIN)/lib64)
endif

	$(call make_action)
	$(call post_build)
endif

define make_action
# 检查build目录
	$(eval BUILD_DIR=build_$(PLATFORM))
	@if [ ! -d "$(BUILD_DIR)" ]; then \
		mkdir -p $(BUILD_DIR); \
		echo "create $(BUILD_DIR)"; \
	else \
		echo "$(BUILD_DIR) exists"; \
	fi;
# 添加编译参数
	$(eval CMAKE_PARAMS += -DPLATFORM=$(PLATFORM))
	$(eval CMAKE_PARAMS += -DQWEN_SDK_VERSION=$(QWEN_SDK_VERSION))
	$(eval CMAKE_PARAMS += -DGIT_COMMIT_ID=$(GIT_COMMIT_ID))
	$(eval CMAKE_PARAMS += -DTIMESTAMP=$(TIMESTAMP))
	$(eval CMAKE_PARAMS += -DPACKAGE_MODE=$(PACKAGE_MODE))
# 编译
	@cd $(BUILD_DIR) && \
		export PATH=$(BIN_PATH):$$PATH && \
		export LD_LIBRARY_PATH=$(LIB_PATH):$$LD_LIBRARY_PATH && \
		echo "PATH $$PATH" && \
		echo "LD_LIBRARY_PATH $$LD_LIBRARY_PATH" && \
		echo "CMAKE_PARAMS $$CMAKE_PARAMS" && \
		cmake $(CMAKE_PARAMS) .. && \
		make -j8;
# VERBOSE=1;
endef

define copy_core_headers
	echo "copy core headers"; \
	mkdir -p "$(SDK_OUT)/include"; \
	cp "core/c_license/lib_c_license.h" "$(SDK_OUT)/include/"; \
	cp "core/c_mmi/lib_c_sdk.h" "$(SDK_OUT)/include/"; \
	cp core/c_mmi/c_mmi*.h "$(SDK_OUT)/include/"; \
	mkdir -p "$(SDK_OUT)/third_party/cJSON"; \
	cp "third_party/cJSON/cJSON.h" "$(SDK_OUT)/third_party/cJSON/"; \
	mkdir -p "$(SDK_OUT)/third_party/tinycrypt"; \
	cp -r "third_party/tinycrypt/lib/include" "$(SDK_OUT)/third_party/tinycrypt/"; \
	mkdir -p "$(SDK_OUT)/include/c_utils"; \
	cp "hal/include/hal_util_mem.h" "$(SDK_OUT)/include/c_utils/"; \
	cp "hal/include/hal_util_mutex.h" "$(SDK_OUT)/include/c_utils/"; \
	cp "hal/include/hal_util_random.h" "$(SDK_OUT)/include/c_utils/"; \
	cp "hal/include/hal_util_storage.h" "$(SDK_OUT)/include/c_utils/"; \
	cp "hal/include/hal_util_time.h" "$(SDK_OUT)/include/c_utils/"; \
	cp core/c_mmi/c_utils/*.h "$(SDK_OUT)/include/c_utils/"; \
	mkdir -p "$(SDK_OUT)/include/c_agent"; \
	cp core/c_mmi/c_agent/*.h "$(SDK_OUT)/include/c_agent/"; \
	mkdir -p "$(SDK_OUT)/include/c_mmi_cmd"; \
	cp "core/c_mmi/c_mmi_cmd/c_mmi_cmd.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/c_mmi_cmd_string.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/application/c_mmi_cmd_application.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/brightness/c_mmi_cmd_brightness.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/camera/c_mmi_cmd_camera.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/device/c_mmi_cmd_device.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/multimedia/c_mmi_cmd_multimedia.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/music/c_mmi_cmd_music.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/music_radio/c_mmi_cmd_music_radio.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/navigate/c_mmi_cmd_navigate.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/recording/c_mmi_cmd_recording.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/screen/c_mmi_cmd_screen.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/telephone/c_mmi_cmd_telephone.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/voice_translate/c_mmi_cmd_voice_translate.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	cp "core/c_mmi/c_mmi_cmd/volume/c_mmi_cmd_volume.h" "$(SDK_OUT)/include/c_mmi_cmd/"; \
	mkdir -p "$(SDK_OUT)/include/c_visual"; \
	cp "core/c_mmi/c_visual/c_visual.h" "$(SDK_OUT)/include/c_visual/"
endef

# 常规编译输出sdk使用该指令
define copy_core
	echo "create dirs"; \
	mkdir -p "$(SDK_OUT)/libs"; \
	$(call copy_core_headers); \
	echo "copy libs"; \
	cp "$(BUILD_DIR)/third_party/tinycrypt/libtinycrypt.a" "$(SDK_OUT)/third_party/tinycrypt/"; \
	cp "$(BUILD_DIR)/third_party/cJSON/libcjson.a" "$(SDK_OUT)/third_party/cJSON/"; \
	for lib_path in \
		$$(find $(BUILD_DIR) -type f -name 'libqwen*.a') \
		$$(find $(BUILD_DIR) -type f -name 'libhal_dummy.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_agent.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_license.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_no_license.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_visual.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_mmi*.a'); \
	do \
		if [ -f "$$lib_path" ]; then \
			echo "→ copy: $$(basename $$lib_path)"; \
			cp "$$lib_path" "$(SDK_OUT)/libs/"; \
		fi \
	done; \
	cp "ReleaseNote.md" "$(SDK_OUT)/"; \
	echo "copy done"
endef

# 打包依赖库和应用源码
define copy_full
	echo "create dirs"; \
	mkdir -p "$(SDK_OUT)/libs"; \
	$(call copy_core_headers); \
	echo "copy source"; \
	mkdir -p "$(SDK_OUT)/application"; \
	cp application/CMakeLists.txt "$(SDK_OUT)/application"; \
	mkdir -p "$(SDK_OUT)/include/components"; \
	cp components/*/*.h "$(SDK_OUT)/include/components/"; \
	cp cmake/config.cmake "$(SDK_OUT)/cmake"; \
	mkdir -p "$(SDK_OUT)/hal"; \
	cp -r hal/include "$(SDK_OUT)/hal/"; \
	echo "copy all libs"; \
	cp "$(BUILD_DIR)/third_party/tinycrypt/libtinycrypt.a" "$(SDK_OUT)/third_party/tinycrypt/"; \
	cp "$(BUILD_DIR)/third_party/cJSON/libcjson.a" "$(SDK_OUT)/third_party/cJSON/"; \
	for lib_path in \
		$$(find $(BUILD_DIR) -type f -name 'lib*.a'); \
	do \
		if [ -f "$$lib_path" ]; then \
			echo "→ copy: $$(basename $$lib_path)"; \
			cp "$$lib_path" "$(SDK_OUT)/libs/"; \
		fi \
	done; \
	echo "copy done"
endef

# 输出测试用sdk使用该指令
define copy_test
	echo "create dirs"; \
	mkdir -p "$(SDK_OUT)/libs"; \
	echo "copy libs"; \
	for lib_path in \
		$$(find $(BUILD_DIR) -type f -name '*.a'); \
	do \
		if [ -f "$$lib_path" ]; then \
			echo "→ copy: $$(basename $$lib_path)"; \
			cp "$$lib_path" "$(SDK_OUT)/libs/"; \
		fi \
	done; \
	echo "copy others"; \
	cp "application/mac/main.c" "$(SDK_OUT)/"; \
	cp application/mac/app_sdk_test/* "$(SDK_OUT)/"; \
	cp "cmake/config_test.json" "$(SDK_OUT)/"; \
	echo "copy done"
endef

define copy_rel
	echo "copy_rel create dirs"; \
	echo "create dirs"; \
	mkdir -p "$(SDK_REL)/libs"; \
	$(call copy_core_headers); \
	echo "copy libs"; \
	cp "$(BUILD_DIR)/third_party/tinycrypt/libtinycrypt.a" "$(SDK_REL)/third_party/tinycrypt/"; \
	cp "$(BUILD_DIR)/third_party/cJSON/libcjson.a" "$(SDK_REL)/third_party/cJSON/"; \
	for lib_path in \
		$$(find $(BUILD_DIR) -type f -name 'libqwen*.a') \
		$$(find $(BUILD_DIR) -type f -name 'libhal_dummy.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_agent.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_license.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_no_license.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_visual.a') \
		$$(find $(BUILD_DIR) -type f -name 'libc_mmi*.a'); \
	do \
		if [ -f "$$lib_path" ]; then \
			echo "→ copy: $$(basename $$lib_path)"; \
			cp "$$lib_path" "$(SDK_REL)/libs/"; \
		fi \
	done; \
	cp "ReleaseNote.md" "$(SDK_REL)/"; \
	echo "copy done"
endef

define post_build
	@if [ $(PLATFORM) = mac ] && [ ! -f /tmp/device_data.bin ] && [ -f device_data.bin ]; then \
		cp device_data.bin /tmp/device_data.bin; \
	fi
	$(eval SDK_REL := $(shell pwd)/..) 
	@echo "sdk_rel [$(SDK_REL)]"

	$(eval SDK_OUT := $(BUILD_DIR)/qwen_sdk)
	@echo "sdk_out [$(SDK_OUT)]"
	@if [ -d "$(SDK_OUT)" ]; then \
		echo "Removing [$(SDK_OUT)]"; \
		rm -rf "$(SDK_OUT)"; \
	fi;

	@echo "PACKAGE_MODE [$(PACKAGE_MODE)]"
	$(eval TAR_FILE_NAME := $(if $(filter-out 0,$(PACKAGE_MODE)),\
    	qwen_sdk_$(PACKAGE_MODE)_$(PLATFORM)_v$(QWEN_SDK_VERSION)_$(GIT_COMMIT_ID)_$(TIMESTAMP).tar.gz,\
	))
	@echo "TAR_FILE_NAME [$(TAR_FILE_NAME)]"

	@if [ $(PACKAGE_MODE) = core ]; then \
		$(call copy_core); \
	elif [ $(PACKAGE_MODE) = full ]; then \
		$(call copy_full); \
	elif [ $(PACKAGE_MODE) = test ]; then \
		$(call copy_test); \
	elif [ $(PACKAGE_MODE) = rel ]; then \
		$(call copy_rel); \
	else \
		echo "No Package"; \
	fi;

	$(call package)

	@echo "postbuild done!!"
endef

define package
# 删除原打包文件
	@find $(CURDIR) -maxdepth 1 -type f -name 'qwen_sdk_*$(PLATFORM)_*.tar.gz' -print -exec rm {} +
	@if [ -d "$(BUILD_DIR)/qwen_sdk" ] && [ ! -z $(TAR_FILE_NAME) ]; then \
		tar -czf $(TAR_FILE_NAME) -C $(BUILD_DIR) qwen_sdk; \
		echo "Package $(TAR_FILE_NAME) success!!"; \
	fi;
endef
