import CoreGraphics
import CoreText
import Foundation

/// Everything a view does that is the same on a Mac and on a phone: the clock, the cells, the picture and the rules of the
/// input. It knows no window. The views hand it what happened, in points from the upper left corner.
@MainActor
final class Surface {
    /// What a view does for the surface.
    struct Host {
        /// Something changed: call ``Surface/step(at:)`` soon.
        var wake: () -> Void = {}
        var copy: (String) -> Void = { _ in }
        var open: (URL) -> Void = { _ in }
        var reducedMotion: () -> Bool = { false }
    }

    var host = Host()
    var options = ArgandViewOptions() { didSet { host.wake() } }
    var source: ArgandSource {
        didSet {
            oldValue.changed = nil
            began = nil
            now = 0
            generation = 0
            (buttons, pointer, keys, wheel) = (0, nil, [:], .zero)
            listen()
        }
    }

    private(set) var now: ArgandTimeUs = 0
    /// The cells of the view, and one of them in points.
    private(set) var size = ArgandCellSize()
    private(set) var cell = CGSize(width: 8, height: 16)
    /// The last thing that was refused. The view goes on with the frame it has.
    var error: Error?

    private let ink = Ink()
    private var room = CGSize.zero, scale: CGFloat = 1
    private var began: (at: TimeInterval, clock: ArgandTimeUs)?
    private var generation: UInt64 = 0
    private var matte: ArgandRgba?
    private var buttons: UInt32 = 0
    private var pointer: ArgandCellPoint?
    private var keys: [Int: UInt32] = [:]
    private var wheel = CGPoint.zero
    private var wheelUsed = false

    init(_ source: ArgandSource) {
        self.source = source
        listen()
    }

    private func listen() {
        source.changed = { [weak self] in MainActor.assumeIsolated { self?.host.wake() } }
        host.wake()
    }

    @discardableResult
    private func keep<T>(_ body: () throws -> T) -> T? {
        do { return try body() } catch {
            self.error = error
            return nil
        }
    }

    // MARK: - the time and the picture

    /// The room the view has, and how many pixels a point is.
    func place(_ room: CGSize, scale: CGFloat) {
        guard room != self.room || scale != self.scale else { return }
        self.room = room
        self.scale = max(scale, 0.1)
        host.wake()
    }

    /// The points that a fixed number of cells takes.
    var wanted: CGSize? {
        guard let size = options.size else { return nil }
        measure()
        return CGSize(width: CGFloat(max(1, size.columns)) * cell.width, height: CGFloat(max(1, size.rows)) * cell.height)
    }

    @discardableResult
    private func measure() -> Bool {
        let fresh = ink.prepare(font: options.font, cell: options.cell, scale: scale)
        cell = CGSize(width: CGFloat(ink.width) / scale, height: CGFloat(ink.height) / scale)
        return fresh
    }

    private func fits() -> ArgandCellSize {
        if let size = options.size { return ArgandCellSize(columns: max(1, size.columns), rows: max(1, size.rows)) }
        // A room that is as large as its cells holds them all, whatever the last bit of the division says.
        let count = { (room: CGFloat, cell: CGFloat) in UInt32(min(max((room / cell + 0.001).rounded(.down), 1), 4096)) }
        return ArgandCellSize(columns: count(room.width, cell.width), rows: count(room.height, cell.height))
    }

    /// Let the time pass and draw what changed. Gives the parts of the view to be shown anew, and the seconds until
    /// the picture changes by itself, `nil` for never.
    func step(at seconds: TimeInterval) -> (dirty: [CGRect], next: TimeInterval?) {
        let start = began ?? (seconds, source.clock)
        began = start
        now = max(now, start.clock + ArgandTimeUs(max(0, seconds - start.at) * 1e6), source.clock)
        let still = options.motion == .reduced || (options.motion == .system && host.reducedMotion())
        keep { try source.advance(to: now, motion: still ? ARGAND_MOTION_REDUCED : ARGAND_MOTION_FULL) }

        var focus = source.focusOptions
        if focus.leaves != options.tab {
            focus.leaves = options.tab
            keep { try argandCheck(argand_tree_set_focus_options(source.tree, &focus)) }
        }

        var whole = measure()
        guard room.width > 0, room.height > 0 else { return ([], nil) }
        let fits = fits()
        let last = source.size
        let resized = last?.columns != fits.columns || last?.rows != fits.rows || size.columns == 0
        if generation == 0 || resized || whole {
            let pixels = ArgandCellSize(columns: UInt32(ink.width), rows: UInt32(ink.height))
            keep { try argandCheck(argand_tree_set_cell_pixels(source.tree, pixels)) }
        }
        if keep({ try source.publish(fits) }) != nil, resized {
            size = fits
            give(ARGAND_EVENT_RESIZE) { $0.resize = fits }
        }
        whole = whole || matte.map { $0.red != options.matte.red || $0.green != options.matte.green || $0.blue != options.matte.blue } ?? true
        matte = options.matte
        let dirty = draw(whole)
        if source.pending { return (dirty, 0) }
        return (dirty, source.nextUpdate.map { $0 > now ? Double($0 - now) / 1e6 : 0 })
    }

