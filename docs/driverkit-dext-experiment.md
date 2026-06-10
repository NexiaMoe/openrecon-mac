# DriverKit Dext Experiment

Branch: `driverkit-dext-experiment`

## Goal

Explore whether a DriverKit system extension can match the Turtle Beach Recon
Controller Wired Xbox (`10f5:7008`) directly and eventually expose it as a
native macOS game controller without the CoreHID virtual-device bridge.

This branch is experimental. `main` remains the Phase 1 user-space CoreHID
bridge.

## Current Provisioning Profiles

Local DriverKit extension profile: `recondext.provisionprofile`

Decoded profile summary:

- Name: `recondext`
- Team ID: `Q6QPTTVS3D`
- App identifier: `Q6QPTTVS3D.com.openrecon.recon-driver.dext`
- Bundle ID: `com.openrecon.recon-driver.dext`
- Platform: macOS/iOS profile entries, used here for macOS development only

Profile entitlements include:

- `com.apple.developer.driverkit`
- `com.apple.developer.driverkit.transport.usb`
- `com.apple.developer.driverkit.family.hid.device`
- `com.apple.developer.driverkit.family.audio`
- `com.apple.developer.driverkit.allow-any-userclient-access`
- `com.apple.security.get-task-allow`

Local host app profile: `recondriverapp.provisionprofile`

Decoded profile summary:

- Name: `recondriverapp`
- Team ID: `Q6QPTTVS3D`
- App identifier: `Q6QPTTVS3D.com.openrecon.recon-driver-app`
- Bundle ID: `com.openrecon.recon-driver-app`

Profile entitlements include:

- `com.apple.developer.system-extension.install`
- `com.apple.security.get-task-allow`

Developer ID driver profile: `OpenRecondriver.provisionprofile`

Decoded profile summary:

- Name: `OpenRecon-driver`
- Team ID: `Q6QPTTVS3D`
- App identifier: `Q6QPTTVS3D.com.openrecon.recon-driver.dext`
- Bundle ID: `com.openrecon.recon-driver.dext`
- USB transport scope: `idVendor = 4341`, `idProduct = 28680`

Profile entitlements include:

- `com.apple.developer.driverkit`
- `com.apple.developer.driverkit.transport.usb`
- `com.apple.developer.driverkit.transport.hid`
- `com.apple.developer.driverkit.family.hid.device`
- `com.apple.developer.driverkit.family.hid.eventservice`
- `com.apple.developer.driverkit.family.audio`
- `com.apple.developer.system-extension.install`

Developer ID host app profile: `OpenRecondriverapp.provisionprofile`

Decoded profile summary:

- Name: `OpenRecon-driver-app`
- Team ID: `Q6QPTTVS3D`
- App identifier: `Q6QPTTVS3D.com.openrecon.recon-driver-app`
- Bundle ID: `com.openrecon.recon-driver-app`

Profile entitlements include:

- `com.apple.developer.system-extension.install`

The separate `com.apple.developer.hid.virtual.device` entitlement request was
rejected as a duplicate request and is not part of this release path.

## First Experiment Scope

Use only the DriverKit entitlements needed to prove USB matching:

- DriverKit base entitlement
- DriverKit USB transport entitlement
- DriverKit HID device family entitlement only if required to publish HID state

The first milestone is not a full replacement driver. It should only answer:

1. Can macOS install and activate a development `.dext` signed with this profile?
2. Can the `.dext` match the controller by `idVendor = 0x10f5` and `idProduct = 0x7008`?
3. Can it start, log lifecycle events, and see the USB interface layout?

## Deferred Scope

Do not implement these in the first `.dext` slice:

- Audio/chat support for the 3.5mm jack
- Volume/chat buttons
- Rear buttons
- Steam/macOS Game Controllers integration
- Production distribution/notarization
- Any user-client API unless a host app becomes necessary for activation or debugging

## Expected Architecture

The DriverKit path will likely need two bundles:

- Host app: installs and activates the system extension.
- DriverKit extension: matches the USB controller and owns the low-level device path.

Suggested bundle IDs:

- Host app: `com.openrecon.recon-driver-app`
- DriverKit extension: `com.openrecon.recon-driver.dext`

The existing CoreHID bridge bundle ID remains separate:

- CoreHID bridge app: `com.openrecon.recon-bridge`

## Risks And Unknowns

- DriverKit project scaffolding may require Xcode project support instead of SwiftPM-only layout.
- Publishing a gamepad from DriverKit may require a different HID/EventService model than the CoreHID virtual-device descriptor.
- The current profile includes broad entitlements. The implementation should still start with the minimum entitlement set in code and entitlements files.
- Audio support is likely a separate DriverKit family and should be treated as a later phase.

## Initial Verification Commands

After scaffolding:

