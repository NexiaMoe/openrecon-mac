# Phase 1 Virtual Gamepad Bridge Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a local bridge that reads the Turtle Beach Recon Controller over USB and publishes a virtual HID gamepad that macOS and Steam can detect.

**Architecture:** Keep the existing `usb_probe` as the diagnostic tool, but split its working USB and decode logic into reusable modules. Add a Swift executable that uses CoreHID `HIDVirtualDevice` to publish a gamepad report descriptor and dispatch input reports produced from the decoded Xbox One packets.

**Tech Stack:** C11, libusb 1.0, Swift Package Manager, CoreHID, macOS code signing with the virtual HID entitlement.

---

## File Structure

- Keep: `usb_probe.c`
  - Current working raw diagnostic until the modular version replaces it.
- Modify: `Makefile`
  - Continue supporting `make`, `make test`, and add SwiftPM helper targets.
- Create: `Package.swift`
  - SwiftPM package with one system library target, one C core target, and one Swift bridge executable.
- Create: `Sources/ReconCore/include/recon_core.h`
  - Public C API for decoded controller state, packet decoding, HID report packing, and USB reader types.
- Create: `Sources/ReconCore/recon_decoder.c`
  - Xbox One input packet parser.
- Create: `Sources/ReconCore/recon_hid_report.c`
  - HID gamepad descriptor and report packing.
- Create: `Sources/ReconCore/recon_usb.c`
  - libusb open/init/read loop helpers.
- Create: `Sources/ReconBridge/main.swift`
  - CoreHID virtual gamepad publisher and bridge event loop.
- Create: `ReconBridge.entitlements`
  - Entitlement file for signing the bridge binary.
- Create: `scripts/sign_bridge.sh`
  - Signs the built bridge with a developer identity supplied by environment variable.
- Create: `tests/test_recon_core.c`
  - Unit tests for decoder and HID report packing.
- Create: `tests/run_core_tests.sh`
  - Builds and runs the C unit tests.
- Modify: `tests/run_probe_self_test.sh`
  - Keep existing probe compile/self-test.
- Modify: `README.md`
  - Add Phase 1 bridge build, signing, and verification instructions.

## Task 1: Commit Current Probe Baseline

**Files:**
- Stage existing: `.gitignore`
- Stage existing: `Makefile`
- Stage existing: `README.md`
- Stage existing: `tests/run_probe_self_test.sh`
- Stage existing: `usb_probe.c`

- [ ] **Step 1: Run existing checks**

Run:

```sh
make test
```

Expected:

```text
self-test passed
```

- [ ] **Step 2: Confirm the live probe still works**

Run from a normal Terminal session, not from a sandboxed runner:

```sh
./usb_probe --seconds 2
```

Expected lines:

```text
xbox init write ep=0x01 len=5: ok
input seq=
```

- [ ] **Step 3: Commit the diagnostic baseline**

Run:

```sh
git add .gitignore Makefile README.md tests/run_probe_self_test.sh usb_probe.c
git commit -m "Add Recon USB probe baseline"
```

Expected:

```text
[main ...] Add Recon USB probe baseline
```

## Task 2: Add Core Types And Decoder Tests

**Files:**
- Create: `Sources/ReconCore/include/recon_core.h`
- Create: `Sources/ReconCore/recon_decoder.c`
- Create: `tests/test_recon_core.c`
- Create: `tests/run_core_tests.sh`
- Modify: `Makefile`

- [ ] **Step 1: Write the public core header**

Create `Sources/ReconCore/include/recon_core.h`:

