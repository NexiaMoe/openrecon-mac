// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "ReconMacDriver",
    platforms: [.macOS(.v15)],
    products: [
        .executable(name: "recon_bridge", targets: ["ReconBridge"])
    ],
    targets: [
        .systemLibrary(
            name: "CLibusb",
            pkgConfig: "libusb-1.0",
            providers: [.brew(["libusb"])]
        ),
        .target(
            name: "ReconCore",
            dependencies: ["CLibusb"],
            path: "Sources/ReconCore",
            publicHeadersPath: "include"
        ),
        .executableTarget(
            name: "ReconBridge",
            dependencies: ["ReconCore"],
            path: "Sources/ReconBridge",
            linkerSettings: [.linkedFramework("CoreHID")]
        )
    ]
)
