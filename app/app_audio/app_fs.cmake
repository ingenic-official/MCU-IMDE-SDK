# Resources packaged into the flash filesystem image under /audio.
#
# config/, pcm/, pic/ and wozai.wav come from this application's res/
# directory, which the fs_image target in app/CMakeLists.txt stages. Add or
# remove files there and they are picked up by the next build (no reconfigure
# needed).
app_partition_register(fs res audio)

# The KWS model and token table ship next to the KWS component libraries, so
# stage them straight from there instead of copying them into res/. They appear
# at runtime as /fs/kws_model/{Ingenic_voice_8bit.mgk,tokens.txt}.
if(CONFIG_COMPONENT_ALGORITHM_KWS)
    app_partition_register(fs
        "${SDK_ROOT}/components/algorithm/g32s10/TNPU/kws/model"
        kws_model REQUIRED)
endif()