```c
#ifndef RECON_CORE_H
#define RECON_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RECON_VID 0x10f5
#define RECON_PID 0x7008
#define RECON_XBOXONE_OUT_ENDPOINT 0x01
#define RECON_XBOXONE_IN_ENDPOINT 0x81
#define RECON_XBOXONE_POWER_ON_LEN 5

enum recon_button {
    RECON_BUTTON_MENU = 1u << 0,
    RECON_BUTTON_VIEW = 1u << 1,
    RECON_BUTTON_A = 1u << 2,
    RECON_BUTTON_B = 1u << 3,
    RECON_BUTTON_X = 1u << 4,
    RECON_BUTTON_Y = 1u << 5,
    RECON_BUTTON_LB = 1u << 6,
    RECON_BUTTON_RB = 1u << 7,
    RECON_BUTTON_LS = 1u << 8,
    RECON_BUTTON_RS = 1u << 9
};

struct recon_state {
    uint16_t buttons;
    int8_t dpad_x;
    int8_t dpad_y;
    uint16_t left_trigger;
    uint16_t right_trigger;
    int16_t left_x;
    int16_t left_y;
    int16_t right_x;
    int16_t right_y;
};

struct recon_hid_report {
    uint16_t buttons;
    uint8_t hat;
    int16_t left_x;
    int16_t left_y;
    int16_t right_x;
    int16_t right_y;
    uint16_t left_trigger;
    uint16_t right_trigger;
};

uint16_t recon_read_le16(const uint8_t *data);
int16_t recon_read_s16_le(const uint8_t *data);
bool recon_decode_input_packet(const uint8_t *data, size_t len, struct recon_state *out);
uint8_t recon_hat_from_dpad(int8_t dpad_x, int8_t dpad_y);
void recon_pack_hid_report(const struct recon_state *state, struct recon_hid_report *out);
const uint8_t *recon_hid_descriptor(size_t *len);

#endif
```

- [ ] **Step 2: Write failing decoder tests**

Create `tests/test_recon_core.c`:

```c
#include "recon_core.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_decode_standard_xbox_packet(void) {
    uint8_t packet[36] = {
        0x20, 0x00, 0x7a, 0x20,
        0x30, 0x08,             /* A + B, dpad right */
        0x34, 0x12,             /* LT */
        0x78, 0x56,             /* RT */
        0x01, 0x80,             /* LX */
        0xff, 0x7f,             /* LY */
        0x34, 0x12,             /* RX */
        0x78, 0x56              /* RY */
    };
    struct recon_state state = {0};

    assert(recon_decode_input_packet(packet, sizeof(packet), &state));
    assert((state.buttons & RECON_BUTTON_A) != 0);
    assert((state.buttons & RECON_BUTTON_B) != 0);
    assert(state.dpad_x == 1);
    assert(state.dpad_y == 0);
    assert(state.left_trigger == 0x1234);
    assert(state.right_trigger == 0x5678);
    assert(state.left_x == -32767);
    assert(state.left_y == 32767);
    assert(state.right_x == 0x1234);
    assert(state.right_y == 0x5678);
}

static void test_rejects_non_input_packet(void) {
    uint8_t packet[8] = {0x03, 0x20, 0x01, 0x04, 0x80, 0x00, 0x00, 0x00};
    struct recon_state state = {0};
    assert(!recon_decode_input_packet(packet, sizeof(packet), &state));
}

int main(void) {
    test_decode_standard_xbox_packet();
    test_rejects_non_input_packet();
    puts("core tests passed");
    return 0;
}
```

- [ ] **Step 3: Write the test runner**

Create `tests/run_core_tests.sh`:

```sh
#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

cc -Wall -Wextra -Werror -std=c11 \
  -ISources/ReconCore/include \
  -o /tmp/recon_core_tests \
  tests/test_recon_core.c \
  Sources/ReconCore/recon_decoder.c \
  Sources/ReconCore/recon_hid_report.c

/tmp/recon_core_tests
```

- [ ] **Step 4: Add Makefile test target**

Modify `Makefile` so the `test` target runs both checks:

```make
test:
	sh tests/run_probe_self_test.sh
	sh tests/run_core_tests.sh
```

- [ ] **Step 5: Run the failing test**