    private func draw(_ whole: Bool) -> [CGRect] {
        var damage = ArgandDamageView()
        guard let frame = argand_tree_frame(source.tree),
              keep({ try argandCheck(argand_tree_damage(source.tree, &damage)) }) != nil else { return [] }
        let size = argand_frame_size(frame)
        let same = !whole && ink.columns == Int(size.columns) && ink.rows == Int(size.rows)
        if same && damage.generation == generation { return [] }
        let all = ArgandCellRect(x: 0, y: 0, columns: size.columns, rows: size.rows)
        var rects = [all]
        if same && damage.reason == ARGAND_DAMAGE_PARTIAL && damage.generation == generation + 1 {
            // The other half of a wide letter lies beside the cell that changed.
            rects = (0..<damage.count).map { at in
                let rect = damage.rects[at]
                return ArgandCellRect(x: rect.origin.x - 1, y: rect.origin.y, columns: rect.size.columns + 2, rows: rect.size.rows).cut(all)
            }.filter { !$0.isEmpty }
        }
        generation = damage.generation
        rects = ink.changed(frame, rects, fresh: !same)
        ink.paint(frame, rects, matte: options.matte)
        return whole || !same ? [CGRect(origin: .zero, size: room)] : rects.map(points)
    }

    private func points(_ rect: ArgandCellRect) -> CGRect {
        CGRect(x: CGFloat(rect.origin.x) * cell.width, y: CGFloat(rect.origin.y) * cell.height,
               width: CGFloat(rect.size.columns) * cell.width, height: CGFloat(rect.size.rows) * cell.height)
    }

    /// Show the picture in a context whose origin is the upper left corner.
    func show(in context: CGContext, _ dirty: CGRect) {
        let matte = options.matte, part = { (v: UInt8) in CGFloat(v) / 255 }
        context.setFillColor(CGColor(srgbRed: part(matte.red), green: part(matte.green), blue: part(matte.blue), alpha: 1))
        context.fill(dirty)
        let top = Int((dirty.minY * scale).rounded(.down)), bottom = Int((dirty.maxY * scale).rounded(.up))
        guard let image = ink.image(rows: top, bottom) else { return }
        let place = CGRect(x: 0, y: CGFloat(max(0, top)) / scale, width: CGFloat(image.width) / scale, height: CGFloat(image.height) / scale)
        context.saveGState()
        context.clip(to: dirty)
        context.interpolationQuality = .none
        // An image has its first row at the top, and Core Graphics counts from the bottom.
        context.translateBy(x: 0, y: place.maxY + place.minY)
        context.scaleBy(x: 1, y: -1)
        context.draw(image, in: place)
        context.restoreGState()
    }

    // MARK: - input

    private func cell(at point: CGPoint) -> ArgandCellPoint {
        let inside = { (v: CGFloat, count: UInt32) in Int32(min(max(v.rounded(.down), 0), CGFloat(max(count, 1) - 1))) }
        return ArgandCellPoint(x: inside(point.x / cell.width, size.columns), y: inside(point.y / cell.height, size.rows))
    }

    /// The pointer is a finger. The view says so before what the finger does.
    var finger = false

    /// Give it an event, and the key a hint was pressed for, as if it had been typed.
    @discardableResult
    private func give(_ kind: ArgandEventKind, text: String = "", _ fill: (inout ArgandEvent.__Unnamed_union_data) -> Void = { _ in }) -> Bool {
        let used = giveOne(kind, text: text, fill)
        var key = ArgandKeyInput(), typed = ArgandByteView()
        while argand_tree_take_pressed_key(source.tree, &key, &typed) {
            giveOne(ARGAND_EVENT_KEY, text: typed.string) { $0.key = key }
        }
        return used
    }

