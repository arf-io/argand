import Foundation

/// What a view shows: an ``ArgandTree``, an ``ArgandScene``, or a type of your own that holds one of them and does more,
/// such as handling its intents after each input.
public protocol ArgandSource: AnyObject {
    /// The tree that is shown, for the functions of the C library. Ask each time: a scene that is restored has another one.
    var tree: OpaquePointer { get }
    /// The time it is now, in microseconds: the view's clock begins here.
    var clock: ArgandTimeUs { get }
    /// Let the time pass.
    func advance(to now: ArgandTimeUs, motion: ArgandMotionPolicy) throws
    /// When the picture changes by itself, `nil` for never.
    var nextUpdate: ArgandTimeUs? { get }
    /// Draw a frame of this size, unless the last one still stands.
    func publish(_ size: ArgandCellSize) throws
    /// Give it a key, text, the pointer or the wheel. `text` is what a key typed.
    func dispatch(_ event: ArgandEvent, text: String, policy: ArgandDispatchPolicy) throws -> ArgandDispatchResult
    /// Called when something was changed from outside of the view, so that the view looks. The view sets it.
    var changed: (() -> Void)? { get set }
}

/// One thing on the screen, as a person would read it.
public struct ArgandWords {
    public let node: ArgandNodeId
    public let role: ArgandRole
    /// `ARGAND_READING_` bits.
    public let state: UInt32
    public let level: UInt32
    public let bounds: ArgandCellRect
    public let name, value: String
}

extension ArgandSource {
    public var clock: ArgandTimeUs { 0 }

    /// Whether it has to be drawn anew at once, also when nothing is pressed and no time passes.
    public var pending: Bool { argand_tree_pending(tree) != ARGAND_INVALIDATE_NONE }

    /// The size of the frame that was drawn last, `nil` before the first.
    public var size: ArgandCellSize? { argand_tree_frame(tree).map { argand_frame_size($0) } }

    /// The glyph and the colors of a cell, `nil` outside of the frame. The glyph is borrowed until the next publish.
    public func cell(_ x: Int, _ y: Int) -> ArgandCellView? {
        guard let frame = argand_tree_frame(tree), let x = Int32(exactly: x), let y = Int32(exactly: y) else { return nil }
        var cell = ArgandCellView()
        return argand_frame_cell(frame, ArgandCellPoint(x: x, y: y), &cell) == ARGAND_RESULT_OK ? cell : nil
    }

    /// The rows of the frame as plain text.
    public var picture: [String] {
        guard let size else { return [] }
        return (0..<Int(size.rows)).map { y in
            var row = ""
            for x in 0..<Int(size.columns) {
                guard let cell = cell(x, y), cell.lead.x == Int32(x) else { continue }
                row += cell.glyph.count == 0 ? " " : cell.glyph.string
            }
            return row
        }
    }

    /// The text the last input copied.
    public var copied: String { argand_tree_copied(tree).string }

    /// Whether the thing in focus wants text.
    public var takesText: Bool { argand_tree_takes_text(tree) }

    /// How the mark of Tab looks, and whether Tab leaves at the ends.
    public var focusOptions: ArgandFocusOptions { argand_tree_focus_options(tree) }

    public func setFocusOptions(_ options: ArgandFocusOptions) throws {
        var options = options
        try argandCheck(argand_tree_set_focus_options(tree, &options))
        changed?()
    }

    /// The keys are elsewhere: take the mark away, and begin at the end Tab comes from.
    public func focusOutside() throws { try argandCheck(argand_tree_focus_outside(tree)) }

    /// What can be read on the screen, in reading order.
    public func read(frontOnly: Bool = false) throws -> [ArgandWords] {
        try withReading(frontOnly) { reading in
            try (0..<argand_reading_count(reading)).map { at in
                var item = ArgandReadingItem()
                try argandCheck(argand_reading_item(reading, at, &item))
                return ArgandWords(node: item.node, role: item.role, state: item.state, level: item.level,
                                   bounds: item.bounds, name: item.name.string, value: item.value.string)
            }
        }
    }

    /// The same as text, a line for each thing.
    public func readText(frontOnly: Bool = false) throws -> String {
        try withReading(frontOnly) { reading in
            var count = 0
            let asked = argand_reading_text(reading, nil, 0, &count)
            guard count > 0 else {
                try argandCheck(asked)
                return ""
            }
            var bytes = [CChar](repeating: 0, count: count)
            try argandCheck(argand_reading_text(reading, &bytes, count, nil))
            return bytes.withUnsafeBufferPointer { ArgandByteView(data: $0.baseAddress, count: count).string }
        }
    }

    private func withReading<T>(_ frontOnly: Bool, _ body: (OpaquePointer) throws -> T) throws -> T {
        var options = ArgandReadingOptions(front_only: frontOnly), reading: OpaquePointer?
        try argandCheck(argand_tree_read(tree, &options, &reading))
        guard let reading else { throw ArgandFailure(ARGAND_RESULT_ALLOCATION_FAILED) }
        defer { argand_reading_destroy(reading) }
        return try body(reading)
    }
}
