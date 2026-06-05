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

struct recon_usb_device;

typedef void (*recon_input_callback)(const struct recon_state *state, void *context);

int recon_usb_open(struct recon_usb_device **out);
int recon_usb_send_init(struct recon_usb_device *device);
int recon_usb_read_loop(struct recon_usb_device *device, recon_input_callback callback, void *context);
void recon_usb_close(struct recon_usb_device *device);
const char *recon_usb_error_name(int code);

#endif
