#include "recon_core.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const uint8_t *find_bytes(const uint8_t *data, size_t len, const uint8_t *needle, size_t needle_len) {
    if (needle_len == 0 || needle_len > len) {
        return NULL;
    }

    for (size_t i = 0; i <= len - needle_len; i++) {
        if (memcmp(data + i, needle, needle_len) == 0) {
            return data + i;
        }
    }

    return NULL;
}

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

static void test_decode_xbox_series_share_button(void) {
    uint8_t packet[36] = {
        0x20, 0x00, 0x03, 0x20,
        0x00, 0x00,
        0x00, 0x00,
        0x00, 0x00,
        0x31, 0xfb,
        0x92, 0x00,
        0xdc, 0xfe,
        0x65, 0x06,
        0x01
    };
    struct recon_state state = {0};

    assert(recon_decode_input_packet(packet, sizeof(packet), &state));
    assert((state.buttons & RECON_BUTTON_SHARE) != 0);
}

static void test_detects_recon_guide_packet(void) {
    uint8_t packet[8] = {0x03, 0x20, 0x15, 0x04, 0x80, 0x00, 0x00, 0x00};
    uint8_t normal_packet[8] = {0x20, 0x00, 0x15, 0x20, 0x00, 0x00, 0x00, 0x00};
    uint8_t sequence = 0;

    assert(recon_is_xbox_guide_packet(packet, sizeof(packet), &sequence));
    assert(sequence == 0x15);
    assert(!recon_is_xbox_guide_packet(normal_packet, sizeof(normal_packet), &sequence));
}

static void test_rejects_non_input_packet(void) {
    uint8_t packet[8] = {0x03, 0x20, 0x01, 0x04, 0x80, 0x00, 0x00, 0x00};
    struct recon_state state = {0};

    assert(!recon_decode_input_packet(packet, sizeof(packet), &state));
}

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

static void test_hid_input_report_bytes_match_descriptor(void) {
    struct recon_state state = {
        .buttons = RECON_BUTTON_A | RECON_BUTTON_B | RECON_BUTTON_RB,
        .dpad_x = 1,
        .dpad_y = 0,
        .left_trigger = 2000,
        .right_trigger = 512,
        .left_x = -100,
        .left_y = 200,
        .right_x = -300,
        .right_y = 400
    };
    uint8_t report[RECON_HID_INPUT_REPORT_LEN] = {0};

    recon_pack_hid_input_report(&state, report);

#ifdef RECON_HID_XBOX_COMPAT
    assert(sizeof(report) == 19);
    assert(report[0] == 0x20);
    assert(report[1] == 0x00);
    assert(report[2] == 0x00);
    assert(report[3] == 0x00);
    assert(report[4] == 0x30);
    assert(report[5] == 0x28);
    assert(report[6] == 0xd0);
    assert(report[7] == 0x07);
    assert(report[8] == 0x00);
    assert(report[9] == 0x02);
    assert(report[10] == 0x9c);
    assert(report[11] == 0xff);
    assert(report[12] == 0xc8);
    assert(report[13] == 0x00);
    assert(report[14] == 0xd4);
    assert(report[15] == 0xfe);
    assert(report[16] == 0x90);
    assert(report[17] == 0x01);
    assert(report[18] == 0x00);
#else
    assert(sizeof(report) == 16);
    assert(report[0] == 1);
    assert(report[1] == (RECON_BUTTON_A | RECON_BUTTON_B | RECON_BUTTON_RB));
    assert(report[2] == 0);
    assert(report[3] == 2);
    assert(report[4] == 0x9c);
    assert(report[5] == 0xff);
    assert(report[6] == 0xc8);
    assert(report[7] == 0x00);
    assert(report[8] == 0xd4);
    assert(report[9] == 0xfe);
    assert(report[10] == 0x90);
    assert(report[11] == 0x01);
    assert(report[12] == 0xff);
    assert(report[13] == 0x03);
    assert(report[14] == 0x00);
    assert(report[15] == 0x02);
#endif
}

