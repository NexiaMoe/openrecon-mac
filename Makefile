CC ?= cc
CFLAGS ?= -Wall -Wextra -Werror -std=c11
LIBUSB_CFLAGS := $(shell pkg-config --cflags libusb-1.0)
LIBUSB_LIBS := $(shell pkg-config --libs libusb-1.0)

.PHONY: all test clean bridge sign-bridge

all: usb_probe

usb_probe: usb_probe.c
	$(CC) $(LIBUSB_CFLAGS) $(CFLAGS) -o $@ $< $(LIBUSB_LIBS)

test:
	sh tests/run_probe_self_test.sh
	sh tests/run_core_tests.sh

clean:
	rm -f usb_probe

bridge:
	swift build

sign-bridge:
	sh scripts/sign_bridge.sh
