#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

if [ "${RECON_SIGN_IDENTITY:-}" = "" ]; then
  echo "Set RECON_SIGN_IDENTITY to your Apple Developer signing identity." >&2
  echo "Example: export RECON_SIGN_IDENTITY='Apple Development: Example Developer (ABCDE12345)'" >&2
  exit 2
fi

swift build
BIN="$(swift build --show-bin-path)/recon_bridge"
codesign --force --sign "$RECON_SIGN_IDENTITY" --entitlements ReconBridge.entitlements "$BIN"
codesign --display --entitlements :- "$BIN"