static void test_xbox_compat_hid_report_includes_share_button(void) {
    struct recon_state state = {
        .buttons = RECON_BUTTON_SHARE
    };
    uint8_t report[RECON_HID_INPUT_REPORT_LEN] = {0};

    recon_pack_hid_input_report(&state, report);

#ifdef RECON_HID_XBOX_COMPAT
    assert(report[18] == 0x01);
#else
    assert(report[1] == 0x00);
    assert(report[2] == 0x04);
#endif
}

static void test_xbox_compat_guide_report_pulse(void) {
    uint8_t report[RECON_HID_XBOX_GUIDE_REPORT_LEN] = {0};

    recon_pack_xbox_guide_input_report(0x15, true, report);

    assert(report[0] == RECON_HID_XBOX_GUIDE_REPORT_ID);
    assert(report[1] == 0x30);
    assert(report[2] == 0x15);
    assert(report[3] == 0x00);
    assert(report[4] == 0x01);
    assert(report[5] == 0x00);

    recon_pack_xbox_guide_input_report(0x15, false, report);
    assert(report[4] == 0x00);
}

static void test_xbox_rumble_output_report_is_packed_for_usb(void) {
    const uint8_t hid_payload[RECON_XBOXONE_RUMBLE_HID_PAYLOAD_LEN] = {
        0x00, 0x2a, 0x09, 0x00, 0x0f, 0x00,
        0x00, 0x64, 0x32, 0xff, 0x00, 0xff
    };
    const uint8_t hid_report[RECON_XBOXONE_RUMBLE_HID_REPORT_LEN] = {
        RECON_XBOXONE_RUMBLE_HID_REPORT_ID,
        0x00, 0x2a, 0x09, 0x00, 0x0f, 0x00,
        0x00, 0x64, 0x32, 0xff, 0x00, 0xff
    };
    const uint8_t expected_usb[RECON_XBOXONE_RUMBLE_USB_PACKET_LEN] = {
        0x09, 0x00, 0x2a, 0x09, 0x00, 0x0f, 0x00,
        0x00, 0x64, 0x32, 0xff, 0x00, 0xff
    };
    uint8_t usb_packet[RECON_XBOXONE_RUMBLE_USB_PACKET_LEN] = {0};

    assert(recon_pack_xbox_rumble_usb_packet(
        RECON_XBOXONE_RUMBLE_HID_REPORT_ID,
        hid_payload,
        sizeof(hid_payload),
        usb_packet
    ));
    assert(memcmp(usb_packet, expected_usb, sizeof(expected_usb)) == 0);

    memset(usb_packet, 0, sizeof(usb_packet));
    assert(recon_pack_xbox_rumble_usb_packet(0, hid_report, sizeof(hid_report), usb_packet));
    assert(memcmp(usb_packet, expected_usb, sizeof(expected_usb)) == 0);

    assert(!recon_pack_xbox_rumble_usb_packet(5, hid_payload, sizeof(hid_payload), usb_packet));
    assert(!recon_pack_xbox_rumble_usb_packet(
        RECON_XBOXONE_RUMBLE_HID_REPORT_ID,
        hid_payload,
        sizeof(hid_payload) - 1,
        usb_packet
    ));
}

