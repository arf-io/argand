// swift-tools-version:5.9
// Argand for Swift programs: the C library, compiled from this repository, and a view for AppKit, UIKit and SwiftUI.
// docs/areas/swift.md tells how to use it.
import PackageDescription

let package = Package(
    name: "Argand",
    platforms: [.macOS(.v13), .iOS(.v16)],
    products: [.library(name: "Argand", targets: ["Argand"])],
    targets: [
        // Made by tools/swift_sources.py: a file of two lines for each source in src/.
        .target(name: "CArgand", path: "bindings/swift/Sources/CArgand"),
        .target(name: "Argand", dependencies: ["CArgand"], path: "bindings/swift/Sources/Argand"),
        .executableTarget(name: "ArgandExample", dependencies: ["Argand"], path: "bindings/swift/Example"),
        .testTarget(name: "ArgandTests", dependencies: ["Argand"], path: "bindings/swift/Tests/ArgandTests"),
    ],
    cLanguageStandard: .c99
)
