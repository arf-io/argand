import Foundation

/// A tree of components. It goes when the last one who holds it lets go.
///
/// Everything the C library does with a tree works with ``tree``; call ``changed`` afterwards when a view shows it:
///
///     try argandCheck(argand_label_mount(tree.tree, parent, &label, options, &node))
///     tree.changed?()
///
/// A tree belongs to one thread at a time.
public final class ArgandTree: ArgandSource {
    public let tree: OpaquePointer
    public var changed: (() -> Void)?

    public init() throws {
        var made: OpaquePointer?
        try argandCheck(argand_tree_create(nil, &made))
        guard let made else { throw ArgandFailure(ARGAND_RESULT_ALLOCATION_FAILED) }
        tree = made
    }

    deinit { argand_tree_destroy(tree) }

    public var clock: ArgandTimeUs { argand_tree_time(tree) }

    public func advance(to now: ArgandTimeUs, motion: ArgandMotionPolicy) throws {
        try argandCheck(argand_tree_tick(tree, now, motion))
    }

    public var nextUpdate: ArgandTimeUs? {
        let next = argand_tree_next_update(tree)
        return next.scheduled ? next.at : nil
    }

    public func publish(_ size: ArgandCellSize) throws {
        if !pending, let last = self.size, last.columns == size.columns, last.rows == size.rows { return }
        try argandCheck(argand_tree_publish(tree, size))
    }

    public func dispatch(_ event: ArgandEvent, text: String = "",
                         policy: ArgandDispatchPolicy = ArgandDispatchPolicy()) throws -> ArgandDispatchResult {
        var event = event, policy = policy, out = ArgandDispatchResult()
        try text.withArgandBytes { try argandCheck(argand_tree_dispatch(tree, &event, $0, &policy, &out)) }
        return out
    }
}

// MARK: - Components of your own

/// A component written in Swift. Everything but ``paint(_:size:)`` has an answer already. What a function throws comes
/// out of the call that led to it: of `publish`, of `dispatch`, or as the view's error.
///
/// A component holds no other components. For one that does, mount an `ArgandComponentOps` of your own with the C library.
public protocol ArgandComponent: AnyObject {
    /// How many cells it would like. The library gives it what there is.
    func measure(_ room: ArgandConstraints) throws -> ArgandCellSize
    func paint(_ paint: ArgandPainter, size: ArgandCellSize) throws
    /// The time went on. Say when to be asked again, and whether something has to be drawn anew.
    func update(_ info: ArgandUpdateInfo) throws -> ArgandUpdateReply
    func event(_ event: ArgandEvent, _ context: OpaquePointer) throws -> ArgandEventReply
}

extension ArgandComponent {
    public func measure(_ room: ArgandConstraints) -> ArgandCellSize {
        ArgandCellSize(columns: room.columns.bounded ? room.columns.max : max(room.columns.min, 1),
                       rows: room.rows.bounded ? room.rows.max : max(room.rows.min, 1))
    }

    public func update(_ info: ArgandUpdateInfo) -> ArgandUpdateReply { ArgandUpdateReply() }
    public func event(_ event: ArgandEvent, _ context: OpaquePointer) -> ArgandEventReply { ArgandEventReply() }
}

private final class Holder {
    let component: ArgandComponent
    init(_ component: ArgandComponent) { self.component = component }

    static func of(_ state: UnsafeRawPointer?) -> ArgandComponent {
        Unmanaged<Holder>.fromOpaque(state!).takeUnretainedValue().component
    }

    static var ops = ArgandComponentOps(
        measure: { state, _, room, out in Thrown.from { out!.pointee = try Holder.of(state).measure(room) } },
        layout: { _, _, _ in ARGAND_RESULT_OK },
        update: { state, info, out in Thrown.from { out!.pointee = try Holder.of(state).update(info) } },
        paint: { state, context, size in
            Thrown.from { try Holder.of(state).paint(ArgandPainter(context: context!), size: size) }
        },
        event: { state, context, event, out in
            Thrown.from { out!.pointee = try Holder.of(state).event(event!.pointee, context!) }
        },
        dispose: { state in Unmanaged<Holder>.fromOpaque(state!).release() }
    )
}

