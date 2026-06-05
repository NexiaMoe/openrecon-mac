#include "recon_core.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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
    test_rejects_non_input_packet();
    test_hid_report_packing();
    test_button_name_formatting();
    test_usb_error_names();
    test_scan_usb_configuration_finds_xbox_endpoints();
    test_scan_usb_configuration_rejects_malformed_descriptor();
    test_scan_usb_configuration_keeps_endpoints_on_same_interface();
    puts("core tests passed");
    return 0;
}