Run:

```sh
sh tests/run_core_tests.sh
```

Expected:

```text
no such file or directory: Sources/ReconCore/recon_decoder.c
```

## Task 3: Implement Decoder And HID Report Packing

**Files:**
- Create: `Sources/ReconCore/recon_decoder.c`
- Create: `Sources/ReconCore/recon_hid_report.c`
- Modify: `tests/test_recon_core.c`

- [ ] **Step 1: Implement packet decoder**

Create `Sources/ReconCore/recon_decoder.c`:

```c
#include "recon_core.h"
#include <string.h>

uint16_t recon_read_le16(const uint8_t *data) {
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

int16_t recon_read_s16_le(const uint8_t *data) {
    return (int16_t)recon_read_le16(data);
}

bool recon_decode_input_packet(const uint8_t *data, size_t len, struct recon_state *out) {
    if (data == NULL || out == NULL || len < 18 || data[0] != 0x20) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    if (data[4] & 0x04) out->buttons |= RECON_BUTTON_MENU;
    if (data[4] & 0x08) out->buttons |= RECON_BUTTON_VIEW;
    if (data[4] & 0x10) out->buttons |= RECON_BUTTON_A;
    if (data[4] & 0x20) out->buttons |= RECON_BUTTON_B;
    if (data[4] & 0x40) out->buttons |= RECON_BUTTON_X;
    if (data[4] & 0x80) out->buttons |= RECON_BUTTON_Y;
    if (data[5] & 0x10) out->buttons |= RECON_BUTTON_LB;
    if (data[5] & 0x20) out->buttons |= RECON_BUTTON_RB;
    if (data[5] & 0x40) out->buttons |= RECON_BUTTON_LS;
    if (data[5] & 0x80) out->buttons |= RECON_BUTTON_RS;

    out->dpad_x = (int8_t)(((data[5] & 0x08) ? 1 : 0) - ((data[5] & 0x04) ? 1 : 0));
    out->dpad_y = (int8_t)(((data[5] & 0x02) ? 1 : 0) - ((data[5] & 0x01) ? 1 : 0));
    out->left_trigger = recon_read_le16(data + 6);
    out->right_trigger = recon_read_le16(data + 8);
    out->left_x = recon_read_s16_le(data + 10);
    out->left_y = recon_read_s16_le(data + 12);
    out->right_x = recon_read_s16_le(data + 14);
    out->right_y = recon_read_s16_le(data + 16);
    return true;
}
```

- [ ] **Step 2: Implement HID report packing and descriptor**

Create `Sources/ReconCore/recon_hid_report.c`:

