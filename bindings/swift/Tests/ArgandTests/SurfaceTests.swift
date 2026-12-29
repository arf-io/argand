import CoreText
import XCTest
@testable import Argand

@MainActor
final class SurfaceTests: XCTestCase {
    private let enter = UInt32(ARGAND_KEY_ENTER.rawValue), up = UInt32(ARGAND_KEY_UP.rawValue)

    func testItFillsTheRoomAndDrawsOnlyWhatChanged() throws {
        let desk = try Desk { $0.types = true }
        XCTAssertGreaterThanOrEqual(desk.surface.size.columns, 40)
        XCTAssertGreaterThanOrEqual(desk.surface.size.rows, 10)
        XCTAssertEqual(desk.frame(), [])

        desk.surface.type("x")
        let dirty = desk.frame()
        XCTAssertEqual(desk.board.take(), ["key x+0", "text x"])
        XCTAssertFalse(dirty.isEmpty)
        XCTAssertLessThan(dirty.reduce(0) { $0 + $1.width * $1.height }, 400 * 240 / 20)
        for text in ["y", "字", "e\u{301}", "🌊"] { desk.surface.type(text) }
        desk.frame()
        let parts = desk.picture()

        // The same drawn all at once, by a surface that has never seen it before.
        let fresh = Desk(desk.surface.source)
        XCTAssertEqual(fresh.picture(), parts)
        XCTAssertTrue(parts.contains { $0 != 0xFF0A_141E && $0 != 0xFF00_0000 }, "there are letters")
        XCTAssertTrue(parts.contains(0xFF0A_141E), "the ground has the color it was given")
    }

    func testThePictureStandsUpright() throws {
        // A block in the upper half of a cell is above, and at whole pixels.
        let tree = try ArgandTree()
        final class Half: ArgandComponent {
            func paint(_ paint: ArgandPainter, size: ArgandCellSize) throws {
                try paint.fill(ArgandCellRect(x: 0, y: 0, columns: size.columns, rows: size.rows), ArgandRgba(0, 0, 255))
                try paint.text("▀", x: 2, y: 1, ArgandRgba(255, 0, 0))
            }
        }
        try tree.mount(Half())
        let desk = Desk(tree), picture = desk.picture()
        let wide = Int(desk.surface.cell.width * 2), high = Int(desk.surface.cell.height * 2)
        let at = { (x: Int, y: Int) in picture[y * 800 + x] }
        XCTAssertEqual(at(2 * wide, high), 0xFFFF_0000)
        XCTAssertEqual(at(3 * wide - 1, high + high / 2 - 1), 0xFFFF_0000)
        XCTAssertEqual(at(2 * wide, high - 1), 0xFF00_00FF)
        XCTAssertEqual(at(2 * wide, 2 * high - 1), 0xFF00_00FF)
        XCTAssertEqual(at(2 * wide - 1, high), 0xFF00_00FF)
    }

    func testAPictureThatStandsStillAsksForNothing() throws {
        let desk = try Desk()
        desk.frame()
        XCTAssertNil(desk.next)
        // A change from outside wakes the view.
        desk.woken = 0
        let tree = desk.surface.source as! ArgandTree
        try tree.focus(argand_tree_focus(tree.tree))
        XCTAssertGreaterThan(desk.woken, 0)
    }

    func testATreeThatHasRunGoesOnFromItsOwnTime() throws {
        let tree = try ArgandTree()
        try tree.mount(Board())
        try tree.advance(to: 5_000_000, motion: ARGAND_MOTION_FULL)
        let desk = Desk(tree)
        desk.frame(after: 0.5)
        XCTAssertNil(desk.surface.error)
        XCTAssertGreaterThanOrEqual(tree.clock, 5_400_000)
    }

