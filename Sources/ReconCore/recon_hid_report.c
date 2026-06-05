#include "recon_core.h"

#include <stddef.h>

#ifndef RECON_HID_XBOX_COMPAT
static const uint8_t kReconGamepadDescriptor[] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x05,       /* Usage (Game Pad) */
    0xA1, 0x01,       /* Collection (Application) */
    0x85, RECON_HID_INPUT_REPORT_ID, /* Report ID (1) */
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
    0x25, 0x07,       /* Logical Maximum (7) */
    0x35, 0x00,       /* Physical Minimum (0) */
    0x46, 0x3B, 0x01, /* Physical Maximum (315) */
    0x65, 0x14,       /* Unit (English Rotation, Degrees) */
    0x75, 0x08,       /* Report Size (8) */
    0x95, 0x01,       /* Report Count (1) */
    0x81, 0x42,       /* Input (Data, Variable, Absolute, Null State) */
    0x65, 0x00,       /* Unit (None) */
    0x35, 0x00,       /* Physical Minimum (0) */
    0x46, 0x00, 0x00, /* Physical Maximum (0) */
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
#endif

#ifdef RECON_HID_XBOX_COMPAT
static const uint8_t kReconXboxCompatDescriptor[] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop) */
    0x09, 0x05,       /* Usage (Game Pad) */
    0xA1, 0x01,       /* Collection (Application) */
    0x06, 0x00, 0xFF, /* Usage Page (Vendor Defined) */
    0x15, 0x00,       /* Logical Minimum (0) */
    0x26, 0xFF, 0x00, /* Logical Maximum (255) */
    0x85, 0x01,       /* Report ID (1) */
    0x09, 0x01,       /* Usage (1) */
    0x75, 0x08,       /* Report Size (8) */
    0x95, 0x0C,       /* Report Count (12) */
    0x91, 0x02,       /* Output (Data, Variable, Absolute) */
    0x85, 0x05,       /* Report ID (5) */
    0x09, 0x05,       /* Usage (5) */
    0x75, 0x08,       /* Report Size (8) */
    0x95, 0x04,       /* Report Count (4) */
    0x91, 0x02,       /* Output (Data, Variable, Absolute) */
    0x85, 0x07,       /* Report ID (7) */
    0x09, 0x07,       /* Usage (7) */
    0x75, 0x08,       /* Report Size (8) */
    0x95, 0x05,       /* Report Count (5) */
    0x81, 0x02,       /* Input (Data, Variable, Absolute) */
    0x85, 0x20,       /* Report ID (32) */
    0x09, 0x20,       /* Usage (32) */
    0x75, 0x08,       /* Report Size (8) */
    0x95, 0x12,       /* Report Count (18) */
    0x81, 0x02,       /* Input (Data, Variable, Absolute) */
    0xC0              /* End Collection */
};
#endif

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

static void recon_write_le16(uint8_t *out, uint16_t value) {
    out[0] = (uint8_t)(value & 0xff);
    out[1] = (uint8_t)((value >> 8) & 0xff);
}

void recon_pack_hid_input_report(const struct recon_state *state, uint8_t out[RECON_HID_INPUT_REPORT_LEN]) {
#ifdef RECON_HID_XBOX_COMPAT
    out[0] = RECON_HID_XBOX_INPUT_REPORT_ID;
    out[1] = 0x00;
    out[2] = 0x00;
    out[3] = 0x00;
    out[4] = 0x00;
    out[5] = 0x00;

    if ((state->buttons & RECON_BUTTON_MENU) != 0) out[4] |= 0x04;
    if ((state->buttons & RECON_BUTTON_VIEW) != 0) out[4] |= 0x08;
    if ((state->buttons & RECON_BUTTON_A) != 0) out[4] |= 0x10;
    if ((state->buttons & RECON_BUTTON_B) != 0) out[4] |= 0x20;
    if ((state->buttons & RECON_BUTTON_X) != 0) out[4] |= 0x40;
    if ((state->buttons & RECON_BUTTON_Y) != 0) out[4] |= 0x80;
    if (state->dpad_y < 0) out[5] |= 0x01;
    if (state->dpad_y > 0) out[5] |= 0x02;
    if (state->dpad_x < 0) out[5] |= 0x04;
    if (state->dpad_x > 0) out[5] |= 0x08;
    if ((state->buttons & RECON_BUTTON_LB) != 0) out[5] |= 0x10;
    if ((state->buttons & RECON_BUTTON_RB) != 0) out[5] |= 0x20;
    if ((state->buttons & RECON_BUTTON_LS) != 0) out[5] |= 0x40;
    if ((state->buttons & RECON_BUTTON_RS) != 0) out[5] |= 0x80;

    recon_write_le16(out + 6, state->left_trigger);
    recon_write_le16(out + 8, state->right_trigger);
    recon_write_le16(out + 10, (uint16_t)state->left_x);
    recon_write_le16(out + 12, (uint16_t)state->left_y);
    recon_write_le16(out + 14, (uint16_t)state->right_x);
    recon_write_le16(out + 16, (uint16_t)state->right_y);
    out[18] = (state->buttons & RECON_BUTTON_SHARE) != 0 ? 0x01 : 0x00;
#else
    struct recon_hid_report report = {0};
    recon_pack_hid_report(state, &report);

    out[0] = RECON_HID_INPUT_REPORT_ID;
    recon_write_le16(out + 1, report.buttons);
    out[3] = report.hat;
    recon_write_le16(out + 4, (uint16_t)report.left_x);
    recon_write_le16(out + 6, (uint16_t)report.left_y);
    recon_write_le16(out + 8, (uint16_t)report.right_x);
    recon_write_le16(out + 10, (uint16_t)report.right_y);
    recon_write_le16(out + 12, report.left_trigger);
    recon_write_le16(out + 14, report.right_trigger);
#endif
}

