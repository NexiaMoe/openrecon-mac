#include <errno.h>
#include <libusb.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RECON_VID 0x10f5
#define RECON_PID 0x7008
#define DEFAULT_READ_SECONDS 10
#define DEFAULT_TIMEOUT_MS 250
#define XBOXONE_OUT_ENDPOINT 0x01

struct endpoint_info {
    int interface_number;
    int alternate_setting;
    uint8_t address;
    uint8_t transfer_type;
    uint16_t max_packet_size;
    uint8_t interval;
};

static uint16_t read_le16(const uint8_t *data) {
    return (uint16_t)data[0] | ((uint16_t)data[1] << 8);
}

static int16_t read_s16_le(const uint8_t *data) {
    return (int16_t)read_le16(data);
}

static const char *usb_speed_name(int speed) {
    switch (speed) {
    case LIBUSB_SPEED_LOW:
        return "low";
    case LIBUSB_SPEED_FULL:
        return "full";
    case LIBUSB_SPEED_HIGH:
        return "high";
    case LIBUSB_SPEED_SUPER:
        return "super";
    case LIBUSB_SPEED_SUPER_PLUS:
        return "super-plus";
    default:
        return "unknown";
    }
}

static const char *transfer_type_name(uint8_t transfer_type) {
    switch (transfer_type) {
    case LIBUSB_TRANSFER_TYPE_CONTROL:
        return "control";
    case LIBUSB_TRANSFER_TYPE_ISOCHRONOUS:
        return "isochronous";
    case LIBUSB_TRANSFER_TYPE_BULK:
        return "bulk";
    case LIBUSB_TRANSFER_TYPE_INTERRUPT:
        return "interrupt";
    default:
        return "unknown";
    }
}

static const char *direction_name(uint8_t endpoint_address) {
    return (endpoint_address & LIBUSB_ENDPOINT_IN) ? "IN" : "OUT";
}

static void format_hex(const uint8_t *data, int length, char *out, size_t out_size) {
    size_t used = 0;

    if (out_size == 0) {
        return;
    }

    out[0] = '\0';
    for (int i = 0; i < length; i++) {
        int written = snprintf(out + used, out_size - used, "%s%02x", i == 0 ? "" : " ", data[i]);
        if (written < 0) {
            out[0] = '\0';
            return;
        }
        if ((size_t)written >= out_size - used) {
            out[out_size - 1] = '\0';
            return;
        }
        used += (size_t)written;
    }
}

static bool endpoint_is_readable(uint8_t endpoint_address, uint8_t transfer_type) {
    if ((endpoint_address & LIBUSB_ENDPOINT_IN) == 0) {
        return false;
    }
    return transfer_type == LIBUSB_TRANSFER_TYPE_INTERRUPT || transfer_type == LIBUSB_TRANSFER_TYPE_BULK;
}

static int run_self_test(void) {
    char hex[32];
    uint8_t data[] = {0x00, 0x01, 0x0f, 0xa5, 0xff};

    format_hex(data, (int)sizeof(data), hex, sizeof(hex));
    if (strcmp(hex, "00 01 0f a5 ff") != 0) {
        fprintf(stderr, "format_hex failed: %s\n", hex);
        return 1;
    }

    if (!endpoint_is_readable(0x81, LIBUSB_TRANSFER_TYPE_INTERRUPT)) {
        fprintf(stderr, "interrupt IN endpoint should be readable\n");
        return 1;
    }

    if (!endpoint_is_readable(0x82, LIBUSB_TRANSFER_TYPE_BULK)) {
        fprintf(stderr, "bulk IN endpoint should be readable\n");
        return 1;
    }

    if (endpoint_is_readable(0x01, LIBUSB_TRANSFER_TYPE_INTERRUPT)) {
        fprintf(stderr, "OUT endpoint should not be readable\n");
        return 1;
    }

    if (read_le16((const uint8_t[]){0x34, 0x12}) != 0x1234) {
        fprintf(stderr, "read_le16 failed\n");
        return 1;
    }

    if (read_s16_le((const uint8_t[]){0xff, 0x7f}) != 32767 ||
        read_s16_le((const uint8_t[]){0x00, 0x80}) != -32768) {
        fprintf(stderr, "read_s16_le failed\n");
        return 1;
    }

    printf("self-test passed\n");
    return 0;
}

