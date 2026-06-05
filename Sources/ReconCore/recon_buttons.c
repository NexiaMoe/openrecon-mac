#include "recon_core.h"

#include <string.h>

struct recon_button_name {
    uint16_t mask;
    const char *name;
};

static const struct recon_button_name kReconButtonNames[] = {
    { RECON_BUTTON_MENU, "Menu" },
    { RECON_BUTTON_VIEW, "View" },
    { RECON_BUTTON_A, "A" },
    { RECON_BUTTON_B, "B" },
    { RECON_BUTTON_X, "X" },
    { RECON_BUTTON_Y, "Y" },
    { RECON_BUTTON_LB, "LB" },
    { RECON_BUTTON_RB, "RB" },
    { RECON_BUTTON_LS, "LS" },
    { RECON_BUTTON_RS, "RS" },
    { RECON_BUTTON_SHARE, "Share" }
};

static bool recon_append_button_name(char *out, size_t out_len, size_t *used, const char *name, bool first) {
    const size_t name_len = strlen(name);
    const size_t comma_len = first ? 0 : 1;
    if (*used + comma_len + name_len + 1 > out_len) {
        return false;
    }

    if (!first) {
        out[(*used)++] = ',';
    }
    memcpy(out + *used, name, name_len);
    *used += name_len;
    out[*used] = '\0';
    return true;
}

void recon_format_buttons(uint16_t buttons, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return;
    }

    out[0] = '\0';
    if (buttons == 0) {
        (void)recon_append_button_name(out, out_len, &(size_t){0}, "none", true);
        return;
    }

    size_t used = 0;
    bool first = true;
    for (size_t i = 0; i < sizeof(kReconButtonNames) / sizeof(kReconButtonNames[0]); i++) {
        if ((buttons & kReconButtonNames[i].mask) == 0) {
            continue;
        }
        if (!recon_append_button_name(out, out_len, &used, kReconButtonNames[i].name, first)) {
            break;
        }
        first = false;
    }
}
