#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDManager.h>
#include <IOKit/hid/IOHIDKeys.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define OPENRECON_VENDOR_ID 0x045e
#define OPENRECON_PRODUCT_ID 0x0b12
#define XBOX_RUMBLE_REPORT_ID 0x01

static CFNumberRef number_ref(int value) {
    return CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &value);
}

static void set_number(CFMutableDictionaryRef dictionary, CFStringRef key, int value) {
    CFNumberRef number = number_ref(value);
    if (number == NULL) {
        return;
    }
    CFDictionarySetValue(dictionary, key, number);
    CFRelease(number);
}

static IOHIDDeviceRef copy_openrecon_device(void) {
    IOHIDManagerRef manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
    if (manager == NULL) {
        return NULL;
    }

    CFMutableDictionaryRef match = CFDictionaryCreateMutable(
        kCFAllocatorDefault,
        0,
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks
    );
    if (match == NULL) {
        CFRelease(manager);
        return NULL;
    }

    set_number(match, CFSTR(kIOHIDVendorIDKey), OPENRECON_VENDOR_ID);
    set_number(match, CFSTR(kIOHIDProductIDKey), OPENRECON_PRODUCT_ID);

    IOHIDManagerSetDeviceMatching(manager, match);
    CFRelease(match);

    IOReturn ret = IOHIDManagerOpen(manager, kIOHIDOptionsTypeNone);
    if (ret != kIOReturnSuccess) {
        fprintf(stderr, "IOHIDManagerOpen failed: 0x%x\n", ret);
        CFRelease(manager);
        return NULL;
    }

    CFSetRef devices = IOHIDManagerCopyDevices(manager);
    if (devices == NULL || CFSetGetCount(devices) == 0) {
        fprintf(stderr, "OpenRecon HID device not found\n");
        if (devices != NULL) {
            CFRelease(devices);
        }
        IOHIDManagerClose(manager, kIOHIDOptionsTypeNone);
        CFRelease(manager);
        return NULL;
    }

    CFIndex count = CFSetGetCount(devices);
    const void **values = calloc((size_t)count, sizeof(*values));
    if (values == NULL) {
        fprintf(stderr, "device list allocation failed\n");
        CFRelease(devices);
        IOHIDManagerClose(manager, kIOHIDOptionsTypeNone);
        CFRelease(manager);
        return NULL;
    }
    CFSetGetValues(devices, values);
    IOHIDDeviceRef device = (IOHIDDeviceRef)CFRetain(values[0]);
    free(values);
    CFRelease(devices);
    IOHIDManagerClose(manager, kIOHIDOptionsTypeNone);
    CFRelease(manager);
    return device;
}

static IOReturn send_rumble(IOHIDDeviceRef device, uint8_t strong, uint8_t weak, uint8_t duration) {
    uint8_t report[12] = {
        0x00, 0x2a, 0x09, 0x00, 0x0f, 0x00,
        0x00, strong, weak, 0xff, 0x00, duration
    };

    return IOHIDDeviceSetReport(
        device,
        kIOHIDReportTypeOutput,
        XBOX_RUMBLE_REPORT_ID,
        report,
        sizeof(report)
    );
}

int main(void) {
    IOHIDDeviceRef device = copy_openrecon_device();
    if (device == NULL) {
        return 1;
    }

    IOReturn ret = IOHIDDeviceOpen(device, kIOHIDOptionsTypeNone);
    if (ret != kIOReturnSuccess) {
        fprintf(stderr, "IOHIDDeviceOpen failed: 0x%x\n", ret);
        CFRelease(device);
        return 1;
    }

    ret = send_rumble(device, 0xff, 0xff, 0xff);
    printf("rumble on ret=0x%x\n", ret);
    usleep(700000);

    IOReturn stop_ret = send_rumble(device, 0x00, 0x00, 0x00);
    printf("rumble off ret=0x%x\n", stop_ret);

    IOHIDDeviceClose(device, kIOHIDOptionsTypeNone);
    CFRelease(device);
    return ret == kIOReturnSuccess && stop_ret == kIOReturnSuccess ? 0 : 1;
}
