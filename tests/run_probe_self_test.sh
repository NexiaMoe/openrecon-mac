#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

cc $(pkg-config --cflags libusb-1.0) -Wall -Wextra -Werror -std=c11 \
  -o /tmp/recon_usb_probe usb_probe.c \
  $(pkg-config --libs libusb-1.0)

/tmp/recon_usb_probe --self-test
