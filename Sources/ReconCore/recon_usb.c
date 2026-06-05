#include "recon_core.h"

#include <libusb.h>
#include <stdlib.h>

#define RECON_USB_TIMEOUT_MS 250
#define RECON_USB_ERROR_INVALID_ARGUMENT -1001
#define RECON_USB_ERROR_ALLOCATION_FAILED -1002
#define RECON_USB_ERROR_INIT_FAILED -1003
#define RECON_USB_ERROR_NOT_OPENABLE -1004
#define RECON_USB_ERROR_CLAIM_INTERFACE_FAILED -1005
#define RECON_USB_ERROR_XBOX_INIT_FAILED -1006

struct recon_usb_device {
    libusb_context *context;
    libusb_device_handle *handle;
};

static libusb_device_handle *find_and_open(libusb_context *context) {
    libusb_device **devices = NULL;
    libusb_device_handle *handle = NULL;
    ssize_t count = libusb_get_device_list(context, &devices);
    if (count < 0) {
        return NULL;
    }

    for (ssize_t i = 0; i < count; i++) {
        struct libusb_device_descriptor desc;
        if (libusb_get_device_descriptor(devices[i], &desc) != LIBUSB_SUCCESS) {
            continue;
        }
        if (desc.idVendor == RECON_VID && desc.idProduct == RECON_PID) {
            if (libusb_open(devices[i], &handle) != LIBUSB_SUCCESS) {
                handle = NULL;
            }
            break;
        }
    }

    libusb_free_device_list(devices, 1);
    return handle;
}

int recon_usb_open(struct recon_usb_device **out) {
    struct recon_usb_device *device;
    if (out == NULL) return RECON_USB_ERROR_INVALID_ARGUMENT;

    device = calloc(1, sizeof(*device));
    if (device == NULL) return RECON_USB_ERROR_ALLOCATION_FAILED;

    if (libusb_init(&device->context) != LIBUSB_SUCCESS) {
        free(device);
        return RECON_USB_ERROR_INIT_FAILED;
    }
    libusb_set_option(device->context, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_NONE);

    device->handle = find_and_open(device->context);
    if (device->handle == NULL) {
        libusb_exit(device->context);
        free(device);
        return RECON_USB_ERROR_NOT_OPENABLE;
    }

    libusb_set_configuration(device->handle, 1);
    if (libusb_claim_interface(device->handle, 0) != LIBUSB_SUCCESS) {
        libusb_close(device->handle);
        libusb_exit(device->context);
        free(device);
        return RECON_USB_ERROR_CLAIM_INTERFACE_FAILED;
    }

    *out = device;
    return 0;
}

int recon_usb_send_init(struct recon_usb_device *device) {
    static uint8_t init[] = {0x05, 0x20, 0x00, 0x01, 0x00};
    int transferred = 0;
    int rc;
    if (device == NULL || device->handle == NULL) return RECON_USB_ERROR_INVALID_ARGUMENT;

    rc = libusb_interrupt_transfer(
        device->handle,
        RECON_XBOXONE_OUT_ENDPOINT,
        init,
        (int)sizeof(init),
        &transferred,
        RECON_USB_TIMEOUT_MS
    );
    return rc == LIBUSB_SUCCESS && transferred == (int)sizeof(init) ? 0 : RECON_USB_ERROR_XBOX_INIT_FAILED;
}

int recon_usb_read_loop(struct recon_usb_device *device, recon_input_callback callback, void *context) {
    uint8_t buffer[64];
    if (device == NULL || device->handle == NULL || callback == NULL) return RECON_USB_ERROR_INVALID_ARGUMENT;

    for (;;) {
        int transferred = 0;
        int rc = libusb_interrupt_transfer(
            device->handle,
            RECON_XBOXONE_IN_ENDPOINT,
            buffer,
            (int)sizeof(buffer),
            &transferred,
            RECON_USB_TIMEOUT_MS
        );

        if (rc == LIBUSB_ERROR_TIMEOUT) {
            continue;
        }
        if (rc != LIBUSB_SUCCESS) {
            return rc;
        }

        struct recon_state state;
        if (recon_decode_input_packet(buffer, (size_t)transferred, &state)) {
            callback(&state, context);
        }
    }
}

void recon_usb_close(struct recon_usb_device *device) {
    if (device == NULL) return;
    if (device->handle != NULL) {
        libusb_release_interface(device->handle, 0);
        libusb_close(device->handle);
    }
    if (device->context != NULL) {
        libusb_exit(device->context);
    }
    free(device);
}

const char *recon_usb_error_name(int code) {
    if (code >= 0) return "OK";
    if (code <= LIBUSB_ERROR_IO && code >= LIBUSB_ERROR_OTHER) {
        return libusb_error_name(code);
    }

    switch (code) {
    case RECON_USB_ERROR_INVALID_ARGUMENT: return "invalid argument";
    case RECON_USB_ERROR_ALLOCATION_FAILED: return "allocation failed";
    case RECON_USB_ERROR_INIT_FAILED: return "libusb init failed";
    case RECON_USB_ERROR_NOT_OPENABLE: return "controller not openable";
    case RECON_USB_ERROR_CLAIM_INTERFACE_FAILED: return "claim interface failed";
    case RECON_USB_ERROR_XBOX_INIT_FAILED: return "Xbox init failed";
    default: return "unknown error";
    }
}
