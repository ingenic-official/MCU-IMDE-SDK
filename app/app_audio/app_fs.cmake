# Register res/ for staging under /audio in the flash filesystem image.
# At runtime the application loads these resources from /fs/audio.
app_partition_register(fs res audio)