```c
#include "recon_core.h"
#include <stddef.h>

static const uint8_t kReconGamepadDescriptor[] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x05,       /* Usage (Game Pad) */
    0xA1, 0x01,       /* Collection (Application) */
    0x05, 0x09,       /* Usage Page (Button) */
    0x19, 0x01,       /* Usage Minimum (1) */
    0x29, 0x10,       /* Usage Maximum (16) */
    0x15, 0x00,       /* Logical Minimum (0) */
    0x25, 0x01,       /* Logical Maximum (1) */
    0x75, 0x01,       /* Report Size (1) */
    0x95, 0x10,       /* Report Count (16) */
    0x81, 0x02,       /* Input (Data, Variable, Absolute) */
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x39,       /* Usage (Hat switch) */
    0x15, 0x00,       /* Logical Minimum (0) */
    0x25, 0x08,       /* Logical Maximum (8) */
    0x35, 0x00,       /* Physical Minimum (0) */
    0x46, 0x3B, 0x01, /* Physical Maximum (315) */
    0x65, 0x14,       /* Unit (English Rotation, Degrees) */
    0x75, 0x08,       /* Report Size (8) */
    0x95, 0x01,       /* Report Count (1) */
    0x81, 0x02,       /* Input (Data, Variable, Absolute) */
    0x65, 0x00,       /* Unit (None) */
    0x16, 0x00, 0x80, /* Logical Minimum (-32768) */
    0x26, 0xFF, 0x7F, /* Logical Maximum (32767) */
    0x75, 0x10,       /* Report Size (16) */
    0x95, 0x04,       /* Report Count (4) */
    0x09, 0x30,       /* Usage (X) */
    0x09, 0x31,       /* Usage (Y) */
    0x09, 0x33,       /* Usage (Rx) */
    0x09, 0x34,       /* Usage (Ry) */
    0x81, 0x02,       /* Input (Data, Variable, Absolute) */
    0x15, 0x00,       /* Logical Minimum (0) */
    0x26, 0xFF, 0x03, /* Logical Maximum (1023) */
    0x75, 0x10,       /* Report Size (16) */
    0x95, 0x02,       /* Report Count (2) */
    0x09, 0x32,       /* Usage (Z) */
    0x09, 0x35,       /* Usage (Rz) */
    0x81, 0x02,       /* Input (Data, Variable, Absolute) */
    0xC0              /* End Collection */
};

uint8_t recon_hat_from_dpad(int8_t dpad_x, int8_t dpad_y) {
    if (dpad_x == 0 && dpad_y < 0) return 0;
    if (dpad_x > 0 && dpad_y < 0) return 1;
    if (dpad_x > 0 && dpad_y == 0) return 2;
    if (dpad_x > 0 && dpad_y > 0) return 3;
    if (dpad_x == 0 && dpad_y > 0) return 4;
    if (dpad_x < 0 && dpad_y > 0) return 5;
    if (dpad_x < 0 && dpad_y == 0) return 6;
    if (dpad_x < 0 && dpad_y < 0) return 7;
    return 8;
}

void recon_pack_hid_report(const struct recon_state *state, struct recon_hid_report *out) {
    out->buttons = state->buttons;
    out->hat = recon_hat_from_dpad(state->dpad_x, state->dpad_y);
    out->left_x = state->left_x;
    out->left_y = state->left_y;
    out->right_x = state->right_x;
    out->right_y = state->right_y;
    out->left_trigger = state->left_trigger > 1023 ? 1023 : state->left_trigger;
    out->right_trigger = state->right_trigger > 1023 ? 1023 : state->right_trigger;
}

const uint8_t *recon_hid_descriptor(size_t *len) {
    if (len != NULL) {
        *len = sizeof(kReconGamepadDescriptor);
    }
    return kReconGamepadDescriptor;
}
```

- [ ] **Step 3: Add HID report tests**

Append to `tests/test_recon_core.c`:

```c
static void test_hid_report_packing(void) {
    struct recon_state state = {
        .buttons = RECON_BUTTON_A | RECON_BUTTON_RB,
        .dpad_x = 0,
        .dpad_y = -1,
        .left_trigger = 2000,
        .right_trigger = 512,
        .left_x = -100,
        .left_y = 200,
        .right_x = -300,
        .right_y = 400
    };
    struct recon_hid_report report = {0};
    size_t descriptor_len = 0;

    recon_pack_hid_report(&state, &report);
    assert(report.buttons == (RECON_BUTTON_A | RECON_BUTTON_RB));
    assert(report.hat == 0);
    assert(report.left_trigger == 1023);
    assert(report.right_trigger == 512);
    assert(report.left_x == -100);
    assert(recon_hid_descriptor(&descriptor_len) != NULL);
    assert(descriptor_len > 0);
}
```

Call `test_hid_report_packing();` in `main`.

- [ ] **Step 4: Run core tests**

Run:

```sh
sh tests/run_core_tests.sh
```

Expected:

```text
core tests passed
```

- [ ] **Step 5: Run all tests**

Run:

```sh
make test
```

Expected:

```text
self-test passed
core tests passed
```

- [ ] **Step 6: Commit**

