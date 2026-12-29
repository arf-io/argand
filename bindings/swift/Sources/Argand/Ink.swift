import CoreGraphics
import CoreText
import Foundation

/// Cells to pixels: letters by Core Text, lines and blocks by `argand_cell_shape`.
final class Ink {
    /// How much of each pixel is covered, or a letter with colors of its own.
    private enum Stamp {
        case cover([UInt8], letter: Bool)
        case picture([UInt32])
        case nothing
    }

    private struct Key: Hashable {
        /// Up to seven bytes of the glyph, then its columns and its letters. A longer glyph is in `long`.
        var short: UInt64
        var long: String?
    }

    private struct Made: Equatable {
        var font: CTFont
        var scale: CGFloat
        var cell: CGSize?
    }

    /// Letters that are kept before all of them are drawn anew.
    private static let kept = 4096
    private static let srgb = CGColorSpace(name: CGColorSpace.sRGB)!

    /// A cell in pixels.
    private(set) var width = 0, height = 0
    private var made: Made?
    private var font: CTFont!
    private var baseline: CGFloat = 0
    private var stamps: [Key: Stamp] = [:]

    // The picture: blue, green, red and 255 in each pixel, from the upper left.
    private(set) var pixels: [UInt32] = []
    private(set) var columns = 0, rows = 0
    /// What each cell of the picture shows, as a number.
    private var shown: [Int] = []

    /// True when every cell has to be drawn anew.
    func prepare(font wanted: CTFont, cell: ArgandCellSize?, scale: CGFloat) -> Bool {
        let now = Made(font: wanted, scale: scale, cell: cell.map { CGSize(width: Int($0.columns), height: Int($0.rows)) })
        guard now != made else { return false }
        made = now
        font = CTFontCreateCopyWithAttributes(wanted, CTFontGetSize(wanted) * scale, nil, nil)
        var letter: UniChar = 0x4D, glyph = CGGlyph(), advance = CGSize.zero
        CTFontGetGlyphsForCharacters(font, &letter, &glyph, 1)
        CTFontGetAdvancesForGlyphs(font, .horizontal, &glyph, &advance, 1)
        let up = CTFontGetAscent(font), down = CTFontGetDescent(font), between = CTFontGetLeading(font)
        let side = { (v: CGFloat) in Int(min(max(v.rounded(), 1), CGFloat(ARGAND_CELL_SHAPE_SIDE))) }
        width = cell.map { side(CGFloat($0.columns)) } ?? side(advance.width)
        height = cell.map { side(CGFloat($0.rows)) } ?? side(up + down + between)
        // From the lower edge, as Core Graphics counts.
        baseline = ((CGFloat(height) - up - down) / 2 + down).rounded()
        stamps.removeAll()
        return true
    }

    /// The parts of `rects` whose cells are not what they were. A component that draws one letter anew has drawn all of
    /// its cells, and most of them are the same. With `fresh` nothing of the picture is known.
    func changed(_ frame: OpaquePointer, _ rects: [ArgandCellRect], fresh: Bool) -> [ArgandCellRect] {
        let size = argand_frame_size(frame), wide = Int(size.columns), count = wide * Int(size.rows)
        let known = !fresh && shown.count == count
        if !known { shown = [Int](repeating: 0, count: count) }
        var out: [ArgandCellRect] = []
        for rect in rects {
            let first = out.count
            for y in rect.origin.y..<rect.origin.y + Int32(rect.size.rows) {
                var from = Int32.max, to = Int32.min
                for x in rect.origin.x..<rect.origin.x + Int32(rect.size.columns) {
                    let shows = Ink.mark(frame, ArgandCellPoint(x: x, y: y)), at = Int(y) * wide + Int(x)
                    guard !known || shown[at] != shows else { continue }
                    shown[at] = shows
                    from = min(from, x)
                    to = x + 1
                }
                guard from < to else { continue }
                let row = ArgandCellRect(x: from, y: y, columns: UInt32(to - from), rows: 1)
                // Rows that lie together go as one piece, unless that would take much that is the same.
                if out.count > first, let last = out.last, last.origin.y + Int32(last.size.rows) == y {
                    let left = min(from, last.origin.x), right = max(to, last.origin.x + Int32(last.size.columns))
                    let both = ArgandCellRect(x: left, y: last.origin.y, columns: UInt32(right - left), rows: last.size.rows + 1)
                    let area = { (r: ArgandCellRect) in Int(r.size.columns) * Int(r.size.rows) }
                    if area(both) <= 2 * (area(last) + area(row)) {
                        out[out.count - 1] = both
                        continue
                    }
                }
                out.append(row)
            }
        }
        return out
    }

