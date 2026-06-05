import CoreHID
import Foundation
import ReconCore

final class VirtualGamepadDelegate: HIDVirtualDeviceDelegate {
    func hidVirtualDevice(
        _ device: HIDVirtualDevice,
        receivedSetReportRequestOfType type: HIDReportType,
        id: HIDReportID?,
        data: Data
    ) async throws {
        print("set report type=\(type) id=\(String(describing: id)) len=\(data.count)")
    }

    func hidVirtualDevice(
        _ device: HIDVirtualDevice,
        receivedGetReportRequestOfType type: HIDReportType,
        id: HIDReportID?,
        maxSize: Int
    ) async throws -> Data {
        print("get report type=\(type) id=\(String(describing: id)) max=\(maxSize)")
        return Data()
    }
}

final class BridgeContext {
    let device: HIDVirtualDevice

    init(device: HIDVirtualDevice) {
        self.device = device
    }

    func send(_ state: recon_state) {
        var report = recon_hid_report()
        var mutableState = state
        recon_pack_hid_report(&mutableState, &report)
        let data = withUnsafeBytes(of: report) { Data($0) }
        let device = self.device

        Task {
            do {
                try await device.dispatchInputReport(data: data, timestamp: .now)
            } catch {
                print("dispatch input report failed: \(error)")
            }
        }
    }
}

func makeDescriptorData() -> Data {
    var len = 0
    guard let pointer = recon_hid_descriptor(&len) else {
        return Data()
    }
    return Data(bytes: pointer, count: len)
}

@main
struct ReconBridge {
    static func main() async {
        let descriptor = makeDescriptorData()
        guard !descriptor.isEmpty else {
            fputs("empty HID descriptor\n", stderr)
            exit(1)
        }

        let properties = HIDVirtualDevice.Properties(
            descriptor: descriptor,
            vendorID: UInt32(RECON_VID),
            productID: UInt32(RECON_PID),
            transport: .usb,
            product: "Turtle Beach Recon Virtual Gamepad",
            manufacturer: "OpenRecon",
            serialNumber: "virtual-10f5-7008"
        )

        guard let device = HIDVirtualDevice(properties: properties) else {
            fputs("failed to create HIDVirtualDevice\n", stderr)
            exit(1)
        }

        await device.activate(delegate: VirtualGamepadDelegate())
        print("virtual gamepad active")

        let context = BridgeContext(device: device)
        var usbDevice: OpaquePointer?
        let openResult = recon_usb_open(&usbDevice)
        guard openResult == 0, let opened = usbDevice else {
            fputs("failed to open USB controller: \(String(cString: recon_usb_error_name(openResult)))\n", stderr)
            exit(1)
        }
        defer { recon_usb_close(opened) }

        let initResult = recon_usb_send_init(opened)
        guard initResult == 0 else {
            fputs("failed to send Xbox init: \(String(cString: recon_usb_error_name(initResult)))\n", stderr)
            exit(1)
        }
        print("USB controller initialized")

        let callback: recon_input_callback = { statePointer, rawContext in
            guard let statePointer, let rawContext else { return }
            let bridgeContext = Unmanaged<BridgeContext>.fromOpaque(rawContext).takeUnretainedValue()
            bridgeContext.send(statePointer.pointee)
        }

        let retainedContext = Unmanaged.passUnretained(context).toOpaque()
        let readResult = recon_usb_read_loop(opened, callback, retainedContext)
        fputs("USB read loop ended: \(String(cString: recon_usb_error_name(readResult)))\n", stderr)
    }
}
