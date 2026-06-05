# Phase 2: Extra Controls Discovery And Mapping Design

## Goal

Discover and map non-standard Turtle Beach Recon controls after the standard
virtual gamepad bridge works.

Controls of interest:

- Xbox logo / guide button
- share or screenshot button
- mode button
- select/view and start/menu button names
- two rear buttons
- chat volume + / -
- game volume + / -
- possible mute, EQ, or audio mode controls

## Phase 1 Dependency

Phase 2 starts only after Phase 1 has a working bridge that macOS and Steam
detect as a gamepad. Extra controls should not block standard gamepad support.

## Non-Goals

- Do not implement audio output/input in this phase.
- Do not build a USB audio driver in this phase.
- Do not assume rear buttons are independent controls until packet evidence
  proves it.
- Do not map vendor controls blindly to macOS volume or keyboard events without
  explicit packet evidence.

## Current Assumptions

- The rear buttons may be internal remap buttons rather than independent USB
  inputs.
- If rear buttons are unassigned, pressing them may produce no packet change.
- If rear buttons are assigned in controller firmware, they may mirror a normal
  face/bumper button instead of exposing unique bits.
- Audio and chat controls may use vendor packets, HID-like consumer usages, or
  the second USB interface.

These are assumptions to test, not final facts.

## Architecture

Extend the diagnostic and bridge tooling with an evidence-first workflow:

```text
physical button press
  -> raw packet capture
  -> packet diff detector
  -> field classification
  -> mapping decision
  -> virtual HID/control output
```

The bridge should not expose an extra control until we know which packet byte or
bit changes for that control.

## Components

### Raw Watch Mode

Add a diagnostic mode that prints packet diffs, not only decoded gamepad state.

Expected behavior:

- Print only bytes that changed between input packets.
- Label packet type, sequence, length, and changed byte offsets.
- Support a guided test flow where the user presses one named control at a time.

Example output shape:

```text
press=volume_plus packet=20 seq=41 changes=[byte 22: 00 -> 04]
```

### Button Test Script

Add a repeatable manual capture script or CLI mode:

```text
baseline
press A
press B
press dpad up
press share
press mode
press rear left
press rear right
press chat +
press chat -
press volume +
press volume -
```

Each step should capture raw packets long enough to identify stable changes.

### Mapping Table

Create a mapping table only after captures are reviewed.

Potential output classes:

- Standard gamepad buttons for guide/share/mode if accepted by macOS/Steam.
- HID consumer controls for volume + / - if appropriate.
- Bridge-local actions if macOS does not accept the control as part of a
  gamepad.
- No mapping when the control produces no distinct packet data.

### Rear Button Investigation

Test rear buttons in three states:

- Press rear left/right with no assignment.
- Assign rear buttons using the controller's own mapping flow, if available.
- Press rear buttons again and compare whether packets show unique bits or only
  mirrored standard button bits.

If no unique byte changes appear, document that independent rear-button support
is not available from the observed USB protocol without an unknown vendor enable
command.

## Audio Note

The USB descriptor shows a second interface with isochronous endpoints:

```text
interface 1 alt 1
endpoint 0x08 OUT isochronous
endpoint 0x87 IN isochronous
```

That likely relates to headset/chat audio transport, but Phase 2 does not
implement audio. Audio should become a separate Phase 3 spec because it may need
USB audio handling, DriverKit, or a different output model.

## Verification

Automated checks:

- Packet diff formatting tests.
- Mapping table tests for known captured byte changes.
- HID report tests for any extra gamepad buttons added.

Manual checks:

- Capture each special button individually.
- Confirm whether each button produces a unique packet change.
- Confirm mapped controls appear in the bridge output.
- Confirm Steam can bind mapped controls when exposed as gamepad buttons.
- Confirm macOS volume controls only change when intentionally mapped.

## Success Criteria

Phase 2 is complete when:

- Each special control is classified as mapped, mirrored, unavailable, or
  deferred.
- Share/guide/mode/select/start behavior is documented and mapped when packet
  evidence supports it.
- Rear button behavior is documented from packet evidence.
- Chat/volume controls are either mapped safely or deferred with a clear reason.
- Audio remains separated into a future Phase 3 decision.
