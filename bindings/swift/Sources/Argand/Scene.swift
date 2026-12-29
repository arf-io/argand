import Foundation

/// A scene: a screen that is described by commands in JSON (docs/SCENE.md).
///
///     let scene = try ArgandScene()
///     try scene.command(#"{"op": "label", "id": "hello", "text": "Hello"}"#)
public final class ArgandScene: ArgandSource {
    /// For the functions of the C library that take an `ArgandScene`.
    public let scene: OpaquePointer
    public var changed: (() -> Void)?
    private var words: [Word] = []

    /// A scene that knows every word of docs/SCENE.md: components, graphs, spatial scenes and simulations.
    public init(_ options: ArgandSceneOptions = ArgandSceneOptions()) throws {
        var options = options, made: OpaquePointer?
        try argandCheck(argand_scene_create(nil, &options, &made))
        guard let made else { throw ArgandFailure(ARGAND_RESULT_ALLOCATION_FAILED) }
        scene = made
        try check(argand_scene_register_stock(scene))
        try check(argand_scene_register_graph(scene))
        try check(argand_scene_register_spatial(scene))
        try check(argand_scene_register_simulation(scene))
    }

    deinit { argand_scene_destroy(scene) }

    /// "where: why" for what was refused last, or "".
    public var refusal: String { String(cString: argand_scene_error(scene)) }

    private func check(_ result: ArgandResult) throws { try argandCheck(result, refusal) }

    /// One command, or an array of them: all of it holds, or nothing.
    public func command(_ json: String) throws {
        try json.withArgandBytes { try check(argand_scene_command(scene, $0)) }
        changed?()
    }

    public var tree: OpaquePointer { argand_scene_tree(scene) }
    public var clock: ArgandTimeUs { argand_scene_time(scene) }

    public func advance(to now: ArgandTimeUs, motion: ArgandMotionPolicy) throws {
        try check(argand_scene_advance(scene, now, motion))
    }

    public var nextUpdate: ArgandTimeUs? {
        let next = argand_scene_next_update(scene)
        return next.scheduled ? next.at : nil
    }

    public func publish(_ size: ArgandCellSize) throws {
        // The scene knows best: what it painted may go by the time with nothing pending.
        var frame: OpaquePointer?
        try check(argand_scene_render(scene, size, &frame))
    }

    public func dispatch(_ event: ArgandEvent, text: String = "",
                         policy: ArgandDispatchPolicy = ArgandDispatchPolicy()) throws -> ArgandDispatchResult {
        var event = event, policy = policy, out = ArgandDispatchResult()
        try text.withArgandBytes { try check(argand_scene_dispatch(scene, &event, $0, &policy, &out)) }
        return out
    }

    // MARK: words of your own

    /// Teach the scene a command of yours. A rule of the scene can say it, when a button is pressed for example.
    ///
    ///     try scene.register("throw-bottle", ["far": ARGAND_SCENE_NUMBER]) { bottles.append($0.number("far")) }
    ///
    /// Every field in `fields` may be left out. The scene holds `body`; let it hold the scene weakly.
    public func register(_ name: String, _ fields: KeyValuePairs<String, ArgandSceneType> = [:], help: String = "",
                         _ body: @escaping (ArgandSceneArguments) throws -> Void) throws {
        let word = Word(name, fields, help, body)
        var op = ArgandSceneOp()
        op.name = UnsafePointer(word.name)
        op.help = UnsafePointer(word.help)
        op.kind = ARGAND_SCENE_OP_COMMAND
        op.fields = UnsafePointer(word.fields)
        op.field_count = word.count
        op.user = Unmanaged.passUnretained(word).toOpaque()
        op.apply = { _, args, user in
            let word = Unmanaged<Word>.fromOpaque(user!).takeUnretainedValue()
            return Thrown.from { try word.body(ArgandSceneArguments(args: args)) }
        }
        // The library borrows the strings, so a word stays as long as the scene.
        words.append(word)
        try check(argand_scene_register(scene, &op))
    }

    private final class Word {
        let name, help: UnsafeMutablePointer<CChar>
        let fields: UnsafeMutablePointer<ArgandSceneField>
        let count: Int
        let body: (ArgandSceneArguments) throws -> Void

        init(_ name: String, _ fields: KeyValuePairs<String, ArgandSceneType>, _ help: String,
             _ body: @escaping (ArgandSceneArguments) throws -> Void) {
            self.name = strdup(name)
            self.help = strdup(help.isEmpty ? "A command of this program." : help)
            self.body = body
            count = fields.count
            self.fields = .allocate(capacity: max(count, 1))
            for (at, field) in fields.enumerated() {
                var made = ArgandSceneField()
                made.name = UnsafePointer(strdup(field.key))
                made.type = field.value
                self.fields.advanced(by: at).initialize(to: made)
            }
        }

        deinit {
            for at in 0..<count { free(UnsafeMutablePointer(mutating: fields[at].name)) }
            fields.deallocate()
            free(name)
            free(help)
        }
    }
}

/// The fields of a command, inside its function. A field that was left out is 0, false or "".
public struct ArgandSceneArguments {
    /// For the functions of the C library.
    public let args: OpaquePointer?

    public func has(_ name: String) -> Bool { argand_scene_present(argand_scene_get(args, name)) }
    public func number(_ name: String) -> Double { argand_scene_number(argand_scene_get(args, name)) }
    public func integer(_ name: String) -> Int64 { argand_scene_integer(argand_scene_get(args, name)) }
    public func bool(_ name: String) -> Bool { argand_scene_bool(argand_scene_get(args, name)) }
    public func text(_ name: String) -> String { argand_scene_text(argand_scene_get(args, name)).string }
}
