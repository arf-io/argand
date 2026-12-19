#ifndef ARGAND_NOTIFICATION_H
#define ARGAND_NOTIFICATION_H

#include <argand/controls.h>
#include <argand/event_rules.h>
#include <argand/paint_mix.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The stock limit of a notification's actions, which a zero max_actions selects. */
enum { ARGAND_NOTIFICATION_MAX_ACTIONS = 8 };
typedef struct ArgandNotificationAction { uint64_t id; ArgandByteView label; bool disabled; } ArgandNotificationAction;
typedef struct ArgandNotificationOptions {
    uint64_t id;
    ArgandByteView title, message, dismiss_label;
    const ArgandNotificationAction *actions;
    size_t action_count;
    ArgandTimeUs expires_at;         /* Absolute tree time. Zero is persistent. */
    uint32_t columns, message_rows;  /* Each at most INT32_MAX. */
    ArgandControlStyle style;
    bool dismissible, dismiss_on_action;
    uint32_t max_actions;            /* The most actions it takes; zero: ARGAND_NOTIFICATION_MAX_ACTIONS. */
} ArgandNotificationOptions;

typedef enum ArgandNotificationStatus {
    ARGAND_NOTIFICATION_ACTIVE, ARGAND_NOTIFICATION_EXPIRED, ARGAND_NOTIFICATION_DISMISSED
} ArgandNotificationStatus;
typedef struct ArgandNotificationState {
    uint64_t id, selected_action;
    ArgandTimeUs expires_at;
    ArgandNotificationStatus status;
} ArgandNotificationState;
typedef enum ArgandNotificationEventKind {
    ARGAND_NOTIFICATION_PERFORMED = 1, ARGAND_NOTIFICATION_DISMISSED_EVENT
} ArgandNotificationEventKind;
typedef struct ArgandNotificationEvent {
    ArgandNotificationEventKind kind;
    uint64_t notification, action;
} ArgandNotificationEvent;
enum { ARGAND_INTENT_NOTIFICATION = 0x4e4e0001 };

ArgandNotificationOptions argand_notification_options_default(void);
/* Copied UTF-8 title, message and action labels, with application-supplied
 * nonzero IDs. A persistent status is a card with no actions and no expiry.
 * User actions emit typed intents. Expiry and explicit dismissal are silent. */
ArgandResult argand_notification_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                 const ArgandNotificationOptions *options, ArgandNodeId *out);
ArgandResult argand_notification_set(ArgandTree *tree, ArgandNodeId node, const ArgandNotificationOptions *options);
ArgandResult argand_notification_get(const ArgandTree *tree, ArgandNodeId node, ArgandNotificationState *out);
ArgandResult argand_notification_dismiss(ArgandTree *tree, ArgandNodeId node);
ArgandResult argand_notification_event_decode(ArgandEventIntentView intent, ArgandNotificationEvent *out);

/* ---- Status areas ----------------------------------------------------
 * A status area is a translucent region that shows posted messages, each
 * with its own motion and lifetime: still, scrolling as a marquee, fading
 * in and out, or popping. Everything is mixed over what lies beneath
 * (<argand/paint_mix.h>), so areas nest and stack over any scene.
 *
 * Messages flow top to bottom (ordered), one at a time in priority order
 * with a gap between them (queue), or at their own cell (direct). In a
 * queue the dwell starts when a message is shown, not while it waits. */

typedef enum ArgandStatusMode {
    ARGAND_STATUS_STATIC, ARGAND_STATUS_HORIZONTAL, ARGAND_STATUS_VERTICAL, ARGAND_STATUS_FADE, ARGAND_STATUS_POP,
    ARGAND_STATUS_HORIZONTAL_FADE, ARGAND_STATUS_VERTICAL_FADE
} ArgandStatusMode;
typedef enum ArgandStatusLayout { ARGAND_STATUS_ORDERED, ARGAND_STATUS_QUEUE, ARGAND_STATUS_DIRECT } ArgandStatusLayout;
typedef enum ArgandStatusCoalesce {
    ARGAND_STATUS_COALESCE_NONE,
    ARGAND_STATUS_COALESCE_COUNT,          /* An identical message under the key counts an occurrence. */
    ARGAND_STATUS_COALESCE_REPLACE_QUEUED  /* A message under the key replaces the queued one. */
} ArgandStatusCoalesce;

/* One action button. Its tints multiply the message's coverage. */
typedef struct ArgandStatusActionStyle { ArgandTint fill, border, label; } ArgandStatusActionStyle;
/* Per-glyph override of a message's ink, for patterned or indexed color.
 * Cluster is the message cluster index; cell is node-local. */