static void test_hid_descriptor_uses_report_id_hat_null_state_and_clears_physical_range_before_axes(void) {
    size_t descriptor_len = 0;
    const uint8_t *descriptor = recon_hid_descriptor(&descriptor_len);
#ifdef RECON_HID_XBOX_COMPAT
    const uint8_t report_id[] = {0x85, 0x20};
    const uint8_t guide_input[] = {
        0x85, 0x07,
        0x09, 0x07,
        0x75, 0x08,
        0x95, 0x05,
        0x81, 0x02
    };
    const uint8_t xbox_input[] = {
        0x85, 0x20,
        0x09, 0x20,
        0x75, 0x08,
        0x95, 0x12,
        0x81, 0x02
    };

    assert(RECON_HID_INPUT_REPORT_LEN == 19);
    assert(RECON_HID_XBOX_GUIDE_REPORT_LEN == 6);
    assert(find_bytes(descriptor, descriptor_len, report_id, sizeof(report_id)) != NULL);
    assert(find_bytes(descriptor, descriptor_len, guide_input, sizeof(guide_input)) != NULL);
    assert(find_bytes(descriptor, descriptor_len, xbox_input, sizeof(xbox_input)) != NULL);
#else
    const uint8_t report_id[] = {0x85, 0x01};
    const uint8_t hat_input[] = {
        0x09, 0x39,
        0x15, 0x00,
        0x25, 0x07,
        0x35, 0x00,
        0x46, 0x3B, 0x01,
        0x65, 0x14,
        0x75, 0x08,
        0x95, 0x01,
        0x81, 0x42
    };
    const uint8_t axis_usage[] = {0x09, 0x30};
    const uint8_t clear_physical_minimum[] = {0x35, 0x00};
    const uint8_t clear_physical_maximum[] = {0x46, 0x00, 0x00};

    assert(find_bytes(descriptor, descriptor_len, report_id, sizeof(report_id)) != NULL);

    const uint8_t *hat = find_bytes(descriptor, descriptor_len, hat_input, sizeof(hat_input));
    assert(hat != NULL);

    size_t after_hat_offset = (size_t)(hat - descriptor) + sizeof(hat_input);
    const uint8_t *after_hat = descriptor + after_hat_offset;
    size_t after_hat_len = descriptor_len - after_hat_offset;
    const uint8_t *axis = find_bytes(after_hat, after_hat_len, axis_usage, sizeof(axis_usage));
    assert(axis != NULL);

    size_t gap_len = (size_t)(axis - after_hat);
    assert(find_bytes(after_hat, gap_len, clear_physical_minimum, sizeof(clear_physical_minimum)) != NULL);
    assert(find_bytes(after_hat, gap_len, clear_physical_maximum, sizeof(clear_physical_maximum)) != NULL);
#endif
}

static void test_game_controller_event_mapping_uses_fixed_point_values(void) {
    struct recon_state state = {
        .buttons = RECON_BUTTON_A | RECON_BUTTON_X | RECON_BUTTON_LB | RECON_BUTTON_RS,
        .dpad_x = -1,
        .dpad_y = -1,
        .left_trigger = 1023,
        .right_trigger = 512,
        .left_x = -32768,
        .left_y = 32767,
        .right_x = 0,
        .right_y = -16384
    };
    struct recon_game_controller_event event = {0};

    recon_pack_game_controller_event(&state, &event);

    assert(event.dpad_up == RECON_FIXED_ONE);
    assert(event.dpad_down == 0);
    assert(event.dpad_left == RECON_FIXED_ONE);
    assert(event.dpad_right == 0);
    assert(event.face_a == RECON_FIXED_ONE);
    assert(event.face_b == 0);
    assert(event.face_x == RECON_FIXED_ONE);
    assert(event.face_y == 0);
    assert(event.shoulder_l1 == RECON_FIXED_ONE);
    assert(event.shoulder_r1 == 0);
    assert(event.shoulder_l2 == RECON_FIXED_ONE);
    assert(event.shoulder_r2 > 0);
    assert(event.shoulder_r2 < RECON_FIXED_ONE);
    assert(event.joystick_x == -RECON_FIXED_ONE);
    assert(event.joystick_y == RECON_FIXED_ONE);
    assert(event.joystick_z == 0);
    assert(event.joystick_rz == -(RECON_FIXED_ONE / 2));
    assert(!event.thumbstick_button_left);
    assert(event.thumbstick_button_right);
}

static void test_button_name_formatting(void) {
    char buffer[64] = {0};

    recon_format_buttons(RECON_BUTTON_A | RECON_BUTTON_RB | RECON_BUTTON_MENU, buffer, sizeof(buffer));
    assert(strcmp(buffer, "Menu,A,RB") == 0);

    recon_format_buttons(0, buffer, sizeof(buffer));
    assert(strcmp(buffer, "none") == 0);

    memset(buffer, 0, sizeof(buffer));
    recon_format_buttons(RECON_BUTTON_A | RECON_BUTTON_B | RECON_BUTTON_X, buffer, 5);
    assert(strcmp(buffer, "A,B") == 0);
}

static void test_usb_error_names(void) {
    assert(strcmp(recon_usb_error_name(0), "OK") == 0);
    assert(strcmp(recon_usb_error_name(-1004), "controller not openable") == 0);
    assert(strcmp(recon_usb_error_name(-1005), "claim interface failed") == 0);
    assert(strcmp(recon_usb_error_name(-1006), "Xbox init failed") == 0);
}

