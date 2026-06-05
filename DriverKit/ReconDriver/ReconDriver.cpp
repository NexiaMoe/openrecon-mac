#include <os/log.h>

#include <DriverKit/IOLib.h>
#include <DriverKit/IOBufferMemoryDescriptor.h>
#include <DriverKit/IOMemoryMap.h>
#include <DriverKit/OSData.h>
#include <DriverKit/OSDictionary.h>
#include <DriverKit/OSNumber.h>
#include <DriverKit/OSString.h>
#include <DriverKit/IOService.h>
#include <DriverKit/IOUserServer.h>
#include <HIDDriverKit/IOHIDDeviceKeys.h>
#include <HIDDriverKit/IOUserHIDDevice.h>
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
    IOBufferMemoryDescriptor *hidReportBuffer = nullptr; \
    OSAction *inputAction = nullptr; \
    uint8_t *inputBytes = nullptr; \
    uint8_t *outputBytes = nullptr; \
    uint8_t *hidReportBytes = nullptr; \
    uint32_t inputLogCount = 0; \
    bool inputReadArmed = false;

#include "ReconDriver.h"

#define RECON_INPUT_BUFFER_SIZE 64
#define RECON_OUTPUT_BUFFER_SIZE 64
#define RECON_MAX_LOGGED_INPUTS 256

#ifndef RECON_HID_VENDOR_ID
#define RECON_HID_VENDOR_ID RECON_VID
#endif

#ifndef RECON_HID_PRODUCT_ID
#define RECON_HID_PRODUCT_ID RECON_PID
#endif

#ifndef RECON_HID_MANUFACTURER
#define RECON_HID_MANUFACTURER "OpenRecon"
#endif

#ifndef RECON_HID_PRODUCT
#define RECON_HID_PRODUCT "Turtle Beach Recon Controller"
#endif

#ifndef RECON_ENABLE_GUIDE_REPORT
#define RECON_ENABLE_GUIDE_REPORT 0
#endif

static const uint8_t kReconXboxInitPacket[RECON_XBOXONE_POWER_ON_LEN] = {
    0x05, 0x20, 0x00, 0x01, 0x00
};

static void
LogRawBytes(const char *prefix, const uint8_t *data, uint32_t len)
{
    char hex[3 * RECON_INPUT_BUFFER_SIZE + 1] = {};
    uint32_t limit = len < RECON_OUTPUT_BUFFER_SIZE ? len : RECON_OUTPUT_BUFFER_SIZE;
    uint32_t offset = 0;

    for (uint32_t i = 0; i < limit && offset + 3 < sizeof(hex); i++) {
        static const char digits[] = "0123456789abcdef";
        hex[offset++] = digits[(data[i] >> 4) & 0x0f];
        hex[offset++] = digits[data[i] & 0x0f];
        hex[offset++] = i + 1 == limit ? '\0' : ' ';
    }

    os_log(OS_LOG_DEFAULT, "%{public}s len=%u bytes=%{public}s", prefix, len, hex);
}