static void print_usage(const char *argv0) {
    printf("Usage: %s [--seconds N] [--timeout-ms N] [--no-set-config] [--no-xbox-init] [--self-test]\n", argv0);
    printf("\n");
    printf("Probe Turtle Beach Recon Controller USB access on macOS.\n");
}

static int parse_positive_int(const char *value, const char *name) {
    char *end = NULL;
    long parsed;

    errno = 0;
    parsed = strtol(value, &end, 10);
    if (errno != 0 || end == value || *end != '\0' || parsed <= 0 || parsed > 60000) {
        fprintf(stderr, "Invalid %s: %s\n", name, value);
        return -1;
    }
    return (int)parsed;
}

static void print_device_descriptor(libusb_device *device) {
    struct libusb_device_descriptor desc;
    int rc = libusb_get_device_descriptor(device, &desc);
    if (rc != LIBUSB_SUCCESS) {
        fprintf(stderr, "libusb_get_device_descriptor failed: %s\n", libusb_error_name(rc));
        return;
    }

    printf("Device %04x:%04x\n", desc.idVendor, desc.idProduct);
    printf("  class/subclass/protocol: 0x%02x/0x%02x/0x%02x\n",
           desc.bDeviceClass, desc.bDeviceSubClass, desc.bDeviceProtocol);
    printf("  usb: %x.%02x device: %x.%02x configs: %u speed: %s\n",
           desc.bcdUSB >> 8, desc.bcdUSB & 0xff,
           desc.bcdDevice >> 8, desc.bcdDevice & 0xff,
           desc.bNumConfigurations, usb_speed_name(libusb_get_device_speed(device)));
}

static void print_endpoint_descriptor(const struct libusb_endpoint_descriptor *endpoint) {
    uint8_t type = endpoint->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK;
    printf("        endpoint 0x%02x %s type=%s max_packet=%u interval=%u\n",
           endpoint->bEndpointAddress,
           direction_name(endpoint->bEndpointAddress),
           transfer_type_name(type),
           endpoint->wMaxPacketSize,
           endpoint->bInterval);
}

static void print_config_descriptor(const struct libusb_config_descriptor *config) {
    printf("  config value=%u interfaces=%u attributes=0x%02x max_power=%umA\n",
           config->bConfigurationValue,
           config->bNumInterfaces,
           config->bmAttributes,
           config->MaxPower * 2);

    for (int i = 0; i < config->bNumInterfaces; i++) {
        const struct libusb_interface *iface = &config->interface[i];
        printf("    interface index=%d altsettings=%d\n", i, iface->num_altsetting);
        for (int j = 0; j < iface->num_altsetting; j++) {
            const struct libusb_interface_descriptor *alt = &iface->altsetting[j];
            printf("      alt=%u interface=%u class/subclass/protocol=0x%02x/0x%02x/0x%02x endpoints=%u\n",
                   alt->bAlternateSetting,
                   alt->bInterfaceNumber,
                   alt->bInterfaceClass,
                   alt->bInterfaceSubClass,
                   alt->bInterfaceProtocol,
                   alt->bNumEndpoints);
            for (int k = 0; k < alt->bNumEndpoints; k++) {
                print_endpoint_descriptor(&alt->endpoint[k]);
            }
        }
    }
}

static int collect_readable_endpoints(const struct libusb_config_descriptor *config,
                                      struct endpoint_info *endpoints,
                                      int max_endpoints) {
    int count = 0;

    for (int i = 0; i < config->bNumInterfaces; i++) {
        const struct libusb_interface *iface = &config->interface[i];
        for (int j = 0; j < iface->num_altsetting; j++) {
            const struct libusb_interface_descriptor *alt = &iface->altsetting[j];
            for (int k = 0; k < alt->bNumEndpoints; k++) {
                const struct libusb_endpoint_descriptor *ep = &alt->endpoint[k];
                uint8_t type = ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK;

                if (!endpoint_is_readable(ep->bEndpointAddress, type)) {
                    continue;
                }
                if (count >= max_endpoints) {
                    return count;
                }

                endpoints[count].interface_number = alt->bInterfaceNumber;
                endpoints[count].alternate_setting = alt->bAlternateSetting;
                endpoints[count].address = ep->bEndpointAddress;
                endpoints[count].transfer_type = type;
                endpoints[count].max_packet_size = ep->wMaxPacketSize;
                endpoints[count].interval = ep->bInterval;
                count++;
            }
        }
    }

    return count;
}

