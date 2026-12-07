# Resources packaged into the flash filesystem image under /smart_track.
#
# config/ and pic/ come from this application's res/ directory, which the
# fs_image target in app/CMakeLists.txt stages. Add or remove files there and
# they are picked up by the next build (no reconfigure needed).
#
# The function and the target live in app/CMakeLists.txt; app_smart_track only
# contributes its own entries.
#
# The detection models are not copied into res/. They ship with the algorithm
# component next to the libregister_*.a libraries built for them, so they are
# staged straight from there and stay in step with the linked libraries. They
# appear at runtime as /fs/smart_track/model/*.mgk.
app_partition_register(fs res smart_track)
app_partition_register(fs "${SDK_ROOT}/components/algorithm/g32s10/TNPU/multi_obj_det/model"
    smart_track/model REQUIRED)
