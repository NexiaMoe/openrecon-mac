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

static void test_usb_error_names(void) {
    assert(strcmp(recon_usb_error_name(0), "OK") == 0);
    assert(strcmp(recon_usb_error_name(-1004), "controller not openable") == 0);
    assert(strcmp(recon_usb_error_name(-1005), "claim interface failed") == 0);
    assert(strcmp(recon_usb_error_name(-1006), "Xbox init failed") == 0);
}

int main(void) {
    test_decode_standard_xbox_packet();
    test_rejects_non_input_packet();
    test_hid_report_packing();
    test_usb_error_names();
    puts("core tests passed");
    return 0;
}
