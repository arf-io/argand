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
    ARGAND_EVENT_HOST_CANCEL, ARGAND_EVENT_RESIZE,
    /* Copy, cut or select everything, from a menu or a key. They carry no data and go to the focus. Only a
     * dispatch with ArgandDispatchPolicy.clipboard makes them from keys. A component that answers one
     * consumes it (clipboard.h). */
    ARGAND_EVENT_COPY, ARGAND_EVENT_CUT, ARGAND_EVENT_SELECT_ALL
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
typedef struct ArgandKeyInput {
    uint32_t key, modifiers;
    ArgandKeyState state;
    uint32_t place;     /* Where the key is, whatever it types: the key that is there on a US keyboard, in lower case, so
                         * that 'w', 'a', 's' and 'd' are the same four keys on every layout. Zero: the host does not know. */
} ArgandKeyInput;
/* A key that is down (argand_tree_keys_down). */
typedef struct ArgandHeldKey { uint32_t key, place; ArgandTimeUs since; } ArgandHeldKey;
/* The oldest first. More than ARGAND_KEYS_DOWN_LIMIT at once are not kept. */
typedef struct ArgandKeysView { const ArgandHeldKey *keys; size_t count; } ArgandKeysView;
enum { ARGAND_KEYS_DOWN_LIMIT = 32 };
typedef enum ArgandPointerButton {
    ARGAND_BUTTON_PRIMARY = 1u << 0, ARGAND_BUTTON_MIDDLE = 1u << 1, ARGAND_BUTTON_SECONDARY = 1u << 2,
    ARGAND_BUTTON_8 = 1u << 3, ARGAND_BUTTON_9 = 1u << 4, ARGAND_BUTTON_10 = 1u << 5, ARGAND_BUTTON_11 = 1u << 6
} ArgandPointerButton;
/* What points. UNKNOWN is a host that cannot tell: a terminal sends fingers as it sends the mouse. */
typedef enum ArgandPointerKind { ARGAND_POINTER_UNKNOWN, ARGAND_POINTER_MOUSE, ARGAND_POINTER_FINGER, ARGAND_POINTER_PEN } ArgandPointerKind;
typedef struct ArgandPointerInput {
    ArgandPointerId id;
    ArgandCellPoint position;
    uint32_t button, pressed;
    bool has_position;
    uint32_t modifiers;
    ArgandPointerKind kind;
    float pressure;     /* How hard it is pressed, from 0 to 1. Zero: the host does not know. */
    float dx, dy;       /* How far it went since its last event, in cells and parts of one. Both zero: go by the position. */
} ArgandPointerInput;
typedef struct ArgandWheelInput {
    ArgandCellPoint position;
    int32_t dx, dy;
    uint32_t modifiers;
    bool cells;         /* dx and dy are cells to scroll by, as a finger went, and not notches of a wheel. */
} ArgandWheelInput;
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
    bool clipboard;     /* The copy, cut and select-all keys work where no component uses them (clipboard.h). */
} ArgandDispatchPolicy;

typedef struct ArgandDispatchResult {
    ArgandNodeId target;
    bool reserved, consumed, text_delivered;
    bool copied;        /* Text was copied: argand_tree_copied has it. */
} ArgandDispatchResult;

typedef enum ArgandEventPhase { ARGAND_EVENT_PREVIEW, ARGAND_EVENT_TARGET, ARGAND_EVENT_BUBBLE } ArgandEventPhase;
typedef enum ArgandCaptureRequest { ARGAND_CAPTURE_KEEP, ARGAND_CAPTURE_TAKE, ARGAND_CAPTURE_RELEASE } ArgandCaptureRequest;

/* What becomes of a finger's press when fingers scroll (ArgandFingerWheel in component.h). One that gives way ends in a
 * POINTER_CANCEL, and the wheel is heard in its place. */
typedef enum ArgandPressYield {
    ARGAND_PRESS_KEEPS,         /* It never gives way: a slider, a button, whatever a finger drags. */
    ARGAND_PRESS_YIELDS_TWO,    /* To two fingers: one alone selects text or moves something. */
    ARGAND_PRESS_YIELDS         /* To one as well: a list whose rows are pressed. */
} ArgandPressYield;

typedef struct ArgandDeadline { bool scheduled; ArgandTimeUs at; } ArgandDeadline;

typedef struct ArgandEventReply {
    ArgandInvalidation invalidate;
    ArgandCaptureRequest capture;
    bool consume, focus;
    /* When the component's update is to be called, if nothing calls it sooner: what an event starts that goes on by itself,
     * such as a long press (ArgandFingersReport.next). Counts in every phase. Unscheduled leaves the time as it is; the
     * update's own reply says when it is called after that. */
    ArgandDeadline next;
    ArgandPressYield yield;     /* With ARGAND_CAPTURE_TAKE. */
} ArgandEventReply;

typedef struct ArgandIntentView {
    ArgandNodeId source;
    uint32_t kind;
    ArgandByteView payload;
} ArgandIntentView;

ArgandEventPhase argand_event_phase(const ArgandEventContext *context);
bool argand_event_local_position(const ArgandEventContext *context, ArgandCellPoint *out);
/* The keys that are down, this one with them if it is a press. They stand until the callback returns. */
ArgandKeysView argand_event_keys_down(const ArgandEventContext *context);
/* Whether a key is among them, by what it types or by where it is. A key whose place nobody said is where it types. */
bool argand_keys_have(ArgandKeysView keys, uint32_t key);
bool argand_keys_have_place(ArgandKeysView keys, uint32_t place);
/* For a host of your own: ArgandKeyInput.place from the number the system gives the key, which is a PC's scan code (in X11
 * and Wayland 8 more than that, in Windows without the extended keys) or a Mac's virtual key code. Zero for the number
 * pad, the modifiers and keys that a US keyboard does not have. */
uint32_t argand_key_place_scan(uint32_t code);
uint32_t argand_key_place_mac(uint32_t code);
ArgandResult argand_event_emit(ArgandEventContext *context, uint32_t kind, ArgandByteView payload);
/* Say that this text was copied or cut. The tree keeps a copy (argand_tree_copied). The text is nonempty
 * UTF-8. Like an intent it counts only when the callback succeeds, and the last call of a callback wins. */
ArgandResult argand_event_copy(ArgandEventContext *context, ArgandByteView text);

#ifdef __cplusplus
}
#endif
#endif
