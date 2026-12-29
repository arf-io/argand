#if canImport(AppKit)
import AppKit
import SwiftUI
import XCTest
@testable import Argand

/// The view in a window that is never shown. The clipboard of whoever runs the tests is not touched.
@MainActor
final class AppKitTests: XCTestCase {
    private var window: NSWindow!
    private var before: Field!, view: ArgandView!, after: Field!
    private let board = Board()

    private final class Field: NSView {
        var cancelled = 0
        override var acceptsFirstResponder: Bool { true }
        override var canBecomeKeyView: Bool { true }
    }

    private final class Room: NSView {
        var cancelled = 0, scrolled = 0, menus = 0
        override var isFlipped: Bool { true }
        override func cancelOperation(_ sender: Any?) { cancelled += 1 }
        override func scrollWheel(with event: NSEvent) { scrolled += 1 }
        override func rightMouseDown(with event: NSEvent) { menus += 1 }
    }

    private var room: Room { window.contentView as! Room }

    // Not an async one: the views come to their turn on the main queue, which stands still while it runs a test's own beginning.
    override func setUpWithError() throws { try MainActor.assumeIsolated { try begin() } }

    private func begin() throws {
        _ = NSApplication.shared
        window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 400, height: 300), styleMask: [.titled], backing: .buffered, defer: true)
        window.isReleasedWhenClosed = false
        window.contentView = Room()
        let tree = try ArgandTree()
        let node = try tree.mount(board, focusable: true)
        try tree.publish(ArgandCellSize(columns: 20, rows: 5))
        try tree.focus(node)
        before = Field(frame: NSRect(x: 0, y: 0, width: 400, height: 20))
        view = ArgandView(source: tree)
        view.frame = NSRect(x: 0, y: 20, width: 400, height: 240)
        after = Field(frame: NSRect(x: 0, y: 270, width: 400, height: 20))
        [before, view, after].forEach { room.addSubview($0) }
        before.nextKeyView = view
        view.nextKeyView = after
        after.nextKeyView = before
        settle()
    }

    private func settle() { RunLoop.main.run(until: Date(timeIntervalSinceNow: 0.02)) }

    private var stamp = 1.0
    private func key(_ text: String, code: UInt16 = 0, _ flags: NSEvent.ModifierFlags = []) -> NSEvent {
        stamp += 1
        return NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: flags, timestamp: stamp, windowNumber: window.windowNumber,
                                context: nil, characters: text, charactersIgnoringModifiers: text, isARepeat: false, keyCode: code)!
    }

    private func tab(back: Bool = false) { view.keyDown(with: key(back ? "\u{19}" : "\t", code: 48, back ? .shift : [])) }

    private func mouse(_ type: NSEvent.EventType, _ x: CGFloat, _ y: CGFloat) -> NSEvent {
        let cell = view.surface.cell
        let at = view.convert(CGPoint(x: (x + 0.5) * cell.width, y: (y + 0.5) * cell.height), to: nil)
        return NSEvent.mouseEvent(with: type, location: at, modifierFlags: [], timestamp: 0, windowNumber: window.windowNumber, context: nil,
                                  eventNumber: 0, clickCount: 1, pressure: 1)!
    }

    private var stop: Int32? {
        var node = ArgandNodeId(), stop = ArgandFocusStop()
        return argand_tree_focus_stop(view.source.tree, &node, &stop) ? stop.data : nil
    }

    func testTabGoesInThroughAndOn() {
        window.makeFirstResponder(before)
        window.selectNextKeyView(nil)
        XCTAssertTrue(window.firstResponder === view)
        XCTAssertEqual(stop, 0)
        tab()
        tab()
        XCTAssertEqual(stop, 2)
        tab()
        XCTAssertTrue(window.firstResponder === after)
        XCTAssertNil(stop)
        window.selectPreviousKeyView(nil)
        XCTAssertEqual(stop, 2)
        tab(back: true)
        tab(back: true)
        XCTAssertEqual(stop, 0)
        tab(back: true)
        XCTAssertTrue(window.firstResponder === before)
    }

    func testAloneInItsWindowItGoesRound() {
        before.removeFromSuperview()
        after.removeFromSuperview()
        view.nextKeyView = nil
        window.makeFirstResponder(view)
        for wanted in [0, 1, 2, 0, 1] as [Int32] {
            tab()
            XCTAssertEqual(stop, wanted)
        }
    }

    func testOneStepWhenTabIsOff() {
        view.options.tab = false
        settle()
        window.makeFirstResponder(before)
        window.selectNextKeyView(nil)
        XCTAssertTrue(window.firstResponder === view)
        XCTAssertNil(stop)
        tab()
        XCTAssertTrue(window.firstResponder === after)
        XCTAssertEqual(board.take(), [])
    }

    func testEscapeGoesOnAndTheNextTabLeaves() {
        window.makeFirstResponder(view)
        view.keyDown(with: key("\u{1B}", code: 53))
        XCTAssertEqual(room.cancelled, 1)
        tab()
        XCTAssertTrue(window.firstResponder === after)
        // A component that uses both keeps them.
        board.greedy = true
        window.makeFirstResponder(view)
        view.keyDown(with: key("\u{1B}", code: 53))
        tab()
        XCTAssertEqual(room.cancelled, 1)
        XCTAssertTrue(window.firstResponder === view)
    }

    func testAKeyIsGivenOnceAndTheMenuGetsWhatIsLeft() {
        window.makeFirstResponder(view)
        let save = key("s", code: 1, .command)
        XCTAssertFalse(view.performKeyEquivalent(with: save))
        view.keyDown(with: save)
        XCTAssertEqual(board.take(), ["key s+\(Keys.command)"])
        window.makeFirstResponder(before)
        XCTAssertFalse(view.performKeyEquivalent(with: key("s", code: 1, .command)))
        XCTAssertEqual(board.take(), [], "the keys are elsewhere")
    }

    func testTypingAndAnInputMethod() {
        board.types = true
        window.makeFirstResponder(view)
        view.keyDown(with: key("a"))
        XCTAssertEqual(board.take(), ["key a+0", "text a"])
        view.setMarkedText("ni", selectedRange: NSRange(location: 2, length: 0), replacementRange: NSRange(location: NSNotFound, length: 0))
        XCTAssertTrue(view.hasMarkedText())
        XCTAssertEqual(board.take(), [], "what is not finished is not the tree's")
        view.insertText("你好", replacementRange: NSRange(location: NSNotFound, length: 0))
        XCTAssertFalse(view.hasMarkedText())
        XCTAssertEqual(board.take(), ["text 你好"])
        let caret = view.surface.caret
        XCTAssertTrue(view.bounds.contains(caret), "\(caret)")
    }

    func testTheMouseTheOtherButtonAndTheWheel() {
        view.mouseDown(with: mouse(.leftMouseDown, 7, 1))
        view.mouseUp(with: mouse(.leftMouseUp, 7, 1))
        XCTAssertTrue(window.firstResponder === view)
        XCTAssertEqual(board.take(), ["down 7,1 b1", "up 7,1"])
        let wheel = { NSEvent(cgEvent: CGEvent(scrollWheelEvent2Source: nil, units: .line, wheelCount: 1, wheel1: -2, wheel2: 0, wheel3: 0)!)! }
        view.scrollWheel(with: wheel())
        XCTAssertEqual(board.take().map { $0.hasPrefix("wheel 0,") && !$0.hasSuffix("cells") }, [true])
        view.scrollWheel(with: NSEvent(cgEvent: CGEvent(scrollWheelEvent2Source: nil, units: .pixel, wheelCount: 1, wheel1: -60, wheel2: 0, wheel3: 0)!)!)
        XCTAssertEqual(board.take().map { $0.hasPrefix("wheel 0,") && $0.hasSuffix("cells") }, [true])
        XCTAssertEqual(room.scrolled, 0)
        board.scrolls = false
        view.scrollWheel(with: wheel())
        XCTAssertEqual(room.scrolled, 1, "what the view does not use is the page's")
        view.options.viewOnly = true
        view.mouseDown(with: mouse(.leftMouseDown, 7, 1))
        view.rightMouseDown(with: mouse(.rightMouseDown, 7, 1))
        XCTAssertEqual(board.take(), [])
        XCTAssertEqual(room.menus, 1)
        XCTAssertFalse(view.acceptsFirstResponder)
    }

    func testVoiceOverReadsIt() throws {
        let scene = try ArgandScene()
        try scene.command(#"{"op":"label","id":"hello","text":"Hello"}"#)
        view.source = scene
        view.options.name = "The bay"
        settle()
        XCTAssertEqual(view.accessibilityLabel(), "The bay")
        XCTAssertEqual(view.accessibilityValue() as? String, "Hello")
    }

    func testAPanelOfSwiftUI() throws {
        let scene = try ArgandScene()
        try scene.command(#"{"op":"label","id":"hello","text":"Hello"}"#)
        var options = ArgandViewOptions()
        options.size = ArgandCellSize(columns: 30, rows: 4)
        let host = NSHostingView(rootView: ArgandPanel(scene, options: options).fixedSize())
        window.contentView = host
        host.layoutSubtreeIfNeeded()
        settle()
        XCTAssertEqual(scene.size?.columns, 30)
        XCTAssertEqual(scene.picture.first?.hasPrefix("Hello"), true)
        let wide = CGFloat(30) * CTFontMeasure.width(options.font)
        XCTAssertEqual(host.fittingSize.width, wide, accuracy: 16)
    }

    func testWhatIsRefusedIsTold() {
        var told: [String] = []
        view.refused = { told.append("\($0)") }
        board.fails = true
        try? view.source.invalidate(argand_tree_focus(view.source.tree))
        settle()
        XCTAssertEqual(told.first, "\(Refused(why: "no paint left"))")
        XCTAssertNil(view.takeError())
    }
}

private enum CTFontMeasure {
    static func width(_ font: CTFont) -> CGFloat {
        var letter: UniChar = 0x4D, glyph = CGGlyph(), advance = CGSize.zero
        CTFontGetGlyphsForCharacters(font, &letter, &glyph, 1)
        CTFontGetAdvancesForGlyphs(font, .horizontal, &glyph, &advance, 1)
        return advance.width
    }
}
#endif