Run:

```sh
git add Sources/ReconCore/include/recon_core.h Sources/ReconCore/recon_decoder.c Sources/ReconCore/recon_hid_report.c tests/test_recon_core.c tests/run_core_tests.sh Makefile
git commit -m "Add Recon packet decoder and HID report packing"
```

## Task 4: Add Swift Package And Virtual HID Publisher

**Files:**
- Create: `Package.swift`
- Create: `Sources/ReconBridge/main.swift`
- Create: `ReconBridge.entitlements`
- Create: `scripts/sign_bridge.sh`
- Modify: `Makefile`

- [ ] **Step 1: Add Swift package manifest**

Create `Package.swift`:

```swift
// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "ReconMacDriver",
    platforms: [.macOS(.v15)],
    products: [
        .executable(name: "recon_bridge", targets: ["ReconBridge"])
    ],
    targets: [
        .systemLibrary(
            name: "CLibusb",
            pkgConfig: "libusb-1.0",
            providers: [.brew(["libusb"])]
        ),
        .target(
            name: "ReconCore",
            dependencies: ["CLibusb"],
            path: "Sources/ReconCore",
            publicHeadersPath: "include"
        ),
        .executableTarget(
            name: "ReconBridge",
            dependencies: ["ReconCore"],
            path: "Sources/ReconBridge",
            linkerSettings: [.linkedFramework("CoreHID")]
        )
    ]
)
```

- [ ] **Step 2: Add entitlement file**

Create `ReconBridge.entitlements`:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN"
  "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>com.apple.developer.hid.virtual.device</key>
  <true/>
</dict>
</plist>
```

- [ ] **Step 3: Add signing helper**

Create `scripts/sign_bridge.sh`:

```sh
#!/bin/sh
set -eu

cd "$(dirname "$0")/.."

if [ "${RECON_SIGN_IDENTITY:-}" = "" ]; then
  echo "Set RECON_SIGN_IDENTITY to your Apple Developer signing identity." >&2
  echo "Example: export RECON_SIGN_IDENTITY='Apple Development: Example Developer (ABCDE12345)'" >&2
  exit 2
fi

swift build
BIN="$(swift build --show-bin-path)/recon_bridge"
codesign --force --sign "$RECON_SIGN_IDENTITY" --entitlements ReconBridge.entitlements "$BIN"
codesign --display --entitlements :- "$BIN"
```

- [ ] **Step 4: Add minimal virtual HID executable**

Create `Sources/ReconBridge/main.swift`:

```swift
import CoreHID
import Foundation
import ReconCore

final class VirtualGamepadDelegate: HIDVirtualDeviceDelegate {
    func hidVirtualDevice(
        _ device: HIDVirtualDevice,
        receivedSetReportRequestOfType type: HIDReportType,
        id: HIDReportID?,
        data: Data
    ) async throws {
        print("set report type=\\(type) id=\\(String(describing: id)) len=\\(data.count)")
    }

    func hidVirtualDevice(
        _ device: HIDVirtualDevice,
        receivedGetReportRequestOfType type: HIDReportType,
        id: HIDReportID?,
        maxSize: Int
    ) async throws -> Data {
        print("get report type=\\(type) id=\\(String(describing: id)) max=\\(maxSize)")
        return Data()
    }
}

func makeDescriptorData() -> Data {
    var len: Int = 0
    guard let pointer = recon_hid_descriptor(&len) else {
        return Data()
    }
    return Data(bytes: pointer, count: len)
}

