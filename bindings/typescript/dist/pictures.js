import { floatSlot, glyphStyles, nativeCellPoint, nativeField, nativeSize, packedColor, pointerSlot, readCString, readRGBA, setNativeField, timeSlot, toU32, toU64, writeCellPoint, writeNativeBounds, writeNativeSize } from "./native.js";
/* Pictures from PNG, JPEG and GIF files (<argand/picture.h>, <argand/picture_view.h>). */
const formats = ["unknown", "pixels", "png", "jpeg", "gif", "frames"];
const fits = ["contain", "cover", "stretch", "none"];
const plays = ["asFile", "forever", "once", "still"];
/** A file that was refused. The message is the reason in one sentence, and report how far it was read. */
export class PictureError extends Error {
    code;
    report;
    constructor(code, report, native) {
        super(report.reason || native.message, { cause: native });
        this.code = code;
        this.report = report;
        this.name = "PictureError";
    }
}
const live = new WeakMap();
function named(names, value, failure) {
    const at = names.indexOf(value);
    if (at < 0)
        throw failure(1);
    return at;
}
function writeLook(arena, address, look, failure) {
    const type = "ArgandPictureLook", real = (field, value) => arena.setFloat64(address + arena.api.field(type, field).offset, value);
    setNativeField(arena, address, type, "fit", named(fits, look.fit ?? "contain", failure));
    real("align_x", look.alignX ?? 0);
    real("align_y", look.alignY ?? 0);
    real("transparency", look.transparency ?? 0);
    setNativeField(arena, address, type, "nearest", look.nearest ? 1 : 0);
    const crop = address + arena.api.field(type, "crop").offset;
    for (const side of ["x", "y", "width", "height"])
        arena.setFloat64(crop + arena.api.field("ArgandPictureCrop", side).offset, look.crop?.[side] ?? 0);
}
function readLook(arena, address) {
    const type = "ArgandPictureLook", crop = address + arena.api.field(type, "crop").offset;
    const real = (field) => arena.float64(address + arena.api.field(type, field).offset);
    const share = (field) => arena.float64(crop + arena.api.field("ArgandPictureCrop", field).offset);
    return { fit: fits[nativeField(arena, address, type, "fit")], alignX: real("align_x"), alignY: real("align_y"),
        crop: { x: share("x"), y: share("y"), width: share("width"), height: share("height") }, transparency: real("transparency"),
        nearest: nativeField(arena, address, type, "nearest") !== 0 };
}
function writePaint(arena, address, paint, failure) {
    const type = "ArgandPicturePaint";
    setNativeField(arena, address, type, "frame", toU32(paint.frame ?? 0));
    setNativeField(arena, address, type, "sampling", named(glyphStyles, paint.sampling ?? "asDrawn", failure));
    setNativeField(arena, address, type, "characters", paint.characters ? 1 : 0);
    writeLook(arena, address + arena.api.field(type, "look").offset, paint.look ?? {}, failure);
}
/** The handle of a picture of this module that is not closed. */
export function pictureHandle(raw, picture, failure) {
    const found = live.get(picture);
    if (!found || found.raw !== raw)
        throw failure(1);
    return found.handle();
}
export function picturePaint(arena, paint, failure) {
    const address = arena.value("ArgandPicturePaint");
    writePaint(arena, address, paint, failure);
    return pointerSlot(arena, address);
}
export function pictureView(raw, arena, options, failure) {
    const type = "ArgandPictureViewOptions", address = arena.value(type);
    if (options.picture)
        setNativeField(arena, address, type, "picture", pictureHandle(raw, options.picture, failure));
    writePaint(arena, address + arena.api.field(type, "paint").offset, options.paint ?? {}, failure);
    if (options.background)
        setNativeField(arena, address, type, "background", packedColor(options.background));
    setNativeField(arena, address, type, "play", named(plays, options.play ?? "asFile", failure));
    arena.setFloat64(address + arena.api.field(type, "speed").offset, options.speed ?? 1);
    setNativeField(arena, address, type, "start_us", toU64(options.startUs ?? 0n));
    if (options.preferred)
        writeNativeSize(arena, address + arena.api.field(type, "preferred").offset, options.preferred);
    return pointerSlot(arena, address);
}
function ownPicture(raw, address, failure, report) {
    let native = address;
    const handle = () => {
        if (!native)
            throw failure(5);
        return native;
    };
    const picture = Object.freeze({
        report,
        get info() {
            return raw.withArena(arena => {
                const type = "ArgandPictureInfo", out = arena.call("argand_picture_info", pointerSlot(arena, handle()));
                const big = (name) => arena.unsigned(out + arena.api.field(type, name).offset, 8);
                return { id: big("id"), format: formats[nativeField(arena, out, type, "format")], width: nativeField(arena, out, type, "width"),
                    height: nativeField(arena, out, type, "height"), frames: nativeField(arena, out, type, "frames"),
                    loops: nativeField(arena, out, type, "loops"), durationUs: big("duration_us"), transparent: nativeField(arena, out, type, "transparent") !== 0 };
            });
        },
        playAt(elapsedUs, play = "asFile", speed = 1) {
            return raw.withArena(arena => {
                const way = arena.value("ArgandPicturePlay"), frame = arena.value("uint32_t"), remaining = arena.value("ArgandTimeUs");
                arena.setUnsigned(way, arena.api.size("ArgandPicturePlay"), BigInt(named(plays, play, failure)));
                arena.result("argand_picture_play", pointerSlot(arena, handle()), way, floatSlot(arena, speed), timeSlot(arena, elapsedUs), pointerSlot(arena, frame), pointerSlot(arena, remaining));
                return { frame: Number(arena.unsigned(frame, 4)), remainingUs: arena.unsigned(remaining, 8) };
            });
        },
        pixels(frame = 0) {
            return raw.withArena(arena => {
                const type = "ArgandImageView", out = arena.value(type), at = arena.value("uint32_t");
                arena.setUnsigned(at, 4, BigInt(toU32(frame)));
                arena.result("argand_picture_pixels", pointerSlot(arena, handle()), at, pointerSlot(arena, out));
                const { columns, rows } = nativeSize(arena, out + arena.api.field(type, "size").offset);
                const pixels = nativeField(arena, out, type, "pixels"), stride = nativeField(arena, out, type, "stride");
                const copy = new Uint8ClampedArray(columns * rows * 4);
                for (let row = 0; row < rows; row++)
                    copy.set(arena.read(pixels + row * stride * 4, columns * 4), row * columns * 4);
                return copy;
            });
        },
        draw({ frame = 0, look = {}, box, cell, area = { origin: { x: 0, y: 0 }, size: { columns: box.columns * cell.columns, rows: box.rows * cell.rows } } }) {
            const width = toU32(area.size.columns), count = width * toU32(area.size.rows);
            if (count > 1 << 28)
                throw failure(2);
            return raw.withArena(arena => {
                const type = "ArgandPictureDraw", record = arena.value(type), at = (name) => record + arena.api.field(type, name).offset;
                const size = (value) => {
                    const slot = arena.value("size_t");
                    arena.setUnsigned(slot, arena.api.size("size_t"), BigInt(value));
                    return slot;
                };
                setNativeField(arena, record, type, "frame", toU32(frame));
                writeLook(arena, at("look"), look, failure);
                writeNativeSize(arena, at("box"), box);
                writeNativeSize(arena, at("cell"), cell);
                writeNativeBounds(arena, at("area"), area);
                const out = count ? arena.allocate(count * 4) : 0;
                arena.result("argand_picture_draw", pointerSlot(arena, handle()), pointerSlot(arena, record), pointerSlot(arena, out), size(width), size(count));
                const copy = new Uint8ClampedArray(count * 4);
                if (count)
                    copy.set(arena.read(out, count * 4));
                return copy;
            });
        },
        close() {
            if (!native)
                return;
            const last = native;
            native = 0;
            raw.withArena(arena => arena.call("argand_picture_release", pointerSlot(arena, last)));
        },
    });
    live.set(picture, { raw, handle });
    return picture;
}
/** The picture that a cell of a frame shows. The frame's address is in the slot. */
export function readPicture(raw, arena, frame, at, failure) {
    const type = "ArgandPicturePlace", out = arena.value(type), point = arena.value("ArgandCellPoint");
    const field = (name) => out + arena.api.field(type, name).offset;
    writeCellPoint(arena, point, at);
    if (!arena.unsigned(arena.call("argand_frame_picture", frame, point, pointerSlot(arena, out)), arena.api.size("_Bool")))
        return undefined;
    const picture = arena.pointer(arena.call("argand_picture_retain", pointerSlot(arena, nativeField(arena, out, type, "picture"))));
    return { picture: ownPicture(raw, picture, failure), frame: nativeField(arena, out, type, "frame"), look: readLook(arena, field("look")),
        box: nativeSize(arena, field("box")), cell: nativeSize(arena, field("cell")), tile: nativeCellPoint(arena, field("tile")),
        ground: readRGBA(arena, field("ground")) };
}
/** A copy of the frame whose address is in the slot, links and pictures with it. */
export function copyFrame(arena, frame, own) {
    const out = arena.value("pointer");
    arena.result("argand_frame_copy", pointerSlot(arena, 0), frame, pointerSlot(arena, out));
    return own(arena.pointer(out));
}
export function treeCellPixels(arena, tree) {
    return nativeSize(arena, arena.call("argand_tree_cell_pixels", tree));
}
export function setTreeCellPixels(arena, tree, cell) {
    const size = arena.value("ArgandCellSize");
    writeNativeSize(arena, size, cell);
    arena.result("argand_tree_set_cell_pixels", tree, size);
}
export function pictureBindings(raw, failure, image) {
    function read(limits, call) {
        return raw.withArena(arena => {
            const type = "ArgandPictureLimits", bounds = arena.value(type), out = arena.value("pointer");
            setNativeField(arena, bounds, type, "side", toU32(limits.side ?? 0));
            setNativeField(arena, bounds, type, "frames", toU32(limits.frames ?? 0));
            setNativeField(arena, bounds, type, "pixels", toU64(limits.pixels ?? 0n));
            setNativeField(arena, bounds, type, "all_pixels", toU64(limits.allPixels ?? 0n));
            setNativeField(arena, bounds, type, "cache_bytes", toU32(limits.cacheBytes ?? 0));
            const record = "ArgandPictureReport", said = arena.value(record);
            const report = () => ({ format: formats[nativeField(arena, said, record, "format")], width: nativeField(arena, said, record, "width"),
                height: nativeField(arena, said, record, "height"), frames: nativeField(arena, said, record, "frames"),
                reason: readCString(arena, said + arena.api.field(record, "reason").offset) });
            try {
                call(arena, pointerSlot(arena, bounds), pointerSlot(arena, 0), pointerSlot(arena, out), pointerSlot(arena, said));
            }
            catch (cause) {
                const code = cause.code;
                if (!(cause instanceof Error) || typeof code !== "number")
                    throw cause;
                throw new PictureError(code, report(), cause);
            }
            return ownPicture(raw, arena.pointer(out), failure, report());
        });
    }
    return Object.freeze({
        decodePicture(file, limits = {}) {
            return read(limits, (arena, bounds, allocator, out, report) => arena.result("argand_picture_decode", arena.byteView(file), bounds, allocator, out, report));
        },
        decodePictureFrames(frames, loops = 0, limits = {}) {
            return read(limits, (arena, bounds, allocator, out, report) => {
                const type = "ArgandPictureFrame", step = arena.api.size(type), list = frames.length ? arena.allocate(frames.length * step) : 0;
                frames.forEach(({ bytes, durationUs = 0n }, index) => {
                    const at = list + index * step;
                    arena.write(at + arena.api.field(type, "bytes").offset, arena.read(arena.byteView(bytes), arena.api.size("ArgandByteView")));
                    setNativeField(arena, at, type, "duration_us", toU64(durationUs));
                });
                const count = arena.value("size_t"), times = arena.value("uint32_t");
                arena.setUnsigned(count, arena.api.size("size_t"), BigInt(frames.length));
                arena.setUnsigned(times, 4, BigInt(toU32(loops)));
                arena.result("argand_picture_decode_frames", pointerSlot(arena, list), count, times, bounds, allocator, out, report);
            });
        },
        pictureFromPixels(pixels) {
            return raw.withArena(arena => {
                const out = arena.value("pointer");
                arena.result("argand_picture_from_pixels", image(arena, pixels), pointerSlot(arena, 0), pointerSlot(arena, out));
                return ownPicture(raw, arena.pointer(out), failure);
            });
        },
        sniffPicture(file) {
            return raw.withArena(arena => formats[Number(arena.unsigned(arena.call("argand_picture_sniff", arena.byteView(file)), arena.api.size("ArgandPictureFormat")))]);
        },
        pictureCells(width, height, cell = { columns: 0, rows: 0 }, columns = 0) {
            return raw.withArena(arena => {
                const number = (value) => {
                    const slot = arena.value("uint32_t");
                    arena.setUnsigned(slot, 4, BigInt(toU32(value)));
                    return slot;
                };
                const size = arena.value("ArgandCellSize");
                writeNativeSize(arena, size, cell);
                return nativeSize(arena, arena.call("argand_picture_cells", number(width), number(height), size, number(columns)));
            });
        },
    });
}
