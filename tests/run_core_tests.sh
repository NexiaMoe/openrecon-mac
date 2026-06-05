#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

cc $(pkg-config --cflags libusb-1.0) -Wall -Wextra -Werror -std=c11 \
  -ISources/ReconCore/include \
  -o /tmp/recon_core_tests \
  tests/test_recon_core.c \
  Sources/ReconCore/recon_buttons.c \
  Sources/ReconCore/recon_decoder.c \
  Sources/ReconCore/recon_hid_report.c \
  Sources/ReconCore/recon_usb_descriptors.c \
  Sources/ReconCore/recon_usb.c \
  $(pkg-config --libs libusb-1.0)

/tmp/recon_core_tests

cc $(pkg-config --cflags libusb-1.0) -Wall -Wextra -Werror -std=c11 \
  -DRECON_HID_XBOX_COMPAT=1 \
  -ISources/ReconCore/include \
  -o /tmp/recon_core_xbox_compat_tests \
  tests/test_recon_core.c \
  Sources/ReconCore/recon_buttons.c \
  Sources/ReconCore/recon_decoder.c \
  Sources/ReconCore/recon_hid_report.c \
  Sources/ReconCore/recon_usb_descriptors.c \
  Sources/ReconCore/recon_usb.c \
  $(pkg-config --libs libusb-1.0)

/tmp/recon_core_xbox_compat_tests