static void print_all_descriptors(libusb_device *device) {
    struct libusb_device_descriptor desc;
    int rc = libusb_get_device_descriptor(device, &desc);
    if (rc != LIBUSB_SUCCESS) {
        fprintf(stderr, "descriptor read failed: %s\n", libusb_error_name(rc));
        return;
    }

    for (uint8_t i = 0; i < desc.bNumConfigurations; i++) {
        struct libusb_config_descriptor *config = NULL;
        rc = libusb_get_config_descriptor(device, i, &config);
        if (rc != LIBUSB_SUCCESS) {
            fprintf(stderr, "config descriptor %u failed: %s\n", i, libusb_error_name(rc));
            continue;
        }
        print_config_descriptor(config);
        libusb_free_config_descriptor(config);
    }
}

static libusb_device_handle *find_and_open_device(libusb_context *ctx) {
    libusb_device **devices = NULL;
    libusb_device_handle *handle = NULL;
    ssize_t device_count = libusb_get_device_list(ctx, &devices);

    if (device_count < 0) {
        fprintf(stderr, "libusb_get_device_list failed: %s\n", libusb_error_name((int)device_count));
        return NULL;
    }

    printf("libusb device count: %zd\n", device_count);
    for (ssize_t i = 0; i < device_count; i++) {
        struct libusb_device_descriptor desc;
        int rc = libusb_get_device_descriptor(devices[i], &desc);
        if (rc != LIBUSB_SUCCESS) {
            continue;
        }

        if (desc.idVendor != RECON_VID || desc.idProduct != RECON_PID) {
            continue;
        }

        printf("matched target at bus=%u address=%u class/subclass/protocol=0x%02x/0x%02x/0x%02x\n",
               libusb_get_bus_number(devices[i]),
               libusb_get_device_address(devices[i]),
               desc.bDeviceClass,
               desc.bDeviceSubClass,
               desc.bDeviceProtocol);

        rc = libusb_open(devices[i], &handle);
        if (rc != LIBUSB_SUCCESS) {
            fprintf(stderr, "libusb_open matched target failed: %s\n", libusb_error_name(rc));
            handle = NULL;
        }
        break;
    }

    libusb_free_device_list(devices, 1);
    return handle;
}

static bool claim_interfaces(libusb_device_handle *handle,
                             const struct libusb_config_descriptor *config,
                             bool *claimed,
                             int claimed_size) {
    bool any_claimed = false;

    memset(claimed, 0, (size_t)claimed_size * sizeof(bool));
    for (int i = 0; i < config->bNumInterfaces; i++) {
        const struct libusb_interface *iface = &config->interface[i];
        if (iface->num_altsetting == 0) {
            continue;
        }

        int interface_number = iface->altsetting[0].bInterfaceNumber;
        if (interface_number < 0 || interface_number >= claimed_size) {
            continue;
        }

        int rc = libusb_claim_interface(handle, interface_number);
        if (rc == LIBUSB_SUCCESS) {
            claimed[interface_number] = true;
            any_claimed = true;
            printf("claimed interface %d\n", interface_number);
        } else {
            printf("claim interface %d failed: %s\n", interface_number, libusb_error_name(rc));
        }
    }

    return any_claimed;
}

