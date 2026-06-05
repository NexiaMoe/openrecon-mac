#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

RECON_BUNDLE_ID="${RECON_BUNDLE_ID:-com.openrecon.recon-bridge}"
RECON_PROFILE="${RECON_PROFILE:-ReconDrivers.provisionprofile}"
APP_DIR="${RECON_APP_DIR:-dist/ReconBridge.app}"
PROFILE_PLIST="/tmp/recon_profile_$$.plist"
ENTITLEMENTS_PLIST="/tmp/recon_entitlements_$$.plist"

cleanup() {
  rm -f "$PROFILE_PLIST" "$ENTITLEMENTS_PLIST"
}
trap cleanup EXIT

if [ "${RECON_SIGN_IDENTITY:-}" = "" ]; then
  echo "Set RECON_SIGN_IDENTITY to your Apple Developer signing identity." >&2
  echo "Example: export RECON_SIGN_IDENTITY='Apple Development: Example Developer (ABCDE12345)'" >&2
  exit 2
fi

if [ ! -f "$RECON_PROFILE" ]; then
  echo "Provisioning profile not found: $RECON_PROFILE" >&2
  echo "Set RECON_PROFILE=/path/to/profile.provisionprofile" >&2
  exit 2
fi

security cms -D -i "$RECON_PROFILE" > "$PROFILE_PLIST"

TEAM_ID="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.developer.team-identifier' "$PROFILE_PLIST")"
APP_IDENTIFIER="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.application-identifier' "$PROFILE_PLIST")"
EXPECTED_IDENTIFIER="$TEAM_ID.$RECON_BUNDLE_ID"

if ! /usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.developer.hid.virtual.device' "$PROFILE_PLIST" >/dev/null 2>&1; then
  echo "Provisioning profile '$RECON_PROFILE' does not grant com.apple.developer.hid.virtual.device." >&2
  echo "Current profile application identifier: $APP_IDENTIFIER" >&2
  echo "Create an explicit macOS App Development profile for $RECON_BUNDLE_ID after Apple grants the virtual HID entitlement." >&2
  exit 3
fi

case "$APP_IDENTIFIER" in
  "$EXPECTED_IDENTIFIER"|"$TEAM_ID.*") ;;
  *)
    echo "Provisioning profile app identifier '$APP_IDENTIFIER' does not match '$EXPECTED_IDENTIFIER'." >&2
    echo "Set RECON_BUNDLE_ID to the profile's bundle id or create a matching profile." >&2
    exit 3
    ;;
esac

sh scripts/build_app.sh
cp "$RECON_PROFILE" "$APP_DIR/Contents/embedded.provisionprofile"

cat > "$ENTITLEMENTS_PLIST" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
  "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>com.apple.application-identifier</key>
  <string>$EXPECTED_IDENTIFIER</string>
  <key>com.apple.developer.team-identifier</key>
  <string>$TEAM_ID</string>
  <key>com.apple.developer.hid.virtual.device</key>
  <true/>
</dict>
</plist>
EOF

codesign --force --sign "$RECON_SIGN_IDENTITY" --entitlements "$ENTITLEMENTS_PLIST" "$APP_DIR/Contents/MacOS/recon_bridge"
codesign --force --sign "$RECON_SIGN_IDENTITY" --entitlements "$ENTITLEMENTS_PLIST" "$APP_DIR"
codesign --verify --verbose=4 "$APP_DIR"
codesign --display --entitlements :- "$APP_DIR"