```sh
make dext
RECON_SIGN_IDENTITY="Apple Development: Aji Priyo Wibowo (F4G8L86C4P)" \
RECON_DEXT_PROFILE="recondext.provisionprofile" \
RECON_DRIVER_APP_PROFILE="recondriverapp.provisionprofile" \
make sign-dext
sudo rm -rf /Applications/ReconDriverApp.app
sudo cp -R build/driverkit/ReconDriverApp.app /Applications/ReconDriverApp.app
/Applications/ReconDriverApp.app/Contents/MacOS/ReconDriverApp
systemextensionsctl list
log stream --predicate 'eventMessage CONTAINS "OpenRecon" OR process CONTAINS "recon"'
```

Developer ID release-candidate signing:

```sh
make dext
RECON_SIGN_IDENTITY="Developer ID Application: Aji Priyo Wibowo (Q6QPTTVS3D)" \
RECON_DEXT_PROFILE="OpenRecondriver.provisionprofile" \
RECON_DRIVER_APP_PROFILE="OpenRecondriverapp.provisionprofile" \
make sign-dext-release
codesign --verify --verbose=4 build/driverkit/ReconDriverApp.app
codesign --display --entitlements :- build/driverkit/ReconDriverApp.app/Contents/Library/SystemExtensions/com.openrecon.recon-driver.dext
```

Release packaging without notarization credentials:

```sh
make package-release
```

This creates a Developer ID-signed zip and a notary upload zip under
`build/release`.

Notarized release packaging:

```sh
xcrun notarytool store-credentials openrecon-notary \
  --apple-id "you@example.com" \
  --team-id "Q6QPTTVS3D" \
  --password "app-specific-password"
RECON_NOTARY_PROFILE="openrecon-notary" make package-release
```

The package script submits the notary upload zip with `notarytool --wait`,
staples the accepted ticket to `ReconDriverApp.app`, validates the stapled app,
and creates `build/release/OpenRecon-<version>-macos-notarized.zip`.

Expected early success:

- The host app builds.
- The `.dext` is signed with `com.openrecon.recon-driver.dext`.
- macOS prompts for or registers the system extension.
- Logs show the driver starting against `10f5:7008`.

## Current Result

With the two provisioning profiles above, the host app can activate the
DriverKit extension from `/Applications`.

Verified activation state:

- `systemextensionsctl list` reports
  `Q6QPTTVS3D com.openrecon.recon-driver.dext (0.1.0/1) ReconDriver [activated enabled]`.
- Unified logs show `OpenRecon DriverKit: Start provider=... result=0x0`.
- DriverKit logs show the service starting against
  `Turtle Beach Recon Controller`.

This proves the `.dext` can be installed, activated, and matched to the
controller by USB vendor/product ID. It does not yet read controller packets,
publish a replacement HID gamepad, or integrate with Steam/macOS Game
Controllers.

The current experimental code also includes a shared USB configuration
descriptor scanner. On `Start`, the `.dext` copies configuration descriptor 0,
scans interface and endpoint descriptors, and logs the selected interface plus
input/output endpoint details. The scanner is unit-tested with single-interface,
multi-interface, and malformed descriptor fixtures.

If repeated same-session upgrades fail with `OSSystemExtensionErrorDomain
Code=4`, check `systemextensionsctl list`. `sysextd` may reject another upgrade
while an older OpenRecon entry remains `terminating_for_upgrade_via_delegate`.
Unplugging/replugging the controller or rebooting should let macOS tear down the
old service and start the newest registered `.dext`.

## Next DriverKit Work

The current DriverKit slice opens the selected USB interface, copies the
interrupt input/output pipes, sends the Xbox-style init packet, reads raw input
packets, decodes controller state through `ReconCore`, and publishes an
Xbox-compatible HID device.

Verified local HID identity:

- Virtual HID VID/PID: `045e:0b12`
- Manufacturer: `Microsoft`
- Product: `Controller`
- Transport: `USB`
- `MaxInputReportSize = 19`
- `MaxOutputReportSize = 13`

Bundle version `43` fixed an output-buffer start regression from version `42`.
The driver now validates the full 64-byte output buffer before shortening it for
the 5-byte Xbox init packet. This keeps the controller LED/init path working and
leaves enough buffer capacity for 13-byte rumble packets.

Rumble is implemented through DriverKit `setReport` for HID output report ID
`1`. The driver accepts the 12-byte HID payload, converts it to the 13-byte
Xbox USB rumble packet, and writes it to the controller output pipe.

Manual rumble verification:

```sh
make hid-rumble-test
```

Expected output:

```text
rumble on ret=0x0
rumble off ret=0x0
```

Expected driver logs:

```text
OpenRecon DriverKit: setReport type=1 id=0x01 ...
OpenRecon DriverKit: rumble write ret=0x0 transferred=13
```

Steam currently detects the controller and input works, but Steam's rumble test
does not send a rumble `setReport` to the OpenRecon HID device. IORegistry shows
Apple's `AppleGCSyntheticDevice` for the game-controller layer has
`MaxOutputReportSize = 0`, while the raw OpenRecon HID device has
`MaxOutputReportSize = 13`. The next useful investigation is how to make the
GameController synthetic layer expose output/rumble, or whether Steam must be
made to target the raw HID service instead of the synthetic service.