    /// All that `paint` reads of a cell, as one number.
    private static func mark(_ frame: OpaquePointer, _ at: ArgandCellPoint) -> Int {
        var sum = Hasher(), cell = ArgandCellView()
        guard argand_frame_cell(frame, at, &cell) == ARGAND_RESULT_OK else { return 0 }
        var style = cell.style
        if cell.lead.x != at.x || cell.lead.y != at.y {
            var lead = ArgandCellView()
            if argand_frame_cell(frame, cell.lead, &lead) == ARGAND_RESULT_OK { style = lead.style }
        }
        for c in [style.foreground, style.background] {
            sum.combine(UInt32(c.red) << 24 | UInt32(c.green) << 16 | UInt32(c.blue) << 8 | UInt32(c.alpha))
        }
        sum.combine(cell.letters)
        sum.combine(cell.glyph_columns)
        sum.combine(at.x - cell.lead.x)
        sum.combine(bytes: UnsafeRawBufferPointer(start: cell.glyph.data, count: cell.glyph.count))
        return sum.finalize()
    }

    /// Draw these cells. A picture of another size is begun anew.
    func paint(_ frame: OpaquePointer, _ rects: [ArgandCellRect], matte: ArgandRgba) {
        let size = argand_frame_size(frame)
        if Int(size.columns) != columns || Int(size.rows) != rows || pixels.count != Int(size.columns) * width * Int(size.rows) * height {
            columns = Int(size.columns)
            rows = Int(size.rows)
            pixels = [UInt32](repeating: 0xFF00_0000, count: columns * width * rows * height)
        }
        if stamps.count > Ink.kept { stamps.removeAll() }
        let line = columns * width
        let ground = ArgandRgba(matte.red, matte.green, matte.blue)
        pixels.withUnsafeMutableBufferPointer { pixels in
            for rect in rects {
                for y in rect.origin.y..<rect.origin.y + Int32(rect.size.rows) {
                    for x in rect.origin.x..<rect.origin.x + Int32(rect.size.columns) {
                        let to = pixels.baseAddress! + Int(y) * height * line + Int(x) * width
                        paint(frame, ArgandCellPoint(x: x, y: y), ground, to, line)
                    }
                }
            }
        }
    }

    private func paint(_ frame: OpaquePointer, _ at: ArgandCellPoint, _ matte: ArgandRgba, _ to: UnsafeMutablePointer<UInt32>,
                       _ line: Int) {
        var cell = ArgandCellView()
        var style = ArgandCellStyle(foreground: matte, background: matte)
        if argand_frame_cell(frame, at, &cell) == ARGAND_RESULT_OK {
            style = cell.style
            if cell.lead.x != at.x || cell.lead.y != at.y {
                // A wide letter's other cell has the colors of its first.
                var lead = ArgandCellView()
                if argand_frame_cell(frame, cell.lead, &lead) == ARGAND_RESULT_OK { style = lead.style }
            }
        }
        let ground = Ink.over(matte, style.background), fore = Ink.over(ground, style.foreground)
        let flat = Ink.pixel(ground)
        for y in 0..<height { (to + y * line).update(repeating: flat, count: width) }
        guard style.foreground.alpha > 0 else { return }

        let blank = cell.glyph.count == 0 || (cell.glyph.count == 1 && cell.glyph.data[0] == 32)
        if !blank {
            let whole = width * max(1, Int(cell.glyph_columns)), from = max(0, Int(at.x - cell.lead.x)) * width
            switch stamp(cell, whole) {
            case .nothing: break
            case let .cover(cover, letter):
                let light = letter && Ink.bright(fore) > Ink.bright(ground)
                for y in 0..<height {
                    for x in 0..<width {
                        let c = UInt32(cover[y * whole + from + x])
                        guard c > 0 else { continue }
                        // Light letters on a dark ground look thin without a little more.
                        to[y * line + x] = Ink.mix(ground, fore, light ? (2 * c * 255 - c * c) / 255 : c)
                    }
                }
            case let .picture(ink):
                for y in 0..<height {
                    for x in 0..<width { to[y * line + x] = Ink.lay(ink[y * whole + from + x], over: ground) }
                }
            }
        }
        let thick = max(1, Int((CGFloat(height) / 16).rounded()))
        for (bit, share) in [(ARGAND_LETTERS_UNDERLINE, 0.86), (ARGAND_LETTERS_STRIKE, 0.52)]
        where cell.letters & UInt32(bit.rawValue) != 0 {
            let top = Int((Double(height) * share).rounded())
            for y in top..<max(top, min(height, top + thick)) {
                (to + y * line).update(repeating: Ink.pixel(fore), count: width)
            }
        }
    }

