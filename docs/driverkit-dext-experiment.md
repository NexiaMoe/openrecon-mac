# DriverKit Dext Experiment

Branch: `driverkit-dext-experiment`

## Goal

Explore whether a DriverKit system extension can match the Turtle Beach Recon
Controller Wired Xbox (`10f5:7008`) directly and eventually expose it as a
native macOS game controller without the CoreHID virtual-device bridge.

This branch is experimental. `main` remains the Phase 1 user-space CoreHID
bridge.

## Current Provisioning Profile

Local profile: `recondext.provisionprofile`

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
RECON_DRIVER_APP_PROFILE="recon-driver-app.provisionprofile" \
make sign-dext
build/driverkit/ReconDriverApp.app/Contents/MacOS/ReconDriverApp
systemextensionsctl list
log stream --predicate 'eventMessage CONTAINS "OpenRecon" OR process CONTAINS "recon"'
```

Expected early success:

- The host app builds.
- The `.dext` is signed with `com.openrecon.recon-driver.dext`.
- macOS prompts for or registers the system extension.
- Logs show the driver starting against `10f5:7008`.

## Current Local Blocker

The `.dext` profile `recondext.provisionprofile` is valid for:

- `Q6QPTTVS3D.com.openrecon.recon-driver.dext`

The host app also needs a separate macOS development provisioning profile for:

- `com.openrecon.recon-driver-app`

That App ID must include:

- `com.apple.developer.system-extension.install`

Without that host-app profile, launching `ReconDriverApp` is killed by AMFI with:

```text
No matching profile found
Code has restricted entitlements, but the validation of its code signature failed
```