static void
ResetUSBDataPathFields(ReconDriver *driver)
{
    driver->usbInterface = nullptr;
    driver->inputPipe = nullptr;
    driver->outputPipe = nullptr;
    driver->inputBuffer = nullptr;
    driver->outputBuffer = nullptr;
    driver->hidReportBuffer = nullptr;
    driver->inputAction = nullptr;
    driver->inputBytes = nullptr;
    driver->outputBytes = nullptr;
    driver->hidReportBytes = nullptr;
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
    driver->hidReportBytes = nullptr;
    driver->inputReadArmed = false;

    OSSafeReleaseNULL(driver->inputAction);
    OSSafeReleaseNULL(driver->inputBuffer);
    OSSafeReleaseNULL(driver->outputBuffer);
    OSSafeReleaseNULL(driver->hidReportBuffer);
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

static bool
SetNumberProperty(OSDictionary *dictionary, const char *key, uint64_t value, size_t bits)
{
    OSNumber *number = OSNumber::withNumber(value, bits);
    if (number == nullptr) {
        return false;
    }
    bool ok = dictionary->setObject(key, number);
    number->release();
    return ok;
}

static bool
SetStringProperty(OSDictionary *dictionary, const char *key, const char *value)
{
    OSString *string = OSString::withCString(value);
    if (string == nullptr) {
        return false;
    }
    bool ok = dictionary->setObject(key, string);
    string->release();
    return ok;
}

static kern_return_t
DispatchHIDInputReportBytes(ReconDriver *driver, const uint8_t *report, size_t reportLength, uint64_t timestamp)
{
    if (driver->hidReportBuffer == nullptr || driver->hidReportBytes == nullptr || report == nullptr) {
        return kIOReturnNotReady;
    }

    kern_return_t ret = driver->hidReportBuffer->SetLength(reportLength);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: HID report SetLength failed ret=0x%x", ret);
        return ret;
    }

    memcpy(driver->hidReportBytes, report, reportLength);
    ret = driver->handleReport(
        timestamp,
        driver->hidReportBuffer,
        static_cast<uint32_t>(reportLength),
        kIOHIDReportTypeInput,
        0
    );
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: HID handleReport failed ret=0x%x", ret);
    }
    return ret;
}

static kern_return_t
DispatchHIDInputReport(ReconDriver *driver, const struct recon_state *state, uint64_t timestamp)
{
    uint8_t report[RECON_HID_INPUT_REPORT_LEN] = {};
    recon_pack_hid_input_report(state, report);
    return DispatchHIDInputReportBytes(driver, report, sizeof(report), timestamp);
}

static kern_return_t
DispatchXboxRumbleReport(ReconDriver *driver, const uint8_t *report, size_t reportLength, uint8_t reportId)
{
    uint8_t packet[RECON_XBOXONE_RUMBLE_USB_PACKET_LEN] = {};
    if (!recon_pack_xbox_rumble_usb_packet(reportId, report, reportLength, packet)) {
        return kIOReturnUnsupported;
    }

    if (driver->outputPipe == nullptr || driver->outputBuffer == nullptr || driver->outputBytes == nullptr) {
        return kIOReturnNotReady;
    }

    kern_return_t ret = driver->outputBuffer->SetLength(sizeof(packet));
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: rumble SetLength failed ret=0x%x", ret);
        return ret;
    }

    memcpy(driver->outputBytes, packet, sizeof(packet));
    LogRawBytes("OpenRecon DriverKit: rumble usb", packet, sizeof(packet));

    uint32_t transferred = 0;
    ret = driver->outputPipe->IO(driver->outputBuffer, sizeof(packet), &transferred, 0);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: rumble write ret=0x%x transferred=%u", ret, transferred);
    return ret;
}

#if RECON_ENABLE_GUIDE_REPORT
static void
DispatchXboxGuidePulse(ReconDriver *driver, uint8_t sequence, uint64_t timestamp)
{
    uint8_t report[RECON_HID_XBOX_GUIDE_REPORT_LEN] = {};

    recon_pack_xbox_guide_input_report(sequence, true, report);
    kern_return_t ret = DispatchHIDInputReportBytes(driver, report, sizeof(report), timestamp);
    if (ret != kIOReturnSuccess) {
        return;
    }

    recon_pack_xbox_guide_input_report(sequence, false, report);
    DispatchHIDInputReportBytes(driver, report, sizeof(report), timestamp);
}
#endif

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
        RECON_OUTPUT_BUFFER_SIZE,
        0,
        &driver->outputBuffer
    );
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: output buffer create failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = IOBufferMemoryDescriptor::Create(
        kIOMemoryDirectionIn,
        RECON_HID_INPUT_REPORT_LEN,
        0,
        &driver->hidReportBuffer
    );
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: HID report buffer create failed ret=0x%x", ret);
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

    ret = GetBufferBytes(driver->outputBuffer, RECON_OUTPUT_BUFFER_SIZE, &driver->outputBytes);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: output address failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = driver->outputBuffer->SetLength(sizeof(kReconXboxInitPacket));
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: output SetLength failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = driver->hidReportBuffer->SetLength(RECON_HID_INPUT_REPORT_LEN);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: HID report SetLength failed ret=0x%x", ret);
        ReleaseUSBDataPath(driver);
        return ret;
    }

    ret = GetBufferBytes(driver->hidReportBuffer, RECON_HID_INPUT_REPORT_LEN, &driver->hidReportBytes);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: HID report address failed ret=0x%x", ret);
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