@main
struct ReconBridge {
    static func main() async {
        let descriptor = makeDescriptorData()
        guard !descriptor.isEmpty else {
            fputs("empty HID descriptor\\n", stderr)
            exit(1)
        }

        let properties = HIDVirtualDevice.Properties(
            descriptor: descriptor,
            vendorID: RECON_VID,
            productID: RECON_PID,
            transport: "USB",
            product: "Turtle Beach Recon Virtual Gamepad",
            manufacturer: "OpenRecon",
            serialNumber: "virtual-10f5-7008"
        )

        guard let device = HIDVirtualDevice(properties: properties) else {
            fputs("failed to create HIDVirtualDevice\\n", stderr)
            exit(1)
        }

        await device.activate(delegate: VirtualGamepadDelegate())
        print("virtual gamepad active; press Ctrl-C to stop")

        while true {
            try? await Task.sleep(for: .seconds(60))
        }
    }
}
```

- [ ] **Step 5: Add Makefile bridge targets**

Append to `Makefile`:

```make
.PHONY: bridge sign-bridge

bridge:
	swift build

sign-bridge:
	sh scripts/sign_bridge.sh
```

- [ ] **Step 6: Build bridge**

Run:

```sh
swift build
```

Expected:

```text
Build complete!
```

- [ ] **Step 7: Commit**

Run:

```sh
git add Package.swift Sources/ReconBridge/main.swift ReconBridge.entitlements scripts/sign_bridge.sh Makefile
git commit -m "Add CoreHID virtual gamepad publisher"
```

## Task 5: Add USB Reader Module And Bridge Loop

**Files:**
- Create: `Sources/ReconCore/recon_usb.c`
- Modify: `Sources/ReconCore/include/recon_core.h`
- Modify: `Sources/ReconBridge/main.swift`
- Modify: `tests/run_core_tests.sh`

- [ ] **Step 1: Extend core header with USB API**

Append to `Sources/ReconCore/include/recon_core.h` before `#endif`:

```c
struct recon_usb_device;

typedef void (*recon_input_callback)(const struct recon_state *state, void *context);

int recon_usb_open(struct recon_usb_device **out);
int recon_usb_send_init(struct recon_usb_device *device);
int recon_usb_read_loop(struct recon_usb_device *device, recon_input_callback callback, void *context);
void recon_usb_close(struct recon_usb_device *device);
const char *recon_usb_error_name(int code);
```

- [ ] **Step 2: Implement USB open/init/read**

Create `Sources/ReconCore/recon_usb.c`:

