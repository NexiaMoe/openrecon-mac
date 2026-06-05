#include "recon_core.h"

#include <string.h>

uint16_t recon_read_le16(const uint8_t *data) {
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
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
    if (len > 18 && (data[18] & 0x01)) out->buttons |= RECON_BUTTON_SHARE;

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

bool recon_is_xbox_guide_packet(const uint8_t *data, size_t len, uint8_t *sequence) {
    if (data == NULL || len != 8) {
        return false;
    }
    if (data[0] != 0x03 || data[1] != 0x20 || data[3] != 0x04) {
        return false;
    }
    if (data[4] != 0x80 || data[5] != 0x00 || data[6] != 0x00 || data[7] != 0x00) {
        return false;
    }

    if (sequence != NULL) {
        *sequence = data[2];
    }
    return true;
}
