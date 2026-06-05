#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

APP_DIR="${RECON_DRIVER_APP_DIR:-build/driverkit/ReconDriverApp.app}"
DEXT_ID="com.openrecon.recon-driver.dext"
APP_ID="com.openrecon.recon-driver-app"
DEXT_DIR="$APP_DIR/Contents/Library/SystemExtensions/$DEXT_ID.dext"
DEXT_PROFILE="${RECON_DEXT_PROFILE:-recondext.provisionprofile}"
APP_PROFILE="${RECON_DRIVER_APP_PROFILE:-}"
PROFILE_PLIST="/tmp/recon_dext_profile_$$.plist"
APP_PROFILE_PLIST="/tmp/recon_driver_app_profile_$$.plist"
DEXT_ENTITLEMENTS="/tmp/recon_dext_entitlements_$$.plist"
APP_ENTITLEMENTS="/tmp/recon_driver_app_entitlements_$$.plist"

cleanup() {
  rm -f "$PROFILE_PLIST" "$APP_PROFILE_PLIST" "$DEXT_ENTITLEMENTS" "$APP_ENTITLEMENTS"
}
trap cleanup EXIT

if [ "${RECON_SIGN_IDENTITY:-}" = "" ]; then
  echo "Set RECON_SIGN_IDENTITY to your Apple Developer signing identity." >&2
  exit 2
fi

if [ ! -f "$DEXT_PROFILE" ]; then
  echo "DriverKit provisioning profile not found: $DEXT_PROFILE" >&2
  echo "Set RECON_DEXT_PROFILE=/path/to/recondext.provisionprofile" >&2
  exit 2
fi

if [ ! -d "$APP_DIR" ]; then
  sh scripts/build_dext.sh
fi

security cms -D -i "$DEXT_PROFILE" > "$PROFILE_PLIST"
TEAM_ID="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.developer.team-identifier' "$PROFILE_PLIST")"
APP_IDENTIFIER="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.application-identifier' "$PROFILE_PLIST")"
EXPECTED_IDENTIFIER="$TEAM_ID.$DEXT_ID"

if [ "$APP_IDENTIFIER" != "$EXPECTED_IDENTIFIER" ]; then
  echo "DriverKit profile app identifier '$APP_IDENTIFIER' does not match '$EXPECTED_IDENTIFIER'." >&2
  exit 3
fi

for entitlement in \
  com.apple.developer.driverkit \
  com.apple.developer.driverkit.transport.usb \
  com.apple.developer.driverkit.family.hid.device
do
  if ! /usr/libexec/PlistBuddy -c "Print :Entitlements:$entitlement" "$PROFILE_PLIST" >/dev/null 2>&1; then
    echo "DriverKit profile does not grant $entitlement." >&2
    exit 3
  fi
done

cp "$DEXT_PROFILE" "$DEXT_DIR/Contents/embedded.provisionprofile"

cat > "$DEXT_ENTITLEMENTS" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
  "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>com.apple.application-identifier</key>
  <string>$EXPECTED_IDENTIFIER</string>
  <key>com.apple.developer.team-identifier</key>
  <string>$TEAM_ID</string>
  <key>com.apple.developer.driverkit</key>
  <true/>
  <key>com.apple.developer.driverkit.family.hid.device</key>
  <true/>
  <key>com.apple.developer.driverkit.transport.usb</key>
  <array>
    <dict>
      <key>idVendor</key>
      <string>*</string>
    </dict>
  </array>
  <key>com.apple.security.get-task-allow</key>
  <true/>
</dict>
</plist>
EOF

codesign --force --sign "$RECON_SIGN_IDENTITY" --entitlements "$DEXT_ENTITLEMENTS" "$DEXT_DIR"

if [ "$APP_PROFILE" != "" ]; then
  if [ ! -f "$APP_PROFILE" ]; then
    echo "Driver host app provisioning profile not found: $APP_PROFILE" >&2
    exit 2
  fi

  security cms -D -i "$APP_PROFILE" > "$APP_PROFILE_PLIST"
  APP_TEAM_ID="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.developer.team-identifier' "$APP_PROFILE_PLIST")"
  APP_IDENTIFIER="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.application-identifier' "$APP_PROFILE_PLIST")"
  EXPECTED_APP_IDENTIFIER="$APP_TEAM_ID.$APP_ID"

  if [ "$APP_IDENTIFIER" != "$EXPECTED_APP_IDENTIFIER" ]; then
    echo "Driver host app profile app identifier '$APP_IDENTIFIER' does not match '$EXPECTED_APP_IDENTIFIER'." >&2
    exit 3
  fi

  if ! /usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.developer.system-extension.install' "$APP_PROFILE_PLIST" >/dev/null 2>&1; then
    echo "Driver host app profile does not grant com.apple.developer.system-extension.install." >&2
    exit 3
  fi

  cp "$APP_PROFILE" "$APP_DIR/Contents/embedded.provisionprofile"
  cat > "$APP_ENTITLEMENTS" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
  "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>com.apple.application-identifier</key>
  <string>$EXPECTED_APP_IDENTIFIER</string>
  <key>com.apple.developer.team-identifier</key>
  <string>$APP_TEAM_ID</string>
  <key>com.apple.developer.system-extension.install</key>
  <true/>
  <key>com.apple.security.get-task-allow</key>
  <true/>
</dict>
</plist>
EOF
  codesign --force --sign "$RECON_SIGN_IDENTITY" --entitlements "$APP_ENTITLEMENTS" "$APP_DIR"
else
  echo "No RECON_DRIVER_APP_PROFILE set; signing host app without embedded provisioning profile." >&2
  codesign --force --sign "$RECON_SIGN_IDENTITY" --entitlements ReconDriverApp.entitlements "$APP_DIR"
fi

codesign --verify --verbose=4 "$DEXT_DIR"
codesign --verify --verbose=4 "$APP_DIR"
codesign --display --entitlements :- "$DEXT_DIR"
