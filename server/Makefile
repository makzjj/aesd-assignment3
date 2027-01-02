# Native build:  make
# Cross-compile: make CROSS_COMPILE=aarch64-none-linux-gnu-

ifeq ($(origin CC),default)
CC := $(CROSS_COMPILE)gcc
endif
CFLAGS ?= -g -Wall -Werror
TARGET := aesdsocket

.PHONY: all default clean

all: $(TARGET)

default: all

$(TARGET): $(TARGET).c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

clean:
	rm -f $(TARGET) *.o