    @discardableResult
    private func giveOne(_ kind: ArgandEventKind, text: String = "", _ fill: (inout ArgandEvent.__Unnamed_union_data) -> Void = { _ in }) -> Bool {
        var event = ArgandEvent()
        event.kind = kind
        event.at = now
        fill(&event.data)
        var policy = ArgandDispatchPolicy()
        policy.traverse_focus = options.tab
        policy.clipboard = options.clipboard
        guard let answer = keep({ try source.dispatch(event, text: text, policy: policy) }) else { return false }
        if answer.copied && options.clipboard { host.copy(source.copied) }
        host.wake()
        return answer.consumed
    }

    /// Whether the tree is told when keys are let go, which it hears before the first key it counts.
    private var releases = false
    private func tellReleases() {
        guard releases != options.keyRelease else { return }
        releaseKeys()
        releases = options.keyRelease
        keep { try argandCheck(argand_tree_set_key_releases(source.tree, releases)) }
    }

    /// A key went down. `id` is the key's own number, by which ``keyUp(_:held:)`` finds it. True when it was used.
    @discardableResult
    func key(_ key: UInt32, held: UInt32 = 0, text: String = "", again: Bool = false, id: Int? = nil) -> Bool {
        tellReleases()
        let used = give(ARGAND_EVENT_KEY, text: text) {
            $0.key = ArgandKeyInput(key: key, modifiers: held, state: again ? ARGAND_KEY_REPEAT : ARGAND_KEY_PRESS, place: 0)
        }
        if releases, let id, keys[id] == nil { keys[id] = key }
        return used
    }

    func keyUp(_ id: Int, held: UInt32 = 0) {
        guard let key = keys.removeValue(forKey: id) else { return }
        give(ARGAND_EVENT_KEY) { $0.key = ArgandKeyInput(key: key, modifiers: held, state: ARGAND_KEY_RELEASE, place: 0) }
    }

    /// What was typed: one character is a key as well, more is text.
    @discardableResult
    func type(_ text: String, held: UInt32 = 0, again: Bool = false, id: Int? = nil) -> Bool {
        guard !text.isEmpty else { return false }
        if let letter = Keys.single(text) {
            let (key, held) = Keys.chord(letter, held)
            return self.key(key, held: held, text: text, again: again, id: id)
        }
        return text.withArgandBytes { bytes in give(ARGAND_EVENT_TEXT) { $0.text = bytes } }
    }

    @discardableResult
    func paste(_ text: String) -> Bool {
        text.withArgandBytes { bytes in give(ARGAND_EVENT_PASTE) { $0.text = bytes } }
    }

    @discardableResult func copy() -> Bool { give(ARGAND_EVENT_COPY) }
    @discardableResult func cut() -> Bool { give(ARGAND_EVENT_CUT) }
    @discardableResult func selectAll() -> Bool { give(ARGAND_EVENT_SELECT_ALL) }

    /// Whether this key pastes, which a tree never does by itself.
    func pastes(_ key: UInt32, held: UInt32) -> Bool {
        var kind = ARGAND_EVENT_KEY, input = ArgandKeyInput(key: key, modifiers: held, state: ARGAND_KEY_PRESS, place: 0)
        return options.clipboard && argand_clipboard_key(&input, &kind) && kind == ARGAND_EVENT_PASTE
    }

    /// Tab brought the keys here, from the thing before or after the view.
    func enter(backward: Bool) {
        keep { try source.focusOutside() }
        if options.tab { key(Keys.tab, held: backward ? Keys.shift : 0, id: -1) }
        keyUp(-1)
        host.wake()
    }

    func releaseKeys() { for id in Array(keys.keys) { keyUp(id) } }

    /// The keys are elsewhere now.
    func leave() {
        releaseKeys()
        cancel(ARGAND_CANCEL_FOCUS_LOSS)
        keep { try source.focusOutside() }
        host.wake()
    }

    private func pointerInput(_ at: ArgandCellPoint, _ button: UInt32, _ held: UInt32, there: Bool = true) -> ArgandPointerInput {
        let size = argand_finger_cells(Double(finger ? max(options.fingerSize, 0) : 0), Double(cell.width), Double(cell.height))
        keep { try argandCheck(argand_tree_set_finger_size(source.tree, size)) }
        return ArgandPointerInput(id: 0, position: at, button: button, pressed: buttons, has_position: there, modifiers: held,
                                  kind: finger ? ARGAND_POINTER_FINGER : ARGAND_POINTER_MOUSE, pressure: 0, dx: 0, dy: 0)
    }

