#if canImport(AppKit)
import AppKit

/// An Argand tree or scene as a view of AppKit.
///
///     let view = ArgandView(source: scene)
///     window.contentView = view
///
/// Tab goes from one thing to the next in the view, in reading order, and at the end on to the window's next view;
/// Shift+Tab goes back the same way. Escape that nothing used goes on to whoever takes a cancel, and the next Tab leaves.
public final class ArgandView: NSView, NSTextInputClient, NSMenuItemValidation {
    let surface: Surface
    private var timer: Timer?
    private var asked = false
    private var escaped = false, entered = false
    private var offered: TimeInterval = -1
    private var typing: NSEvent?
    private var marked = NSAttributedString()

    public init(source: ArgandSource, options: ArgandViewOptions = ArgandViewOptions()) {
        surface = Surface(source)
        super.init(frame: .zero)
        surface.options = options
        surface.host = Surface.Host(
            wake: { [weak self] in self?.wake() },
            copy: { text in
                NSPasteboard.general.clearContents()
                NSPasteboard.general.setString(text, forType: .string)
            },
            open: { NSWorkspace.shared.open($0) },
            reducedMotion: { NSWorkspace.shared.accessibilityDisplayShouldReduceMotion })
        let seen = NotificationCenter.default
        seen.addObserver(self, selector: #selector(windowChanged), name: NSWindow.didChangeOcclusionStateNotification, object: nil)
        seen.addObserver(self, selector: #selector(windowLeft), name: NSWindow.didResignKeyNotification, object: nil)
        NSWorkspace.shared.notificationCenter.addObserver(
            self, selector: #selector(lookAgain), name: NSWorkspace.accessibilityDisplayOptionsDidChangeNotification, object: nil)
        wake()
    }

    @available(*, unavailable)
    public required init?(coder: NSCoder) { fatalError("made in code: ArgandView(source:options:)") }

    /// What is shown.
    public var source: ArgandSource {
        get { surface.source }
        set { surface.source = newValue }
    }

    public var options: ArgandViewOptions {
        get { surface.options }
        set {
            surface.options = newValue
            invalidateIntrinsicContentSize()
        }
    }

    /// The last thing that was refused, once. The view goes on with the frame it has.
    public func takeError() -> Error? {
        defer { surface.error = nil }
        return surface.error
    }

    /// Told each time something is refused. Without it the last one waits in ``takeError()``.
    public var refused: ((Error) -> Void)?

    /// The cells of the view.
    public var cells: ArgandCellSize { surface.size }

    // MARK: the picture

    public override var isFlipped: Bool { true }
    public override var isOpaque: Bool { true }
    public override var intrinsicContentSize: NSSize {
        surface.wanted ?? NSSize(width: NSView.noIntrinsicMetric, height: NSView.noIntrinsicMetric)
    }

    private var scale: CGFloat { window?.backingScaleFactor ?? 1 }
    private var shown: Bool { window != nil && !isHiddenOrHasHiddenAncestor && window?.occlusionState.contains(.visible) == true }

    private func wake() {
        guard !asked else { return }
        asked = true
        DispatchQueue.main.async { [weak self] in
            guard let self, self.asked else { return }
            self.step()
        }
    }

    /// Let the time pass and draw. A view that nobody sees stands still until it is seen, but it is there when it is asked for its picture.
    private func step() {
        asked = false
        timer?.invalidate()
        timer = nil
        surface.place(bounds.size, scale: scale)
        let (dirty, next) = surface.step(at: ProcessInfo.processInfo.systemUptime)
        asked = false
        if let refused, let error = takeError() { refused(error) }
        for rect in dirty { setNeedsDisplay(rect) }
        guard shown, let next else { return }
        let timer = Timer(timeInterval: max(next, 0.001), repeats: false) { [weak self] _ in
            MainActor.assumeIsolated { self?.step() }
        }
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
    }

    public override func viewWillDraw() {
        super.viewWillDraw()
        if asked || surface.size.columns == 0 { step() }
    }

    public override func draw(_ dirtyRect: NSRect) {
        guard let context = NSGraphicsContext.current?.cgContext else { return }
        surface.show(in: context, dirtyRect.intersection(bounds))
        if hasMarkedText() { marked.draw(at: markedPlace) }
    }

    public override func setFrameSize(_ newSize: NSSize) {
        super.setFrameSize(newSize)
        needsDisplay = true
        wake()
    }

    public override func viewDidMoveToWindow() {
        super.viewDidMoveToWindow()
        wake()
    }

    public override func viewDidChangeBackingProperties() {
        super.viewDidChangeBackingProperties()
        needsDisplay = true
        wake()
    }

    public override func viewDidUnhide() {
        super.viewDidUnhide()
        wake()
    }

    @objc private func windowChanged(_ note: Notification) { if note.object as? NSWindow === window { wake() } }
    @objc private func lookAgain(_: Notification) { wake() }
    @objc private func windowLeft(_ note: Notification) {
        guard note.object as? NSWindow === window, window != nil else { return }
        surface.cancel(ARGAND_CANCEL_FOCUS_LOSS)
        surface.releaseKeys()
    }

    // MARK: focus

    public override var acceptsFirstResponder: Bool { !options.viewOnly }
    /// A stop for Tab like any other view, whatever the keyboard settings say of buttons.
    public override var canBecomeKeyView: Bool { acceptsFirstResponder && window != nil && !isHiddenOrHasHiddenAncestor }

    public override func becomeFirstResponder() -> Bool {
        guard super.becomeFirstResponder() else { return false }
        escaped = false
        switch window?.keyViewSelectionDirection {
        case .selectingNext: enter(backward: false)
        case .selectingPrevious: enter(backward: true)
        default: break
        }
        return true
    }

    public override func resignFirstResponder() -> Bool {
        guard super.resignFirstResponder() else { return false }
        unmarkText()
        surface.leave()
        return true
    }

    private func enter(backward: Bool) {
        entered = true
        surface.enter(backward: backward)
    }

    private func leave(backward: Bool) {
        escaped = false
        entered = false
        if backward { window?.selectKeyView(preceding: self) } else { window?.selectKeyView(following: self) }
        // Alone in its window, the view is the next one after itself.
        if options.tab, !entered, window?.firstResponder === self { surface.enter(backward: backward) }
    }

    // MARK: keys

    private func held(_ event: NSEvent) -> UInt32 {
        let pairs: [(NSEvent.ModifierFlags, UInt32)] = [
            (.shift, Keys.shift), (.option, Keys.alt), (.control, Keys.control), (.command, Keys.command),
        ]
        return pairs.reduce(0) { event.modifierFlags.contains($1.0) ? $0 | $1.1 : $0 }
    }

    private func named(_ event: NSEvent) -> UInt32? {
        guard let special = event.specialKey else { return event.keyCode == 53 ? Keys.escape : nil }
        let names: [(NSEvent.SpecialKey, ArgandNamedKey)] = [
            (.enter, ARGAND_KEY_ENTER), (.carriageReturn, ARGAND_KEY_ENTER), (.newline, ARGAND_KEY_ENTER), (.tab, ARGAND_KEY_TAB),
            (.backTab, ARGAND_KEY_TAB), (.delete, ARGAND_KEY_BACKSPACE), (.backspace, ARGAND_KEY_BACKSPACE),
            (.insert, ARGAND_KEY_INSERT), (.help, ARGAND_KEY_INSERT), (.deleteForward, ARGAND_KEY_DELETE),
            (.home, ARGAND_KEY_HOME), (.end, ARGAND_KEY_END), (.pageUp, ARGAND_KEY_PAGE_UP), (.pageDown, ARGAND_KEY_PAGE_DOWN),
            (.upArrow, ARGAND_KEY_UP), (.downArrow, ARGAND_KEY_DOWN), (.leftArrow, ARGAND_KEY_LEFT), (.rightArrow, ARGAND_KEY_RIGHT),
        ]
        if let name = names.first(where: { $0.0 == special }) { return UInt32(name.1.rawValue) }
        return Keys.function(special.rawValue - NSEvent.SpecialKey.f1.rawValue + 1)
    }

    /// The key without what is held, for a chord: with Option a layout writes something else.
    private func chord(_ event: NSEvent) -> (key: UInt32, held: UInt32)? {
        if let named = named(event) { return (named, held(event)) }
        let plain = event.characters(byApplyingModifiers: event.modifierFlags.intersection(.shift)) ?? event.charactersIgnoringModifiers
        return plain.flatMap(Keys.single).map { Keys.chord($0, held(event)) }
    }

    public override func keyDown(with event: NSEvent) {
        guard !options.viewOnly else { return super.keyDown(with: event) }
        // The view had it already, before the menu.
        guard event.timestamp != offered else { return }
        if hasMarkedText() {
            interpret(event)
            return
        }
        NSCursor.setHiddenUntilMouseMoves(true)
        let id = Int(event.keyCode)
        if let key = named(event) {
            let chorded = !event.modifierFlags.intersection([.control, .option, .command]).isEmpty
            if key == Keys.tab, !chorded, escaped || !options.tab { return leave(backward: event.modifierFlags.contains(.shift)) }
            let used = surface.key(key, held: held(event), again: event.isARepeat, id: id)
            escaped = false
            if used || chorded { return }
            if key == Keys.tab {
                leave(backward: event.modifierFlags.contains(.shift))
            } else if key == Keys.escape {
                escaped = true
                nextResponder?.tryToPerform(#selector(NSResponder.cancelOperation(_:)), with: self)
            }
            return
        }
        escaped = false
        let commands = event.modifierFlags.intersection([.control, .command])
        if !commands.isEmpty || (options.optionIsAlt && event.modifierFlags.contains(.option)) {
            if let (key, held) = chord(event) {
                let used = surface.key(key, held: held, again: event.isARepeat, id: id)
                if !used && surface.pastes(key, held: held) { paste(nil) }
            }
            return
        }
        // Where text goes, the system writes it: accents, input methods, the list of a held key.
        if surface.source.takesText { interpret(event) } else { typed(event.characters ?? "", event) }
    }

    private func interpret(_ event: NSEvent) {
        typing = event
        interpretKeyEvents([event])
        typing = nil
    }

    private func typed(_ text: String, _ event: NSEvent?) {
        let shift = event?.modifierFlags.contains(.shift) == true ? Keys.shift : 0
        surface.type(text, held: shift, again: event?.isARepeat ?? false, id: event.map { Int($0.keyCode) })
    }

    public override func keyUp(with event: NSEvent) { surface.keyUp(Int(event.keyCode), held: held(event)) }

    /// The view is asked before the menu, for a component that has a meaning for a Command key. What it does not use is the menu's.
    public override func performKeyEquivalent(with event: NSEvent) -> Bool {
        guard event.type == .keyDown, event.modifierFlags.contains(.command), window?.firstResponder === self,
              !options.viewOnly, !hasMarkedText(), let (key, held) = chord(event) else { return super.performKeyEquivalent(with: event) }
        offered = event.timestamp
        if surface.key(key, held: held, again: event.isARepeat, id: Int(event.keyCode)) { return true }
        guard surface.pastes(key, held: held) else { return false }
        paste(nil)
        return true
    }

    // MARK: menu

    @objc public func copy(_ sender: Any?) { surface.copy() }
    @objc public func cut(_ sender: Any?) { surface.cut() }
    @objc public func paste(_ sender: Any?) {
        guard options.clipboard, !options.viewOnly, let text = NSPasteboard.general.string(forType: .string) else { return }
        surface.paste(text)
    }

    public override func selectAll(_ sender: Any?) { surface.selectAll() }

    public func validateMenuItem(_ item: NSMenuItem) -> Bool {
        let ours = [#selector(copy(_:)), #selector(cut(_:)), #selector(selectAll(_:))]
        if item.action == #selector(paste(_:)) { return options.clipboard && !options.viewOnly && surface.source.takesText }
        return !ours.contains { $0 == item.action } || (options.clipboard && !options.viewOnly)
    }

    // MARK: input methods

    public func insertText(_ string: Any, replacementRange: NSRange) {
        let text = (string as? NSAttributedString)?.string ?? string as? String ?? ""
        let composed = hasMarkedText()
        unmarkText()
        typed(text, composed ? nil : typing)
    }

    public override func doCommand(by selector: Selector) {}

    public func setMarkedText(_ string: Any, selectedRange: NSRange, replacementRange: NSRange) {
        let text = (string as? NSAttributedString)?.string ?? string as? String ?? ""
        let looks: [NSAttributedString.Key: Any] = [
            .font: options.font as NSFont, .foregroundColor: NSColor.white, .backgroundColor: NSColor.darkGray,
            .underlineStyle: NSUnderlineStyle.single.rawValue,
        ]
        marked = NSAttributedString(string: text, attributes: looks)
        needsDisplay = true
    }

    public func unmarkText() {
        guard marked.length > 0 else { return }
        marked = NSAttributedString()
        needsDisplay = true
    }

    private var markedPlace: CGPoint {
        let caret = surface.caret
        return CGPoint(x: max(0, min(caret.minX, bounds.width - marked.size().width)), y: caret.minY)
    }

    public func hasMarkedText() -> Bool { marked.length > 0 }
    public func markedRange() -> NSRange { NSRange(location: hasMarkedText() ? 0 : NSNotFound, length: marked.length) }
    public func selectedRange() -> NSRange { NSRange(location: marked.length, length: 0) }
    public func attributedSubstring(forProposedRange range: NSRange, actualRange: NSRangePointer?) -> NSAttributedString? { nil }
    public func validAttributesForMarkedText() -> [NSAttributedString.Key] { [] }
    public func characterIndex(for point: NSPoint) -> Int { 0 }
    public func firstRect(forCharacterRange range: NSRange, actualRange: NSRangePointer?) -> NSRect {
        window?.convertToScreen(convert(surface.caret, to: nil)) ?? .zero
    }

    // MARK: mouse

    public override func updateTrackingAreas() {
        super.updateTrackingAreas()
        trackingAreas.filter { $0.owner === self }.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseMoved, .mouseEnteredAndExited, .activeInKeyWindow, .inVisibleRect],
                                       owner: self))
    }

    private func at(_ event: NSEvent) -> CGPoint { convert(event.locationInWindow, from: nil) }

    @discardableResult
    private func press(_ event: NSEvent, _ button: ArgandPointerButton) -> Bool {
        guard !options.viewOnly else { return false }
        escaped = false
        if window?.firstResponder !== self { window?.makeFirstResponder(self) }
        return surface.press(at(event), button, held: held(event))
    }

    private func more(_ event: NSEvent) -> ArgandPointerButton? {
        switch event.buttonNumber {
        case 2: return ARGAND_BUTTON_MIDDLE
        case 3: return ARGAND_BUTTON_8
        case 4: return ARGAND_BUTTON_9
        default: return nil
        }
    }

    public override func mouseDown(with event: NSEvent) { press(event, ARGAND_BUTTON_PRIMARY) }
    public override func mouseUp(with event: NSEvent) { surface.release(at(event), ARGAND_BUTTON_PRIMARY, held: held(event)) }
    public override func rightMouseDown(with event: NSEvent) {
        // What nothing in the view used opens the view's own menu, if the program gave it one.
        if !press(event, ARGAND_BUTTON_SECONDARY) { super.rightMouseDown(with: event) }
    }
    public override func rightMouseUp(with event: NSEvent) { surface.release(at(event), ARGAND_BUTTON_SECONDARY, held: held(event)) }
    public override func otherMouseDown(with event: NSEvent) {
        if let button = more(event) { press(event, button) } else { super.otherMouseDown(with: event) }
    }
    public override func otherMouseUp(with event: NSEvent) {
        if let button = more(event) { surface.release(at(event), button, held: held(event)) } else { super.otherMouseUp(with: event) }
    }

    private func moved(_ event: NSEvent) { if !options.viewOnly { surface.move(at(event), held: held(event)) } }
    public override func mouseMoved(with event: NSEvent) { moved(event) }
    public override func mouseDragged(with event: NSEvent) { moved(event) }
    public override func rightMouseDragged(with event: NSEvent) { moved(event) }
    public override func otherMouseDragged(with event: NSEvent) { moved(event) }
    public override func mouseExited(with event: NSEvent) { surface.left() }

    public override func scrollWheel(with event: NSEvent) {
        // The system says how far the page moves; the tree wants to know where the reader goes.
        let cell = event.hasPreciseScrollingDeltas ? surface.cell : CGSize(width: 1, height: 1)
        let used = !options.viewOnly && surface.wheel(at(event), columns: -event.scrollingDeltaX / cell.width,
                                                      rows: -event.scrollingDeltaY / cell.height,
                                                      exact: event.hasPreciseScrollingDeltas, held: held(event))
        if !used { super.scrollWheel(with: event) }
    }

    // MARK: VoiceOver

    public override func isAccessibilityElement() -> Bool { true }
    public override func accessibilityRole() -> NSAccessibility.Role? { .textArea }
    public override func accessibilityLabel() -> String? { options.name }
    public override func accessibilityValue() -> Any? { surface.words }
}
#endif