bool
ReconDriver::handleStart(IOService *provider)
{
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: handleStart provider=%p", provider);
    ResetUSBDataPathFields(this);

    struct recon_usb_endpoint_summary summary = {};
    if (!ScanUSBConfiguration(provider, &summary)) {
        return false;
    }

    kern_return_t ret = OpenUSBDataPath(provider, this, &summary);
    if (ret != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: handleStart USB open failed ret=0x%x", ret);
        return false;
    }

    return true;
}

OSDictionary *
ReconDriver::newDeviceDescription()
{
    OSDictionary *description = OSDictionary::withCapacity(11);
    if (description == nullptr) {
        return nullptr;
    }

    bool ok =
        SetStringProperty(description, kIOHIDTransportKey, "USB") &&
        SetStringProperty(description, kIOHIDManufacturerKey, RECON_HID_MANUFACTURER) &&
        SetStringProperty(description, kIOHIDProductKey, RECON_HID_PRODUCT) &&
        SetStringProperty(description, kIOHIDSerialNumberKey, "openrecon-10f5-7008") &&
        SetStringProperty(description, "ProductCategory", "HID") &&
        SetNumberProperty(description, kIOHIDVendorIDKey, RECON_HID_VENDOR_ID, 32) &&
        SetNumberProperty(description, kIOHIDProductIDKey, RECON_HID_PRODUCT_ID, 32) &&
        SetNumberProperty(description, kIOHIDVersionNumberKey, 1, 32) &&
        SetNumberProperty(description, kIOHIDPrimaryUsagePageKey, 0x01, 32) &&
        SetNumberProperty(description, kIOHIDPrimaryUsageKey, 0x05, 32) &&
        SetNumberProperty(description, kIOHIDReportIntervalKey, 8000, 32);

    if (!ok) {
        description->release();
        return nullptr;
    }

    return description;
}

OSData *
ReconDriver::newReportDescriptor()
{
    size_t descriptorLength = 0;
    const uint8_t *descriptor = recon_hid_descriptor(&descriptorLength);
    if (descriptor == nullptr || descriptorLength == 0) {
        return nullptr;
    }
    return OSData::withBytes(descriptor, descriptorLength);
}

kern_return_t
IMPL(ReconDriver, Start)
{
    kern_return_t ret = Start(provider, SUPERDISPATCH);
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Start provider=%p result=0x%x", provider, ret);
    if (ret != kIOReturnSuccess) {
        ReleaseUSBDataPath(this);
        return ret;
    }

    kern_return_t registerRet = RegisterService();
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: RegisterService result=0x%x", registerRet);
    return registerRet;
}

kern_return_t
IMPL(ReconDriver, Stop)
{
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: Stop provider=%p", provider);
    ReleaseUSBDataPath(this);
    return Stop(provider, SUPERDISPATCH);
}

