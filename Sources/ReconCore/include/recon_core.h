#ifndef RECON_CORE_H
#define RECON_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RECON_VID 0x10f5
#define RECON_PID 0x7008
#define RECON_XBOXONE_OUT_ENDPOINT 0x01
#define RECON_XBOXONE_IN_ENDPOINT 0x81
#define RECON_XBOXONE_POWER_ON_LEN 5
#define RECON_XBOXONE_RUMBLE_HID_REPORT_ID 0x01
#define RECON_XBOXONE_RUMBLE_HID_PAYLOAD_LEN 12
#define RECON_XBOXONE_RUMBLE_HID_REPORT_LEN 13
#define RECON_XBOXONE_RUMBLE_USB_PACKET_LEN 13
#define RECON_HID_INPUT_REPORT_ID 1
#define RECON_HID_GENERIC_INPUT_REPORT_LEN 16
#define RECON_HID_XBOX_INPUT_REPORT_ID 0x20
#define RECON_HID_XBOX_INPUT_REPORT_LEN 19
#define RECON_HID_XBOX_GUIDE_REPORT_ID 0x07
#define RECON_HID_XBOX_GUIDE_REPORT_LEN 6
#ifdef RECON_HID_XBOX_COMPAT
#define RECON_HID_INPUT_REPORT_LEN RECON_HID_XBOX_INPUT_REPORT_LEN
#else
#define RECON_HID_INPUT_REPORT_LEN RECON_HID_GENERIC_INPUT_REPORT_LEN
#endif
#define RECON_FIXED_ONE 65536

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
    RECON_BUTTON_RS = 1u << 9,
    RECON_BUTTON_SHARE = 1u << 10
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

struct recon_game_controller_event {
    int32_t dpad_up;
    int32_t dpad_down;
    int32_t dpad_left;
    int32_t dpad_right;
    int32_t face_x;
    int32_t face_y;
    int32_t face_a;
    int32_t face_b;
    int32_t shoulder_l1;
    int32_t shoulder_r1;
    int32_t shoulder_l2;
    int32_t shoulder_r2;
    int32_t joystick_x;
    int32_t joystick_y;
    int32_t joystick_z;
    int32_t joystick_rz;
    bool thumbstick_button_left;
    bool thumbstick_button_right;
    int32_t shoulder_l4;
    int32_t shoulder_r4;
    int32_t bottom_m1;
    int32_t bottom_m2;
    int32_t bottom_m3;
    int32_t bottom_m4;
};

struct recon_usb_endpoint_summary {
    size_t interface_count;
    size_t endpoint_count;
    uint8_t configuration_value;
    uint8_t interface_number;
    uint8_t alternate_setting;
    uint8_t interface_class;
    uint8_t interface_subclass;
    uint8_t interface_protocol;
    uint8_t input_endpoint;
    uint8_t input_attributes;
    uint16_t input_max_packet_size;
    uint8_t input_interval;
    uint8_t output_endpoint;
    uint8_t output_attributes;
    uint16_t output_max_packet_size;
    uint8_t output_interval;
    bool has_input;
    bool has_output;
};

uint16_t recon_read_le16(const uint8_t *data);
int16_t recon_read_s16_le(const uint8_t *data);
bool recon_decode_input_packet(const uint8_t *data, size_t len, struct recon_state *out);
bool recon_is_xbox_guide_packet(const uint8_t *data, size_t len, uint8_t *sequence);
void recon_format_buttons(uint16_t buttons, char *out, size_t out_len);
bool recon_scan_usb_configuration(const uint8_t *data, size_t len, struct recon_usb_endpoint_summary *out);
uint8_t recon_hat_from_dpad(int8_t dpad_x, int8_t dpad_y);
void recon_pack_hid_report(const struct recon_state *state, struct recon_hid_report *out);
void recon_pack_hid_input_report(const struct recon_state *state, uint8_t out[RECON_HID_INPUT_REPORT_LEN]);
void recon_pack_xbox_guide_input_report(uint8_t sequence, bool pressed, uint8_t out[RECON_HID_XBOX_GUIDE_REPORT_LEN]);
bool recon_pack_xbox_rumble_usb_packet(uint8_t report_id, const uint8_t *report, size_t report_len, uint8_t out[RECON_XBOXONE_RUMBLE_USB_PACKET_LEN]);
void recon_pack_game_controller_event(const struct recon_state *state, struct recon_game_controller_event *out);
const uint8_t *recon_hid_descriptor(size_t *len);

struct recon_usb_device;

typedef void (*recon_input_callback)(const struct recon_state *state, void *context);

int recon_usb_open(struct recon_usb_device **out);
int recon_usb_send_init(struct recon_usb_device *device);
int recon_usb_read_loop(struct recon_usb_device *device, recon_input_callback callback, void *context);
void recon_usb_close(struct recon_usb_device *device);
const char *recon_usb_error_name(int code);

#ifdef __cplusplus
}
#endif

#endif
