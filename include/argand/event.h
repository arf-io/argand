#ifndef ARGAND_EVENT_H
#define ARGAND_EVENT_H

#include <argand/base.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ArgandTree ArgandTree;
typedef struct ArgandEventContext ArgandEventContext;
typedef struct ArgandNodeId {
    const ArgandTree *tree;
    uint32_t slot, generation;
} ArgandNodeId;

typedef enum ArgandInvalidation { ARGAND_INVALIDATE_NONE, ARGAND_INVALIDATE_PAINT, ARGAND_INVALIDATE_LAYOUT } ArgandInvalidation;

typedef uint64_t ArgandPointerId;
typedef enum ArgandEventKind {
    ARGAND_EVENT_KEY, ARGAND_EVENT_TEXT, ARGAND_EVENT_PASTE,
    ARGAND_EVENT_POINTER_DOWN, ARGAND_EVENT_POINTER_MOVE, ARGAND_EVENT_POINTER_UP, ARGAND_EVENT_WHEEL,
    ARGAND_EVENT_POINTER_CANCEL, ARGAND_EVENT_FOCUS_GAIN, ARGAND_EVENT_FOCUS_LOSS,
    ARGAND_EVENT_HOST_CANCEL, ARGAND_EVENT_RESIZE
} ArgandEventKind;

/* Printable keys use Unicode scalar identities. Named keys occupy a
 * separate range beyond Unicode. */
typedef enum ArgandNamedKey {
    ARGAND_KEY_ESCAPE = 0x110000, ARGAND_KEY_ENTER, ARGAND_KEY_TAB, ARGAND_KEY_BACKSPACE,
    ARGAND_KEY_INSERT, ARGAND_KEY_DELETE, ARGAND_KEY_HOME, ARGAND_KEY_END,
    ARGAND_KEY_PAGE_UP, ARGAND_KEY_PAGE_DOWN, ARGAND_KEY_UP, ARGAND_KEY_DOWN, ARGAND_KEY_LEFT, ARGAND_KEY_RIGHT,
    ARGAND_KEY_F1, ARGAND_KEY_F2, ARGAND_KEY_F3, ARGAND_KEY_F4, ARGAND_KEY_F5, ARGAND_KEY_F6,
    ARGAND_KEY_F7, ARGAND_KEY_F8, ARGAND_KEY_F9, ARGAND_KEY_F10, ARGAND_KEY_F11, ARGAND_KEY_F12
} ArgandNamedKey;

typedef enum ArgandModifier {
    ARGAND_MOD_SHIFT = 1u << 0, ARGAND_MOD_ALT = 1u << 1, ARGAND_MOD_CONTROL = 1u << 2,
    ARGAND_MOD_SUPER = 1u << 3, ARGAND_MOD_HYPER = 1u << 4, ARGAND_MOD_META = 1u << 5,
    ARGAND_MOD_CAPS_LOCK = 1u << 6, ARGAND_MOD_NUM_LOCK = 1u << 7
} ArgandModifier;

typedef enum ArgandKeyState { ARGAND_KEY_PRESS, ARGAND_KEY_REPEAT, ARGAND_KEY_RELEASE } ArgandKeyState;
typedef struct ArgandKeyInput { uint32_t key, modifiers; ArgandKeyState state; } ArgandKeyInput;
typedef enum ArgandPointerButton {
    ARGAND_BUTTON_PRIMARY = 1u << 0, ARGAND_BUTTON_MIDDLE = 1u << 1, ARGAND_BUTTON_SECONDARY = 1u << 2,
    ARGAND_BUTTON_8 = 1u << 3, ARGAND_BUTTON_9 = 1u << 4, ARGAND_BUTTON_10 = 1u << 5, ARGAND_BUTTON_11 = 1u << 6
} ArgandPointerButton;
typedef struct ArgandPointerInput {
    ArgandPointerId id;
    ArgandCellPoint position;
    uint32_t button, pressed;
    bool has_position;
    uint32_t modifiers;
} ArgandPointerInput;
typedef struct ArgandWheelInput { ArgandCellPoint position; int32_t dx, dy; uint32_t modifiers; } ArgandWheelInput;
typedef enum ArgandCancelReason {
    ARGAND_CANCEL_HOST, ARGAND_CANCEL_RELEASE, ARGAND_CANCEL_ROUTE_INTERRUPTED,
    ARGAND_CANCEL_FOCUS_LOSS, ARGAND_CANCEL_INELIGIBLE, ARGAND_CANCEL_REMOVED
} ArgandCancelReason;
typedef struct ArgandPointerCancel { ArgandPointerId id; ArgandCancelReason reason; } ArgandPointerCancel;

typedef struct ArgandEvent {
    ArgandEventKind kind;
    ArgandTimeUs at;
    union {
        ArgandKeyInput key;
        ArgandByteView text;
        ArgandPointerInput pointer;
        ArgandWheelInput wheel;
        ArgandCellSize resize;
        ArgandPointerCancel pointer_cancel;
        ArgandCancelReason reason;
    } data;
} ArgandEvent;

/* Check a host-created event before dispatch using the normalized contract. */
ArgandResult argand_event_validate(const ArgandEvent *event);

typedef struct ArgandKeyChord { uint32_t key, modifiers; } ArgandKeyChord;
typedef struct ArgandDispatchPolicy {
    const ArgandKeyChord *reserved;
    size_t reserved_count;
    bool traverse_focus;
} ArgandDispatchPolicy;

typedef struct ArgandDispatchResult {
    ArgandNodeId target;
    bool reserved, consumed, text_delivered;
} ArgandDispatchResult;

typedef enum ArgandEventPhase { ARGAND_EVENT_PREVIEW, ARGAND_EVENT_TARGET, ARGAND_EVENT_BUBBLE } ArgandEventPhase;
typedef enum ArgandCaptureRequest { ARGAND_CAPTURE_KEEP, ARGAND_CAPTURE_TAKE, ARGAND_CAPTURE_RELEASE } ArgandCaptureRequest;

typedef struct ArgandEventReply {
    ArgandInvalidation invalidate;
    ArgandCaptureRequest capture;
    bool consume, focus;
} ArgandEventReply;

typedef struct ArgandIntentView {
    ArgandNodeId source;
    uint32_t kind;
    ArgandByteView payload;
} ArgandIntentView;

ArgandEventPhase argand_event_phase(const ArgandEventContext *context);
bool argand_event_local_position(const ArgandEventContext *context, ArgandCellPoint *out);
ArgandResult argand_event_emit(ArgandEventContext *context, uint32_t kind, ArgandByteView payload);

#ifdef __cplusplus
}
#endif
#endif