    func move(_ point: CGPoint, held: UInt32 = 0) {
        let at = cell(at: point)
        guard pointer?.x != at.x || pointer?.y != at.y else { return }
        pointer = at
        let input = pointerInput(at, 0, held)
        give(ARGAND_EVENT_POINTER_MOVE) { $0.pointer = input }
    }

    /// The pointer is over something else.
    func left() {
        guard buttons == 0, let at = pointer else { return }
        pointer = nil
        let input = pointerInput(at, 0, 0, there: false)
        give(ARGAND_EVENT_POINTER_MOVE) { $0.pointer = input }
    }

    @discardableResult
    func press(_ point: CGPoint, _ button: ArgandPointerButton = ARGAND_BUTTON_PRIMARY, held: UInt32 = 0) -> Bool {
        let bit = UInt32(button.rawValue), at = cell(at: point)
        guard buttons & bit == 0 else { return true }
        if button == ARGAND_BUTTON_PRIMARY && held & Keys.command != 0 && openLink(at) { return true }
        pointer = at
        buttons |= bit
        let input = pointerInput(at, bit, held)
        return give(ARGAND_EVENT_POINTER_DOWN) { $0.pointer = input }
    }

    func release(_ point: CGPoint, _ button: ArgandPointerButton = ARGAND_BUTTON_PRIMARY, held: UInt32 = 0) {
        let bit = UInt32(button.rawValue), at = cell(at: point)
        guard buttons & bit != 0 else { return }
        pointer = at
        buttons &= ~bit
        let input = pointerInput(at, bit, held)
        give(ARGAND_EVENT_POINTER_UP) { $0.pointer = input }
    }

    /// A press that nobody will end.
    func cancel(_ reason: ArgandCancelReason) {
        guard buttons != 0 else { return }
        buttons = 0
        give(ARGAND_EVENT_POINTER_CANCEL) { $0.pointer_cancel = ArgandPointerCancel(id: 0, reason: reason) }
    }

    private func openLink(_ at: ArgandCellPoint) -> Bool {
        guard options.links, let link = source.cell(Int(at.x), Int(at.y))?.link.string,
              let url = URL(string: link), let kind = url.scheme?.lowercased(), ["http", "https", "mailto"].contains(kind)
        else { return false }
        host.open(url)
        return true
    }

    /// The wheel, or two fingers. `rows` and `columns` say where the reader goes, in cells. True when the view scrolled,
    /// so that whatever it is in does not. `exact` is a finger, which went just so far; a wheel turns by notches, and what is under it
    /// says how many rows one is.
    @discardableResult
    func wheel(_ point: CGPoint, columns: CGFloat, rows: CGFloat, exact: Bool = true, held: UInt32 = 0) -> Bool {
        wheel.x += columns * options.wheelScale
        wheel.y += rows * options.wheelScale
        guard wheel.x.isFinite, wheel.y.isFinite, abs(wheel.x) < 1e6, abs(wheel.y) < 1e6 else {
            wheel = .zero
            return false
        }
        let dx = wheel.x.rounded(.towardZero), dy = wheel.y.rounded(.towardZero)
        guard dx != 0 || dy != 0 else { return wheelUsed }
        wheel.x -= dx
        wheel.y -= dy
        let input = ArgandWheelInput(position: cell(at: point), dx: Int32(dx), dy: Int32(dy), modifiers: held, cells: exact)
        wheelUsed = give(ARGAND_EVENT_WHEEL) { $0.wheel = input }
        return wheelUsed
    }

    /// Where text goes, for the window of an input method: the last line of the thing in focus, in points.
    var caret: CGRect {
        let focused = (try? source.read())?.last { $0.state & UInt32(ARGAND_READING_FOCUSED.rawValue) != 0 }?.bounds
        let place = points(focused ?? ArgandCellRect(x: 0, y: 0, columns: size.columns, rows: size.rows))
        return CGRect(x: place.minX, y: max(place.minY, place.maxY - cell.height), width: 1, height: cell.height)
    }

    /// What the screen says, for VoiceOver.
    var words: String { (try? source.read())?.map(\.name).filter { !$0.isEmpty }.joined(separator: "\n") ?? "" }
}
