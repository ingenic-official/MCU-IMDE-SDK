
list(APPEND WY_MUSIC_SRC_FILES
    c_wy_music.c
    c_wy_music_storage.c
    c_wy_music_ca.c
    c_wy_music_api.c
    c_wy_music_action.c
    c_wy_music_sign.c
    c_wy_music_analyze.c
    c_wy_music_songlist.c
)
add_library(wy_music STATIC ${WY_MUSIC_SRC_FILES})
target_include_directories(wy_music PRIVATE
    ./
)
target_link_libraries(wy_music PRIVATE
    mm_gen_cmd
)