    private func stamp(_ cell: ArgandCellView, _ whole: Int) -> Stamp {
        let looks = UInt64(cell.letters & UInt32(ARGAND_LETTERS_BOLD.rawValue | ARGAND_LETTERS_ITALIC.rawValue))
        var key = Key(short: UInt64(cell.glyph_columns) << 60 | looks << 56, long: nil)
        if cell.glyph.count <= 7 {
            for at in 0..<cell.glyph.count { key.short |= UInt64(UInt8(bitPattern: cell.glyph.data[at])) << (8 * at) }
        } else {
            key.long = cell.glyph.string
        }
        if let kept = stamps[key] { return kept }
        let text = cell.glyph.string
        let made = shape(text, whole) ?? letter(text, whole, bold: looks & UInt64(ARGAND_LETTERS_BOLD.rawValue) != 0,
                                               italic: looks & UInt64(ARGAND_LETTERS_ITALIC.rawValue) != 0)
        stamps[key] = made
        return made
    }

    private func shape(_ text: String, _ whole: Int) -> Stamp? {
        guard text.unicodeScalars.count == 1, let scalar = text.unicodeScalars.first else { return nil }
        var cover = [UInt8](repeating: 0, count: whole * height), drawn = false
        let done = argand_cell_shape(scalar.value, UInt32(whole), UInt32(height), &cover, cover.count, &drawn)
        return done == ARGAND_RESULT_OK && drawn ? .cover(cover, letter: false) : nil
    }

    private func letter(_ text: String, _ whole: Int, bold: Bool, italic: Bool) -> Stamp {
        var text = text
        if let first = text.unicodeScalars.first?.properties.generalCategory, first == .nonspacingMark || first == .enclosingMark {
            text = "\u{25CC}" + text   // a mark with nothing under it stands on a dotted ring
        }
        var face: CTFont = font, smear = false
        if bold {
            if let own = CTFontCreateCopyWithSymbolicTraits(face, 0, nil, .traitBold, .traitBold) { face = own } else { smear = true }
        }
        if italic {
            if let own = CTFontCreateCopyWithSymbolicTraits(face, 0, nil, .traitItalic, .traitItalic) {
                face = own
            } else {
                var lean = CGAffineTransform(a: 1, b: 0, c: 0.2, d: 1, tx: 0, ty: 0)
                face = CTFontCreateCopyWithAttributes(face, 0, &lean, nil)
            }
        }
        var line = Ink.line(text, face)
        var wide = CTLineGetTypographicBounds(line, nil, nil, nil)
        if wide > Double(whole) * 1.08 {
            // A letter of another font may be wider than its cells: then it is written smaller.
            line = Ink.line(text, CTFontCreateCopyWithAttributes(face, CTFontGetSize(face) * CGFloat(whole) / CGFloat(wide), nil, nil))
            wide = CTLineGetTypographicBounds(line, nil, nil, nil)
        }
        let runs = CTLineGetGlyphRuns(line) as? [CTRun] ?? []
        let colored = runs.contains { run in
            let used = (CTRunGetAttributes(run) as NSDictionary)[kCTFontAttributeName]
            return used.map { CTFontGetSymbolicTraits($0 as! CTFont).contains(.traitColorGlyphs) } ?? false
        }
        let from = CGPoint(x: ((CGFloat(whole) - CGFloat(wide)) / 2).rounded(), y: baseline)
        let draw = { (context: CGContext) in
            context.setShouldSmoothFonts(false)
            context.setAllowsFontSmoothing(false)
            context.setShouldAntialias(true)
            context.textMatrix = .identity
            for step in 0...(smear ? max(1, Int((self.made?.scale ?? 1) / 2)) : 0) {
                context.textPosition = CGPoint(x: from.x + CGFloat(step), y: from.y)
                CTLineDraw(line, context)
            }
        }
        if colored {
            var out = [UInt32](repeating: 0, count: whole * height)
            let info = CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
            let done = out.withUnsafeMutableBytes { bytes -> Bool in
                guard let context = CGContext(data: bytes.baseAddress, width: whole, height: height, bitsPerComponent: 8,
                                              bytesPerRow: whole * 4, space: Ink.srgb, bitmapInfo: info) else { return false }
                draw(context)
                return true
            }
            return done && out.contains { $0 != 0 } ? .picture(out) : .nothing
        }
        var out = [UInt8](repeating: 0, count: whole * height)
        let done = out.withUnsafeMutableBytes { bytes -> Bool in
            guard let context = CGContext(data: bytes.baseAddress, width: whole, height: height, bitsPerComponent: 8, bytesPerRow: whole,
                                          space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue)
            else { return false }
            draw(context)
            return true
        }
        return done && out.contains { $0 != 0 } ? .cover(out, letter: true) : .nothing
    }

