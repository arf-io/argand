import Foundation

/// Keys as Argand names them.
enum Keys {
    static let shift = UInt32(ARGAND_MOD_SHIFT.rawValue), alt = UInt32(ARGAND_MOD_ALT.rawValue)
    static let control = UInt32(ARGAND_MOD_CONTROL.rawValue), command = UInt32(ARGAND_MOD_SUPER.rawValue)
    static let tab = UInt32(ARGAND_KEY_TAB.rawValue), escape = UInt32(ARGAND_KEY_ESCAPE.rawValue)

    /// F1 to F12.
    static func function(_ number: Int) -> UInt32? {
        (1...12).contains(number) ? UInt32(ARGAND_KEY_F1.rawValue) + UInt32(number - 1) : nil
    }

    /// A character and what is held, as a terminal reports the same chord: a letter is lower case with Shift, anything
    /// else carries no Shift.
    static func chord(_ letter: Unicode.Scalar, _ held: UInt32) -> (key: UInt32, held: UInt32) {
        switch letter {
        case "A"..."Z": return (letter.value + 32, held | shift)
        case "a"..."z": return (letter.value, held)
        default: return (letter.value, held & ~shift)
        }
    }

    /// The character of a text that is one character that can be printed.
    static func single(_ text: String) -> Unicode.Scalar? {
        let letters = text.unicodeScalars
        guard letters.count == 1, let letter = letters.first else { return nil }
        // The system gives keys without a character numbers from the private area.
        let control = letter.properties.generalCategory == .control || (0xF700...0xF8FF).contains(letter.value)
        return control ? nil : letter
    }
}
