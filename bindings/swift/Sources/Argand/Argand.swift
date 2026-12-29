@_exported import CArgand
import Foundation

/// What the library refused, and why.
public struct ArgandFailure: Error, CustomStringConvertible {
    public let result: ArgandResult
    /// The library's own words, empty when it has none.
    public let words: String

    public init(_ result: ArgandResult, _ words: String = "") {
        self.result = result
        self.words = words
    }

    public var description: String {
        let name = argand_result_name(Int32(result.rawValue)).map { String(cString: $0) } ?? "result \(result.rawValue)"
        return words.isEmpty ? name : "\(words) (\(name))"
    }
}

extension ArgandByteView {
    /// The bytes as text, a copy.
    public var string: String {
        guard let data, count > 0 else { return "" }
        return String(decoding: UnsafeRawBufferPointer(start: data, count: count), as: UTF8.self)
    }
}

extension String {
    /// The text as the library takes it. It holds only inside `body`.
    public func withArgandBytes<T>(_ body: (ArgandByteView) throws -> T) rethrows -> T {
        var text = self
        return try text.withUTF8 { bytes in
            try bytes.withMemoryRebound(to: CChar.self) { try body(ArgandByteView(data: $0.baseAddress, count: $0.count)) }
        }
    }
}

/// An error that Swift code threw inside a callback of the library. The library knows only a number, so the error waits
/// here until the call that led to the callback comes back.
enum Thrown {
    private static let key = "io.arf.argand.thrown"

    static func keep(_ error: Error) -> ArgandResult {
        Thread.current.threadDictionary[key] = error
        return (error as? ArgandFailure)?.result ?? ARGAND_RESULT_CALLBACK_FAILED
    }

    static func take() -> Error? {
        defer { Thread.current.threadDictionary.removeObject(forKey: key) }
        return Thread.current.threadDictionary[key] as? Error
    }

    /// Run a callback's body.
    static func from(_ body: () throws -> Void) -> ArgandResult {
        do {
            try body()
            return ARGAND_RESULT_OK
        } catch {
            return keep(error)
        }
    }
}

/// Throw what a call of the library refused; what a callback of yours threw comes back as it was.
public func argandCheck(_ result: ArgandResult, _ words: @autoclosure () -> String = "") throws {
    guard result != ARGAND_RESULT_OK else { return }
    if let error = Thrown.take() { throw error }
    throw ArgandFailure(result, words())
}

extension ArgandRgba {
    public init(_ red: UInt8, _ green: UInt8, _ blue: UInt8, _ alpha: UInt8 = 255) {
        self.init(red: red, green: green, blue: blue, alpha: alpha)
    }
}

extension ArgandCellRect {
    public init(x: Int32, y: Int32, columns: UInt32, rows: UInt32) {
        self.init(origin: ArgandCellPoint(x: x, y: y), size: ArgandCellSize(columns: columns, rows: rows))
    }

    var isEmpty: Bool { size.columns == 0 || size.rows == 0 }

    /// The part that lies in the other one too.
    func cut(_ other: ArgandCellRect) -> ArgandCellRect {
        let x = max(Int64(origin.x), Int64(other.origin.x)), y = max(Int64(origin.y), Int64(other.origin.y))
        let right = min(Int64(origin.x) + Int64(size.columns), Int64(other.origin.x) + Int64(other.size.columns))
        let below = min(Int64(origin.y) + Int64(size.rows), Int64(other.origin.y) + Int64(other.size.rows))
        return ArgandCellRect(x: Int32(x), y: Int32(y), columns: UInt32(max(0, right - x)), rows: UInt32(max(0, below - y)))
    }
}
