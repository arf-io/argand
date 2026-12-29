// A window of SwiftUI with an Argand scene in it, and a word each way: the slider moves the tide in the scene, and the
// scene's button counts in SwiftUI.
//
//     swift run ArgandExample
//     swift run ArgandExample SCENE.json              a scene of your own: an array of commands
//     swift run ArgandExample --picture FILE.png      take a picture without showing a window, and end
#if os(macOS)
import Argand
import SwiftUI

@MainActor
final class Shore: ObservableObject {
    let scene: ArgandScene
    let own: Bool
    @Published var tide = 62.0 { didSet { if !own { set("/tide", tide) } } }
    @Published var bottles = 0
    @Published var said = ""
    @Published var options = ArgandViewOptions()
    @Published var letters = 13.0 {
        didSet { options.font = CTFontCreateCopyWithAttributes(options.font, letters, nil, nil) }
    }

    init(_ file: String?) throws {
        scene = try ArgandScene()
        own = file != nil
        options.name = "The bay"
        // A word of the program's own: the scene's rule says it when the button is pressed.
        try scene.register("throw-bottle") { [weak self] _ in MainActor.assumeIsolated { self?.bottles += 1 } }
        try scene.command(file.map { try String(contentsOfFile: $0, encoding: .utf8) } ?? bay)
    }

    private func set(_ path: String, _ value: Double) {
        do { try scene.command(#"{"op":"set","path":"\#(path)","value":\#(Int(value))}"#) } catch { said = "\(error)" }
    }
}

struct Window: View {
    @ObservedObject var shore: Shore

    var body: some View {
        HStack(spacing: 0) {
            VStack(alignment: .leading, spacing: 12) {
                Text("This side is SwiftUI").font(.title2)
                LabeledContent("tide") { Slider(value: $shore.tide, in: 0...100) }.disabled(shore.own)
                Text("bottles thrown: \(shore.bottles)")
                Divider()
                LabeledContent("letters") { Slider(value: $shore.letters, in: 8...32) }
                Toggle("Tab goes through the scene", isOn: $shore.options.tab)
                Toggle("Less motion", isOn: Binding { shore.options.motion == .reduced } set: { shore.options.motion = $0 ? .reduced : .system })
                Toggle("Only look", isOn: $shore.options.viewOnly)
                Divider()
                Text("Tab goes from here into the scene, through it, and on. Enter presses.").foregroundStyle(.secondary)
                Text(shore.said).foregroundStyle(.red)
                Spacer()
            }
            .padding()
            .frame(width: 230)
            ArgandPanel(shore.scene, options: shore.options) { shore.said = "\($0)" }
        }
        .frame(minWidth: 640, minHeight: 360)
    }
}

/// Draw the window's content without a window on the screen.
@MainActor
func picture(of shore: Shore, to file: String) throws {
    let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 960, height: 540), styleMask: [.titled], backing: .buffered, defer: false)
    let host = NSHostingView(rootView: Window(shore: shore).background(Color(nsColor: .windowBackgroundColor)))
    window.contentView = host
    host.layoutSubtreeIfNeeded()
    RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.5))
    guard let image = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: 1920, pixelsHigh: 1080, bitsPerSample: 8, samplesPerPixel: 4,
                                       hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)
    else { throw CocoaError(.fileWriteUnknown) }
    image.size = host.bounds.size
    host.cacheDisplay(in: host.bounds, to: image)
    guard let bytes = image.representation(using: .png, properties: [:]) else { throw CocoaError(.fileWriteUnknown) }
    try bytes.write(to: URL(fileURLWithPath: file))
}

struct BayApp: App {
    static var shore: Shore!

    var body: some Scene {
        WindowGroup("Argand in Swift") { Window(shore: BayApp.shore) }.defaultSize(width: 960, height: 540)
    }
}

var words = Array(CommandLine.arguments.dropFirst())
var file: String?
if let at = words.firstIndex(of: "--picture") {
    guard at + 1 < words.count else { fatalError("--picture FILE.png") }
    file = words[at + 1]
    words.removeSubrange(at...(at + 1))
}
do {
    try MainActor.assumeIsolated {
        let app = NSApplication.shared
        BayApp.shore = try Shore(words.first)
        if let file {
            app.setActivationPolicy(.prohibited)
            try picture(of: BayApp.shore, to: file)
        } else {
            app.setActivationPolicy(.regular)
            app.activate(ignoringOtherApps: true)
            BayApp.main()
        }
    }
} catch {
    FileHandle.standardError.write(Data("\(error)\n".utf8))
    exit(1)
}
#else
print("This example is a window of the Mac. In an app for a phone, put ArgandPanel(scene) in a view.")
#endif
