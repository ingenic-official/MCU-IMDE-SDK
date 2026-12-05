# Sample audio shipped with the BT app; staged into the data partition at
# /data/bt_audio, which the app's library scan picks up automatically.
app_partition_register(data res bt_audio REQUIRED)
