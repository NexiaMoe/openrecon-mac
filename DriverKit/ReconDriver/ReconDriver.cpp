#include <os/log.h>

#include <DriverKit/IOLib.h>
#include <DriverKit/IOBufferMemoryDescriptor.h>
#include <DriverKit/IOService.h>
#include <DriverKit/IOUserServer.h>
#include <USBDriverKit/AppleUSBDefinitions.h>
#include <USBDriverKit/IOUSBHostDevice.h>
#include <USBDriverKit/IOUSBHostInterface.h>
#include <USBDriverKit/IOUSBHostPipe.h>
#include <USBDriverKit/USBDriverKitDefs.h>

#include <string.h>

#include "recon_core.h"

#define ReconDriver_DECLARE_IVARS \
    IOUSBHostInterface *usbInterface = nullptr; \
    IOUSBHostPipe *inputPipe = nullptr; \
    IOUSBHostPipe *outputPipe = nullptr; \
    IOBufferMemoryDescriptor *inputBuffer = nullptr; \
    IOBufferMemoryDescriptor *outputBuffer = nullptr; \
    OSAction *inputAction = nullptr; \
    uint8_t *inputBytes = nullptr; \
    uint8_t *outputBytes = nullptr; \
    uint32_t inputLogCount = 0; \
    bool inputReadArmed = false;

#include "ReconDriver.h"

#define RECON_INPUT_BUFFER_SIZE 64
#define RECON_MAX_LOGGED_INPUTS 64

static const uint8_t kReconXboxInitPacket[RECON_XBOXONE_POWER_ON_LEN] = {
    0x05, 0x20, 0x00, 0x01, 0x00
};

static void
LogRawBytes(const char *prefix, const uint8_t *data, uint32_t len)
{
    char hex[3 * 18 + 1] = {};
    uint32_t limit = len < 18 ? len : 18;
    uint32_t offset = 0;

    for (uint32_t i = 0; i < limit && offset + 3 < sizeof(hex); i++) {
        static const char digits[] = "0123456789abcdef";
        hex[offset++] = digits[(data[i] >> 4) & 0x0f];
        hex[offset++] = digits[data[i] & 0x0f];
        hex[offset++] = i + 1 == limit ? '\0' : ' ';
    }

    os_log(OS_LOG_DEFAULT, "%s len=%u bytes=%s", prefix, len, hex);
}

static void
ResetUSBDataPathFields(ReconDriver *driver)
{
    driver->usbInterface = nullptr;
    driver->inputPipe = nullptr;
    driver->outputPipe = nullptr;
    driver->inputBuffer = nullptr;
    driver->outputBuffer = nullptr;
    driver->inputAction = nullptr;
    driver->inputBytes = nullptr;
    driver->outputBytes = nullptr;
    driver->inputLogCount = 0;
    driver->inputReadArmed = false;
}

static void
ReleaseUSBDataPath(ReconDriver *driver)
{
    if (driver->inputPipe != nullptr) {
        driver->inputPipe->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, driver);
    }
    if (driver->outputPipe != nullptr) {
        driver->outputPipe->Abort(kIOUSBAbortSynchronous, kIOReturnAborted, driver);
    }
    if (driver->usbInterface != nullptr) {
        driver->usbInterface->AbortDeviceRequests(kIOUSBAbortSynchronous, kIOReturnAborted);
        driver->usbInterface->Close(driver, 0);
    }

    driver->inputBytes = nullptr;
    driver->outputBytes = nullptr;
    driver->inputReadArmed = false;

    OSSafeReleaseNULL(driver->inputAction);
    OSSafeReleaseNULL(driver->inputBuffer);
    OSSafeReleaseNULL(driver->outputBuffer);
    OSSafeReleaseNULL(driver->inputPipe);
    OSSafeReleaseNULL(driver->outputPipe);
    OSSafeReleaseNULL(driver->usbInterface);
    ResetUSBDataPathFields(driver);
}

