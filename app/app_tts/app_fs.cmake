# UI images and algorithm models are packaged into the fs partition.
app_partition_register(fs res/pic tts/pic REQUIRED)
app_partition_register(fs "${SDK_ROOT}/components/algorithm/g32s10/TNPU/tts/model_zoo/multi_voice"
    tts/models REQUIRED)

# Sample text is packaged directly into the data partition root.
app_partition_register(data res/text . REQUIRED)
