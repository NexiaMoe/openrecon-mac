#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

APP_DIR="${RECON_DRIVER_APP_DIR:-build/driverkit/ReconDriverApp.app}"
DIST_DIR="${RECON_RELEASE_DIR:-build/release}"
PRODUCT_NAME="${RECON_RELEASE_PRODUCT_NAME:-OpenRecon}"
NOTARY_TIMEOUT="${RECON_NOTARY_TIMEOUT:-30m}"
DEXT_ID="com.openrecon.recon-driver.dext"
DEXT_DIR="$APP_DIR/Contents/Library/SystemExtensions/$DEXT_ID"

if [ ! -d "$APP_DIR" ]; then
  echo "Release app not found: $APP_DIR" >&2
  echo "Build and sign it first, for example: make dext && make sign-dext-release" >&2
  exit 2
fi

if [ ! -d "$DEXT_DIR" ]; then
  echo "DriverKit extension not found: $DEXT_DIR" >&2
  exit 2
fi

app_version="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP_DIR/Contents/Info.plist")"
app_build="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$APP_DIR/Contents/Info.plist")"
dext_build="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$DEXT_DIR/Contents/Info.plist")"
release_version="${RECON_RELEASE_VERSION:-$app_version-$app_build-dext$dext_build}"

mkdir -p "$DIST_DIR"

upload_zip="$DIST_DIR/$PRODUCT_NAME-$release_version-notary-upload.zip"
developer_id_zip="$DIST_DIR/$PRODUCT_NAME-$release_version-developer-id.zip"
notarized_zip="$DIST_DIR/$PRODUCT_NAME-$release_version-macos-notarized.zip"

codesign --verify --verbose=4 "$DEXT_DIR"
codesign --verify --verbose=4 "$APP_DIR"

rm -f "$upload_zip" "$developer_id_zip" "$notarized_zip"

ditto -c -k --keepParent "$APP_DIR" "$upload_zip"
ditto -c -k --keepParent "$APP_DIR" "$developer_id_zip"

echo "Created Developer ID package:"
echo "$developer_id_zip"
echo
echo "Created notarization upload package:"
echo "$upload_zip"

notarized=0

if [ "${RECON_NOTARY_PROFILE:-}" != "" ]; then
  xcrun notarytool submit "$upload_zip" \
    --keychain-profile "$RECON_NOTARY_PROFILE" \
    --wait \
    --timeout "$NOTARY_TIMEOUT"
  notarized=1
elif [ "${RECON_NOTARY_KEY:-}" != "" ] && [ "${RECON_NOTARY_KEY_ID:-}" != "" ]; then
  if [ "${RECON_NOTARY_ISSUER:-}" != "" ]; then
    xcrun notarytool submit "$upload_zip" \
      --key "$RECON_NOTARY_KEY" \
      --key-id "$RECON_NOTARY_KEY_ID" \
      --issuer "$RECON_NOTARY_ISSUER" \
      --wait \
      --timeout "$NOTARY_TIMEOUT"
  else
    xcrun notarytool submit "$upload_zip" \
      --key "$RECON_NOTARY_KEY" \
      --key-id "$RECON_NOTARY_KEY_ID" \
      --wait \
      --timeout "$NOTARY_TIMEOUT"
  fi
  notarized=1
elif [ "${RECON_NOTARY_APPLE_ID:-}" != "" ] && [ "${RECON_NOTARY_PASSWORD:-}" != "" ] && [ "${RECON_NOTARY_TEAM_ID:-}" != "" ]; then
  xcrun notarytool submit "$upload_zip" \
    --apple-id "$RECON_NOTARY_APPLE_ID" \
    --password "$RECON_NOTARY_PASSWORD" \
    --team-id "$RECON_NOTARY_TEAM_ID" \
    --wait \
    --timeout "$NOTARY_TIMEOUT"
  notarized=1
fi

if [ "$notarized" = "0" ]; then
  echo
  echo "No notarization credentials were provided, so the app was packaged but not notarized."
  echo "Set RECON_NOTARY_PROFILE, or Apple ID/API key notarization variables, then run again."
  exit 0
fi

xcrun stapler staple "$APP_DIR"
xcrun stapler validate "$APP_DIR"
ditto -c -k --keepParent "$APP_DIR" "$notarized_zip"

echo
echo "Created notarized release package:"
echo "$notarized_zip"
