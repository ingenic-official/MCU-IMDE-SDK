app_partition_register(data res/micropython micropython REQUIRED)

app_partition_register(data
    "${SDK_ROOT}/components/micropython/micropython/extmod/asyncio"
    micropython/asyncio REQUIRED)

app_partition_register(data res/dynamic micropython/dynamic REQUIRED)

# Keep firmware and external scripts ready for the same normal build.
add_custom_target(micropython_data_image ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/artifacts"
    COMMAND "${Python3_EXECUTABLE}" -B "${SDK_ROOT}/tools/imde/imde.py"
        fs build --type yaffs2 --source "${APP_DATA_IMAGE_DIR}"
        --output "${CMAKE_BINARY_DIR}/artifacts/data.yaffs2"
        --page-size 2048 --force
    BYPRODUCTS "${CMAKE_BINARY_DIR}/artifacts/data.yaffs2"
    COMMENT "Packing MicroPython scripts into data.yaffs2"
    VERBATIM)
add_dependencies(micropython_data_image data_image)
