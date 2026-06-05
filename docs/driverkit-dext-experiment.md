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

The next useful slice is USB data-plane access after descriptor logging is
confirmed from a fresh service start:

- Open the selected USB interface in DriverKit.
- Copy the selected input/output pipes.
- Send the existing Xbox-style init packet.
- Read and log raw input packets from the interrupt IN endpoint.
- Log raw input reports in the `.dext`.
- Port the existing `ReconCore` decoder into the DriverKit path.
- Decide whether to publish gamepad state through DriverKit HID or bridge it to
  the existing CoreHID virtual gamepad until the Virtual HID entitlement is
  granted.
