# Resources packaged into the flash filesystem image under /setting, plus the
# persisted configuration staged into the /data image.
#
# res/ holds icons only; the JSON configuration lives in data/.
app_partition_register(fs res setting)
app_partition_register(data data .)
