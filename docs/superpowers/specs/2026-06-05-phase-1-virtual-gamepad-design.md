# Phase 1: Virtual Gamepad Bridge Design

## Goal

Make the Turtle Beach Recon Controller Wired Xbox (`10f5:7008`) appear to macOS
and Steam as a usable game controller.

The first successful outcome is visible detection in:

- `hidutil list`
- `ioreg -r -c IOHIDDevice -l -w0`
- System Settings > Game Controllers
- Steam controller settings

## Current Evidence

The existing `usb_probe` proves the input side works:

- macOS sees the device as USB class `0xff/0x47/0xd0`, not HID.
- `libusb` can open the controller outside the Codex sandbox.
- The controller has interrupt OUT endpoint `0x01` and interrupt IN endpoint
  `0x81` on interface `0`.
- Sending Xbox One power-on packet `05 20 00 01 00` enables input reports.
- Input packets with command byte `0x20` can be decoded using Linux `xpad`
  offsets.

## Non-Goals

- Do not support the 3.5mm audio interface in this phase.
- Do not implement a DriverKit `.dext` in this phase.
- Do not solve rear button or vendor-specific control mapping in this phase.
- Do not distribute a signed/notarized release package in this phase.

## Architecture

Build a user-space bridge executable, separate from the diagnostic probe:

```text
Turtle Beach Recon USB
  -> libusb reader
  -> Xbox One packet decoder
  -> controller state model
  -> virtual HID gamepad publisher
  -> macOS GameController / Steam
```

The existing `usb_probe` remains a raw diagnostic tool. The bridge should reuse
the same USB open/init/read behavior, but output a virtual controller instead of
printing packets.

## Components

### USB Reader

Responsibilities:

- Open `idVendor=0x10f5`, `idProduct=0x7008`.
- Set configuration `1` when needed.
- Claim interface `0`.
- Send Xbox One power-on packet `05 20 00 01 00` to endpoint `0x01`.
- Read interrupt input packets from endpoint `0x81`.
- Report connection, disconnect, timeout, and open/claim errors clearly.

### Packet Decoder

Responsibilities:

- Parse only `0x20` input packets for the first bridge.
- Decode the standard Xbox control surface:
  - A, B, X, Y
  - LB, RB
  - LT, RT
  - left stick X/Y
  - right stick X/Y
  - left stick click, right stick click
  - D-pad as hat direction
  - menu/start, view/select
  - share/screenshot when visible in packet data
  - Xbox/guide when visible in packet data
- Preserve unknown packet types for optional debug logging.

### Controller State Model

Responsibilities:

- Hold the latest normalized gamepad state.
- Convert signed 16-bit stick values into HID axis ranges.
- Convert trigger values into HID trigger axis ranges.
- Convert D-pad bits into one HID hat value.
- Avoid sending duplicate reports unless useful for keepalive behavior.

### Virtual HID Publisher

Responsibilities:

- Publish one virtual HID gamepad device.
- Use a gamepad-style HID report descriptor that macOS and Steam can recognize.
- Emit reports whenever decoded controller state changes.
- Shut down cleanly when the USB controller disconnects.

The preferred output path is Apple CoreHID virtual device APIs. If entitlement
or signing blocks that path, the fallback decision is to pause implementation
and decide whether to use DriverKit HID or another virtual HID mechanism.

## HID Report Shape

The first report descriptor should expose:

- Usage Page: Generic Desktop
- Usage: Game Pad
- Buttons: enough for Xbox-style buttons, including guide/share if possible
- Axes:
  - X, Y
  - Rx, Ry
  - Z / Rz or equivalent trigger axes
  - Hat switch for D-pad

The D-pad should be exposed as a hat switch, not as four normal buttons, because
that matches common Xbox controller handling and the current decoder behavior.

## Error Handling

- If `libusb` enumerates zero devices inside Codex, tell the user to run from a
  normal Terminal session.
- If the controller cannot be opened, print likely conflicting processes and ask
  the user to quit Steam/browser gamepad clients.
- If virtual HID creation fails due to entitlement/signing, print the exact
  entitlement or API error and stop.
- If USB disconnects, release interfaces and exit cleanly for the first version.

## Verification

Automated checks:

- Existing probe self-test still passes.
- Decoder tests cover known packet bytes for buttons, D-pad, triggers, and
  sticks.
- HID report packing tests verify button bits, hat values, and axis scaling.

Manual checks:

- Build the bridge.
- Run it from Terminal.
- Confirm a virtual gamepad appears in `hidutil list`.
- Confirm it appears in System Settings > Game Controllers.
- Confirm Steam detects it as a controller.
- Press each standard Xbox control and confirm it changes the expected state.

## Success Criteria

Phase 1 is complete when:

- The bridge reads the physical Turtle Beach controller.
- macOS sees a virtual gamepad while the bridge is running.
- Steam sees the virtual gamepad while the bridge is running.
- Standard controls work: buttons, sticks, triggers, and D-pad.
- Audio and extra buttons remain explicitly deferred.
