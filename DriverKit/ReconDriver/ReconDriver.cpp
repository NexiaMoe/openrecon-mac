#include <os/log.h>

#include <DriverKit/IOLib.h>
#include <DriverKit/IOService.h>
#include <DriverKit/IOUserServer.h>
#include <USBDriverKit/AppleUSBDefinitions.h>
#include <USBDriverKit/IOUSBHostDevice.h>
#include <USBDriverKit/USBDriverKitDefs.h>

#include "recon_core.h"
#include "ReconDriver.h"

static void
LogUSBConfiguration(IOService *provider)
{
    IOUSBHostDevice *device = OSDynamicCast(IOUSBHostDevice, provider);
    if (device == nullptr) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: provider is not IOUSBHostDevice");
        return;
    }

    const IOUSBConfigurationDescriptor *descriptor = device->CopyConfigurationDescriptor(static_cast<uint8_t>(0));
    if (descriptor == nullptr) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: no USB configuration descriptor");
        return;
    }

    struct recon_usb_endpoint_summary summary = {};
    const size_t descriptorLength = descriptor->wTotalLength;
    bool scanned = recon_scan_usb_configuration(
        reinterpret_cast<const uint8_t *>(descriptor),
        descriptorLength,
        &summary
    );

    if (scanned) {
        os_log(
            OS_LOG_DEFAULT,
            "OpenRecon DriverKit: USB config len=%zu interfaces=%zu endpoints=%zu selected_if=%u alt=%u class=0x%02x subclass=0x%02x protocol=0x%02x in=0x%02x attr=0x%02x max=%u interval=%u out=0x%02x attr=0x%02x max=%u interval=%u",
            descriptorLength,
            summary.interface_count,
            summary.endpoint_count,
            summary.interface_number,
            summary.alternate_setting,
            summary.interface_class,
            summary.interface_subclass,
            summary.interface_protocol,
            summary.has_input ? summary.input_endpoint : 0,
            summary.has_input ? summary.input_attributes : 0,
            summary.has_input ? summary.input_max_packet_size : 0,
            summary.has_input ? summary.input_interval : 0,
            summary.has_output ? summary.output_endpoint : 0,
            summary.has_output ? summary.output_attributes : 0,
            summary.has_output ? summary.output_max_packet_size : 0,
            summary.has_output ? summary.output_interval : 0
        );
    } else {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: USB config descriptor scan failed len=%zu", descriptorLength);
    }

    IOUSBHostFreeDescriptor(descriptor);
}

kern_return_t
IMPL(ReconDriver, Start)
{
    kern_return_t ret = Start(provider, SUPERDISPATCH);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Start provider=%p result=0x%x", provider, ret);
    if (ret == kIOReturnSuccess) {
        LogUSBConfiguration(provider);
    }
    return ret;
}

kern_return_t
IMPL(ReconDriver, Stop)
{
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Stop provider=%p", provider);
    return Stop(provider, SUPERDISPATCH);
}