```c
#include "recon_core.h"
#include <libusb.h>
#include <stdlib.h>
#include <string.h>

#define RECON_USB_TIMEOUT_MS 250

struct recon_usb_device {
    libusb_context *context;
    libusb_device_handle *handle;
};

static libusb_device_handle *find_and_open(libusb_context *context) {
    libusb_device **devices = NULL;
    libusb_device_handle *handle = NULL;
    ssize_t count = libusb_get_device_list(context, &devices);
    if (count < 0) {
        return NULL;
    }

    for (ssize_t i = 0; i < count; i++) {
        struct libusb_device_descriptor desc;
        if (libusb_get_device_descriptor(devices[i], &desc) != LIBUSB_SUCCESS) {
            continue;
        }
        if (desc.idVendor == RECON_VID && desc.idProduct == RECON_PID) {
            if (libusb_open(devices[i], &handle) != LIBUSB_SUCCESS) {
                handle = NULL;
            }
            break;
        }
    }

    libusb_free_device_list(devices, 1);
    return handle;
}

int recon_usb_open(struct recon_usb_device **out) {
    struct recon_usb_device *device;
    if (out == NULL) return -1;

    device = calloc(1, sizeof(*device));
    if (device == NULL) return -2;

    if (libusb_init(&device->context) != LIBUSB_SUCCESS) {
        free(device);
        return -3;
    }
    libusb_set_option(device->context, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_NONE);

    device->handle = find_and_open(device->context);
    if (device->handle == NULL) {
        libusb_exit(device->context);
        free(device);
        return -4;
    }

    libusb_set_configuration(device->handle, 1);
    if (libusb_claim_interface(device->handle, 0) != LIBUSB_SUCCESS) {
        libusb_close(device->handle);
        libusb_exit(device->context);
        free(device);
        return -5;
    }

    *out = device;
    return 0;
}

int recon_usb_send_init(struct recon_usb_device *device) {
    static const uint8_t init[] = {0x05, 0x20, 0x00, 0x01, 0x00};
    int transferred = 0;
    int rc;
    if (device == NULL || device->handle == NULL) return -1;

    rc = libusb_interrupt_transfer(
        device->handle,
        RECON_XBOXONE_OUT_ENDPOINT,
        (unsigned char *)init,
        (int)sizeof(init),
        &transferred,
        RECON_USB_TIMEOUT_MS
    );
    return rc == LIBUSB_SUCCESS && transferred == (int)sizeof(init) ? 0 : -2;
}

int recon_usb_read_loop(struct recon_usb_device *device, recon_input_callback callback, void *context) {
    uint8_t buffer[64];
    if (device == NULL || device->handle == NULL || callback == NULL) return -1;

    for (;;) {
        int transferred = 0;
        int rc = libusb_interrupt_transfer(
            device->handle,
            RECON_XBOXONE_IN_ENDPOINT,
            buffer,
            (int)sizeof(buffer),
            &transferred,
            RECON_USB_TIMEOUT_MS
        );

        if (rc == LIBUSB_ERROR_TIMEOUT) {
            continue;
        }
        if (rc != LIBUSB_SUCCESS) {
            return rc;
        }

        struct recon_state state;
        if (recon_decode_input_packet(buffer, (size_t)transferred, &state)) {
            callback(&state, context);
        }
    }
}

void recon_usb_close(struct recon_usb_device *device) {
    if (device == NULL) return;
    if (device->handle != NULL) {
        libusb_release_interface(device->handle, 0);
        libusb_close(device->handle);
    }
    if (device->context != NULL) {
        libusb_exit(device->context);
    }
    free(device);
}

const char *recon_usb_error_name(int code) {
    if (code >= 0) return "OK";
    if (code <= LIBUSB_ERROR_OTHER && code >= LIBUSB_ERROR_IO) {
        return libusb_error_name(code);
    }
    switch (code) {
    case -1: return "invalid argument";
    case -2: return "allocation failed";
    case -3: return "libusb init failed";
    case -4: return "controller not openable";
    case -5: return "claim interface failed";
    default: return "unknown error";
    }
}
```

- [ ] **Step 3: Update bridge to read physical controller and dispatch reports**

Replace the infinite sleep in `Sources/ReconBridge/main.swift` with:

```swift
final class BridgeContext {
    let device: HIDVirtualDevice

    init(device: HIDVirtualDevice) {
        self.device = device
    }

    func send(_ state: recon_state) {
        var report = recon_hid_report()
        var mutableState = state
        recon_pack_hid_report(&mutableState, &report)
        let data = withUnsafeBytes(of: report) { Data($0) }
        Task {
            do {
                try await device.dispatchInputReport(data: data, timestamp: .now)
            } catch {
                print("dispatch input report failed: \\(error)")
            }
        }
    }
}

let context = BridgeContext(device: device)
var usbDevice: OpaquePointer?
let openResult = recon_usb_open(&usbDevice)
guard openResult == 0, let opened = usbDevice else {
    fputs("failed to open USB controller: \\(String(cString: recon_usb_error_name(openResult)))\\n", stderr)
    exit(1)
}
defer { recon_usb_close(opened) }

let initResult = recon_usb_send_init(opened)
guard initResult == 0 else {
    fputs("failed to send Xbox init: \\(String(cString: recon_usb_error_name(initResult)))\\n", stderr)
    exit(1)
}

let callback: recon_input_callback = { statePointer, rawContext in
    guard let statePointer, let rawContext else { return }
    let bridgeContext = Unmanaged<BridgeContext>.fromOpaque(rawContext).takeUnretainedValue()
    bridgeContext.send(statePointer.pointee)
}

let retainedContext = Unmanaged.passUnretained(context).toOpaque()
let readResult = recon_usb_read_loop(opened, callback, retainedContext)
fputs("USB read loop ended: \\(String(cString: recon_usb_error_name(readResult)))\\n", stderr)
```

