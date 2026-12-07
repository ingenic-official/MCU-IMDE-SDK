# Resources packaged into the flash filesystem image under /status_bar.
#
# res/ is staged by the fs_image target in app/CMakeLists.txt; add or remove
# files here and they are picked up by the next build (no reconfigure needed).
#
# The function and the target live in app/CMakeLists.txt; app_status_bar only
# contributes its own entries.
app_partition_register(fs res status_bar)
