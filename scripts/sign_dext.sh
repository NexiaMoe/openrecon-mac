#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

APP_DIR="${RECON_DRIVER_APP_DIR:-build/driverkit/ReconDriverApp.app}"
DEXT_ID="com.openrecon.recon-driver.dext"
APP_ID="com.openrecon.recon-driver-app"
DEXT_DIR="$APP_DIR/Contents/Library/SystemExtensions/$DEXT_ID"
SIGN_MODE="${RECON_SIGN_MODE:-auto}"
PROFILE_PLIST="/tmp/recon_dext_profile_$$.plist"
APP_PROFILE_PLIST="/tmp/recon_driver_app_profile_$$.plist"
DEXT_ENTITLEMENTS="/tmp/recon_dext_entitlements_$$.plist"
APP_ENTITLEMENTS="/tmp/recon_driver_app_entitlements_$$.plist"

cleanup() {
  rm -f "$PROFILE_PLIST" "$APP_PROFILE_PLIST" "$DEXT_ENTITLEMENTS" "$APP_ENTITLEMENTS"
}
trap cleanup EXIT

decode_profile() {
  profile="$1"
  output="$2"

  if security cms -D -i "$profile" > "$output" 2>/dev/null; then
    return 0
  fi

  if command -v openssl >/dev/null 2>&1 &&
     openssl cms -inform DER -verify -noverify -in "$profile" -out "$output" >/dev/null 2>&1; then
    return 0
  fi

  echo "Unable to decode provisioning profile: $profile" >&2
  exit 3
}

extract_entitlements() {
  profile_plist="$1"
  entitlements_plist="$2"

  /usr/libexec/PlistBuddy -x -c 'Print :Entitlements' "$profile_plist" > "$entitlements_plist"
}

require_entitlement() {
  profile_name="$1"
  profile_plist="$2"
  entitlement="$3"

  if ! /usr/libexec/PlistBuddy -c "Print :Entitlements:$entitlement" "$profile_plist" >/dev/null 2>&1; then
    echo "$profile_name profile does not grant $entitlement." >&2
    exit 3
  fi
}

if [ "${RECON_SIGN_IDENTITY:-}" = "" ]; then
  echo "Set RECON_SIGN_IDENTITY to your Apple Developer signing identity." >&2
  exit 2
fi

if [ "$SIGN_MODE" = "auto" ]; then
  case "$RECON_SIGN_IDENTITY" in
    "Developer ID Application:"*) SIGN_MODE="developer-id" ;;
    *) SIGN_MODE="development" ;;
  esac
fi

case "$SIGN_MODE" in
  development)
    DEXT_PROFILE="${RECON_DEXT_PROFILE:-recondext.provisionprofile}"
    APP_PROFILE="${RECON_DRIVER_APP_PROFILE:-recondriverapp.provisionprofile}"
    DEXT_CODESIGN_FLAGS=""
    APP_CODESIGN_FLAGS=""
    ;;
  developer-id)
    DEXT_PROFILE="${RECON_DEXT_PROFILE:-OpenRecondriver.provisionprofile}"
    APP_PROFILE="${RECON_DRIVER_APP_PROFILE:-OpenRecondriverapp.provisionprofile}"
    DEXT_CODESIGN_FLAGS="--timestamp"
    APP_CODESIGN_FLAGS="--timestamp --options runtime"
    ;;
  *)
    echo "Unsupported RECON_SIGN_MODE '$SIGN_MODE'; use development, developer-id, or auto." >&2
    exit 2
    ;;
esac

if [ ! -f "$DEXT_PROFILE" ]; then
  echo "DriverKit provisioning profile not found: $DEXT_PROFILE" >&2
  echo "Set RECON_DEXT_PROFILE=/path/to/profile.provisionprofile" >&2
  exit 2
fi

if [ ! -f "$APP_PROFILE" ]; then
  echo "Driver host app provisioning profile not found: $APP_PROFILE" >&2
  echo "Set RECON_DRIVER_APP_PROFILE=/path/to/profile.provisionprofile" >&2
  exit 2
fi

if [ ! -d "$APP_DIR" ]; then
  sh scripts/build_dext.sh
fi

decode_profile "$DEXT_PROFILE" "$PROFILE_PLIST"
TEAM_ID="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.developer.team-identifier' "$PROFILE_PLIST")"
DEXT_APP_IDENTIFIER="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.application-identifier' "$PROFILE_PLIST")"
EXPECTED_DEXT_IDENTIFIER="$TEAM_ID.$DEXT_ID"

if [ "$DEXT_APP_IDENTIFIER" != "$EXPECTED_DEXT_IDENTIFIER" ]; then
  echo "DriverKit profile app identifier '$DEXT_APP_IDENTIFIER' does not match '$EXPECTED_DEXT_IDENTIFIER'." >&2
  exit 3
fi

for entitlement in \
  com.apple.developer.driverkit \
  com.apple.developer.driverkit.transport.usb \
  com.apple.developer.driverkit.family.hid.device
do
  require_entitlement "DriverKit" "$PROFILE_PLIST" "$entitlement"
done

decode_profile "$APP_PROFILE" "$APP_PROFILE_PLIST"
APP_TEAM_ID="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.developer.team-identifier' "$APP_PROFILE_PLIST")"
APP_IDENTIFIER="$(/usr/libexec/PlistBuddy -c 'Print :Entitlements:com.apple.application-identifier' "$APP_PROFILE_PLIST")"
EXPECTED_APP_IDENTIFIER="$APP_TEAM_ID.$APP_ID"

if [ "$APP_IDENTIFIER" != "$EXPECTED_APP_IDENTIFIER" ]; then
  echo "Driver host app profile app identifier '$APP_IDENTIFIER' does not match '$EXPECTED_APP_IDENTIFIER'." >&2
  exit 3
fi

require_entitlement "Driver host app" "$APP_PROFILE_PLIST" "com.apple.developer.system-extension.install"

cp "$DEXT_PROFILE" "$DEXT_DIR/Contents/embedded.provisionprofile"
extract_entitlements "$PROFILE_PLIST" "$DEXT_ENTITLEMENTS"
codesign --force --sign "$RECON_SIGN_IDENTITY" $DEXT_CODESIGN_FLAGS --entitlements "$DEXT_ENTITLEMENTS" "$DEXT_DIR"

cp "$APP_PROFILE" "$APP_DIR/Contents/embedded.provisionprofile"
extract_entitlements "$APP_PROFILE_PLIST" "$APP_ENTITLEMENTS"
codesign --force --sign "$RECON_SIGN_IDENTITY" $APP_CODESIGN_FLAGS --entitlements "$APP_ENTITLEMENTS" "$APP_DIR"

codesign --verify --verbose=4 "$DEXT_DIR"
codesign --verify --verbose=4 "$APP_DIR"
codesign --display --entitlements :- "$DEXT_DIR"
codesign --display --entitlements :- "$APP_DIR"