kern_return_t
ReconDriver::setReport(
    IOMemoryDescriptor *report,
    IOHIDReportType reportType,
    IOOptionBits options,
    uint32_t completionTimeout,
    OSAction *action
)
{
    uint8_t reportId = static_cast<uint8_t>(options & 0xff);
    IOMemoryMap *map = nullptr;
    uint64_t descriptorLength = 0;
    kern_return_t ret = report != nullptr ? report->GetLength(&descriptorLength) : kIOReturnBadArgument;
    if (ret != kIOReturnSuccess) {
        os_log(
            OS_LOG_DEFAULT,
            "OpenRecon DriverKit: setReport length failed type=%u id=0x%02x timeout=%u action=%p ret=0x%x",
            reportType,
            reportId,
            completionTimeout,
            action,
            ret
        );
        if (action != nullptr) {
            CompleteReport(action, ret, 0);
        }
        return ret;
    }

    ret = report->CreateMapping(kIOMemoryMapReadOnly, 0, 0, 0, 0, &map);
    if (ret != kIOReturnSuccess || map == nullptr) {
        os_log(
            OS_LOG_DEFAULT,
            "OpenRecon DriverKit: setReport mapping failed type=%u id=0x%02x len=%llu ret=0x%x",
            reportType,
            reportId,
            descriptorLength,
            ret
        );
        if (action != nullptr) {
            CompleteReport(action, ret, 0);
        }
        return ret != kIOReturnSuccess ? ret : kIOReturnNoMemory;
    }

    uint64_t mappedLength = map->GetLength();
    if (mappedLength < descriptorLength) {
        descriptorLength = mappedLength;
    }
    const uint8_t *reportBytes = reinterpret_cast<const uint8_t *>(map->GetAddress());
    size_t reportLength = static_cast<size_t>(descriptorLength);
    os_log(
        OS_LOG_DEFAULT,
        "OpenRecon DriverKit: setReport type=%u id=0x%02x options=0x%x timeout=%u action=%p len=%zu",
        reportType,
        reportId,
        options,
        completionTimeout,
        action,
        reportLength
    );

    if (reportBytes != nullptr && reportLength > 0) {
        uint32_t loggedLength = reportLength > 0xffffffffu ? 0xffffffffu : static_cast<uint32_t>(reportLength);
        LogRawBytes("OpenRecon DriverKit: setReport raw", reportBytes, loggedLength);
    }

    uint32_t actualByteCount = static_cast<uint32_t>(reportLength > 0xffffffffu ? 0xffffffffu : reportLength);
    ret = kIOReturnSuccess;
    if (reportType == kIOHIDReportTypeOutput) {
        kern_return_t rumbleRet = DispatchXboxRumbleReport(this, reportBytes, reportLength, reportId);
        if (rumbleRet == kIOReturnUnsupported) {
            os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: unsupported output report id=0x%02x len=%zu ignored", reportId, reportLength);
        } else {
            ret = rumbleRet;
            if (rumbleRet == kIOReturnSuccess) {
                actualByteCount = RECON_XBOXONE_RUMBLE_USB_PACKET_LEN;
            }
        }
    } else {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: non-output setReport type=%u ignored", reportType);
    }

    if (action != nullptr) {
        CompleteReport(action, ret, actualByteCount);
    }
    map->release();
    return ret;
}

void
IMPL(ReconDriver, InputComplete)
{
    (void)action;

    inputReadArmed = false;
    if (status != kIOReturnSuccess) {
        os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: input complete status=0x%x bytes=%u", status, actualByteCount);
        return;
    }

    if (inputBytes != nullptr && actualByteCount > 0) {
        if (inputLogCount < RECON_MAX_LOGGED_INPUTS) {
            LogRawBytes("OpenRecon DriverKit: input raw", inputBytes, actualByteCount);
        }

        uint8_t guideSequence = 0;
        if (recon_is_xbox_guide_packet(inputBytes, actualByteCount, &guideSequence)) {
            if (inputLogCount < RECON_MAX_LOGGED_INPUTS) {
                os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: decoded guide sequence=0x%02x", guideSequence);
            }
#if RECON_ENABLE_GUIDE_REPORT
            DispatchXboxGuidePulse(this, guideSequence, completionTimestamp);
#else
            os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: guide report ignored because RECON_ENABLE_GUIDE_REPORT=0");
#endif
        } else {
            struct recon_state state = {};
            if (recon_decode_input_packet(inputBytes, actualByteCount, &state)) {
                if (inputLogCount < RECON_MAX_LOGGED_INPUTS) {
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
                DispatchHIDInputReport(this, &state, completionTimestamp);
            }
        }
        inputLogCount++;
    }

    ArmInputRead(this);
}

void
IMPL(ReconDriver, CompleteReport)
{
    (void)action;
    os_log(OS_LOG_DEFAULT, "OpenRecon DriverKit: CompleteReport status=0x%x bytes=%u", status, actualByteCount);
}
