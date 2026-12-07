# Host build of the SPL boot head configuration tool.
#
# This is a host utility used by the secure image packaging step, not part of
# the cross-compiled firmware.

CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Wno-unused-parameter
TARGET := spl_head_config

all: $(TARGET)

$(TARGET): spl_head_config.c spl_head_config.h
	$(CC) $(CFLAGS) -o $@ spl_head_config.c

clean:
	rm -f $(TARGET)

.PHONY: all clean
