# STACK/bluedroid — consumed only when AIC_FEATURE_BLUEDROID=ON (package_include).
# Do not use an empty OBJECT target. 白名单源清单见 sources.list (CMake/Make 共用):
# btm/ (aic 适配 + esp/api) + hci/*.c + device/ + stack BLE subset + SDP +
# BTA sys/dm/gatt/sdp/jv + BTC BLE + main/. GLOB is not used.
# hid, l2cap_client, gap_conn, bta av/hf stay off the list.

set(PACKAGE_NAME softutil-bluedroid)
set(OBJ_PACKAGE_NAME ${PACKAGE_NAME}_obj)
set(PACKAGE_PATH ${CMAKE_CURRENT_SOURCE_DIR})
# 驱动根 = STACK/bluedroid 上两级; 跨模块头相对引用, 去 ${XROOT}/softutil/aic8800_driver
# 平台路径硬编码 (对齐 STACK/nimble/CMakeLists.txt 的 AIC_DRIVER_ROOT 做法)
get_filename_component(AIC_DRIVER_ROOT "${PACKAGE_PATH}/../.." ABSOLUTE)

# 源清单单一事实源: sources.list (与 STACK/bluedroid/Makefile 共用, 避免双份清单漂移)。
# 增删源文件只需改 sources.list; 此处 file(STRINGS) 在配置阶段读取。
file(STRINGS ${PACKAGE_PATH}/sources.list _BLUEDROID_SRC_REL)
set(PACKAGE_SRC_FILES "")
foreach(_src ${_BLUEDROID_SRC_REL})
    string(STRIP "${_src}" _src)
    if(_src STREQUAL "" OR _src MATCHES "^#")
        continue()
    endif()
    list(APPEND PACKAGE_SRC_FILES ${PACKAGE_PATH}/${_src})
endforeach()


set(PACKAGE_INC_PATHS
    ${PACKAGE_PATH}/btm/aic/include
    ${PACKAGE_PATH}/btm/esp/include
    ${PACKAGE_PATH}/idf_common/include
    ${PACKAGE_PATH}/idf_common/osi/include
    ${PACKAGE_PATH}/idf_common/hci_log/include
    ${PACKAGE_PATH}/hci/include
    ${PACKAGE_PATH}/common/include
    ${PACKAGE_PATH}/stack/include
    ${PACKAGE_PATH}/stack/l2cap/include
    ${PACKAGE_PATH}/stack/btm/include
    ${PACKAGE_PATH}/stack/gatt/include
    ${PACKAGE_PATH}/stack/gap/include
    ${PACKAGE_PATH}/stack/sdp/include
    ${PACKAGE_PATH}/stack/smp/include
    ${PACKAGE_PATH}/stack/rfcomm/include
    ${PACKAGE_PATH}/device/include
    ${PACKAGE_PATH}/btm/esp/api/include/api
    ${PACKAGE_PATH}/idf_common/api/include/api
    ${PACKAGE_PATH}/btc/include
    ${PACKAGE_PATH}/btc/profile/std/include
    ${PACKAGE_PATH}/idf_common/btc/include
    ${PACKAGE_PATH}/idf_common/btc/profile/esp/include
    ${PACKAGE_PATH}/idf_common/btc/profile/esp/blufi/include
    ${PACKAGE_PATH}/bta/include
    ${PACKAGE_PATH}/bta/sys/include
    ${PACKAGE_PATH}/bta/dm/include
    ${PACKAGE_PATH}/bta/gatt/include
    ${PACKAGE_PATH}/bta/sdp/include
    ${PACKAGE_PATH}/bta/jv/include
    ${PACKAGE_PATH}/bta/hh/include
    ${AIC_DRIVER_ROOT}/port/inc
    ${AIC_DRIVER_ROOT}/platform/bt
    ${AIC_DRIVER_ROOT}/host/driver/utils/inc
)

add_library(${OBJ_PACKAGE_NAME} OBJECT ${PACKAGE_SRC_FILES})
add_library(${PACKAGE_NAME} $<TARGET_OBJECTS:${OBJ_PACKAGE_NAME}>)

target_compile_options(${OBJ_PACKAGE_NAME} PRIVATE
    --c99
    --gnu
    --diag_suppress=warning
    --preinclude=${PACKAGE_PATH}/btm/esp/include/bluedroid_compat.h
)
target_include_directories(${OBJ_PACKAGE_NAME} PRIVATE ${PACKAGE_INC_PATHS})

creat_prebuild_file_pack(${PACKAGE_NAME} ${OBJ_PACKAGE_NAME})
