#include "recon_core.h"

#include <string.h>

#define RECON_USB_DESCRIPTOR_TYPE_CONFIGURATION 0x02
#define RECON_USB_DESCRIPTOR_TYPE_INTERFACE 0x04
#define RECON_USB_DESCRIPTOR_TYPE_ENDPOINT 0x05
#define RECON_USB_ENDPOINT_DIRECTION_IN 0x80

static bool descriptor_bounds_ok(const uint8_t *data, size_t len, size_t offset) {
    if (offset + 2 > len) return false;
    if (data[offset] < 2) return false;
    if (offset + data[offset] > len) return false;
    return true;
}

static void record_endpoint(
    struct recon_usb_endpoint_summary *summary,
    const uint8_t *descriptor
) {
    uint8_t endpoint = descriptor[2];
    bool is_input = (endpoint & RECON_USB_ENDPOINT_DIRECTION_IN) != 0;

    summary->endpoint_count++;
    if (is_input && !summary->has_input) {
        summary->input_endpoint = endpoint;
        summary->input_attributes = descriptor[3];
        summary->input_max_packet_size = recon_read_le16(descriptor + 4);
        summary->input_interval = descriptor[6];
        summary->has_input = true;
    } else if (!is_input && !summary->has_output) {
        summary->output_endpoint = endpoint;
        summary->output_attributes = descriptor[3];
        summary->output_max_packet_size = recon_read_le16(descriptor + 4);
        summary->output_interval = descriptor[6];
        summary->has_output = true;
    }
}

static int interface_score(const struct recon_usb_endpoint_summary *summary) {
    if (!summary->has_input || !summary->has_output) return 0;
    return summary->interface_class == 0xff ? 2 : 1;
}

static void copy_selected_interface(
    struct recon_usb_endpoint_summary *out,
    const struct recon_usb_endpoint_summary *candidate
) {
    size_t interface_count = out->interface_count;
    size_t endpoint_count = out->endpoint_count;

    *out = *candidate;
    out->interface_count = interface_count;
    out->endpoint_count = endpoint_count;
}

bool recon_scan_usb_configuration(
    const uint8_t *data,
    size_t len,
    struct recon_usb_endpoint_summary *out
) {
    size_t total_len;
    size_t offset;
    struct recon_usb_endpoint_summary current = {0};
    int best_score = 0;

    if (data == NULL || out == NULL || len < 9) return false;
    if (data[0] < 9 || data[1] != RECON_USB_DESCRIPTOR_TYPE_CONFIGURATION) return false;

    total_len = recon_read_le16(data + 2);
    if (total_len < 9 || total_len > len) return false;

    memset(out, 0, sizeof(*out));
    out->configuration_value = data[5];
    for (offset = 0; offset < total_len;) {
        const uint8_t *descriptor;
        uint8_t descriptor_len;
        uint8_t descriptor_type;

        if (!descriptor_bounds_ok(data, total_len, offset)) return false;

        descriptor = data + offset;
        descriptor_len = descriptor[0];
        descriptor_type = descriptor[1];

        if (descriptor_type == RECON_USB_DESCRIPTOR_TYPE_INTERFACE) {
            int current_score = interface_score(&current);
            if (descriptor_len < 9) return false;

            if (current_score > best_score) {
                copy_selected_interface(out, &current);
                best_score = current_score;
            }

            out->interface_count++;
            memset(&current, 0, sizeof(current));
            current.configuration_value = out->configuration_value;
            current.interface_number = descriptor[2];
            current.alternate_setting = descriptor[3];
            current.interface_class = descriptor[5];
            current.interface_subclass = descriptor[6];
            current.interface_protocol = descriptor[7];
        } else if (descriptor_type == RECON_USB_DESCRIPTOR_TYPE_ENDPOINT) {
            if (descriptor_len < 7) return false;
            out->endpoint_count++;
            if (out->interface_count > 0) {
                record_endpoint(&current, descriptor);
                current.endpoint_count = out->endpoint_count;
                current.interface_count = out->interface_count;
            }
        }

        offset += descriptor_len;
    }

    if (interface_score(&current) > best_score) {
        copy_selected_interface(out, &current);
    }

    return out->interface_count > 0;
}
