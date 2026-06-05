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