typedef ArgandResult (*ArgandStatusInk)(void *user, uint64_t message, size_t cluster, ArgandCellPoint cell, ArgandTimeUs now,
                                        ArgandTint *ink);

/* A zero record draws text in the stock foreground with no fill or frame.
 * Speeds are cells per second; a scroll wraps after the text and the area
 * plus four cells (horizontal) or one row (vertical), and a message no
 * wider than the area does not scroll horizontally. Fades ease in and, for
 * a timed message, out over fade_us with a smoothstep. Reduced motion shows
 * every message still and unfaded. */
typedef struct ArgandStatusAreaOptions {
    ArgandTint fill;
    ArgandMixOptions fill_mix;
    bool framed;
    ArgandBorderGlyphs border;
    ArgandTint border_ink;
    uint32_t padding, margin;          /* Padding is inside the frame; margin separates messages. */
    ArgandStatusLayout layout;
    double speed_x, speed_y;
    ArgandTimeUs fade_us, gap_us;
    bool hide_empty;
    ArgandTint text;
    ArgandStatusInk ink;
    void *ink_user;
    ArgandBorderGlyphs action_border;
    ArgandStatusActionStyle action, action_used;
    /* Limits, each zero for its stock value below: the messages the area
     * keeps (queued, shown and finished), the actions a message takes and the
     * bytes of its key. A post to a full area forgets the oldest finished
     * message; it is refused (OUT_OF_RANGE) only when every message kept is
     * queued or shown. */
    uint32_t max_messages, max_actions, max_key_bytes;
} ArgandStatusAreaOptions;

enum { ARGAND_STATUS_MAX_ACTIONS = 4, ARGAND_STATUS_MAX_MESSAGES = 48, ARGAND_STATUS_MAX_KEY_BYTES = 63 };
typedef struct ArgandStatusAction {
    uint64_t id;
    ArgandByteView label;
    double value;                      /* Reported with the activation. */
    bool dismiss;
} ArgandStatusAction;
/* A message. A zero id takes the next free identity. Text and labels are
 * copied. A zero duration never expires. A derived dwell (dwell_per_cluster_us
 * nonzero) is that times the cluster count, clamped to its bounds. The
 * message is ready at ready_us (absolute tree time; zero: when posted). */
typedef struct ArgandStatusMessage {
    uint64_t id;
    ArgandByteView text, key;
    ArgandStatusMode mode;
    uint32_t priority;                 /* 0..100; picks the next queued message. */
    ArgandTimeUs ready_us, duration_us;
    ArgandTimeUs dwell_per_cluster_us, min_duration_us, max_duration_us;
    ArgandCellPoint position;          /* Direct layout. */
    ArgandStatusCoalesce coalesce;
    bool important;
    const ArgandStatusAction *actions;
    size_t action_count;
} ArgandStatusMessage;

typedef enum ArgandStatusState {
    ARGAND_STATUS_QUEUED, ARGAND_STATUS_SHOWN, ARGAND_STATUS_EXPIRED, ARGAND_STATUS_DISMISSED
} ArgandStatusState;
typedef struct ArgandStatusRecord {
    uint64_t id;
    ArgandStatusState state;
    ArgandTimeUs shown_at, duration_us;
    uint32_t occurrences, replacements;
    bool important, acknowledged;
} ArgandStatusRecord;

ArgandResult argand_status_area_mount(ArgandTree *tree, ArgandNodeId parent, ArgandMountOptions mount,
                                      const ArgandStatusAreaOptions *options, ArgandNodeId *out);
ArgandResult argand_status_area_set(ArgandTree *tree, ArgandNodeId node, const ArgandStatusAreaOptions *options);
/* Post at the latest tree time. The assigned identity is written to id. An
 * unacknowledged important message cannot be replaced. */
ArgandResult argand_status_post(ArgandTree *tree, ArgandNodeId node, const ArgandStatusMessage *message, uint64_t *id);
ArgandResult argand_status_record(const ArgandTree *tree, ArgandNodeId node, uint64_t id, ArgandStatusRecord *out);
/* Acknowledge an important message, or dismiss any message. A dismissal in
 * a queue frees the area after the gap. */
ArgandResult argand_status_acknowledge(ArgandTree *tree, ArgandNodeId node, uint64_t id);
ArgandResult argand_status_dismiss(ArgandTree *tree, ArgandNodeId node, uint64_t id);

/* A pressed action emits an ARGAND_INTENT_STATUS intent once per action. */
enum { ARGAND_INTENT_STATUS = 0x4e530001 };
typedef struct ArgandStatusEvent { uint64_t message, action; double value; } ArgandStatusEvent;
ArgandResult argand_status_event_decode(ArgandEventIntentView intent, ArgandStatusEvent *out);

#ifdef __cplusplus
}
#endif
#endif
