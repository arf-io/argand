import { guarded, motionOf, readByteView, Registration } from "./hooks.js";
import { writeMixRules } from "./charts.js";
import { nativeCellPoint, nativeField, packedColor, readRGBA, setNativeField, toU32, toU64, writeCellPoint, writeTint } from "./native.js";
import { cString, readGlyph, writeBorder, writeGlyph, writePattern } from "./skin.js";
/* The prompt component (<argand/prompt.h>) and the modal editor's
 * modes (<argand/modal_edit.h>). */
const shapes = ["tint", "glyph", "glyphOnSpace", "hidden"];
function choice(arena, names, value) {
    if (value === undefined)
        return undefined;
    const index = names.indexOf(value);
    if (index < 0)
        throw arena.error(1);
    return index;
}
function setChoice(arena, address, type, name, names, value) {
    const code = choice(arena, names, value);
    if (code !== undefined)
        setNativeField(arena, address, type, name, code);
}
const at = (arena, address, type, name) => address + arena.api.field(type, name).offset;
/** Override a caret record in place; a style callback is registered with keep. */
export function writeCaret(host, arena, address, caret, keep) {
    const type = "ArgandCaretOptions";
    setChoice(arena, address, type, "shape", shapes, caret.shape);
    writeGlyph(arena, at(arena, address, type, "glyph"), caret.glyph);
    writePattern(arena, at(arena, address, type, "frames"), caret.frames);
    if (caret.color)
        setNativeField(arena, address, type, "color", packedColor(caret.color));
    if (caret.secondary)
        setNativeField(arena, address, type, "secondary", packedColor(caret.secondary));
    if (caret.alpha !== undefined)
        arena.setFloat64(at(arena, address, type, "alpha"), caret.alpha);
    if (caret.tintAlpha !== undefined)
        arena.setFloat64(at(arena, address, type, "tint_alpha"), caret.tintAlpha);
    setChoice(arena, address, type, "ink", ["fixed", "pulse", "cycle"], caret.ink);
    if (caret.inkPeriodUs !== undefined)
        setNativeField(arena, address, type, "ink_period_us", toU64(caret.inkPeriodUs));
    if (caret.blinkUs !== undefined)
        setNativeField(arena, address, type, "blink_us", toU64(caret.blinkUs));
    if (caret.duty !== undefined)
        arena.setFloat64(at(arena, address, type, "duty"), caret.duty);
    if (caret.eraseHidden !== undefined)
        setNativeField(arena, address, type, "erase_hidden", caret.eraseHidden ? 1 : 0);
    const style = caret.style;
    if (!style)
        return;
    const callbacks = host.raw.callbacks({
        "ArgandCaretOptions.style": frame => guarded(host, "caretStyle", frame, () => {
            const local = frame.arena, state = local.pointer(frame.argument(0)), kind = "ArgandCaretState";
            const real = (name) => local.float64(at(local, state, kind, name));
            const change = style.call(caret, { now: local.unsigned(at(local, state, kind, "now"), 8),
                motion: motionOf(nativeField(local, state, kind, "motion")), cell: nativeCellPoint(local, at(local, state, kind, "cell")),
                under: readByteView(local, at(local, state, kind, "under")), visible: nativeField(local, state, kind, "visible") !== 0,
                shape: shapes[nativeField(local, state, kind, "shape")], glyph: readGlyph(local, at(local, state, kind, "glyph")),
                color: readRGBA(local, at(local, state, kind, "color")), alpha: real("alpha"), tintAlpha: real("tint_alpha") });
            if (!change)
                return;
            const copy = local.value(kind);
            local.write(copy, local.read(state, local.api.size(kind)));
            if (change.visible !== undefined)
                setNativeField(local, copy, kind, "visible", change.visible ? 1 : 0);
            setChoice(local, copy, kind, "shape", shapes, change.shape);
            if (change.glyph !== undefined)
                writeGlyph(local, at(local, copy, kind, "glyph"), change.glyph);
            if (change.color)
                setNativeField(local, copy, kind, "color", packedColor(change.color));
            if (change.alpha !== undefined)
                local.setFloat64(at(local, copy, kind, "alpha"), change.alpha);
            if (change.tintAlpha !== undefined)
                local.setFloat64(at(local, copy, kind, "tint_alpha"), change.tintAlpha);
            frame.writeOutput(0, copy, local.api.size(kind));
        }),
    });
    setNativeField(arena, address, type, "style", callbacks.function("ArgandCaretOptions.style"));
    setNativeField(arena, address, type, "user", callbacks.context);
    keep(new Registration(callbacks));
}
/** Override the look members of an ArgandPromptOptions record (from argand_prompt_options_default). */
export function writePromptLook(host, arena, options, look, keep) {
    const type = "ArgandPromptOptions";
    const word = (name, value) => { if (value !== undefined)
        setNativeField(arena, options, type, name, toU32(value)); };
    const flag = (name, value) => { if (value !== undefined)
        setNativeField(arena, options, type, name, value ? 1 : 0); };
    setChoice(arena, options, type, "flow", ["marquee", "grow", "grow-words"], look.flow);
    setChoice(arena, options, type, "unit", ["cluster", "scalar"], look.unit);
    word("min_rows", look.minRows);
    word("max_rows", look.maxRows);
    word("extra_rows", look.extraRows);
    flag("size_by_text_rows", look.sizeByTextRows);
    word("overhang_rows", look.overhangRows);
    if (look.insets) {
        const insets = at(arena, options, type, "insets");
        for (const side of ["left", "top", "right", "bottom"]) {
            setNativeField(arena, insets, "ArgandBoxInsets", side, toU32(look.insets[side] ?? 0));
        }
    }
    writeTint(arena, at(arena, options, type, "fill"), look.fill);
    flag("framed", look.framed);
    writeBorder(arena, at(arena, options, type, "border"), look.border);
    writeTint(arena, at(arena, options, type, "border_ink"), look.borderInk);
    if (look.labels) {
        const labelType = "ArgandPromptLabel", size = arena.api.size(labelType);
        const base = look.labels.length ? arena.allocate(size * look.labels.length) : 0;
        look.labels.forEach((label, index) => {
            const entry = base + index * size;
            arena.write(entry, new Uint8Array(size));
            if (label.text !== undefined) {
                arena.write(at(arena, entry, labelType, "text"), arena.read(arena.byteView(label.text), arena.api.size("ArgandByteView")));
            }
            setChoice(arena, entry, labelType, "anchor", ["topLeft", "topRight", "bottomLeft", "bottomRight"], label.anchor);
            if (label.offset)
                writeCellPoint(arena, at(arena, entry, labelType, "offset"), label.offset);
            setNativeField(arena, entry, labelType, "max_columns", toU32(label.maxColumns ?? 0));
            writeTint(arena, at(arena, entry, labelType, "ink"), label.ink ?? { color: [255, 255, 255, 255], alpha: 1 });
            setNativeField(arena, entry, labelType, "above", label.above ? 1 : 0);
            setChoice(arena, entry, labelType, "source", ["text", "mode", "status"], label.source);
        });
        setNativeField(arena, options, type, "labels", base);
        setNativeField(arena, options, type, "label_count", look.labels.length);
    }
    if (look.gutter) {
        const gutter = at(arena, options, type, "gutter");
        setNativeField(arena, gutter, "ArgandPromptGutter", "enabled", 1);
        setNativeField(arena, gutter, "ArgandPromptGutter", "min_columns", toU32(look.gutter.minColumns ?? 0));
        writeTint(arena, at(arena, gutter, "ArgandPromptGutter", "ink"), look.gutter.ink);
    }
    if (look.prefix !== undefined) {
        const made = arena.call("argand_mark_text", cString(arena, look.prefix));
        if (look.prefix && !nativeField(arena, made, "ArgandMark", "length"))
            throw arena.error(1);
        arena.write(at(arena, options, type, "prefix"), arena.read(made, arena.api.size("ArgandMark")));
    }
    writeTint(arena, at(arena, options, type, "prefix_ink"), look.prefixInk);
    writeTint(arena, at(arena, options, type, "text"), look.text);
    writeTint(arena, at(arena, options, type, "text_scrim"), look.textScrim);
    if (look.textMix)
        writeMixRules(arena, at(arena, at(arena, options, type, "text_mix"), "ArgandMixOptions", "rules"), look.textMix, { raw: host.raw, keep: made => keep(new Registration(made)), fail: cause => host.fail("mixRule", cause) });
    setChoice(arena, options, type, "show", ["all", "beforeCaretTail", "beforeCaretHead"], look.show);
    flag("center", look.center);
    writeGlyph(arena, at(arena, options, type, "newline"), look.newline);
    writeTint(arena, at(arena, options, type, "selection"), look.selection);
    flag("selection_above", look.selectionAbove);
    if (look.caret)
        writeCaret(host, arena, at(arena, options, type, "caret"), look.caret, keep);
    flag("submit_on_enter", look.submitOnEnter);
    if (look.effects) {
        const effects = at(arena, options, type, "effects"), kind = "ArgandInputEffectOptions";
        setNativeField(arena, effects, kind, "enabled", look.effects.enabled === false ? 0 : 1);
        setChoice(arena, effects, kind, "paste", ["each", "burst", "off"], look.effects.paste);
        arena.setFloat64(at(arena, effects, kind, "intensity"), look.effects.intensity ?? 0);
        setNativeField(arena, effects, kind, "limit", toU32(look.effects.limit ?? 0));
        setNativeField(arena, effects, kind, "capacity", toU32(look.effects.capacity ?? 0));
        setNativeField(arena, effects, kind, "deletions", look.effects.deletions ? 1 : 0);
        setNativeField(arena, effects, kind, "submissions", look.effects.submissions ? 1 : 0);
    }
    if (look.repaintUs !== undefined)
        setNativeField(arena, options, type, "repaint_us", toU64(look.repaintUs));
    flag("bare_marks", look.bareMarks);
    flag("fill_index_rows", look.fillIndexRows);
    if (look.inkIndex !== undefined)
        arena.setFloat64(at(arena, options, type, "ink_index"), look.inkIndex);
    if (look.inkIndexStep !== undefined)
        arena.setFloat64(at(arena, options, type, "ink_index_step"), look.inkIndexStep);
    if (look.paintOrigin)
        writeCellPoint(arena, at(arena, options, type, "paint_origin"), look.paintOrigin);
    const ink = look.ink;
    if (ink) {
        const callbacks = host.raw.callbacks({
            "ArgandPromptOptions.ink": frame => guarded(host, "promptInk", frame, () => {
                const local = frame.arena;
                const cluster = Number(local.unsigned(frame.argument(0), local.api.size("size_t")));
                const current = readRGBA(local, local.pointer(frame.argument(2)));
                const color = ink.call(look, cluster, local.unsigned(frame.argument(1), 8), current);
                if (!color)
                    return;
                const out = local.value("ArgandRgba");
                local.setUnsigned(out, 4, BigInt(packedColor(color)));
                frame.writeOutput(2, out, 4);
            }),
        });
        setNativeField(arena, options, type, "ink", callbacks.function("ArgandPromptOptions.ink"));
        setNativeField(arena, options, type, "ink_user", callbacks.context);
        keep(new Registration(callbacks));
    }
}
const effectKinds = ["typed", "pasted", "drafted", "deleted", "submitted"];
export function readInputEffect(arena, address) {
    const type = "ArgandInputEffect";
    return { serial: arena.unsigned(at(arena, address, type, "serial"), 8), kind: effectKinds[nativeField(arena, address, type, "kind")],
        at: arena.unsigned(at(arena, address, type, "at"), 8), cell: nativeCellPoint(arena, at(arena, address, type, "cell")),
        offset: Number(arena.unsigned(at(arena, address, type, "offset"), arena.api.size("size_t"))),
        text: readGlyph(arena, at(arena, address, type, "text")),
        intensity: arena.float64(at(arena, address, type, "intensity")) };
}
/* ---- Modal editor modes ---------------------------------------------- */
const actions = ["unbound", "move", "operator", "command", "register", "commandLine", "enter"];
const upperSnake = (name) => name.replace(/[A-Z]/g, letter => `_${letter}`).toUpperCase();
function scalarOf(arena, value) {
    if (value === undefined)
        return 0;
    const scalar = value.codePointAt(0);
    if (scalar === undefined || [...value].length !== 1)
        throw arena.error(1);
    return scalar;
}
/** Fill an ArgandModalOptions record; strings and tables live in arena, callbacks are registered with keep. */
export function writeModalOptions(host, arena, options, modal, keep, execute) {
    const type = "ArgandModalOptions", modeType = "ArgandModalMode", bindingType = "ArgandModalBinding";
    const modeSize = arena.api.size(modeType), bindingSize = arena.api.size(bindingType);
    const modes = modal.modes.length ? arena.allocate(modeSize * modal.modes.length) : 0;
    modal.modes.forEach((mode, index) => {
        const entry = modes + index * modeSize;
        if (mode.label !== undefined)
            arena.write(at(arena, entry, modeType, "label"), arena.read(arena.byteView(mode.label), arena.api.size("ArgandByteView")));
        const bindings = mode.bindings ?? [];
        const base = bindings.length ? arena.allocate(bindingSize * bindings.length) : 0;
        bindings.forEach((binding, slot) => {
            const record = base + slot * bindingSize, chord = at(arena, record, bindingType, "chord");
            const key = typeof binding.chord === "string" ? { code: scalarOf(arena, binding.chord) } : binding.chord;
            setNativeField(arena, chord, "ArgandKeyChord", "key", toU32(key.code));
            setNativeField(arena, chord, "ArgandKeyChord", "modifiers", toU32(key.modifiers ?? 0));
            const action = actions.indexOf(binding.action);
            if (action < 0)
                throw arena.error(1);
            setNativeField(arena, record, bindingType, "action", action);
            if (binding.value !== undefined) {
                /* A motion is an ArgandTextMove; charPrevious and charNext are its clusters. */
                const motion = binding.value === "charPrevious" ? "previousCluster" : binding.value === "charNext" ? "nextCluster" : binding.value;
                const value = arena.api.constant(binding.action === "move" ? `ARGAND_TEXT_MOVE_${upperSnake(motion)}` : `ARGAND_MODAL_${upperSnake(binding.value)}`);
                if (value === undefined)
                    throw arena.error(1);
                setNativeField(arena, record, bindingType, "value", value);
            }
            for (const [key2, field] of [["big", "big"], ["extend", "extend"], ["collapse", "collapse"],
                ["notAfterOperator", "not_after_operator"]]) {
                setNativeField(arena, record, bindingType, field, binding[key2] ? 1 : 0);
            }
            setNativeField(arena, record, bindingType, "next_mode", binding.nextMode === undefined ? 0 : toU32(binding.nextMode) + 1);
        });
        setNativeField(arena, entry, modeType, "bindings", base);
        setNativeField(arena, entry, modeType, "count", bindings.length);
        for (const [key2, field] of [["inserts", "inserts"], ["counts", "counts"], ["registers", "registers"],
            ["commandLine", "command_line"]]) {
            setNativeField(arena, entry, modeType, field, mode[key2] ? 1 : 0);
        }
        setNativeField(arena, entry, modeType, "return_mode", mode.returnMode === undefined ? 0 : toU32(mode.returnMode) + 1);
        if (mode.caret) {
            setNativeField(arena, entry, modeType, "own_caret", 1);
            writeCaret(host, arena, at(arena, entry, modeType, "caret"), mode.caret, keep);
        }
    });
    setNativeField(arena, options, type, "modes", modes);
    setNativeField(arena, options, type, "mode_count", modal.modes.length);
    setNativeField(arena, options, type, "initial_mode", toU32(modal.initialMode ?? 0));
    setNativeField(arena, options, type, "count_limit", toU32(modal.countLimit ?? 0));
    setNativeField(arena, options, type, "unnamed_register", scalarOf(arena, modal.unnamedRegister ?? "\""));
    setNativeField(arena, options, type, "discard_register", scalarOf(arena, modal.discardRegister ?? "_"));
    setNativeField(arena, options, type, "search_prefix", scalarOf(arena, modal.searchPrefix));
    if (modal.notFound !== undefined)
        arena.write(at(arena, options, type, "not_found"), arena.read(arena.byteView(modal.notFound), arena.api.size("ArgandByteView")));
    if (modal.execute) {
        const callbacks = host.raw.callbacks({
            "ArgandModalOptions.execute": frame => guarded(host, "modalExecute", frame, () => execute(frame, readByteView(frame.arena, frame.argument(1)), frame.arena.pointer(frame.argument(0)))),
        });
        setNativeField(arena, options, type, "execute", callbacks.function("ArgandModalOptions.execute"));
        setNativeField(arena, options, type, "execute_user", callbacks.context);
        keep(new Registration(callbacks));
    }
    const wordClass = modal.wordClass;
    if (wordClass) {
        const callbacks = host.raw.callbacks({
            "ArgandModalOptions.word_class": frame => {
                const local = frame.arena;
                const out = local.value("int");
                local.setUnsigned(out, 4, BigInt(toU32(wordClass.call(modal, Number(local.unsigned(frame.argument(0), 4))))));
                return frame.returnValue(out);
            },
        });
        setNativeField(arena, options, type, "word_class", callbacks.function("ArgandModalOptions.word_class"));
        setNativeField(arena, options, type, "word_user", callbacks.context);
        keep(new Registration(callbacks));
    }
}
