#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

cc -Wall -Wextra -Werror -std=c11 \
  -ISources/ReconCore/include \
  -o /tmp/recon_core_tests \
  tests/test_recon_core.c \
  Sources/ReconCore/recon_decoder.c \
  Sources/ReconCore/recon_hid_report.c

/tmp/recon_core_tests
