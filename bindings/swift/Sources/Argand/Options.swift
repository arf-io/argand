import CoreText
import CoreGraphics

/// How a view looks and behaves. They can change while it runs.
public struct ArgandViewOptions {
    /// What a finger does on a touch screen. A mouse and a trackpad are always the pointer.
    public enum Finger: Sendable {
        /// Dragging scrolls and a tap clicks.
        case scrolls
        /// The finger is the pointer: it presses where it comes down, and drags.
        case points
    }

    /// Whether what moves moves.
    public enum Motion: Sendable {
        /// As the person chose in the settings of the system.
        case system
        case full
        /// Movement is shown as its last picture.
        case reduced
    }

    /// The letters. A cell is as wide as an M and as high as a line of them.
    public var font: CTFont = CTFontCreateUIFontForLanguage(.userFixedPitch, 13, nil) ?? CTFontCreateWithName("Menlo" as CFString, 13, nil)
    /// A cell in pixels of the screen, instead of the font's.
    public var cell: ArgandCellSize?
    /// How many cells there are. `nil` takes as many as fit.
    public var size: ArgandCellSize?
    /// What is behind everything, and round the cells where they do not fill the view.
    public var matte = ArgandRgba(0, 0, 0)
    /// Tab goes through what the view draws. Off, the view is one step for Tab and never sees the key.
    public var tab = true
    /// Copied text goes on the clipboard, and the keys and menu items for copy, cut and select all work.
    public var clipboard = true
    /// The Command key and a click opens a link: http, https and mailto.
    public var links = true
    /// Tell the tree when a key is let go.
    public var keyRelease = false
    /// How many rows a notch of the wheel is worth.
    public var wheelScale = 1.0
    public var motion = Motion.system
    /// Only show: no keys and no mouse.
    public var viewOnly = false
    /// The Option key is Alt, as many terminal programs want it. Off, Option writes the characters of the keyboard layout.
    public var optionIsAlt = false
    public var finger = Finger.scrolls
    /// How large each hint of a key is for a finger, in points, however small it is drawn. A mouse has to hit it. Zero: a
    /// finger has to hit it too.
    public var fingerSize = CGFloat(ARGAND_FINGER_PIXELS)
    /// What VoiceOver calls the view.
    public var name = "Argand"

    public init() {}
}
