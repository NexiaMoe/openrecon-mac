# OpenRecon macOS Driver

OpenRecon is an experimental macOS driver project for the Turtle Beach Recon
Controller Wired Xbox (`10f5:7008`).

The controller is an Xbox vendor-specific USB device, not a standard USB HID
gamepad. The current DriverKit branch owns the raw USB device, sends the Xbox
power-on packet, decodes controller input, and publishes an Xbox Series-style
HID gamepad to macOS.

## Current Status

- Direct DriverKit USB matching works for `10f5:7008`.
- The controller LED turns on after the Xbox init packet is sent.
- Face buttons, sticks, triggers, bumpers, and d-pad are decoded.
- macOS Game Controllers and Steam detect the virtual HID gamepad.
- The default HID identity is Xbox Series USB-compatible:
  - Vendor ID: `0x045e`
  - Product ID: `0x0b12`
  - Manufacturer: `Microsoft`
  - Product: `Controller`
- Raw rumble output works through the OpenRecon HID output report path and is
  translated to the Recon USB output pipe.
- Steam/macOS wired Xbox rumble is not expected to work yet through the normal
  Game Controller path; the same limitation appears with a real Xbox Series
  controller over USB.

## Known macOS Limitation

On current macOS versions, a real Xbox Series controller over USB appears as
`Controller` (`045e:0b12`) and does not rumble in Steam or Apple Game
Controller Settings, while the same controller over Bluetooth can rumble.

This matches the behavior reported in SDL issue
[libsdl-org/SDL#14800](https://github.com/libsdl-org/SDL/issues/14800).
Because OpenRecon intentionally mimics the Xbox Series USB identity, normal
Steam or Apple rumble may hit the same Apple stack limitation.

OpenRecon's own manual rumble test still works because it sends the output
report through the raw OpenRecon HID path and then writes the Recon USB rumble
packet directly.

## Build

```sh
make
```

## Test

```sh
make test
```

This runs the USB probe self-test, ReconCore decoder/HID report tests, and
DriverKit configuration tests.

Manual HID rumble test:

```sh
make hid-rumble-test
```

Expected output when the OpenRecon DriverKit device is active:

```text
rumble on ret=0x0
rumble off ret=0x0
```

## DriverKit Build

Build the DriverKit app and `.dext`:

```sh
RECON_DRIVER_CFLAGS='-DRECON_HID_XBOX_COMPAT=1' \
RECON_DRIVER_CXXFLAGS='-DRECON_HID_XBOX_COMPAT=1 -DRECON_HID_VENDOR_ID=0x045e -DRECON_HID_PRODUCT_ID=0x0b12 -DRECON_HID_MANUFACTURER="Microsoft" -DRECON_HID_PRODUCT="Controller"' \
sh scripts/build_dext.sh
```

Sign it with local development profiles:

```sh
export RECON_SIGN_IDENTITY="Apple Development: Your Name (TEAMID)"
export RECON_DEXT_PROFILE="recondext.provisionprofile"
export RECON_DRIVER_APP_PROFILE="recondriverapp.provisionprofile"
sh scripts/sign_dext.sh
```

Sign it with Developer ID profiles for a release candidate:

```sh
export RECON_SIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)"
export RECON_DEXT_PROFILE="OpenRecondriver.provisionprofile"
export RECON_DRIVER_APP_PROFILE="OpenRecondriverapp.provisionprofile"
make sign-dext-release
```

The Developer ID `.dext` profile is expected to restrict USB access to the
physical Recon controller:

```text
idVendor = 4341
idProduct = 28680
```

The signing script derives codesign entitlements from the selected provisioning
profiles, so release builds do not add development-only entitlements such as
`get-task-allow` unless they are present in the profile.

Package the Developer ID-signed app:

```sh
make package-release
```

Without notarization credentials this creates:

```text
build/release/OpenRecon-<version>-developer-id.zip
build/release/OpenRecon-<version>-notary-upload.zip
```

For a full notarization run, first store credentials in Keychain:

```sh
xcrun notarytool store-credentials openrecon-notary \
  --apple-id "you@example.com" \
  --team-id "TEAMID" \
  --password "app-specific-password"
```

Then submit, wait, staple, and create the final release zip:

```sh
export RECON_NOTARY_PROFILE="openrecon-notary"
make package-release
```

Successful notarization creates:

```text
build/release/OpenRecon-<version>-macos-notarized.zip
```

Install and activate locally:

```sh
rm -rf /Applications/ReconDriverApp.app
cp -R build/driverkit/ReconDriverApp.app /Applications/ReconDriverApp.app
/Applications/ReconDriverApp.app/Contents/MacOS/ReconDriverApp activate
```

The first activation may require approval in System Settings.

## Useful Verification

Check the DriverKit extension state:

```sh
systemextensionsctl list | rg -i "openrecon|recon"
```

Check the HID identity:

```sh
ioreg -r -c IOHIDDevice -l -w0 | rg -i -C 20 "OpenRecon|Turtle|Recon|045e|0b12|Controller"
```

Check DriverKit logs:

```sh
log show --last 5m --style compact --predicate 'eventMessage CONTAINS "OpenRecon DriverKit"'
```

## USB Probe

The original diagnostic probe is still available:

```sh
./usb_probe --seconds 10
```

Expected useful output includes:

```text
xbox init write ep=0x01 len=5: ok
input seq=... buttons=[A B ] dpad=(0,0) lt=0 rt=0 lx=... ly=... rx=... ry=...
```

If `libusb device count: 0` appears inside Codex, run the binary from a normal
Terminal session. Codex's sandbox can hide USB devices from libusb.

## Earlier CoreHID Bridge

The older Phase 1 user-space bridge is still present for reference. It reads
the physical controller with libusb and publishes a CoreHID virtual gamepad.

```sh
make bridge
make app
```

Signing the bridge requires the restricted entitlement:

```text
com.apple.developer.hid.virtual.device
```

This path is not the active DriverKit experiment, but it remains useful when
testing future virtual HID-only approaches.

## Roadmap

- Keep the default path Xbox Series USB-compatible for input.
- Revisit Apple's virtual HID entitlement later if needed; it is not part of
  the current approved release-signing path.
- Keep DualShock/PlayStation-style HID identity as an optional experimental
  build flag only; it is backlog, not the default project direction.
- Treat audio, chat mix, volume controls, mode button behavior, and back buttons
  as later phases.

## Notes

The init packet is the generic Xbox One power-on packet from Linux `xpad`:

```text
05 20 00 01 00
```
