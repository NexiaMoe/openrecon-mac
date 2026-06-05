#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

RECON_BUNDLE_ID="${RECON_BUNDLE_ID:-com.openrecon.recon-bridge}"
APP_DIR="${RECON_APP_DIR:-dist/ReconBridge.app}"
CONTENTS_DIR="$APP_DIR/Contents"
MACOS_DIR="$CONTENTS_DIR/MacOS"

swift build
BIN="$(swift build --show-bin-path)/recon_bridge"

rm -rf "$APP_DIR"
mkdir -p "$MACOS_DIR"
cp "$BIN" "$MACOS_DIR/recon_bridge"
sed "s/__RECON_BUNDLE_ID__/$RECON_BUNDLE_ID/g" Resources/ReconBridgeInfo.plist > "$CONTENTS_DIR/Info.plist"

echo "$APP_DIR"
