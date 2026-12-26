
# telephone 组件
list(APPEND MM_TRANSLATE_SRC_FILES
    c_mm_translate.c
)
add_library(mm_translate STATIC ${MM_TRANSLATE_SRC_FILES})
target_include_directories(mm_translate PRIVATE
    ./
)
target_link_libraries(mm_translate PRIVATE
    mm_cmd
)