static int read_endpoint_once(libusb_device_handle *handle,
                              const struct endpoint_info *endpoint,
                              unsigned int timeout_ms) {
    uint8_t buffer[1024];
    int transferred = 0;
    int length = endpoint->max_packet_size;
    int rc;

    if (length <= 0 || length > (int)sizeof(buffer)) {
        length = (int)sizeof(buffer);
    }

    if (endpoint->transfer_type == LIBUSB_TRANSFER_TYPE_INTERRUPT) {
        rc = libusb_interrupt_transfer(handle, endpoint->address, buffer, length, &transferred, timeout_ms);
    } else {
        rc = libusb_bulk_transfer(handle, endpoint->address, buffer, length, &transferred, timeout_ms);
    }

    if (rc == LIBUSB_SUCCESS && transferred > 0) {
        char hex[sizeof(buffer) * 3];
        format_hex(buffer, transferred, hex, sizeof(hex));

        if (transferred >= 18 && buffer[0] == 0x20) {
            int dpad_x = ((buffer[5] & 0x08) ? 1 : 0) - ((buffer[5] & 0x04) ? 1 : 0);
            int dpad_y = ((buffer[5] & 0x02) ? 1 : 0) - ((buffer[5] & 0x01) ? 1 : 0);
            printf("input seq=%u buttons=[%s%s%s%s%s%s%s%s%s%s] dpad=(%d,%d) "
                   "lt=%u rt=%u lx=%d ly=%d rx=%d ry=%d\n",
                   buffer[2],
                   (buffer[4] & 0x04) ? "menu " : "",
                   (buffer[4] & 0x08) ? "view " : "",
                   (buffer[4] & 0x10) ? "A " : "",
                   (buffer[4] & 0x20) ? "B " : "",
                   (buffer[4] & 0x40) ? "X " : "",
                   (buffer[4] & 0x80) ? "Y " : "",
                   (buffer[5] & 0x10) ? "LB " : "",
                   (buffer[5] & 0x20) ? "RB " : "",
                   (buffer[5] & 0x40) ? "LS " : "",
                   (buffer[5] & 0x80) ? "RS " : "",
                   dpad_x,
                   dpad_y,
                   read_le16(buffer + 6),
                   read_le16(buffer + 8),
                   read_s16_le(buffer + 10),
                   read_s16_le(buffer + 12),
                   read_s16_le(buffer + 14),
                   read_s16_le(buffer + 16));
        } else {
            printf("packet iface=%d ep=0x%02x type=%s len=%d data=%s\n",
                   endpoint->interface_number,
                   endpoint->address,
                   transfer_type_name(endpoint->transfer_type),
                   transferred,
                   hex);
        }
        return 1;
    }

    if (rc != LIBUSB_ERROR_TIMEOUT) {
        printf("read iface=%d ep=0x%02x type=%s failed: %s\n",
               endpoint->interface_number,
               endpoint->address,
               transfer_type_name(endpoint->transfer_type),
               libusb_error_name(rc));
    }

    return 0;
}

static bool send_xboxone_init(libusb_device_handle *handle, unsigned int timeout_ms) {
    static const uint8_t xboxone_power_on[] = {0x05, 0x20, 0x00, 0x01, 0x00};
    uint8_t buffer[64];
    int transferred = 0;
    int rc;

    memset(buffer, 0, sizeof(buffer));
    memcpy(buffer, xboxone_power_on, sizeof(xboxone_power_on));

    rc = libusb_interrupt_transfer(handle, XBOXONE_OUT_ENDPOINT, buffer,
                                   (int)sizeof(xboxone_power_on),
                                   &transferred, timeout_ms);
    if (rc != LIBUSB_SUCCESS) {
        printf("xbox init write failed ep=0x%02x: %s\n", XBOXONE_OUT_ENDPOINT, libusb_error_name(rc));
        return false;
    }

    printf("xbox init write ep=0x%02x len=%d: ok\n", XBOXONE_OUT_ENDPOINT, transferred);
    return true;
}