void recon_pack_xbox_guide_input_report(uint8_t sequence, bool pressed, uint8_t out[RECON_HID_XBOX_GUIDE_REPORT_LEN]) {
    out[0] = RECON_HID_XBOX_GUIDE_REPORT_ID;
    out[1] = 0x30;
    out[2] = sequence;
    out[3] = 0x00;
    out[4] = pressed ? 0x01 : 0x00;
    out[5] = 0x00;
}

bool recon_pack_xbox_rumble_usb_packet(
    uint8_t report_id,
    const uint8_t *report,
    size_t report_len,
    uint8_t out[RECON_XBOXONE_RUMBLE_USB_PACKET_LEN]
) {
    const uint8_t *payload = NULL;

    if (report == NULL || out == NULL) {
        return false;
    }

    if (report_len == RECON_XBOXONE_RUMBLE_HID_PAYLOAD_LEN &&
        report_id == RECON_XBOXONE_RUMBLE_HID_REPORT_ID) {
        payload = report;
    } else if (report_len == RECON_XBOXONE_RUMBLE_HID_REPORT_LEN &&
               report[0] == RECON_XBOXONE_RUMBLE_HID_REPORT_ID &&
               (report_id == 0 || report_id == RECON_XBOXONE_RUMBLE_HID_REPORT_ID)) {
        payload = report + 1;
    } else {
        return false;
    }

    out[0] = 0x09;
    for (size_t i = 0; i < RECON_XBOXONE_RUMBLE_HID_PAYLOAD_LEN; i++) {
        out[i + 1] = payload[i];
    }
    return true;
}

static int32_t recon_fixed_button(bool pressed) {
    return pressed ? RECON_FIXED_ONE : 0;
}

static int32_t recon_fixed_axis(int16_t value) {
    if (value <= -32768) {
        return -RECON_FIXED_ONE;
    }
    if (value >= 32767) {
        return RECON_FIXED_ONE;
    }
    if (value < 0) {
        return (int32_t)(((int64_t)value * RECON_FIXED_ONE) / 32768);
    }
    return (int32_t)(((int64_t)value * RECON_FIXED_ONE) / 32767);
}

static int32_t recon_fixed_trigger(uint16_t value) {
    uint16_t clamped = value > 1023 ? 1023 : value;
    return (int32_t)(((int64_t)clamped * RECON_FIXED_ONE) / 1023);
}

void recon_pack_game_controller_event(const struct recon_state *state, struct recon_game_controller_event *out) {
    out->dpad_up = recon_fixed_button(state->dpad_y < 0);
    out->dpad_down = recon_fixed_button(state->dpad_y > 0);
    out->dpad_left = recon_fixed_button(state->dpad_x < 0);
    out->dpad_right = recon_fixed_button(state->dpad_x > 0);

    out->face_x = recon_fixed_button((state->buttons & RECON_BUTTON_X) != 0);
    out->face_y = recon_fixed_button((state->buttons & RECON_BUTTON_Y) != 0);
    out->face_a = recon_fixed_button((state->buttons & RECON_BUTTON_A) != 0);
    out->face_b = recon_fixed_button((state->buttons & RECON_BUTTON_B) != 0);

    out->shoulder_l1 = recon_fixed_button((state->buttons & RECON_BUTTON_LB) != 0);
    out->shoulder_r1 = recon_fixed_button((state->buttons & RECON_BUTTON_RB) != 0);
    out->shoulder_l2 = recon_fixed_trigger(state->left_trigger);
    out->shoulder_r2 = recon_fixed_trigger(state->right_trigger);

    out->joystick_x = recon_fixed_axis(state->left_x);
    out->joystick_y = recon_fixed_axis(state->left_y);
    out->joystick_z = recon_fixed_axis(state->right_x);
    out->joystick_rz = recon_fixed_axis(state->right_y);

    out->thumbstick_button_left = (state->buttons & RECON_BUTTON_LS) != 0;
    out->thumbstick_button_right = (state->buttons & RECON_BUTTON_RS) != 0;
    out->shoulder_l4 = 0;
    out->shoulder_r4 = 0;
    out->bottom_m1 = 0;
    out->bottom_m2 = 0;
    out->bottom_m3 = 0;
    out->bottom_m4 = 0;
}

const uint8_t *recon_hid_descriptor(size_t *len) {
#ifdef RECON_HID_XBOX_COMPAT
    if (len != NULL) {
        *len = sizeof(kReconXboxCompatDescriptor);
    }
    return kReconXboxCompatDescriptor;
#else
    if (len != NULL) {
        *len = sizeof(kReconGamepadDescriptor);
    }
    return kReconGamepadDescriptor;
#endif
}