extension ArgandSource {
    /// Put a component of your own in the tree. The tree holds it until the node goes.
    @discardableResult
    public func mount(_ component: ArgandComponent, in parent: ArgandNodeId = ArgandNodeId(), focusable: Bool = false,
                      hitTestable: Bool = true) throws -> ArgandNodeId {
        let holder = Unmanaged.passRetained(Holder(component))
        var node = ArgandNodeId()
        let options = ArgandMountOptions(enabled: true, focusable: focusable, hit_testable: hitTestable)
        let result = argand_tree_mount(tree, parent, &Holder.ops, holder.toOpaque(), options, &node)
        if result != ARGAND_RESULT_OK { holder.release() }
        try argandCheck(result)
        changed?()
        return node
    }

    public func remove(_ node: ArgandNodeId) throws {
        try argandCheck(argand_tree_remove(tree, node))
        changed?()
    }

    /// Say that a component has to be drawn anew.
    public func invalidate(_ node: ArgandNodeId, _ what: ArgandInvalidation = ARGAND_INVALIDATE_PAINT) throws {
        try argandCheck(argand_tree_invalidate(tree, node, what))
        changed?()
    }

    public func focus(_ node: ArgandNodeId) throws {
        try argandCheck(argand_tree_set_focus(tree, node))
        changed?()
    }
}

/// Where a component draws. It holds only while `paint` runs.
public struct ArgandPainter {
    /// For the drawing functions of the C library.
    public let context: OpaquePointer

    public var time: ArgandTimeUs { argand_paint_time(context) }
    public var reducedMotion: Bool { argand_paint_motion(context) == ARGAND_MOTION_REDUCED }

    public func fill(_ rect: ArgandCellRect, _ color: ArgandRgba) throws {
        try argandCheck(argand_paint_fill(context, rect, color))
    }

    /// Write one line and get how many columns it took. Characters that are two columns wide take two.
    @discardableResult
    public func text(_ text: String, x: Int32, y: Int32, _ foreground: ArgandRgba, on background: ArgandRgba = ArgandRgba(0, 0, 0, 0),
                     letters: UInt32 = 0) throws -> Int32 {
        try text.withArgandBytes { bytes in
            var walk = ArgandGraphemeIterator()
            try argandCheck(argand_grapheme_iterator_init(&walk, bytes))
            try argandCheck(argand_paint_letters(context, letters))
            let style = ArgandCellStyle(foreground: foreground, background: background)
            let widths = ArgandWidthPolicy(ambiguous: ARGAND_WIDTH_ONE, emoji: ARGAND_WIDTH_TWO)
            var at = x
            while true {
                var span = ArgandByteSpan(), more = false
                try argandCheck(argand_grapheme_iterator_next(&walk, &span, &more))
                guard more else { break }
                let glyph = ArgandByteView(data: bytes.data! + span.begin, count: span.end - span.begin)
                var metrics = ArgandGlyphMetrics()
                try argandCheck(argand_glyph_measure(glyph, widths, &metrics))
                guard metrics.columns > 0 else { continue }
                try argandCheck(argand_paint_glyph(context, ArgandCellPoint(x: at, y: y), glyph, metrics.columns, style))
                at += Int32(metrics.columns)
            }
            try argandCheck(argand_paint_letters(context, 0))
            return at - x
        }
    }

    /// What is written inside `body` leads to an address.
    public func link(_ address: String, _ body: () throws -> Void) throws {
        try address.withArgandBytes { try argandCheck(argand_paint_link(context, $0)) }
        try body()
        try argandCheck(argand_paint_link(context, ArgandByteView()))
    }

    /// Say that a click here does something, so that Tab comes by and Enter presses it (`<argand/focus.h>`).
    public func stop(_ rect: ArgandCellRect, id: Int32, data: Int32 = 0, section: Int32 = 0) throws {
        try stop(ArgandFocusStop(bounds: rect, id: id, data: data, section: section, kind: ARGAND_STOP_CLICK))
    }

    /// The same for a stop of another kind, such as a hint of ``argandKeyHints(_:)``.
    public func stop(_ stop: ArgandFocusStop) throws {
        var stop = stop
        try argandCheck(argand_paint_stop(context, &stop))
    }
}

/// The keys that a line of hints names, such as "n next   ? help". Say with ``ArgandPainter/stop(_:)`` where each is drawn,
/// and it can be pressed: `argand_key_hint_stop` makes the stop. A label does all of it by itself.
public func argandKeyHints(_ text: String) throws -> [ArgandKeyHint] {
    try text.withArgandBytes { bytes in
        var count = 0
        try argandCheck(argand_key_hints(bytes, nil, 0, &count))
        var out = [ArgandKeyHint](repeating: ArgandKeyHint(), count: count)
        try argandCheck(argand_key_hints(bytes, &out, count, &count))
        return out
    }
}