    func testASceneMovesByItsOwnClock() throws {
        // The second one repaints itself once in ten seconds, but what it paints goes by the time.
        for wait in [16_666, 10_000_000] {
            let scene = try ArgandScene()
            try scene.command(#"{"op":"shade","id":"background","background":"plasma","repaintUs":\#(wait)}"#)
            let desk = Desk(scene)
            desk.frame()
            let before = desk.picture()
            XCTAssertNotNil(desk.next, "\(wait)")
            XCTAssertFalse(desk.frame(after: 0.5).isEmpty, "\(wait)")
            XCTAssertNotEqual(desk.picture(), before, "\(wait)")
        }
    }

    func testLessMotionIsAskedOfTheSystemUnlessTheProgramSays() throws {
        final class Watch: ArgandComponent {
            var reduced: [Bool] = []
            func paint(_ paint: ArgandPainter, size: ArgandCellSize) { reduced.append(paint.reducedMotion) }
        }
        let watch = Watch(), tree = try ArgandTree()
        let node = try tree.mount(watch), desk = Desk(tree)
        for (motion, system, wanted) in [(ArgandViewOptions.Motion.system, false, false), (.system, true, true), (.full, true, false),
                                         (.reduced, false, true)] {
            desk.surface.host.reducedMotion = { system }
            desk.surface.options.motion = motion
            try tree.invalidate(node)
            desk.frame()
            XCTAssertEqual(watch.reduced.last, wanted, "\(motion) \(system)")
        }
    }

    func testKeysAndTextArriveOnce() throws {
        let desk = try Desk()
        XCTAssertFalse(desk.surface.key(up, held: Keys.control))
        desk.surface.type("Q", held: Keys.shift)
        desk.surface.type("!", held: Keys.shift)
        XCTAssertEqual(desk.board.take(), ["key \(String(up, radix: 16))+\(Keys.control)", "key q+\(Keys.shift)", "key !+0"])
        // Let go of: only when it is asked for.
        desk.surface.key(up, id: 9)
        desk.surface.keyUp(9)
        XCTAssertEqual(desk.board.take().count, 1)
        desk.surface.options.keyRelease = true
        desk.surface.key(up, id: 9)
        XCTAssertEqual(argand_tree_keys_down(desk.surface.source.tree).count, 1)
        desk.surface.leave()
        XCTAssertEqual(desk.board.take().last, "key \(String(up, radix: 16))+0 up")
        desk.surface.keyUp(9)
        XCTAssertEqual(desk.board.take(), [])
        desk.surface.enter(backward: false)
        XCTAssertEqual(argand_tree_keys_down(desk.surface.source.tree).count, 0)
    }

    func testCopyAndPasteAreASetting() throws {
        let desk = try Desk { $0.types = true }
        XCTAssertTrue(desk.surface.copy())
        XCTAssertEqual(desk.copied, ["copied words"])
        XCTAssertTrue(desk.surface.pastes(118, held: Keys.command))
        XCTAssertFalse(desk.surface.pastes(118, held: 0))
        XCTAssertTrue(desk.surface.paste("two\nlines"))
        XCTAssertEqual(desk.board.take(), ["paste two\nlines"])
        desk.surface.options.clipboard = false
        XCTAssertFalse(desk.surface.pastes(118, held: Keys.command))
        desk.surface.copy()
        XCTAssertEqual(desk.copied, ["copied words"])
    }

    func testTabGoesThroughAndOut() throws {
        let desk = try Desk()
        desk.surface.enter(backward: false)
        XCTAssertEqual(desk.stop, 0)
        for wanted in [1, 2] as [Int32] {
            desk.frame()
            XCTAssertTrue(desk.surface.key(Keys.tab))
            XCTAssertEqual(desk.stop, wanted)
        }
        desk.surface.key(enter)
        XCTAssertEqual(desk.board.take().filter { !$0.hasPrefix("key") }, ["down 12,0 b1", "up 12,0"])
        XCTAssertFalse(desk.surface.key(Keys.tab), "after the last one Tab is the window's")
        XCTAssertNil(desk.stop)
        desk.surface.leave()
        desk.surface.enter(backward: true)
        XCTAssertEqual(desk.stop, 2)
        // One step for Tab, when the program wants that.
        desk.surface.leave()
        desk.surface.options.tab = false
        desk.frame()
        desk.surface.enter(backward: false)
        XCTAssertNil(desk.stop)
    }

    func testTheMouseHitsTheCellItIsOn() throws {
        let desk = try Desk()
        desk.surface.move(desk.middle(7, 1))
        desk.surface.press(desk.middle(7, 1))
        // Held, it is the board's wherever it goes; the edge is as far as it gets.
        desk.surface.release(CGPoint(x: -50, y: 9999))
        XCTAssertEqual(desk.board.take(), ["down 7,1 b1", "up 0,\(desk.surface.size.rows - 1)"])
        desk.surface.press(desk.middle(1, 1), ARGAND_BUTTON_SECONDARY)
        desk.surface.leave()
        XCTAssertEqual(desk.board.take(), ["down 1,1 b\(ARGAND_BUTTON_SECONDARY.rawValue)", "cancel"])
        desk.surface.release(desk.middle(1, 1), ARGAND_BUTTON_SECONDARY)
        XCTAssertEqual(desk.board.take(), [])
    }

    func testAHintPressesItsKey() throws {
        let desk = try Desk { $0.hint = true }
        let click = { (y: Int) -> [String] in
            desk.surface.press(desk.middle(2, y))
            desk.surface.release(desk.middle(2, y))
            desk.frame()
            return desk.board.take()
        }
        XCTAssertEqual(click(5), ["key n+0"])
        // Tab goes on to it after the three buttons, and Enter does the same.
        for _ in 0..<4 { desk.surface.key(Keys.tab) }
        _ = desk.board.take()
        desk.surface.key(enter)
        XCTAssertEqual(desk.board.take(), ["key n+0"])

        // A mouse a row above it means what is there; a finger means the hint, unless the program wants it otherwise.
        for (finger, size, pressed) in [(false, 44, false), (true, 44, true), (true, 0, false), (false, 44, false)] as [(Bool, CGFloat, Bool)] {
            desk.surface.finger = finger
            desk.surface.options.fingerSize = size
            XCTAssertEqual(click(4), pressed ? ["key n+0"] : ["down 2,4 b1", "up 2,4"], "finger \(finger), \(size)")
        }
    }

    func testTheWheelAddsUpAndSaysWhetherItWasUsed() throws {
        let desk = try Desk()
        XCTAssertFalse(desk.surface.wheel(desk.middle(3, 3), columns: 0, rows: 0.4))
        XCTAssertTrue(desk.surface.wheel(desk.middle(3, 3), columns: 0, rows: 0.7))
        XCTAssertTrue(desk.surface.wheel(desk.middle(3, 3), columns: 0, rows: 0.1), "a part of a row belongs to the same scroll")
        desk.surface.options.wheelScale = 3
        desk.surface.wheel(desk.middle(3, 3), columns: -1, rows: 0)
        XCTAssertEqual(desk.board.take(), ["wheel 0,1 cells", "wheel -3,0 cells"])
        desk.surface.wheel(desk.middle(3, 3), columns: 0, rows: 1, exact: false)
        XCTAssertEqual(desk.board.take(), ["wheel 0,3"], "a notch is no row")
        XCTAssertFalse(desk.surface.wheel(desk.middle(3, 3), columns: 0, rows: .nan))
        desk.board.scrolls = false
        XCTAssertFalse(desk.surface.wheel(desk.middle(3, 3), columns: 0, rows: 2))
    }

    func testALinkOpensWithCommandAndAClick() throws {
        for (link, opens) in [("https://example.org/a", true), ("mailto:a@example.org", true), ("file:///etc/passwd", false), ("javascript:alert(1)", false)] {
            let desk = try Desk { $0.link = link }
            desk.surface.press(desk.middle(1, 3))
            desk.surface.release(desk.middle(1, 3))
            XCTAssertEqual(desk.opened, [], "a plain click is the board's")
            desk.surface.press(desk.middle(1, 3), held: Keys.command)
            desk.surface.release(desk.middle(1, 3), held: Keys.command)
            XCTAssertEqual(desk.opened, opens ? [link] : [])
            desk.surface.options.links = false
            desk.surface.press(desk.middle(1, 3), held: Keys.command)
            XCTAssertEqual(desk.opened, opens ? [link] : [])
        }
    }

    func testANumberOfCellsAndACellCanBeFixed() throws {
        let desk = try Desk()
        desk.surface.options.size = ArgandCellSize(columns: 20, rows: 5)
        desk.surface.options.cell = ArgandCellSize(columns: 10, rows: 20)
        XCTAssertFalse(desk.frame().isEmpty)
        XCTAssertEqual(desk.surface.size.columns, 20)
        XCTAssertEqual(desk.surface.wanted, CGSize(width: 100, height: 50))
        desk.surface.options.size = nil
        desk.frame()
        XCTAssertEqual(desk.surface.size.columns, 80)
        let before = desk.surface.cell
        desk.surface.options.cell = nil
        desk.surface.options.font = CTFontCreateWithName("Menlo" as CFString, 26, nil)
        desk.frame()
        XCTAssertGreaterThan(desk.surface.cell.width, before.width)
        XCTAssertLessThan(desk.surface.size.columns, 80)
    }

    func testAnotherMatteDrawsEverythingAnew() throws {
        let desk = try Desk()
        desk.surface.options.size = ArgandCellSize(columns: 20, rows: 5)
        desk.frame()
        XCTAssertEqual(desk.frame(), [])
        desk.surface.options.matte = ArgandRgba(200, 0, 0)
        XCTAssertEqual(desk.frame(), [CGRect(x: 0, y: 0, width: 400, height: 240)])
        XCTAssertEqual(desk.picture().last, 0xFFC8_0000, "and the rest of the view that no cell covers")
    }

    func testItGoesOnAfterSomethingWasRefused() throws {
        let desk = try Desk { $0.types = true }
        let before = desk.picture()
        desk.board.fails = true
        desk.surface.type("x")
        desk.frame()
        XCTAssertEqual(desk.surface.error as? Refused, Refused(why: "no paint left"), "the error comes out as it was thrown")
        XCTAssertEqual(desk.picture(), before)
        desk.board.fails = false
        desk.surface.error = nil
        XCTAssertFalse(desk.frame().isEmpty)
        XCTAssertNil(desk.surface.error)
    }

    func testAnotherSourceTakesThePlaceOfTheFirst() throws {
        let desk = try Desk(), scene = try ArgandScene()
        weak var first: ArgandTree?
        first = desk.surface.source as? ArgandTree
        try scene.command(#"{"op":"label","id":"hello","text":"Hello"}"#)
        desk.surface.source = scene
        XCTAssertFalse(desk.frame().isEmpty)
        XCTAssertEqual(scene.picture.first?.hasPrefix("Hello"), true)
        XCTAssertNil(first, "nobody holds the first one any more")
        XCTAssertEqual(desk.surface.words, "Hello")
    }
}

final class SourceTests: XCTestCase {
    func testASceneSaysWhatItRefused() throws {
        let scene = try ArgandScene()
        XCTAssertThrowsError(try scene.command(#"{"op":"no-such-thing"}"#)) { error in
            XCTAssertTrue("\(error)".contains("no-such-thing") || !(error as! ArgandFailure).words.isEmpty, "\(error)")
        }
        XCTAssertThrowsError(try scene.command("{"))
        try scene.command(#"{"op":"label","id":"a","text":"fine"}"#)
    }

    /// The number of the example's bay, in a field that is far too high for it.
    func testALargeNumberKeepsItsShape() throws {
        for (fit, rows) in [("keep", 7...10), ("fill", 24...24)] {
            let scene = try ArgandScene()
            try scene.command(##"{"op":"digits","id":"tide","value":62,"face":"segments","sampling":"octant","foreground":"#ffb86b","stroke":4,"fit":"\##(fit)"}"##)
            try scene.publish(ArgandCellSize(columns: 18, rows: 24))
            // A cell that is full has no letter: it is a blank in the digits' color.
            let picture = scene.picture
            let drawn = picture.indices.filter { y in
                !picture[y].trimmingCharacters(in: .whitespaces).isEmpty || (0..<18).contains { x in
                    guard let ground = scene.cell(x, y)?.style.background else { return false }
                    return (ground.red, ground.green, ground.blue) == (0xff, 0xb8, 0x6b)
                }
            }
            XCTAssertTrue(rows.contains(drawn.count), "\(fit): \(drawn)")
            let first = try XCTUnwrap(drawn.first), last = try XCTUnwrap(drawn.last)
            XCTAssertLessThanOrEqual(abs(first - (23 - last)), 1, fit)
        }
    }

    func testAWordOfTheProgramsOwn() throws {
        var said: [String] = []
        let scene = try ArgandScene()
        try scene.register("shout", ["what": ARGAND_SCENE_STRING, "times": ARGAND_SCENE_INTEGER]) { given in
            guard given.has("what") else { throw Refused(why: "shout what?") }
            said.append(String(repeating: given.text("what"), count: max(1, Int(given.integer("times")))))
        }
        try scene.command(#"[{"op":"shout","what":"ho","times":2},{"op":"shout","what":"hey"}]"#)
        XCTAssertEqual(said, ["hoho", "hey"])
        XCTAssertThrowsError(try scene.command(#"{"op":"shout"}"#)) { XCTAssertEqual($0 as? Refused, Refused(why: "shout what?")) }
        XCTAssertThrowsError(try scene.command(#"{"op":"shout","volume":11}"#))
        // A word that is told again has the new meaning.
        try scene.register("shout") { _ in said.append("hush") }
        try scene.command(#"{"op":"shout"}"#)
        XCTAssertEqual(said.last, "hush")
    }

    func testATreeLetsGoOfItsComponents() throws {
        weak var gone: Board?
        let tree = try ArgandTree()
        let node = try { () -> ArgandNodeId in
            let board = Board()
            gone = board
            return try tree.mount(board)
        }()
        XCTAssertNotNil(gone)
        try tree.publish(ArgandCellSize(columns: 20, rows: 4))
        XCTAssertEqual(tree.picture[0].prefix(12), " A    B    C")
        XCTAssertNil(tree.cell(20, 0))
        try tree.remove(node)
        try tree.publish(ArgandCellSize(columns: 20, rows: 4))
        XCTAssertNil(gone)
        XCTAssertThrowsError(try tree.focus(node))
    }

    func testChordsAreAsATerminalReportsThem() {
        for (letter, held, key, left) in [("A", UInt32(0), UInt32(97), Keys.shift), ("a", Keys.control, 97, Keys.control), ("?", Keys.shift | Keys.alt, 63, Keys.alt)] {
            let chord = Keys.chord(Keys.single(letter)!, held)
            XCTAssertEqual(chord.key, key)
            XCTAssertEqual(chord.held, left)
        }
        XCTAssertNil(Keys.single("ab"))
        XCTAssertNil(Keys.single("\u{F700}"))
        XCTAssertNil(Keys.single("\t"))
        XCTAssertNil(Keys.function(13))
        XCTAssertEqual(Keys.function(12), UInt32(ARGAND_KEY_F12.rawValue))
    }
}
