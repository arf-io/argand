#if canImport(UIKit) && !os(watchOS)
import UIKit

/// An Argand tree or scene as a view of UIKit.
///
/// A finger scrolls by dragging and clicks by tapping; ``ArgandViewOptions/finger-swift.property`` makes it the pointer
/// instead. A keyboard, a mouse and a trackpad work as they do on a Mac. The keyboard on the screen comes up only where
/// text goes.
public final class ArgandView: UIView, UIKeyInput, UIGestureRecognizerDelegate {
    private let surface: Surface
    private var timer: Timer?
    private var asked = false
    private var typesText = false
    private var pointing: UITouch?
    private var button = ARGAND_BUTTON_PRIMARY
    private var scrolled = CGPoint.zero
    private let nothing = UIView()

    public init(source: ArgandSource, options: ArgandViewOptions = ArgandViewOptions()) {
        surface = Surface(source)
        super.init(frame: .zero)
        surface.options = options
        surface.host = Surface.Host(
            wake: { [weak self] in self?.wake() },
            copy: { UIPasteboard.general.string = $0 },
            open: { [weak self] in self?.window?.windowScene?.open($0, options: nil, completionHandler: nil) },
            reducedMotion: { UIAccessibility.isReduceMotionEnabled })
        isOpaque = true
        contentMode = .redraw
        isMultipleTouchEnabled = false
        let drag = UIPanGestureRecognizer(target: self, action: #selector(dragged))
        drag.allowedScrollTypesMask = .all
        drag.delegate = self
        addGestureRecognizer(drag)
        addGestureRecognizer(UIHoverGestureRecognizer(target: self, action: #selector(hovered)))
        let seen = NotificationCenter.default
        for name in [UIAccessibility.reduceMotionStatusDidChangeNotification, UIApplication.didBecomeActiveNotification] {
            seen.addObserver(self, selector: #selector(lookAgain), name: name, object: nil)
        }
        seen.addObserver(self, selector: #selector(rest), name: UIApplication.willResignActiveNotification, object: nil)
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

    public override var intrinsicContentSize: CGSize {
        surface.wanted ?? CGSize(width: UIView.noIntrinsicMetric, height: UIView.noIntrinsicMetric)
    }

    private func wake() {
        guard !asked else { return }
        asked = true
        DispatchQueue.main.async { [weak self] in
            guard let self, self.asked else { return }
            self.step()
        }
    }

    private func step() {
        asked = false
        timer?.invalidate()
        timer = nil
        surface.place(bounds.size, scale: contentScaleFactor)
        let (dirty, next) = surface.step(at: ProcessInfo.processInfo.systemUptime)
        asked = false
        if let refused, let error = takeError() { refused(error) }
        dirty.forEach(setNeedsDisplay)
        if surface.source.takesText != typesText {
            typesText.toggle()
            if isFirstResponder { reloadInputViews() }
        }
        guard window != nil, !isHidden, UIApplication.shared.applicationState != .background, let next else { return }
        let timer = Timer(timeInterval: max(next, 0.001), repeats: false) { [weak self] _ in
            MainActor.assumeIsolated { self?.step() }
        }
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
    }

    public override func draw(_ rect: CGRect) {
        if surface.size.columns == 0 { step() }
        guard let context = UIGraphicsGetCurrentContext() else { return }
        surface.show(in: context, rect.intersection(bounds))
    }

    public override func layoutSubviews() {
        super.layoutSubviews()
        wake()
    }

    public override func didMoveToWindow() {
        super.didMoveToWindow()
        contentScaleFactor = window?.screen.scale ?? contentScaleFactor
        setNeedsDisplay()
        wake()
    }

    @objc private func lookAgain() { wake() }
    @objc private func rest() {
        surface.cancel(ARGAND_CANCEL_FOCUS_LOSS)
        surface.releaseKeys()
        timer?.invalidate()
        timer = nil
    }

    // MARK: focus and keys

    public override var canBecomeFirstResponder: Bool { !options.viewOnly }
    public override func resignFirstResponder() -> Bool {
        guard super.resignFirstResponder() else { return false }
        surface.leave()
        return true
    }

    /// No keyboard comes up where no text goes; the keys of a real one work all the same.
    public override var inputView: UIView? { typesText ? nil : nothing }
    public var hasText: Bool { true }
    public func insertText(_ text: String) {
        if text == "\n" { surface.key(UInt32(ARGAND_KEY_ENTER.rawValue)) } else if text == "\t" { surface.key(Keys.tab) } else { surface.type(text) }
    }
    public func deleteBackward() { surface.key(UInt32(ARGAND_KEY_BACKSPACE.rawValue)) }

    private func held(_ flags: UIKeyModifierFlags) -> UInt32 {
        let pairs: [(UIKeyModifierFlags, UInt32)] = [
            (.shift, Keys.shift), (.alternate, Keys.alt), (.control, Keys.control), (.command, Keys.command),
        ]
        return pairs.reduce(0) { flags.contains($1.0) ? $0 | $1.1 : $0 }
    }

    private func named(_ code: UIKeyboardHIDUsage) -> UInt32? {
        let names: [UIKeyboardHIDUsage: ArgandNamedKey] = [
            .keyboardReturnOrEnter: ARGAND_KEY_ENTER, .keypadEnter: ARGAND_KEY_ENTER, .keyboardTab: ARGAND_KEY_TAB,
            .keyboardEscape: ARGAND_KEY_ESCAPE, .keyboardDeleteOrBackspace: ARGAND_KEY_BACKSPACE, .keyboardInsert: ARGAND_KEY_INSERT,
            .keyboardDeleteForward: ARGAND_KEY_DELETE, .keyboardHome: ARGAND_KEY_HOME, .keyboardEnd: ARGAND_KEY_END,
            .keyboardPageUp: ARGAND_KEY_PAGE_UP, .keyboardPageDown: ARGAND_KEY_PAGE_DOWN, .keyboardUpArrow: ARGAND_KEY_UP,
            .keyboardDownArrow: ARGAND_KEY_DOWN, .keyboardLeftArrow: ARGAND_KEY_LEFT, .keyboardRightArrow: ARGAND_KEY_RIGHT,
        ]
        if let name = names[code] { return UInt32(name.rawValue) }
        return Keys.function(code.rawValue - UIKeyboardHIDUsage.keyboardF1.rawValue + 1)
    }

    /// True when the key is dealt with here; anything else the system goes on with.
    private func press(_ key: UIKey) -> Bool {
        let held = held(key.modifierFlags), id = key.keyCode.rawValue
        let chorded = !key.modifierFlags.intersection([.control, .alternate, .command]).isEmpty
        if let name = named(key.keyCode) {
            if name == Keys.tab && !options.tab { return false }
            return surface.key(name, held: held, id: id) || (chorded && name == Keys.tab)
        }
        let commands = key.modifierFlags.intersection([.control, .command])
        if !commands.isEmpty || (options.optionIsAlt && key.modifierFlags.contains(.alternate)) {
            guard let letter = Keys.single(key.charactersIgnoringModifiers) else { return false }
            let (name, held) = Keys.chord(letter, held)
            if surface.key(name, held: held, id: id) { return true }
            guard surface.pastes(name, held: held) else { return false }
            paste(nil)
            return true
        }
        // Where text goes, the system writes it, by `insertText`.
        return !surface.source.takesText && surface.type(key.characters, held: held, id: id)
    }

    public override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let left = options.viewOnly ? presses : presses.filter { $0.key.map(press) != true }
        if !left.isEmpty { super.pressesBegan(left, with: event) }
    }

    public override func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        for case let key? in presses.map(\.key) { surface.keyUp(key.keyCode.rawValue, held: held(key.modifierFlags)) }
        super.pressesEnded(presses, with: event)
    }

    public override func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        for case let key? in presses.map(\.key) { surface.keyUp(key.keyCode.rawValue) }
        super.pressesCancelled(presses, with: event)
    }

    // MARK: menu

    public override func canPerformAction(_ action: Selector, withSender sender: Any?) -> Bool {
        let ours = [#selector(copy(_:)), #selector(cut(_:)), #selector(selectAll(_:))]
        if action == #selector(paste(_:)) { return options.clipboard && !options.viewOnly && surface.source.takesText }
        if ours.contains(action) { return options.clipboard && !options.viewOnly }
        return super.canPerformAction(action, withSender: sender)
    }

    public override func copy(_ sender: Any?) { surface.copy() }
    public override func cut(_ sender: Any?) { surface.cut() }
    public override func selectAll(_ sender: Any?) { surface.selectAll() }
    public override func paste(_ sender: Any?) {
        guard options.clipboard, !options.viewOnly, let text = UIPasteboard.general.string else { return }
        surface.paste(text)
    }

    // MARK: fingers and mouse

    private func points(_ touch: UITouch) -> Bool { touch.type == .indirectPointer || options.finger == .points }

    public override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard !options.viewOnly, pointing == nil, let touch = touches.first else { return super.touchesBegan(touches, with: event) }
        if !isFirstResponder { becomeFirstResponder() }
        pointing = touch
        surface.finger = touch.type == .direct
        guard points(touch) else { return }
        button = event?.buttonMask.contains(.secondary) == true ? ARGAND_BUTTON_SECONDARY : ARGAND_BUTTON_PRIMARY
        surface.press(touch.location(in: self), button, held: held(event?.modifierFlags ?? []))
    }

    public override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let touch = pointing, touches.contains(touch), points(touch) else { return }
        surface.move(touch.location(in: self), held: held(event?.modifierFlags ?? []))
    }

    public override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let touch = pointing, touches.contains(touch) else { return super.touchesEnded(touches, with: event) }
        pointing = nil
        let at = touch.location(in: self), held = held(event?.modifierFlags ?? [])
        if points(touch) { return surface.release(at, button, held: held) }
        // A tap: it ends where it began, or the drag had taken it. A finger that is gone is over nothing.
        surface.press(at, held: held)
        surface.release(at, held: held)
        surface.left()
    }

    public override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {
        guard let touch = pointing, touches.contains(touch) else { return super.touchesCancelled(touches, with: event) }
        pointing = nil
        surface.cancel(ARGAND_CANCEL_HOST)
    }

    public override func gestureRecognizerShouldBegin(_ gesture: UIGestureRecognizer) -> Bool {
        guard gesture.view === self, let drag = gesture as? UIPanGestureRecognizer else { return super.gestureRecognizerShouldBegin(gesture) }
        // A scroll of a wheel or a trackpad has no touch.
        return !options.viewOnly && (drag.numberOfTouches == 0 || pointing.map { !points($0) } ?? (options.finger == .scrolls))
    }

    @objc private func dragged(_ drag: UIPanGestureRecognizer) {
        if drag.state == .began { scrolled = .zero }
        guard drag.state == .began || drag.state == .changed else { return }
        let moved = drag.translation(in: self), cell = surface.cell
        surface.wheel(drag.location(in: self), columns: (scrolled.x - moved.x) / cell.width, rows: (scrolled.y - moved.y) / cell.height,
                      held: held(drag.modifierFlags))
        scrolled = moved
    }

    @objc private func hovered(_ hover: UIHoverGestureRecognizer) {
        guard !options.viewOnly else { return }
        surface.finger = false
        switch hover.state {
        case .began, .changed: surface.move(hover.location(in: self), held: held(hover.modifierFlags))
        default: surface.left()
        }
    }

    // MARK: VoiceOver

    public override var isAccessibilityElement: Bool {
        get { true }
        set {}
    }
    public override var accessibilityLabel: String? {
        get { options.name }
        set {}
    }
    public override var accessibilityValue: String? {
        get { surface.words }
        set {}
    }
    /// VoiceOver sends a tap on to the middle of the view otherwise; the fingers go through.
    public override var accessibilityTraits: UIAccessibilityTraits {
        get { .allowsDirectInteraction }
        set {}
    }
}
#endif
