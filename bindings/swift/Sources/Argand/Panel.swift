#if canImport(SwiftUI) && (canImport(AppKit) || canImport(UIKit)) && !os(watchOS)
import SwiftUI

/// An Argand tree or scene in SwiftUI.
///
///     struct Tide: View {
///         @State private var scene = try! ArgandScene(json)
///         var body: some View { ArgandPanel(scene) }
///     }
///
/// It takes all the room it is given, or the room of a number of cells with ``ArgandViewOptions/size``.
public struct ArgandPanel {
    private let source: ArgandSource
    private let options: ArgandViewOptions
    private let refused: ((Error) -> Void)?

    /// `refused` is told what the library or a component refused, for a program that shows it.
    public init(_ source: ArgandSource, options: ArgandViewOptions = ArgandViewOptions(), refused: ((Error) -> Void)? = nil) {
        self.source = source
        self.options = options
        self.refused = refused
    }

    @MainActor
    fileprivate func make() -> ArgandView {
        let view = ArgandView(source: source, options: options)
        view.refused = refused
        return view
    }

    @MainActor
    fileprivate func update(_ view: ArgandView) {
        // The same scene goes on where it is; another one begins.
        if view.source !== source { view.source = source }
        view.options = options
        view.refused = refused
    }
}

#if canImport(AppKit)
extension ArgandPanel: NSViewRepresentable {
    public func makeNSView(context: Context) -> ArgandView { make() }
    public func updateNSView(_ view: ArgandView, context: Context) { update(view) }
}
#else
extension ArgandPanel: UIViewRepresentable {
    public func makeUIView(context: Context) -> ArgandView { make() }
    public func updateUIView(_ view: ArgandView, context: Context) { update(view) }
}
#endif
#endif