- [ ] **Step 4: Build**

Run:

```sh
swift build
```

Expected:

```text
Build complete!
```

- [ ] **Step 5: Run from Terminal**

Run:

```sh
.build/debug/recon_bridge
```

Expected:

```text
virtual gamepad active
```

If the process exits with entitlement errors, stop and capture the exact output.

- [ ] **Step 6: Commit**

Run:

```sh
git add Sources/ReconCore/include/recon_core.h Sources/ReconCore/recon_usb.c Sources/ReconBridge/main.swift tests/run_core_tests.sh
git commit -m "Connect Recon USB reader to virtual gamepad bridge"
```

## Task 6: Sign And Verify macOS/Steam Detection

**Files:**
- Modify: `README.md`

- [ ] **Step 1: Find signing identity**

Run:

```sh
security find-identity -v -p codesigning
```

Expected: at least one Apple Developer signing identity.

- [ ] **Step 2: Sign bridge**

Run, replacing the value with the exact identity string from Step 1:

```sh
export RECON_SIGN_IDENTITY="Apple Development: Example Developer (ABCDE12345)"
make sign-bridge
```

Expected output includes the entitlement:

```text
com.apple.developer.hid.virtual.device
```

- [ ] **Step 3: Run signed bridge**

Run:

```sh
"$(swift build --show-bin-path)/recon_bridge"
```

Expected:

```text
virtual gamepad active
```

- [ ] **Step 4: Verify HID registration**

In another Terminal:

```sh
hidutil list | rg -i "recon|openrecon|gamepad|10f5|7008"
```

Expected: one virtual HID device row for the bridge.

- [ ] **Step 5: Verify IORegistry registration**

Run:

```sh
ioreg -r -c IOHIDDevice -l -w0 | rg -i -C 8 "Recon Virtual|OpenRecon|10f5|7008"
```

Expected: one virtual HID device entry.

- [ ] **Step 6: Verify macOS Game Controllers**

Open System Settings > Game Controllers.

Expected: the virtual gamepad appears while `recon_bridge` is running.

- [ ] **Step 7: Verify Steam**

Open Steam > Settings > Controller.

Expected: Steam detects a controller while `recon_bridge` is running.

- [ ] **Step 8: Document verification**

Append to `README.md`:

````markdown
## Phase 1 Bridge Verification

Run:

```sh
make sign-bridge
.build/debug/recon_bridge
```

Expected:

- `hidutil list` shows the virtual gamepad.
- System Settings > Game Controllers shows the virtual gamepad.
- Steam Settings > Controller detects the virtual gamepad.
````

- [ ] **Step 9: Commit**

Run:

```sh
git add README.md
git commit -m "Document virtual gamepad verification"
```

## Self-Review

Spec coverage:

- USB open/init/read is covered by Tasks 2, 3, and 5.
- Standard Xbox packet decoding is covered by Tasks 2 and 3.
- HID report descriptor and report packing are covered by Task 3.
- Virtual HID publishing is covered by Tasks 4 and 5.
- macOS/Steam verification is covered by Task 6.
- Audio and extra controls remain deferred as required by the Phase 1 spec.

Placeholder scan:

- No unresolved placeholder steps.
- Signing identity is user-specific, so the plan uses an environment variable and exact command shape.

Known risk:

- Apple CoreHID virtual device creation may fail if the signing profile lacks
  `com.apple.developer.hid.virtual.device`. If that happens, stop Phase 1
  execution at Task 6 and decide whether to request the entitlement, use an
  Apple-approved profile, or switch to a DriverKit/IOHID fallback.
