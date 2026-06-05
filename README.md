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
