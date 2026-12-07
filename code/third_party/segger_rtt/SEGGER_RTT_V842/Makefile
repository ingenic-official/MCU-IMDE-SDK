
####################################
# CC CPP AR
# CFLAGS INCLUDES
# come from top of Makefile in Kiva
###################################

CROSS_COMPILE :=riscv32-unknown-elf-
CC :=$(CROSS_COMPILE)gcc
CPP :=$(CROSS_COMPILE)g++
STRIP :=$(CROSS_COMPILE)strip
AR :=$(CROSS_COMPILE)ar

CFLAGS := -g -O2 -Wall -Werror -march=rv32imc -mabi=ilp32 -Wno-abi
ARFLAG := -rcs

OBJS := ./RTT/SEGGER_RTT_printf.o \
		./RTT/SEGGER_RTT.o

INCLUDE := -I./include

TARGET := libsegger_rtt.a

%.o:%.c
	$(CC) $(CFLAGS) $(INCLUDE) -o $@ -c $^

%.o:%.cpp
	$(CPP) $(CFLAGS) $(INCLUDE) $(CPPFLAGS) -o $@ -c $^

%.o:%.cc
	$(CPP) $(CFLAGS) $(INCLUDE) -lstdc++ -o $@ -c $^

$(TARGET): $(OBJS)
	$(AR) $(ARFLAG) $@ $^
	mkdir -p ./lib
	cp $(TARGET) ./lib

All: $(TARGET)

clean:
	rm -f $(TARGET) $(OBJS)
