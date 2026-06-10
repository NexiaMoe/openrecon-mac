#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

plist=Resources/ReconDriverInfo.plist
iig=DriverKit/ReconDriver/ReconDriver.iig

version="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$plist")"
match_category="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconDriver:IOMatchCategory' "$plist" 2>/dev/null || true)"
io_class="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconDriver:IOClass' "$plist")"
provider_class="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconDriver:IOProviderClass' "$plist")"
kernel_bundle="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconDriver:CFBundleIdentifierKernel' "$plist" 2>/dev/null || true)"
merge_bundle="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconGameControllerPropertyMerge:CFBundleIdentifier' "$plist")"
merge_class="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconGameControllerPropertyMerge:IOClass' "$plist")"
merge_provider="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconGameControllerPropertyMerge:IOProviderClass' "$plist")"
merge_support="$(/usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconGameControllerPropertyMerge:IOProviderMergeProperties:HIDServiceSupport' "$plist")"

if /usr/libexec/PlistBuddy -c 'Print :IOKitPersonalities:ReconGameControllerIOService' "$plist" >/dev/null 2>&1; then
  echo "ReconGameControllerIOService should not be present; it suppresses AppleUserHIDEventService" >&2
  exit 1
fi

test "$version" = "43"
test "$match_category" = ""
test "$io_class" = "AppleUserHIDDevice"
test "$provider_class" = "IOUSBHostDevice"
test "$kernel_bundle" = "com.apple.iokit.IOHIDFamily"
test "$merge_bundle" = "com.apple.iokit.IOHIDFamily"
test "$merge_class" = "IOHIDProviderPropertyMerger"
test "$merge_provider" = "IOHIDDevice"
test "$merge_support" = "true"

rg -q '#include <HIDDriverKit/IOUserHIDDevice\.iig>' "$iig"
rg -q 'class ReconDriver: public IOUserHIDDevice' "$iig"

rg -q 'RegisterService\(\)' DriverKit/ReconDriver/ReconDriver.cpp
rg -q 'RECON_HID_VENDOR_ID' DriverKit/ReconDriver/ReconDriver.cpp
rg -q 'RECON_HID_MANUFACTURER' DriverKit/ReconDriver/ReconDriver.cpp
rg -F -q '3 * RECON_INPUT_BUFFER_SIZE' DriverKit/ReconDriver/ReconDriver.cpp
rg -F -q 'RECON_OUTPUT_BUFFER_SIZE' DriverKit/ReconDriver/ReconDriver.cpp
rg -F -q '%{public}s len=%u bytes=%{public}s' DriverKit/ReconDriver/ReconDriver.cpp
rg -q 'RECON_DRIVER_CFLAGS' scripts/build_dext.sh
rg -q 'RECON_DRIVER_CXXFLAGS' scripts/build_dext.sh
rg -q 'SystemExtensions/\$DEXT_ID"' scripts/build_dext.sh
rg -q 'SystemExtensions/\$DEXT_ID"' scripts/sign_dext.sh
rg -q 'RECON_SIGN_MODE' scripts/sign_dext.sh
rg -q 'OpenRecondriver\.provisionprofile' scripts/sign_dext.sh
rg -q 'OpenRecondriverapp\.provisionprofile' scripts/sign_dext.sh
rg -q 'openssl cms -inform DER -verify -noverify' scripts/sign_dext.sh
rg -q "Print :Entitlements" scripts/sign_dext.sh
rg -q 'APP_CODESIGN_FLAGS="--timestamp --options runtime"' scripts/sign_dext.sh
rg -q 'codesign --display --entitlements :- "\$APP_DIR"' scripts/sign_dext.sh
rg -q 'RECON_NOTARY_PROFILE' scripts/package_release.sh
rg -q 'xcrun notarytool submit' scripts/package_release.sh
rg -q 'Print :status' scripts/package_release.sh
rg -q 'Notary status: \$status' scripts/package_release.sh
rg -q 'status" != "Accepted"' scripts/package_release.sh
rg -q 'xcrun stapler staple "\$APP_DIR"' scripts/package_release.sh
rg -q 'ditto -c -k --norsrc --keepParent "\$APP_DIR"' scripts/package_release.sh
rg -q 'SetStringProperty\(description, "ProductCategory", "HID"\)' DriverKit/ReconDriver/ReconDriver.cpp
rg -q 'RECON_ENABLE_GUIDE_REPORT' DriverKit/ReconDriver/ReconDriver.cpp

output_address_line="$(rg -n 'GetBufferBytes\(driver->outputBuffer, RECON_OUTPUT_BUFFER_SIZE' DriverKit/ReconDriver/ReconDriver.cpp | cut -d: -f1)"
init_length_line="$(rg -n 'outputBuffer->SetLength\(sizeof\(kReconXboxInitPacket\)\)' DriverKit/ReconDriver/ReconDriver.cpp | cut -d: -f1)"
test "$output_address_line" -lt "$init_length_line"

echo "dext config tests passed"