static bool
CopySelectedInterface(
    IOUSBHostDevice *device,
    ReconDriver *driver,
    const struct recon_usb_endpoint_summary *summary
)
{
    uintptr_t iterator = 0;
    kern_return_t ret = device->CreateInterfaceIterator(&iterator);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: CreateInterfaceIterator failed ret=0x%x", ret);
        return false;
    }

    bool found = false;
    for (;;) {
        IOUSBHostInterface *candidate = nullptr;
        ret = device->CopyInterface(iterator, &candidate);
        if (ret != kIOReturnSuccess || candidate == nullptr) {
            if (ret != kIOReturnSuccess) {
                os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: CopyInterface failed ret=0x%x", ret);
            }
            break;
        }

        const IOUSBConfigurationDescriptor *config = candidate->CopyConfigurationDescriptor();
        const IOUSBInterfaceDescriptor *descriptor = config != nullptr
            ? candidate->GetInterfaceDescriptor(config)
            : nullptr;
        if (descriptor != nullptr &&
            descriptor->bInterfaceNumber == summary->interface_number &&
            descriptor->bAlternateSetting == summary->alternate_setting) {
            driver->usbInterface = candidate;
            found = true;
        } else {
            candidate->release();
        }
        if (config != nullptr) {
            IOUSBHostFreeDescriptor(config);
        }
        if (found) {
            break;
        }
    }

    device->DestroyInterfaceIterator(iterator);
    return found;
}

static kern_return_t
GetBufferBytes(IOBufferMemoryDescriptor *buffer, uint64_t minLength, uint8_t **bytes)
{
    IOAddressSegment range = {};
    kern_return_t ret = buffer->GetAddressRange(&range);
    if (ret != kIOReturnSuccess) {
        return ret;
    }
    *bytes = reinterpret_cast<uint8_t *>(range.address);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: buffer address=%p length=%llu", *bytes, range.length);
    if (*bytes == nullptr || range.length < minLength) {
        return kIOReturnNoMemory;
    }
    return kIOReturnSuccess;
}

static kern_return_t
ArmInputRead(ReconDriver *driver)
{
    kern_return_t ret = driver->inputBuffer->SetLength(RECON_INPUT_BUFFER_SIZE);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input SetLength failed ret=0x%x", ret);
        return ret;
    }

    ret = driver->inputPipe->AsyncIO(
        driver->inputBuffer,
        RECON_INPUT_BUFFER_SIZE,
        driver->inputAction,
        0
    );
    driver->inputReadArmed = ret == kIOReturnSuccess;
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input AsyncIO failed ret=0x%x", ret);
    }
    return ret;
}

static kern_return_t
OpenUSBDataPath(IOService *provider, ReconDriver *driver, const struct recon_usb_endpoint_summary *summary)
{
    IOUSBHostDevice *device = OSDynamicCast(IOUSBHostDevice, provider);
    if (device == nullptr) {
        return kIOReturnBadArgument;
    }

    if (!summary->has_input || !summary->has_output) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: cannot open pipes without both input and output endpoints");
        return kIOReturnUnsupported;
    }

    kern_return_t ret = device->Open(driver, 0, 0);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: device open ret=0x%x", ret);
    if (ret != kIOReturnSuccess) {
        return ret;
    }

    ret = device->SetConfiguration(summary->configuration_value, true);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: set configuration value=%u ret=0x%x", summary->configuration_value, ret);
    device->Close(driver, 0);
    if (ret != kIOReturnSuccess) {
        return ret;
    }

    if (!CopySelectedInterface(device, driver, summary)) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: selected interface %u alt %u not found", summary->interface_number, summary->alternate_setting);
        return kIOReturnNotFound;
    }

    uint8_t alternate = summary->alternate_setting;
    ret = driver->usbInterface->Open(driver, 0, &alternate);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: interface open failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = driver->usbInterface->CopyPipe(summary->input_endpoint, &driver->inputPipe);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: CopyPipe input 0x%02x failed ret=0x%x", summary->input_endpoint, ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = driver->usbInterface->CopyPipe(summary->output_endpoint, &driver->outputPipe);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: CopyPipe output 0x%02x failed ret=0x%x", summary->output_endpoint, ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = IOBufferMemoryDescriptor::Create(
        kIOMemoryDirectionIn,
        RECON_INPUT_BUFFER_SIZE,
        0,
        &driver->inputBuffer
    );
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input buffer create failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = IOBufferMemoryDescriptor::Create(
        kIOMemoryDirectionOut,
        sizeof(kReconXboxInitPacket),
        0,
        &driver->outputBuffer
    );
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: output buffer create failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = driver->inputBuffer->SetLength(RECON_INPUT_BUFFER_SIZE);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input SetLength failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = GetBufferBytes(driver->inputBuffer, RECON_INPUT_BUFFER_SIZE, &driver->inputBytes);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input address failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = driver->outputBuffer->SetLength(sizeof(kReconXboxInitPacket));
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: output SetLength failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = GetBufferBytes(driver->outputBuffer, sizeof(kReconXboxInitPacket), &driver->outputBytes);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: output address failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    memcpy(driver->outputBytes, kReconXboxInitPacket, sizeof(kReconXboxInitPacket));
    uint32_t transferred = 0;
    ret = driver->outputPipe->IO(driver->outputBuffer, sizeof(kReconXboxInitPacket), &transferred, 0);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Xbox init write ret=0x%x transferred=%u", ret, transferred);
    if (ret != kIOReturnSuccess) {
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = driver->CreateActionInputComplete(0, &driver->inputAction);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: CreateActionInputComplete failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    driver->inputLogCount = 0;
    ret = ArmInputRead(driver);
    if (ret == kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input read armed endpoint=0x%02x", summary->input_endpoint);
    }
    return ret;
}

