import CoreGraphics
import XCTest
@testable import Argand

let ink = ArgandRgba(230, 240, 250), ground = ArgandRgba(10, 20, 30)

struct Refused: Error, Equatable { let why: String }

/// Three buttons in a row and what was typed below them. It writes down what it was told.
final class Board: ArgandComponent {
    var log: [String] = []
    var typed = ""
    var types = false
    var scrolls = true
    /// Consumes Tab and Escape itself.
    var greedy = false
    var link: String?
    /// Says "n next" in the fifth row, which can be pressed.
    var hint = false
    var fails = false

    func take() -> [String] {
        defer { log = [] }
        return log
    }

    func paint(_ paint: ArgandPainter, size: ArgandCellSize) throws {
        if fails { throw Refused(why: "no paint left") }
        try paint.fill(ArgandCellRect(x: 0, y: 0, columns: size.columns, rows: size.rows), ground)
        for (n, name) in ["A", "B", "C"].enumerated() {
            try paint.stop(ArgandCellRect(x: Int32(n) * 5, y: 0, columns: 4, rows: 1), id: 1, data: Int32(n))
            try paint.text(name, x: Int32(n) * 5 + 1, y: 0, ink)
        }
        try paint.text(typed, x: 0, y: 2, ink)
        if hint {
            var hint = try argandKeyHints("n next")[0]
            try paint.stop(argand_key_hint_stop(&hint, ArgandCellRect(x: 1, y: 5, columns: 6, rows: 1)))
            try paint.text("n next", x: 1, y: 5, ink)
        }
        if let link { try paint.link(link) { try paint.text("L", x: 1, y: 3, ink) } }
    }

    func event(_ event: ArgandEvent, _ context: OpaquePointer) throws -> ArgandEventReply {
        var reply = ArgandEventReply(), at = ArgandCellPoint()
        let place = argand_event_local_position(context, &at) ? "\(at.x),\(at.y)" : ""
        switch event.kind {
        case ARGAND_EVENT_KEY:
            let key = event.data.key
            let name = UnicodeScalar(key.key).flatMap { Keys.single(String($0)) }.map(String.init) ?? String(key.key, radix: 16)
            let state = key.state == ARGAND_KEY_RELEASE ? " up" : key.state == ARGAND_KEY_REPEAT ? " again" : ""
            log.append("key \(name)+\(key.modifiers)\(state)")
            reply.consume = greedy && (key.key == Keys.tab || key.key == Keys.escape)
        case ARGAND_EVENT_TEXT where types:
            let text = event.data.text.string
            log.append("text \(text)")
            typed += text
            reply.consume = true
            reply.invalidate = ARGAND_INVALIDATE_PAINT
        case ARGAND_EVENT_PASTE where types:
            // An empty one asks whether text is wanted.
            let text = event.data.text.string
            if !text.isEmpty { log.append("paste \(text)") }
            reply.consume = true
        case ARGAND_EVENT_COPY:
            try "copied words".withArgandBytes { try argandCheck(argand_event_copy(context, $0)) }
            reply.consume = true
        case ARGAND_EVENT_POINTER_DOWN:
            log.append("down \(place) b\(event.data.pointer.button)")
            reply.consume = true
            reply.capture = ARGAND_CAPTURE_TAKE
        case ARGAND_EVENT_POINTER_UP:
            log.append("up \(place)")
            reply.consume = true
        case ARGAND_EVENT_POINTER_CANCEL: log.append("cancel")
        case ARGAND_EVENT_WHEEL where scrolls:
            log.append("wheel \(event.data.wheel.dx),\(event.data.wheel.dy)\(event.data.wheel.cells ? " cells" : "")")
            reply.consume = true
        default: break
        }
        return reply
    }
}

/// A surface without a view, and a clock that goes by hand.
@MainActor
final class Desk {
    let board = Board()
    let surface: Surface
    var time = 100.0
    var next: TimeInterval?
    var copied: [String] = [], opened: [String] = [], woken = 0

    init(_ change: (Board) -> Void = { _ in }) throws {
        change(board)
        let tree = try ArgandTree()
        let node = try tree.mount(board, focusable: true)
        // The focus can be on what has a place.
        if !board.fails { try tree.publish(ArgandCellSize(columns: 20, rows: 5)); try tree.focus(node) }
        surface = Surface(tree)
        listen()
        frame()
    }

    init(_ source: ArgandSource) {
        surface = Surface(source)
        listen()
        frame()
    }

    private func listen() {
        surface.host.copy = { [unowned self] in copied.append($0) }
        surface.host.open = { [unowned self] in opened.append($0.absoluteString) }
        surface.host.wake = { [unowned self] in woken += 1 }
        surface.place(CGSize(width: 400, height: 240), scale: 2)
    }

    @discardableResult
    func frame(after seconds: TimeInterval = 0.02) -> [CGRect] {
        time += seconds
        let (dirty, next) = surface.step(at: time)
        self.next = next
        return dirty
    }

    func middle(_ x: Int, _ y: Int) -> CGPoint {
        CGPoint(x: (CGFloat(x) + 0.5) * surface.cell.width, y: (CGFloat(y) + 0.5) * surface.cell.height)
    }

    var stop: Int32? {
        var node = ArgandNodeId(), stop = ArgandFocusStop()
        return argand_tree_focus_stop(surface.source.tree, &node, &stop) ? stop.data : nil
    }

    /// The view's picture, as its `draw` makes it.
    func picture() -> [UInt32] {
        let width = 800, height = 480
        var out = [UInt32](repeating: 0, count: width * height)
        out.withUnsafeMutableBytes { bytes in
            let context = CGContext(data: bytes.baseAddress, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4,
                                    space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                    bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)!
            context.translateBy(x: 0, y: CGFloat(height))
            context.scaleBy(x: 2, y: -2)
            surface.show(in: context, CGRect(x: 0, y: 0, width: 400, height: 240))
        }
        return out
    }
}