static void test_scan_usb_configuration_finds_xbox_endpoints(void) {
    const uint8_t config[] = {
        0x09, 0x02, 0x20, 0x00, 0x01, 0x01, 0x00, 0xa0, 0xfa,
        0x09, 0x04, 0x00, 0x00, 0x02, 0xff, 0x47, 0xd0, 0x00,
        0x07, 0x05, 0x81, 0x03, 0x40, 0x00, 0x04,
        0x07, 0x05, 0x01, 0x03, 0x40, 0x00, 0x04
    };
    struct recon_usb_endpoint_summary summary = {0};

    assert(recon_scan_usb_configuration(config, sizeof(config), &summary));
    assert(summary.interface_count == 1);
    assert(summary.endpoint_count == 2);
    assert(summary.interface_number == 0);
    assert(summary.interface_class == 0xff);
    assert(summary.interface_subclass == 0x47);
    assert(summary.interface_protocol == 0xd0);
    assert(summary.has_input);
    assert(summary.input_endpoint == RECON_XBOXONE_IN_ENDPOINT);
    assert(summary.input_attributes == 0x03);
    assert(summary.input_max_packet_size == 64);
    assert(summary.input_interval == 4);
    assert(summary.has_output);
    assert(summary.output_endpoint == RECON_XBOXONE_OUT_ENDPOINT);
    assert(summary.output_attributes == 0x03);
    assert(summary.output_max_packet_size == 64);
    assert(summary.output_interval == 4);
}

static void test_scan_usb_configuration_rejects_malformed_descriptor(void) {
    const uint8_t config[] = {
        0x09, 0x02, 0x10, 0x00, 0x01, 0x01, 0x00, 0xa0, 0xfa,
        0x00, 0x04
    };
    struct recon_usb_endpoint_summary summary = {0};

    assert(!recon_scan_usb_configuration(config, sizeof(config), &summary));
}

static void test_scan_usb_configuration_keeps_endpoints_on_same_interface(void) {
    const uint8_t config[] = {
        0x09, 0x02, 0x30, 0x00, 0x02, 0x01, 0x00, 0xa0, 0xfa,
        0x09, 0x04, 0x00, 0x00, 0x01, 0x01, 0x01, 0x00, 0x00,
        0x07, 0x05, 0x82, 0x01, 0xc0, 0x00, 0x01,
        0x09, 0x04, 0x01, 0x00, 0x02, 0xff, 0x47, 0xd0, 0x00,
        0x07, 0x05, 0x83, 0x03, 0x40, 0x00, 0x04,
        0x07, 0x05, 0x03, 0x03, 0x40, 0x00, 0x04
    };
    struct recon_usb_endpoint_summary summary = {0};

    assert(recon_scan_usb_configuration(config, sizeof(config), &summary));
    assert(summary.interface_count == 2);
    assert(summary.endpoint_count == 3);
    assert(summary.interface_number == 1);
    assert(summary.interface_class == 0xff);
    assert(summary.interface_subclass == 0x47);
    assert(summary.interface_protocol == 0xd0);
    assert(summary.input_endpoint == 0x83);
    assert(summary.output_endpoint == 0x03);
}

int main(void) {
    test_decode_standard_xbox_packet();
    test_decode_xbox_series_share_button();
    test_detects_recon_guide_packet();
    test_rejects_non_input_packet();
    test_hid_report_packing();
    test_hid_input_report_bytes_match_descriptor();
    test_xbox_compat_hid_report_includes_share_button();
    test_xbox_compat_guide_report_pulse();
    test_xbox_rumble_output_report_is_packed_for_usb();
    test_hid_descriptor_uses_report_id_hat_null_state_and_clears_physical_range_before_axes();
    test_game_controller_event_mapping_uses_fixed_point_values();
    test_button_name_formatting();
    test_usb_error_names();
    test_scan_usb_configuration_finds_xbox_endpoints();
    test_scan_usb_configuration_rejects_malformed_descriptor();
    test_scan_usb_configuration_keeps_endpoints_on_same_interface();
    puts("core tests passed");
    return 0;
}
