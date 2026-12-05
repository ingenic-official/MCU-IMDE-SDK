
add_subdirectory(c_mmi)

if (EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/c_license/CMakeLists.txt)
    add_subdirectory(c_license)
endif()