static int run_probe(int seconds, int timeout_ms, bool set_config, bool xbox_init) {
    libusb_context *ctx = NULL;
    libusb_device_handle *handle = NULL;
    libusb_device *device;
    struct libusb_config_descriptor *active_config = NULL;
    struct endpoint_info endpoints[32];
    bool claimed[32];
    int endpoint_count = 0;
    int packets = 0;
    int rc;

    rc = libusb_init(&ctx);
    if (rc != LIBUSB_SUCCESS) {
        fprintf(stderr, "libusb_init failed: %s\n", libusb_error_name(rc));
        return 1;
    }

    libusb_set_option(ctx, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_NONE);

    handle = find_and_open_device(ctx);
    if (handle == NULL) {
        fprintf(stderr, "Could not open %04x:%04x. Check USB permission/client ownership and replug the controller.\n",
                RECON_VID, RECON_PID);
        libusb_exit(ctx);
        return 1;
    }

    device = libusb_get_device(handle);
    print_device_descriptor(device);

    int current_config = -1;
    rc = libusb_get_configuration(handle, &current_config);
    if (rc == LIBUSB_SUCCESS) {
        printf("current configuration: %d\n", current_config);
    } else {
        printf("current configuration read failed: %s\n", libusb_error_name(rc));
    }

    printf("available descriptors:\n");
    print_all_descriptors(device);

    if (set_config) {
        rc = libusb_set_configuration(handle, 1);
        if (rc == LIBUSB_SUCCESS) {
            printf("set configuration 1: ok\n");
        } else {
            printf("set configuration 1 failed: %s\n", libusb_error_name(rc));
        }
    }

    rc = libusb_get_active_config_descriptor(device, &active_config);
    if (rc != LIBUSB_SUCCESS) {
        printf("active config descriptor failed: %s\n", libusb_error_name(rc));
        libusb_close(handle);
        libusb_exit(ctx);
        return 1;
    }

    printf("active descriptor after setup:\n");
    print_config_descriptor(active_config);

    if (!claim_interfaces(handle, active_config, claimed, (int)(sizeof(claimed) / sizeof(claimed[0])))) {
        printf("no interfaces claimed; cannot read input endpoints\n");
        libusb_free_config_descriptor(active_config);
        libusb_close(handle);
        libusb_exit(ctx);
        return 1;
    }

    if (xbox_init) {
        send_xboxone_init(handle, (unsigned int)timeout_ms);
    }

    endpoint_count = collect_readable_endpoints(active_config, endpoints,
                                                (int)(sizeof(endpoints) / sizeof(endpoints[0])));
    printf("readable IN endpoints: %d\n", endpoint_count);
    for (int i = 0; i < endpoint_count; i++) {
        printf("  iface=%d alt=%d ep=0x%02x type=%s max_packet=%u interval=%u\n",
               endpoints[i].interface_number,
               endpoints[i].alternate_setting,
               endpoints[i].address,
               transfer_type_name(endpoints[i].transfer_type),
               endpoints[i].max_packet_size,
               endpoints[i].interval);
    }

    if (endpoint_count > 0) {
        time_t end_time = time(NULL) + seconds;
        printf("reading for %d seconds; press buttons and move sticks now\n", seconds);
        while (time(NULL) < end_time) {
            for (int i = 0; i < endpoint_count; i++) {
                packets += read_endpoint_once(handle, &endpoints[i], (unsigned int)timeout_ms);
            }
        }
    }

    printf("packets read: %d\n", packets);

    for (int i = 0; i < (int)(sizeof(claimed) / sizeof(claimed[0])); i++) {
        if (claimed[i]) {
            libusb_release_interface(handle, i);
        }
    }
    libusb_free_config_descriptor(active_config);
    libusb_close(handle);
    libusb_exit(ctx);

    return 0;
}

int main(int argc, char **argv) {
    int seconds = DEFAULT_READ_SECONDS;
    int timeout_ms = DEFAULT_TIMEOUT_MS;
    bool set_config = true;
    bool xbox_init = true;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) {
            return run_self_test();
        }
        if (strcmp(argv[i], "--no-set-config") == 0) {
            set_config = false;
            continue;
        }
        if (strcmp(argv[i], "--no-xbox-init") == 0) {
            xbox_init = false;
            continue;
        }
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) {
            seconds = parse_positive_int(argv[++i], "seconds");
            if (seconds < 0) {
                return 2;
            }
            continue;
        }
        if (strcmp(argv[i], "--timeout-ms") == 0 && i + 1 < argc) {
            timeout_ms = parse_positive_int(argv[++i], "timeout-ms");
            if (timeout_ms < 0) {
                return 2;
            }
            continue;
        }

        fprintf(stderr, "Unknown argument: %s\n", argv[i]);
        print_usage(argv[0]);
        return 2;
    }

    return run_probe(seconds, timeout_ms, set_config, xbox_init);
}
