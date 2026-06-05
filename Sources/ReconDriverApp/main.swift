import Foundation
import SystemExtensions

private let dextIdentifier = "com.openrecon.recon-driver.dext"

final class ExtensionRequestDelegate: NSObject, OSSystemExtensionRequestDelegate {
    func requestNeedsUserApproval(_ request: OSSystemExtensionRequest) {
        print("DriverKit extension requires user approval in System Settings.")
    }

    func request(
        _ request: OSSystemExtensionRequest,
        actionForReplacingExtension existing: OSSystemExtensionProperties,
        withExtension replacement: OSSystemExtensionProperties
    ) -> OSSystemExtensionRequest.ReplacementAction {
        print("Replacing existing extension \(existing.bundleVersion) with \(replacement.bundleVersion).")
        return .replace
    }

    func request(_ request: OSSystemExtensionRequest, didFinishWithResult result: OSSystemExtensionRequest.Result) {
        print("DriverKit extension activation finished: \(result)")
        exit(0)
    }

    func request(_ request: OSSystemExtensionRequest, didFailWithError error: Error) {
        fputs("DriverKit extension activation failed: \(error)\n", stderr)
        exit(1)
    }
}

let delegate = ExtensionRequestDelegate()
let request = OSSystemExtensionRequest.activationRequest(
    forExtensionWithIdentifier: dextIdentifier,
    queue: .main
)
request.delegate = delegate
OSSystemExtensionManager.shared.submitRequest(request)

print("Submitted activation request for \(dextIdentifier).")
RunLoop.main.run()
