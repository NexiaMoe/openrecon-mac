# Turtle Beach Recon USB Probe

Diagnostic probe for `10f5:7008` Turtle Beach Recon Controller on macOS.

The controller is an Xbox One-style vendor-specific USB device, not a standard
USB HID gamepad. This probe verifies raw USB access, sends the minimal Xbox One
power-on packet, and prints decoded input packets.

## Build

```sh
make
```

## Test

```sh
make test
```

This runs the USB probe self-test and the ReconCore decoder/HID report tests.

## Virtual Gamepad Bridge

Phase 1 also builds `recon_bridge`, a user-space bridge that reads the physical
controller with libusb and publishes a CoreHID virtual gamepad.

Build the command-line executable with:

```sh
make bridge
```

Build the app bundle with:

```sh
make app
```

Sign `dist/ReconBridge.app` with an Apple Development identity and a macOS
provisioning profile:

```sh
security find-identity -v -p codesigning
export RECON_SIGN_IDENTITY="Apple Development: Your Name (TEAMID)"
export RECON_PROFILE="ReconDrivers.provisionprofile"
export RECON_BUNDLE_ID="com.openrecon.recon-bridge"
make sign-bridge
```

The signing step embeds:

```text
com.apple.developer.hid.virtual.device
```

Run the signed bridge:

```sh
dist/ReconBridge.app/Contents/MacOS/recon_bridge
```

Expected startup output after macOS accepts the entitlement:

```text
virtual gamepad active
USB controller initialized
```

Then verify that macOS sees the virtual gamepad:

```sh
hidutil list | rg -i "recon|openrecon|gamepad|10f5|7008"
ioreg -r -c IOHIDDevice -l -w0 | rg -i "recon|openrecon|10f5|7008"
```

### Provisioning Profile Requirement

`com.apple.developer.hid.virtual.device` is a restricted entitlement. A valid
Apple Development certificate can sign the binary, but macOS still requires an
eligible provisioning profile that grants this entitlement to the executable's
signing identity.

If the bridge is killed immediately, check:

```sh
log show --last 5m --style compact --predicate 'eventMessage CONTAINS "recon_bridge" OR process == "recon_bridge"'
```

Known failure when the profile is missing:

```text
No matching profile found
Code has restricted entitlements, but the validation of its code signature failed
```

The profile must be an explicit macOS development profile for the bundle id in
`RECON_BUNDLE_ID`; wildcard profiles are not enough unless they also contain the
virtual HID entitlement. Create or download a macOS development provisioning
profile for this bridge after Apple grants the virtual HID entitlement to the
developer account, then sign again with `make sign-bridge`.

## Run

Quit apps that may open controllers first, especially Steam and browsers with
gamepad support. Then run:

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

## Notes

The init packet is the generic Xbox One power-on packet from Linux `xpad`:

```text
05 20 00 01 00
```
