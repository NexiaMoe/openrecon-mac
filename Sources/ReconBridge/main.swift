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
        print("virtual gamepad active; press Ctrl-C to stop")

        while true {
            try? await Task.sleep(for: .seconds(60))
        }
    }
}
