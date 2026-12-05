# IMAF middleware sources for the freertos package build.

CFLAGS += -Iapplication/com_services/imaf/common/include
CFLAGS += -Iapplication/com_services/imaf/volume/include
CFLAGS += -Iapplication/com_services/imaf/decoder/include
CFLAGS += -Iapplication/com_services/imaf/encoder/include
CFLAGS += -Iapplication/com_services/imaf/format_convert/include
CFLAGS += -Iapplication/com_services/imaf/player/include
CFLAGS += -Iapplication/com_services/imaf/player/src/core
CFLAGS += -Iapplication/com_services/imaf/cap/include
CFLAGS += -Iapplication/com_services/imaf/cap/src/backend
CFLAGS += -Ithird_party/voxa/include

src-y += common/src/im_af_stream.c
src-y += common/src/im_af_device.c
src-y += common/src/legacy/im_af_legacy_adapter.c
src-y += volume/src/im_af_volume.c

src-$(CONFIG_IMAF_FORMAT_CONVERT) += \
	format_convert/src/im_af_format_convert.c \
	format_convert/src/im_af_sample_rate.c \
	format_convert/src/im_af_sample_format.c \
	format_convert/src/im_af_channel.c

src-$(CONFIG_IMAF_DECODER) += decoder/src/im_af_decoder.c
src-$(CONFIG_IMAF_DECODER) += decoder/src/im_af_ogg_demuxer.c
src-$(CONFIG_IMAF_MP3_DECODER) += decoder/src/im_af_mp3_decoder.c
src-$(CONFIG_IMAF_OPUS_DECODER) += decoder/src/im_af_opus_decoder.c

src-$(CONFIG_IMAF_ENCODER) += encoder/src/im_af_encoder.c
src-$(CONFIG_IMAF_ENCODER) += encoder/src/im_af_ogg_muxer.c
src-$(CONFIG_IMAF_OPUS_ENCODER) += encoder/src/im_af_opus_encoder.c

ifeq ($(CONFIG_IMAF_PLAYER),y)
src-y += player/src/core/im_af_player.c
src-y += player/src/core/im_af_player_volume.c
src-y += player/src/core/im_af_player_task.c
src-y += player/src/core/im_af_player_scheduler.c
src-y += player/src/source/im_af_player_file_source.c
src-y += player/src/source/im_af_player_stream_source.c
src-y += player/src/backend/im_af_player_backend.c

src-$(CONFIG_IMAF_DECODER) += \
	player/src/decoder/im_af_player_decoder_runtime.c

src-$(CONFIG_IMAF_PLAYER_MIX) += \
	player/src/mix/im_af_player_mix_runtime.c
src-$(CONFIG_IMAF_PLAYER_MIX) += \
	player/src/mix/im_af_player_mix_alg.c
endif

ifeq ($(CONFIG_IMAF_CAP),y)
src-y += cap/src/core/im_af_cap.c
src-y += cap/src/core/im_af_cap_volume.c
src-y += cap/src/process/im_af_cap_proc.c
src-y += cap/src/backend/im_af_cap_backend.c

src-$(CONFIG_IMAF_CAP_3A) += \
	cap/src/3a/im_af_cap_3a.c
src-$(CONFIG_IMAF_CAP_3A) += \
	cap/src/3a/im_af_cap_3a_ini_cfg.c
src-$(CONFIG_IMAF_CAP_3A) += \
	cap/src/3a/im_af_cap_frame_sync.c
endif

ifeq ($(CONFIG_IMAF_EXAMPLE),y)
ifeq ($(CONFIG_IMAF_PLAYER),y)
src-y += example/im_af_example_play_file.c
src-y += example/im_af_example_play_interrupt_resume.c
src-y += example/im_af_example_play_stream.c
src-y += example/im_af_example_play_file_rate.c
src-y += example/im_af_example_play_mp3_stream.c
src-y += example/im_af_example_play_mp3_file.c
src-y += example/im_af_example_play_mix.c
src-y += example/im_af_example_play_mp3_mix.c
ifeq ($(CONFIG_IMAF_OPUS_DECODER),y)
src-y += example/im_af_example_play_opus_file.c
src-y += example/im_af_example_play_opus_stream.c
ifeq ($(CONFIG_IMAF_MP3_DECODER),y)
src-y += example/im_af_example_play_opus_mp3_interrupt.c
endif
endif
endif

ifeq ($(CONFIG_IMAF_CAP),y)
src-y += example/im_af_example_cap_without_3a.c
src-y += example/im_af_example_cap_with_3a.c
src-y += example/im_af_example_cap_record.c
ifeq ($(CONFIG_IMAF_ENCODER),y)
ifeq ($(CONFIG_IMAF_OPUS_ENCODER),y)
src-y += example/im_af_example_cap_encode_opus_file.c
endif
endif
endif

ifeq ($(CONFIG_IMAF_PLAYER),y)
ifeq ($(CONFIG_IMAF_CAP),y)
src-y += example/im_af_example_play_and_cap.c
ifeq ($(CONFIG_IMAF_CAP_3A),y)
src-y += example/im_af_example_play_cap_3a_record.c
src-y += example/im_af_example_play_cap_3a_record_stress.c
endif
endif
endif
endif