    private static func line(_ text: String, _ font: CTFont) -> CTLine {
        let white = CGColor(gray: 1, alpha: 1)
        let looks = [kCTFontAttributeName: font, kCTForegroundColorAttributeName: white] as CFDictionary
        return CTLineCreateWithAttributedString(CFAttributedStringCreate(nil, text as CFString, looks))
    }

    /// The pixel rows from `top` to `bottom` as an image, a copy.
    func image(rows top: Int, _ bottom: Int) -> CGImage? {
        let line = columns * width
        let top = max(0, top), bottom = min(bottom, rows * height)
        guard line > 0, top < bottom else { return nil }
        let bytes = pixels.withUnsafeBytes { Data($0[(top * line * 4)..<(bottom * line * 4)]) }
        guard let from = CGDataProvider(data: bytes as CFData) else { return nil }
        let info = CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        return CGImage(width: line, height: bottom - top, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: line * 4,
                       space: Ink.srgb, bitmapInfo: info, provider: from, decode: nil, shouldInterpolate: false,
                       intent: .defaultIntent)
    }

    // MARK: colors

    private static func pixel(_ c: ArgandRgba) -> UInt32 {
        0xFF00_0000 | UInt32(c.red) << 16 | UInt32(c.green) << 8 | UInt32(c.blue)
    }

    private static func over(_ below: ArgandRgba, _ above: ArgandRgba) -> ArgandRgba {
        switch above.alpha {
        case 255: return above
        case 0: return below
        default:
            // The library's own rule, so that a color is the same in every window.
            var out = below
            _ = argand_rgba_composite(below, above, nil, &out)
            return out
        }
    }

    private static func bright(_ c: ArgandRgba) -> UInt32 { 2 * UInt32(c.red) + 5 * UInt32(c.green) + UInt32(c.blue) }

    private static func mix(_ ground: ArgandRgba, _ fore: ArgandRgba, _ share: UInt32) -> UInt32 {
        let one = { (a: UInt8, b: UInt8) in (UInt32(a) * (255 - share) + UInt32(b) * share + 127) / 255 }
        return 0xFF00_0000 | one(ground.red, fore.red) << 16 | one(ground.green, fore.green) << 8 | one(ground.blue, fore.blue)
    }

    /// A pixel whose colors are already multiplied by its alpha.
    private static func lay(_ ink: UInt32, over ground: ArgandRgba) -> UInt32 {
        let rest = 255 - ink >> 24
        let one = { (a: UInt32, b: UInt8) in min(255, (a & 255) + (UInt32(b) * rest + 127) / 255) }
        return 0xFF00_0000 | one(ink >> 16, ground.red) << 16 | one(ink >> 8, ground.green) << 8 | one(ink, ground.blue)
    }
}