static bool
ScanUSBConfiguration(IOService *provider, struct recon_usb_endpoint_summary *summary)
{
    IOUSBHostDevice *device = OSDynamicCast(IOUSBHostDevice, provider);
    if (device == nullptr) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: provider is not IOUSBHostDevice");
        return false;
    }

    const IOUSBConfigurationDescriptor *descriptor = device->CopyConfigurationDescriptor(static_cast<uint8_t>(0));
    if (descriptor == nullptr) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: no USB configuration descriptor");
        return false;
    }

    const size_t descriptorLength = descriptor->wTotalLength;
    bool scanned = recon_scan_usb_configuration(
        reinterpret_cast<const uint8_t *>(descriptor),
        descriptorLength,
        summary
    );

    if (scanned) {
        os_log(
            OS_LOG_DEFAULT,
            "OpenRecon DriverKit: USB config len=%zu interfaces=%zu endpoints=%zu selected_if=%u alt=%u class=0x%02x subclass=0x%02x protocol=0x%02x in=0x%02x attr=0x%02x max=%u interval=%u out=0x%02x attr=0x%02x max=%u interval=%u",
            descriptorLength,
            summary->interface_count,
            summary->endpoint_count,
            summary->interface_number,
            summary->alternate_setting,
            summary->interface_class,
            summary->interface_subclass,
            summary->interface_protocol,
            summary->has_input ? summary->input_endpoint : 0,
            summary->has_input ? summary->input_attributes : 0,
            summary->has_input ? summary->input_max_packet_size : 0,
            summary->has_input ? summary->input_interval : 0,
            summary->has_output ? summary->output_endpoint : 0,
            summary->has_output ? summary->output_attributes : 0,
            summary->has_output ? summary->output_max_packet_size : 0,
            summary->has_output ? summary->output_interval : 0
        );
    } else {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: USB config descriptor scan failed len=%zu", descriptorLength);
    }

    IOUSBHostFreeDescriptor(descriptor);
    return scanned;
}

kern_return_t
IMPL(ReconDriver, Start)
{
    kern_return_t ret = Start(provider, SUPERDISPATCH);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Start provider=%p result=0x%x", provider, ret);
    if (ret == kIOReturnSuccess) {
        ResetUSBDataPathFields(this);
        struct recon_usb_endpoint_summary summary = {};
        if (ScanUSBConfiguration(provider, &summary)) {
            OpenUSBDataPath(provider, this, &summary);
        }
    }
    return ret;
}

kern_return_t
IMPL(ReconDriver, Stop)
{
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Stop provider=%p", provider);
    ReleaseUSBDataPath(this);
    return Stop(provider, SUPERDISPATCH);
}

void
IMPL(ReconDriver, InputComplete)
{
    (void)action;
    (void)completionTimestamp;

    inputReadArmed = false;
    if (status != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input complete status=0x%x bytes=%u", status, actualByteCount);
        return;
    }

    if (inputBytes != nullptr && actualByteCount > 0 && inputLogCount < RECON_MAX_LOGGED_INPUTS) {
        LogRawBytes("OpenRecon DriverKit: input raw", inputBytes, actualByteCount);

        struct recon_state state = {};
        if (recon_decode_input_packet(inputBytes, actualByteCount, &state)) {
            char buttonNames[64] = {};
            recon_format_buttons(state.buttons, buttonNames, sizeof(buttonNames));
            os_log(
                OS_LOG_DEFAULT,
                "OpenRecon DriverKit: decoded buttons=0x%04x names=%s dpad=(%d,%d) lt=%u rt=%u lx=%d ly=%d rx=%d ry=%d",
                state.buttons,
                buttonNames,
                state.dpad_x,
                state.dpad_y,
                state.left_trigger,
                state.right_trigger,
                state.left_x,
                state.left_y,
                state.right_x,
                state.right_y
            );
        }
        inputLogCount++;
    }

    ArmInputRead(this);
}
