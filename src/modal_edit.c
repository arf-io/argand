#include <argand/modal_edit.h>

#include "clipboard_internal.h"
#include "controls_internal.h"
#include "editor_internal.h"

#include <string.h>

enum { SLOTS = 26, LINE_LIMIT = 256, MESSAGE_LIMIT = 2048 };

typedef struct Buffer { char *bytes; size_t count, capacity; bool linewise; } Buffer;

/* The last repeatable deletion: a command, or delete over a motion. */
typedef struct Repeat {
    bool set, operator_kind;
    uint32_t command;
    ArgandModalBinding motion;
    bool own_key;              /* The operator's own key (linewise). */
    uint32_t count, name;
} Repeat;

struct ArgandModalEditor {
    ArgandAllocator allocator;
    ArgandEditor *editor;
    ArgandModalOptions options;
    ArgandModalMode *modes;
    ArgandModalBinding *bindings;
    size_t binding_total;
    uint32_t mode;
    uint32_t count;            /* Pending count. */
    bool operating;
    ArgandModalOperator op;
    ArgandKeyChord op_key;
    uint32_t op_count, op_next;
    bool naming;               /* A register prefix waits for its name. */
    uint32_t name;             /* Selected register scalar; zero: unnamed. */
    Buffer slots[SLOTS], unnamed, line, search, message;
    Repeat repeat;
    ArgandResult last;
    /* Undo returns to the caret before an edit, redo to the caret held when
     * that edit was undone: one caret per step in each direction. */
    size_t *back, *forward;
    size_t back_count, forward_count, history_capacity;
};

ARGAND_DECLARE_ALIGNMENT(ArgandModalEditor);
ARGAND_DECLARE_ALIGNMENT(ArgandModalMode);
ARGAND_DECLARE_ALIGNMENT(ArgandModalBinding);

/* ---- The document as scalars ------------------------------------------ */

typedef struct Doc { ArgandAllocator allocator; uint32_t *g; size_t *off; size_t count, bytes; } Doc;
ARGAND_DECLARE_ALIGNMENT(uint32_t);
ARGAND_DECLARE_ALIGNMENT(size_t);

static void doc_free(Doc *d)
{
    if (d->g) argand_release(&d->allocator,d->g,(d->count + 1) * sizeof(uint32_t),ARGAND_ALIGNMENT(uint32_t));
    if (d->off) argand_release(&d->allocator,d->off,(d->count + 1) * sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    d->g = NULL;
    d->off = NULL;
}

static ArgandResult doc_load(const ArgandModalEditor *m, Doc *d)
{
    const ArgandByteView bytes = argand_text_bytes(argand_editor_text(m->editor));
    size_t count = 0;
    ArgandResult r = argand_utf8_validate(bytes,&count);
    if (r != ARGAND_RESULT_OK) return r;
    *d = (Doc){.allocator = m->allocator, .count = count, .bytes = bytes.count};
    d->g = argand_allocate(&d->allocator,(count + 1) * sizeof(uint32_t),ARGAND_ALIGNMENT(uint32_t));
    d->off = argand_allocate(&d->allocator,(count + 1) * sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    if (!d->g || !d->off) { doc_free(d); return ARGAND_RESULT_ALLOCATION_FAILED; }
    size_t at = 0;
    for (size_t i = 0; i < count; ++i) {
        d->off[i] = at;
        r = argand_utf8_decode(bytes,&at,&d->g[i]);
        if (r != ARGAND_RESULT_OK) { doc_free(d); return r; }
    }
    d->off[count] = bytes.count;
    d->g[count] = 0;
    return ARGAND_RESULT_OK;
}

static size_t scalar_at(const Doc *d, size_t offset)
{
    size_t i = 0;
    while (i < d->count && d->off[i] < offset) ++i;
    return i;
}

static size_t caret_of(const ArgandModalEditor *m, const Doc *d)
{
    return scalar_at(d,argand_editor_selection(m->editor).active.offset);
}

/* A collapsed selection has no anchor. */
static bool selected(const ArgandModalEditor *m, const Doc *d, size_t *first, size_t *last)
{
    const ArgandEditorSelection s = argand_editor_selection(m->editor);
    if (s.anchor.offset == s.active.offset) return false;
    const size_t a = scalar_at(d,s.anchor.offset), b = scalar_at(d,s.active.offset);
    *first = a < b ? a : b;
    *last = a < b ? b : a;
    return true;
}

static ArgandResult set_caret(ArgandModalEditor *m, const Doc *d, size_t caret, bool keep_anchor)
{
    ArgandEditorSelection s = argand_editor_selection(m->editor);
    s.active.offset = d->off[caret > d->count ? d->count : caret];
    s.active.affinity = s.active.offset ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING;
    if (!keep_anchor) s.anchor = s.active;
    return argand_editor_set_selection(m->editor,s);
}

static bool line_end_scalar(uint32_t g) { return g == '\n' || g == '\r'; }

static ArgandResult history_push(ArgandModalEditor *m, size_t **stack, size_t *count, size_t value)
{
    if (*count == m->history_capacity) {
        const size_t capacity = m->history_capacity ? 2 * m->history_capacity : 64;
        size_t *grown[2] = {argand_allocate(&m->allocator,capacity * sizeof(size_t),ARGAND_ALIGNMENT(size_t)),
                            argand_allocate(&m->allocator,capacity * sizeof(size_t),ARGAND_ALIGNMENT(size_t))};
        if (!grown[0] || !grown[1]) {
            for (int i = 0; i < 2; ++i) if (grown[i]) argand_release(&m->allocator,grown[i],capacity * sizeof(size_t),ARGAND_ALIGNMENT(size_t));
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        if (m->back_count) memcpy(grown[0],m->back,m->back_count * sizeof(size_t));
        if (m->forward_count) memcpy(grown[1],m->forward,m->forward_count * sizeof(size_t));
        if (m->back) argand_release(&m->allocator,m->back,m->history_capacity * sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        if (m->forward) argand_release(&m->allocator,m->forward,m->history_capacity * sizeof(size_t),ARGAND_ALIGNMENT(size_t));
        const bool backward = *stack == m->back;
        m->back = grown[0];
        m->forward = grown[1];
        m->history_capacity = capacity;
        *stack = backward ? m->back : m->forward;
    }
    (*stack)[(*count)++] = value;
    return ARGAND_RESULT_OK;
}

/* Replace scalars [a, b) with bytes holding n scalars and leave the caret
 * at scalar k of the edited document. Undo returns to the caret before. */
static ArgandResult edit(ArgandModalEditor *m, const Doc *d, size_t caret_before, size_t a, size_t b, ArgandByteView bytes,
                         size_t n, size_t k)
{
    ArgandResult r = set_caret(m,d,caret_before,false);
    if (r != ARGAND_RESULT_OK) return r;
    size_t offset;
    if (k <= a) offset = d->off[k];
    else if (k <= a + n) {
        offset = d->off[a];
        size_t at = 0;
        uint32_t scalar;
        for (size_t i = 0; i < k - a; ++i) argand_utf8_decode(bytes,&at,&scalar);
        offset += at;
    } else {
        const size_t source = b + (k - a - n);
        offset = d->off[a] + bytes.count + (d->off[source > d->count ? d->count : source] - d->off[b]);
    }
    const ArgandCaret caret = {.offset=offset,.affinity=offset ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING};
    m->repeat.set = false;
    const uint64_t serial = argand_editor_change_serial(m->editor);
    r = argand_editor_replace(m->editor,(ArgandByteSpan){d->off[a],d->off[b]},bytes,(ArgandEditorSelection){.anchor=caret,.active=caret});
    if (r == ARGAND_RESULT_OK && serial != argand_editor_change_serial(m->editor)) {
        r = history_push(m,&m->back,&m->back_count,d->off[caret_before > d->count ? d->count : caret_before]);
        m->forward_count = 0;
    }
    return r;
}

/* ---- Buffers and registers -------------------------------------------- */

static ArgandResult buffer_set(ArgandModalEditor *m, Buffer *buffer, ArgandByteView bytes, bool append)
{
    const size_t keep = append ? buffer->count : 0;
    if (keep + bytes.count > buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity : 64;
        while (capacity < keep + bytes.count) capacity *= 2;
        char *grown = argand_allocate(&m->allocator,capacity,1);
        if (!grown) return ARGAND_RESULT_ALLOCATION_FAILED;
        if (keep) memcpy(grown,buffer->bytes,keep);
        if (buffer->bytes) argand_release(&m->allocator,buffer->bytes,buffer->capacity,1);
        buffer->bytes = grown;
        buffer->capacity = capacity;
    }
    if (bytes.count) memmove(buffer->bytes + keep,bytes.data,bytes.count);
    buffer->count = keep + bytes.count;
    return ARGAND_RESULT_OK;
}

static void cancel_register(ArgandModalEditor *m) { m->naming = false; m->name = 0; }
static void cancel_pending(ArgandModalEditor *m) { m->count = 0; m->operating = false; cancel_register(m); }

static Buffer *slot_for(ArgandModalEditor *m, uint32_t name)
{
    const uint32_t lower = name >= 'A' && name <= 'Z' ? name + 32 : name;
    return lower >= 'a' && lower <= 'z' ? &m->slots[lower - 'a'] : NULL;
}

/* Store scalars [a, b) in the selected register (discard: nowhere). */
static ArgandResult store(ArgandModalEditor *m, const Doc *d, size_t a, size_t b, bool linewise)
{
    const uint32_t name = m->name;
    cancel_register(m);
    if (b <= a || (m->options.discard_register && name == m->options.discard_register)) return ARGAND_RESULT_OK;
    const ArgandByteView text = {argand_text_bytes(argand_editor_text(m->editor)).data + d->off[a],d->off[b] - d->off[a]};
    Buffer *slot = name ? slot_for(m,name) : NULL;
    if (slot) {
        const bool append = name >= 'A' && name <= 'Z';
        const bool separator = append && slot->count && slot->bytes[slot->count - 1] != '\n' && (slot->linewise || linewise);
        ArgandResult r = ARGAND_RESULT_OK;
        if (!append) { slot->count = 0; slot->linewise = false; }
        if (separator) r = buffer_set(m,slot,(ArgandByteView){"\n",1},true);
        if (r == ARGAND_RESULT_OK) r = buffer_set(m,slot,text,true);
        if (r != ARGAND_RESULT_OK) return r;
        slot->linewise = linewise || (append && slot->linewise);
        m->unnamed.linewise = slot->linewise;
        return buffer_set(m,&m->unnamed,(ArgandByteView){slot->bytes,slot->count},false);
    }
    m->unnamed.linewise = linewise;
    return buffer_set(m,&m->unnamed,text,false);
}

/* ---- Motions ------------------------------------------------------------ */

static int word_class(const ArgandModalEditor *m, uint32_t g)
{
    if (m->options.word_class) return m->options.word_class(m->options.word_user,g);
    if (g == ' ' || g == '\t' || g == '\n') return 0;
    if (g >= 128 || g == '_' || (g >= 'a' && g <= 'z') || (g >= 'A' && g <= 'Z') || (g >= '0' && g <= '9')) return 1;
    return 2;
}

/* Word destination: next start, previous start or next end. Words are runs
 * of one class (small) or of nonblanks (big); an empty line is a word.
 * Operator ends may stop at the caret's own end (end = 2) or the end of
 * the document (end >= 1). */
static size_t word_destination(const ArgandModalEditor *m, const Doc *d, size_t at, ArgandTextMove motion, bool big,
                               int end)
{
    size_t destination = motion == ARGAND_TEXT_MOVE_WORD_PREVIOUS ? 0 : d->count;
    if (!end && d->count && d->g[d->count - 1] != '\n')
        destination = motion == ARGAND_TEXT_MOVE_WORD_PREVIOUS ? 0 : d->count - 1;
    for (size_t i = 0; i <= d->count;) {
        size_t start = i, stop = i;
        bool empty = false;
        if (i == d->count) {
            if (!i || d->g[i - 1] != '\n') break;
            empty = true;
            ++i;
        } else if (d->g[i] == '\n' && (i == 0 || d->g[i - 1] == '\n')) {
            empty = true;
            ++i;
        } else if (d->g[i] == ' ' || d->g[i] == '\t' || d->g[i] == '\n') {
            ++i;
            continue;
        } else {
            const int kind = word_class(m,d->g[i]);
            while (i < d->count && word_class(m,d->g[i]) && (big || word_class(m,d->g[i]) == kind)) ++i;
            stop = i;
        }
        if (motion == ARGAND_TEXT_MOVE_WORD_PREVIOUS) {
            if (start < at) destination = start;
            else break;
        } else if (motion == ARGAND_TEXT_MOVE_WORD_NEXT) {
            if (start > at) { destination = start; break; }
        } else if (!empty) {
            const size_t last = stop - 1;
            if (last > at || (end == 2 && last == at)) { destination = last; break; }
        }
    }
    return destination;
}

typedef struct Span { size_t start, end, first; } Span;
static Span line_span(const Doc *d, size_t at)
{
    if (at > 0 && at < d->count && d->g[at] == '\n' && d->g[at - 1] == '\r') --at;
    Span s = {at,at,0};
    while (s.start > 0 && !line_end_scalar(d->g[s.start - 1])) --s.start;
    while (s.end < d->count && !line_end_scalar(d->g[s.end])) ++s.end;
    s.first = s.start;
    while (s.first < s.end && (d->g[s.first] == ' ' || d->g[s.first] == '\t')) ++s.first;
    return s;
}

static ArgandResult move_once(ArgandModalEditor *m, const Doc *d, const ArgandModalView *view, size_t *caret, ArgandTextMove motion,
                              bool big)
{
    const Span line = line_span(d,*caret);
    switch (motion) {
        case ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER: *caret = *caret ? *caret - 1 : 0; break;
        case ARGAND_TEXT_MOVE_NEXT_CLUSTER: *caret = *caret < d->count ? *caret + 1 : d->count; break;
        case ARGAND_TEXT_MOVE_DOCUMENT_START: *caret = 0; break;
        case ARGAND_TEXT_MOVE_DOCUMENT_END: *caret = d->count; break;
        case ARGAND_TEXT_MOVE_LINE_START: *caret = line.start; break;
        case ARGAND_TEXT_MOVE_LINE_FIRST: *caret = line.first; break;
        case ARGAND_TEXT_MOVE_LINE_LAST: *caret = line.end > line.start ? line.end - 1 : line.start; break;
        case ARGAND_TEXT_MOVE_LINE_END: *caret = line.end; break;
        case ARGAND_TEXT_MOVE_WORD_NEXT: case ARGAND_TEXT_MOVE_WORD_PREVIOUS: case ARGAND_TEXT_MOVE_WORD_END:
            *caret = word_destination(m,d,*caret,motion,big,0);
            break;
        case ARGAND_TEXT_MOVE_ROW_UP: case ARGAND_TEXT_MOVE_ROW_DOWN: {
            if (!view || !view->row) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            size_t out;
            const ArgandResult r = view->row(view->user,d->off[*caret],motion == ARGAND_TEXT_MOVE_ROW_UP ? -1 : 1,&out);
            if (r != ARGAND_RESULT_OK) return r;
            *caret = scalar_at(d,out);
            break;
        }
        default: return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    return ARGAND_RESULT_OK;
}

/* ---- Operators and commands -------------------------------------------- */

static ArgandResult enter_mode(ArgandModalEditor *m, uint32_t next)
{
    if (next && next <= m->options.mode_count) m->mode = next - 1;
    return ARGAND_RESULT_OK;
}

static ArgandResult run_operator(ArgandModalEditor *m, const Doc *d, const ArgandModalBinding *motion, bool own_key,
                                 uint32_t repeats, uint32_t next_mode)
{
    const uint32_t total_count = repeats * m->op_count;
    if (total_count > (m->options.count_limit ? m->options.count_limit : 9999)) return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandModalOperator op = m->op;
    const size_t origin = caret_of(m,d);
    size_t a = origin, b = origin, reg_a = SIZE_MAX, reg_b = 0;
    const bool row = motion && motion->action == ARGAND_MODAL_MOVE &&
        (motion->value == ARGAND_TEXT_MOVE_ROW_UP || motion->value == ARGAND_TEXT_MOVE_ROW_DOWN);
    const bool linewise = own_key || row;
    uint32_t total = total_count;
    if (linewise) {
        while (a > 0 && d->g[a - 1] != '\n') --a;
        if (row && motion->value == ARGAND_TEXT_MOVE_ROW_UP) {
            if (!a) { m->operating = false; cancel_register(m); return ARGAND_RESULT_OK; }
            uint32_t previous = total;
            total = 1;
            while (previous-- > 0 && a > 0) {
                --a;
                while (a > 0 && d->g[a - 1] != '\n') --a;
                ++total;
            }
        } else if (row) {
            size_t next = a;
            while (next < d->count && d->g[next] != '\n') ++next;
            if (next == d->count) { m->operating = false; cancel_register(m); return ARGAND_RESULT_OK; }
            ++total;
        }
        b = a;
        for (uint32_t i = 0; i < total && b < d->count; ++i) {
            while (b < d->count && d->g[b] != '\n') ++b;
            if (b < d->count) ++b;
        }
        reg_a = a;
        reg_b = b;
        if (op == ARGAND_MODAL_CHANGE) {
            if (b > a && d->g[b - 1] == '\n') --b;
            if (b > a && d->g[b - 1] == '\r') --b;
        } else if (op == ARGAND_MODAL_DELETE && b == d->count && a > 0 && (b == a || d->g[b - 1] != '\n')) {
            --a;
            if (a > 0 && d->g[a - 1] == '\r') --a;
        }
    } else {
        if (!motion || motion->action != ARGAND_MODAL_MOVE) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        ArgandTextMove step = motion->value;
        const bool word = step == ARGAND_TEXT_MOVE_WORD_NEXT || step == ARGAND_TEXT_MOVE_WORD_PREVIOUS || step == ARGAND_TEXT_MOVE_WORD_END;
        if (!word && step != ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER && step != ARGAND_TEXT_MOVE_NEXT_CLUSTER && step != ARGAND_TEXT_MOVE_LINE_START &&
            step != ARGAND_TEXT_MOVE_LINE_FIRST && step != ARGAND_TEXT_MOVE_LINE_LAST)
            return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        const bool change_word = op == ARGAND_MODAL_CHANGE && step == ARGAND_TEXT_MOVE_WORD_NEXT && origin < d->count &&
            word_class(m,d->g[origin]);
        bool inclusive = step == ARGAND_TEXT_MOVE_WORD_END || step == ARGAND_TEXT_MOVE_LINE_LAST;
        if (change_word) { step = ARGAND_TEXT_MOVE_WORD_END; inclusive = true; }
        size_t caret = origin;
        for (uint32_t i = 0; i < total; ++i) {
            if (word) caret = word_destination(m,d,caret,step,motion->big,change_word && i == 0 ? 2 : 1);
            else if (step == ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER) caret = caret ? caret - 1 : 0;
            else if (step == ARGAND_TEXT_MOVE_NEXT_CLUSTER) caret = caret < d->count ? caret + 1 : d->count;
            else if (step == ARGAND_TEXT_MOVE_LINE_LAST) {
                while (caret < d->count && !line_end_scalar(d->g[caret])) ++caret;
                inclusive = false;
            } else {
                while (caret > 0 && !line_end_scalar(d->g[caret - 1])) --caret;
                if (step == ARGAND_TEXT_MOVE_LINE_FIRST) while (caret < d->count && (d->g[caret] == ' ' || d->g[caret] == '\t')) ++caret;
            }
        }
        a = caret < origin ? caret : origin;
        b = caret < origin ? origin : caret;
        if (inclusive && b < d->count) ++b;
    }
    const Repeat remembered = {true,true,0,motion ? *motion : (ArgandModalBinding){.action = ARGAND_MODAL_UNBOUND},own_key,total,m->name};
    m->operating = false;
    ArgandResult r = store(m,d,reg_a != SIZE_MAX && op != ARGAND_MODAL_CHANGE ? reg_a : a,
                           reg_a != SIZE_MAX && op != ARGAND_MODAL_CHANGE ? reg_b : b,linewise);
    if (r != ARGAND_RESULT_OK || op == ARGAND_MODAL_YANK) return r;
    r = set_caret(m,d,origin,false);
    if (r == ARGAND_RESULT_OK && b > a) {
        r = edit(m,d,origin,a,b,(ArgandByteView){0},0,a);
        if (r == ARGAND_RESULT_OK && op == ARGAND_MODAL_DELETE) m->repeat = remembered;
    }
    if (r == ARGAND_RESULT_OK && op == ARGAND_MODAL_CHANGE) r = enter_mode(m,next_mode);
    return r;
}

static ArgandResult delete_scalars(ArgandModalEditor *m, const Doc *d, ArgandModalCommand command, uint32_t repeats,
                                   uint32_t next_mode)
{
    size_t first, last;
    if (selected(m,d,&first,&last)) {
        ArgandResult r = store(m,d,first,last,false);
        if (r == ARGAND_RESULT_OK) r = edit(m,d,caret_of(m,d),first,last,(ArgandByteView){0},0,first);
        return r == ARGAND_RESULT_OK ? enter_mode(m,next_mode) : r;
    }
    const size_t caret = caret_of(m,d);
    const bool back = command == ARGAND_MODAL_DELETE_BEFORE, tail = command == ARGAND_MODAL_DELETE_TO_LINE_END;
    if (back && !caret) { cancel_register(m); return enter_mode(m,next_mode); }
    size_t a = back ? caret - 1 : caret, b = a + 1;
    if (tail) { b = a; while (b < d->count && !line_end_scalar(d->g[b])) ++b; }
    if (!tail && repeats > 1) {
        if (back) {
            for (uint32_t n = 1; n < repeats && a > 0 && !line_end_scalar(d->g[a - 1]); ++n) --a;
        } else {
            for (uint32_t n = 1; n < repeats && b < d->count && !line_end_scalar(d->g[b]); ++n) ++b;
        }
    }
    bool valid = a < d->count && b > a;
    for (size_t i = a; valid && i < b; ++i) if (line_end_scalar(d->g[i])) valid = false;
    if (!valid) { cancel_register(m); return enter_mode(m,next_mode); }
    const Repeat remembered = {.set = true, .command = command, .count = repeats, .name = m->name};
    ArgandResult r = store(m,d,a,b,false);
    if (r == ARGAND_RESULT_OK) r = edit(m,d,caret,a,b,(ArgandByteView){0},0,a);
    if (r == ARGAND_RESULT_OK && !next_mode) m->repeat = remembered;
    return r == ARGAND_RESULT_OK ? enter_mode(m,next_mode) : r;
}

static ArgandResult put(ArgandModalEditor *m, const Doc *d, bool after, uint32_t repeats)
{
    const uint32_t name = m->name;
    cancel_register(m);
    const Buffer *source = name && slot_for(m,name) ? slot_for(m,name) : &m->unnamed;
    if ((m->options.discard_register && name == m->options.discard_register) || !source->count) return ARGAND_RESULT_OK;
    size_t at = caret_of(m,d);
    bool prefix = false, suffix = false;
    const bool ends = source->bytes[source->count - 1] == '\n';
    if (source->linewise) {
        if (!after) while (at > 0 && d->g[at - 1] != '\n') --at;
        else {
            while (at < d->count && d->g[at] != '\n') ++at;
            if (at < d->count) ++at;
            else if (at > 0 && d->g[at - 1] != '\n') prefix = true;
        }
        suffix = !ends && at < d->count;
    } else if (after && at < d->count) ++at;
    size_t scalars = 0;
    argand_utf8_validate((ArgandByteView){source->bytes,source->count},&scalars);
    const size_t bytes = (size_t)repeats * source->count + prefix + suffix + (source->linewise && !ends ? repeats - 1 : 0);
    char *insert = argand_allocate(&m->allocator,bytes ? bytes : 1,1);
    if (!insert) return ARGAND_RESULT_ALLOCATION_FAILED;
    size_t used = 0;
    if (prefix) insert[used++] = '\n';
    for (uint32_t i = 0; i < repeats; ++i) {
        memcpy(insert + used,source->bytes,source->count);
        used += source->count;
        if (source->linewise && !ends && i + 1 < repeats) insert[used++] = '\n';
    }
    if (suffix) insert[used++] = '\n';
    const size_t added = (size_t)repeats * scalars + prefix + suffix + (source->linewise && !ends ? repeats - 1 : 0);
    const size_t caret = source->linewise ? at + prefix : at + added - 1;
    const ArgandResult r = edit(m,d,caret_of(m,d),at,at,(ArgandByteView){insert,used},added,caret);
    argand_release(&m->allocator,insert,bytes ? bytes : 1,1);
    return r;
}

static ArgandResult search_next(ArgandModalEditor *m, const Doc *d)
{
    if (!m->search.count || !d->count) return ARGAND_RESULT_OK;
    size_t needle = 0;
    argand_utf8_validate((ArgandByteView){m->search.bytes,m->search.count},&needle);
    const size_t caret = caret_of(m,d);
    const ArgandByteView text = argand_text_bytes(argand_editor_text(m->editor));
    for (size_t step = 1; step <= d->count; ++step) {
        const size_t at = (caret + step) % d->count;
        if (at + needle > d->count) continue;
        if (d->off[at + needle] - d->off[at] == m->search.count &&
            !memcmp(text.data + d->off[at],m->search.bytes,m->search.count))
            return set_caret(m,d,at,false);
    }
    return buffer_set(m,&m->message,m->options.not_found,false);
}

static ArgandResult insert_text(ArgandModalEditor *m, const Doc *d, ArgandByteView text)
{
    size_t first, last, scalars = 0;
    const size_t caret = caret_of(m,d);
    if (!selected(m,d,&first,&last)) first = last = caret;
    ArgandResult r = argand_utf8_validate(text,&scalars);
    if (r != ARGAND_RESULT_OK) return r;
    /* The selection is replaced; undo returns to the caret before. */
    return edit(m,d,caret,first,last,text,scalars,first + scalars);
}

ArgandResult argand_modal_editor_delete_selected(ArgandModalEditor *m)
{
    Doc d;
    ArgandResult r = doc_load(m,&d);
    if (r != ARGAND_RESULT_OK) return r;
    r = insert_text(m,&d,(ArgandByteView){"",0});
    doc_free(&d);
    return r;
}

static ArgandResult undo_steps(ArgandModalEditor *m, bool redo, uint32_t repeats)
{
    for (uint32_t i = 0; i < repeats; ++i) {
        bool changed;
        const size_t here = argand_editor_selection(m->editor).active.offset;
        ArgandResult r = redo ? argand_editor_redo(m->editor,&changed) : argand_editor_undo(m->editor,&changed);
        if (r != ARGAND_RESULT_OK || !changed) return r;
        size_t *from = redo ? m->forward : m->back, *count = redo ? &m->forward_count : &m->back_count;
        ArgandEditorSelection s = argand_editor_selection(m->editor);
        if (*count) {
            s.active.offset = from[--*count];
            s.active.affinity = s.active.offset ? ARGAND_CARET_TRAILING : ARGAND_CARET_LEADING;
        }
        s.anchor = s.active;
        r = argand_editor_set_selection(m->editor,s);
        if (r == ARGAND_RESULT_OK) r = redo ? history_push(m,&m->back,&m->back_count,here) :
                                         history_push(m,&m->forward,&m->forward_count,here);
        if (r != ARGAND_RESULT_OK) return r;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_modal_editor_history(ArgandModalEditor *m, bool redo, uint32_t steps)
{
    return m ? undo_steps(m,redo,steps) : ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandResult run_command(ArgandModalEditor *m, const Doc *d, const ArgandModalView *view, const ArgandModalBinding *b,
                                uint32_t repeats, bool explicit_count)
{
    const size_t caret = caret_of(m,d);
    size_t first, last;
    switch ((ArgandModalCommand)b->value) {
        case ARGAND_MODAL_INSERT_NEWLINE: return insert_text(m,d,(ArgandByteView){"\n",1});
        case ARGAND_MODAL_DELETE_BACKWARD: case ARGAND_MODAL_DELETE_FORWARD: {
            if (selected(m,d,&first,&last)) return edit(m,d,caret,first,last,(ArgandByteView){0},0,first);
            const bool back = b->value == ARGAND_MODAL_DELETE_BACKWARD;
            if (back ? !caret : caret >= d->count) return ARGAND_RESULT_OK;
            const size_t a = back ? caret - 1 : caret;
            return edit(m,d,caret,a,a + 1,(ArgandByteView){0},0,a);
        }
        case ARGAND_MODAL_DELETE_UNDER: case ARGAND_MODAL_DELETE_BEFORE: case ARGAND_MODAL_DELETE_TO_LINE_END:
            return delete_scalars(m,d,(ArgandModalCommand)b->value,repeats,b->next_mode);
        case ARGAND_MODAL_PUT_AFTER: case ARGAND_MODAL_PUT_BEFORE:
            return put(m,d,b->value == ARGAND_MODAL_PUT_AFTER,repeats);
        case ARGAND_MODAL_OPEN_BELOW: case ARGAND_MODAL_OPEN_ABOVE: {
            size_t at = caret;
            if (b->value == ARGAND_MODAL_OPEN_ABOVE) while (at > 0 && d->g[at - 1] != '\n') --at;
            else while (at < d->count && d->g[at] != '\n') ++at;
            const ArgandResult r = edit(m,d,caret,at,at,(ArgandByteView){"\n",1},1,at + (b->value == ARGAND_MODAL_OPEN_BELOW));
            return r == ARGAND_RESULT_OK ? enter_mode(m,b->next_mode) : r;
        }
        case ARGAND_MODAL_STEP_RIGHT: {
            const ArgandResult r = caret < d->count ? set_caret(m,d,caret + 1,false) : ARGAND_RESULT_OK;
            return r == ARGAND_RESULT_OK ? enter_mode(m,b->next_mode) : r;
        }
        case ARGAND_MODAL_UNDO: case ARGAND_MODAL_REDO: return undo_steps(m,b->value == ARGAND_MODAL_REDO,repeats);
        case ARGAND_MODAL_REPEAT: {
            if (!m->repeat.set) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
            const Repeat saved = m->repeat;
            const uint32_t count = explicit_count ? repeats : saved.count;
            m->name = saved.name;
            if (!saved.operator_kind) {
                return delete_scalars(m,d,(ArgandModalCommand)saved.command,count,0);
            }
            m->operating = true;
            m->op = ARGAND_MODAL_DELETE;
            m->op_count = count;
            return run_operator(m,d,saved.own_key ? NULL : &saved.motion,saved.own_key,1,0);
        }
        case ARGAND_MODAL_ESCAPE:
            cancel_pending(m);
            if (selected(m,d,&first,&last)) return set_caret(m,d,caret,false);
            return enter_mode(m,b->next_mode);
        case ARGAND_MODAL_SEARCH_NEXT: return search_next(m,d);
        case ARGAND_MODAL_SELECT_ALL: {
            ArgandEditorSelection s = argand_editor_selection(m->editor);
            s.anchor.offset = 0;
            s.active.offset = d->bytes;
            return argand_editor_set_selection(m->editor,s);
        }
        default: return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    (void)view;
}

static ArgandResult run_move(ArgandModalEditor *m, const Doc *d, const ArgandModalView *view, const ArgandModalBinding *b, uint32_t repeats)
{
    size_t caret = caret_of(m,d), first, last;
    const bool has = selected(m,d,&first,&last);
    if (b->extend) {
        for (uint32_t i = 0; i < repeats; ++i) {
            const ArgandResult r = move_once(m,d,view,&caret,b->value,b->big);
            if (r != ARGAND_RESULT_OK) return r;
        }
        const ArgandResult r = set_caret(m,d,caret,true);
        return r == ARGAND_RESULT_OK ? enter_mode(m,b->next_mode) : r;
    }
    if (has && b->collapse && (b->value == ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER || b->value == ARGAND_TEXT_MOVE_NEXT_CLUSTER))
        return set_caret(m,d,b->value == ARGAND_TEXT_MOVE_PREVIOUS_CLUSTER ? first : last,false);
    const bool once = b->value == ARGAND_TEXT_MOVE_LINE_START || b->value == ARGAND_TEXT_MOVE_LINE_FIRST ||
        b->value == ARGAND_TEXT_MOVE_LINE_LAST || b->value == ARGAND_TEXT_MOVE_LINE_END;
    for (uint32_t i = 0; i < (once ? 1 : repeats); ++i) {
        const ArgandResult r = move_once(m,d,view,&caret,b->value,b->big);
        if (r != ARGAND_RESULT_OK) return r;
    }
    const ArgandResult r = set_caret(m,d,caret,false);
    return r == ARGAND_RESULT_OK ? enter_mode(m,b->next_mode) : r;
}

static const ArgandModalBinding *lookup(const ArgandModalMode *mode, ArgandKeyChord chord)
{
    for (size_t i = 0; i < mode->count; ++i)
        if (mode->bindings[i].chord.key == chord.key && mode->bindings[i].chord.modifiers == chord.modifiers)
            return &mode->bindings[i];
    return NULL;
}

static ArgandResult end_line(ArgandModalEditor *m, const Doc *d, bool run)
{
    const ArgandModalMode *mode = &m->modes[m->mode];
    ArgandResult r = ARGAND_RESULT_OK;
    const ArgandByteView line = {m->line.bytes,m->line.count};
    if (run) {
        uint32_t first = 0;
        size_t at = 0;
        if (line.count) argand_utf8_decode(line,&at,&first);
        if (line.count && m->options.search_prefix && first == m->options.search_prefix) {
            r = buffer_set(m,&m->search,(ArgandByteView){line.data + at,line.count - at},false);
            if (r == ARGAND_RESULT_OK) r = search_next(m,d);
        } else {
            m->message.count = 0;
            if (m->options.execute) r = m->options.execute(m->options.execute_user,m,line);
        }
    }
    m->line.count = 0;
    cancel_pending(m);
    if (r == ARGAND_RESULT_OK) enter_mode(m,mode->return_mode);
    return r;
}

static ArgandResult command_line_key(ArgandModalEditor *m, const Doc *d, const ArgandEvent *event)
{
    if (event->kind == ARGAND_EVENT_KEY) {
        const uint32_t key = event->data.key.key;
        if (key == ARGAND_KEY_ESCAPE) return end_line(m,d,false);
        if (key == ARGAND_KEY_ENTER) return end_line(m,d,true);
        if (key == ARGAND_KEY_BACKSPACE) {
            size_t at = m->line.count;
            while (at && ((unsigned char)m->line.bytes[at - 1] & 0xc0) == 0x80) --at;
            if (at) --at;
            m->line.count = at;
            return ARGAND_RESULT_OK;
        }
        if (key >= 0x110000) return ARGAND_RESULT_OK;
        char utf8[4];
        size_t n = 0;
        if (key < 0x80) utf8[n++] = (char)key;
        else if (key < 0x800) { utf8[n++] = (char)(0xc0 | key >> 6); utf8[n++] = (char)(0x80 | (key & 63)); }
        else if (key < 0x10000) { utf8[n++] = (char)(0xe0 | key >> 12); utf8[n++] = (char)(0x80 | ((key >> 6) & 63)); utf8[n++] = (char)(0x80 | (key & 63)); }
        else { utf8[n++] = (char)(0xf0 | key >> 18); utf8[n++] = (char)(0x80 | ((key >> 12) & 63)); utf8[n++] = (char)(0x80 | ((key >> 6) & 63)); utf8[n++] = (char)(0x80 | (key & 63)); }
        size_t scalars = 0;
        argand_utf8_validate((ArgandByteView){m->line.bytes,m->line.count},&scalars);
        return scalars < LINE_LIMIT ? buffer_set(m,&m->line,(ArgandByteView){utf8,n},true) : ARGAND_RESULT_OK;
    }
    size_t scalars = 0;
    argand_utf8_validate((ArgandByteView){m->line.bytes,m->line.count},&scalars);
    return scalars < LINE_LIMIT ? buffer_set(m,&m->line,event->data.text,true) : ARGAND_RESULT_OK;
}

/* One normalized key: text events are split into scalar keys outside
 * inserting modes by the caller. */
static ArgandResult key(ArgandModalEditor *m, const Doc *d, const ArgandModalView *view, ArgandKeyChord chord, bool *handled)
{
    const ArgandModalMode *mode = &m->modes[m->mode];
    const bool modified = (chord.modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT | ARGAND_MOD_META)) != 0;
    const uint32_t typed_count = m->count;
    if (modified) cancel_pending(m);
    const bool pending = mode->registers;
    if (pending && m->naming) {
        const uint32_t k = chord.key;
        if (modified || !((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z') ||
                          (m->options.discard_register && k == m->options.discard_register) ||
                          (m->options.unnamed_register && k == m->options.unnamed_register)))
            return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        m->name = k == m->options.unnamed_register ? 0 : k;
        m->naming = false;
        *handled = true;
        return ARGAND_RESULT_OK;
    }
    const ArgandModalBinding *b = lookup(mode,chord);
    if (pending && !modified && !m->operating && b && b->action == ARGAND_MODAL_REGISTER) {
        cancel_register(m);
        m->naming = true;
        *handled = true;
        return ARGAND_RESULT_OK;
    }
    if (mode->counts && !modified && chord.key >= '0' && chord.key <= '9' && (chord.key != '0' || m->count)) {
        const uint32_t next = m->count * 10 + (chord.key - '0');
        if (next > (m->options.count_limit ? m->options.count_limit : 9999)) return ARGAND_RESULT_OUT_OF_RANGE;
        m->count = next;
        *handled = true;
        return ARGAND_RESULT_OK;
    }
    const bool explicit_count = (modified ? typed_count : m->count) != 0;
    const uint32_t repeats = modified ? (typed_count ? typed_count : 1) : m->count ? m->count : 1;
    m->count = 0;
    /* Escape, command lines and searches stand outside a pending operator. */
    const bool outside = b && ((b->action == ARGAND_MODAL_COMMAND && (b->value == ARGAND_MODAL_ESCAPE ||
                                                                      b->value == ARGAND_MODAL_SEARCH_NEXT)) ||
                               b->action == ARGAND_MODAL_COMMAND_LINE);
    if (outside) cancel_pending(m);
    if (pending && m->operating && !outside) {
        const bool own = b && b->action == ARGAND_MODAL_OPERATOR && b->value == (uint32_t)m->op &&
            chord.key == m->op_key.key && chord.modifiers == m->op_key.modifiers;
        if (!own && (!b || b->action != ARGAND_MODAL_MOVE || b->not_after_operator)) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        *handled = true;
        return run_operator(m,d,own ? NULL : b,own,repeats,m->op_next);
    }
    if (!b) {
        if (!mode->inserts || modified || chord.key >= 0x110000 || chord.key < 0x20) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        char utf8[4];
        const uint32_t k = chord.key;
        size_t n = 0;
        if (k < 0x80) utf8[n++] = (char)k;
        else if (k < 0x800) { utf8[n++] = (char)(0xc0 | k >> 6); utf8[n++] = (char)(0x80 | (k & 63)); }
        else if (k < 0x10000) { utf8[n++] = (char)(0xe0 | k >> 12); utf8[n++] = (char)(0x80 | ((k >> 6) & 63)); utf8[n++] = (char)(0x80 | (k & 63)); }
        else { utf8[n++] = (char)(0xf0 | k >> 18); utf8[n++] = (char)(0x80 | ((k >> 12) & 63)); utf8[n++] = (char)(0x80 | ((k >> 6) & 63)); utf8[n++] = (char)(0x80 | (k & 63)); }
        *handled = true;
        return insert_text(m,d,(ArgandByteView){utf8,n});
    }
    *handled = true;
    const bool keeps_register = b->action == ARGAND_MODAL_OPERATOR ||
        (b->action == ARGAND_MODAL_COMMAND && (b->value == ARGAND_MODAL_DELETE_UNDER || b->value == ARGAND_MODAL_DELETE_BEFORE ||
                                          b->value == ARGAND_MODAL_DELETE_TO_LINE_END || b->value == ARGAND_MODAL_PUT_AFTER ||
                                          b->value == ARGAND_MODAL_PUT_BEFORE || b->value == ARGAND_MODAL_REPEAT));
    if (!keeps_register) cancel_register(m);
    switch (b->action) {
        case ARGAND_MODAL_MOVE: return run_move(m,d,view,b,repeats);
        case ARGAND_MODAL_OPERATOR:
            m->operating = true;
            m->op = (ArgandModalOperator)b->value;
            m->op_key = chord;
            m->op_count = repeats;
            m->op_next = b->next_mode;
            return ARGAND_RESULT_OK;
        case ARGAND_MODAL_COMMAND: return run_command(m,d,view,b,repeats,explicit_count);
        case ARGAND_MODAL_COMMAND_LINE: {
            m->line.count = 0;
            char utf8[4];
            size_t n = 0;
            const uint32_t k = chord.key;
            if (k < 0x80) utf8[n++] = (char)k;
            const ArgandResult r = n ? buffer_set(m,&m->line,(ArgandByteView){utf8,n},false) : ARGAND_RESULT_OK;
            return r == ARGAND_RESULT_OK ? enter_mode(m,b->next_mode) : r;
        }
        case ARGAND_MODAL_ENTER: return enter_mode(m,b->next_mode);
        default: return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    }
}

/* State to restore when a key is rejected. */
typedef struct Saved {
    uint32_t mode, count, op_count, name;
    bool operating, naming;
    ArgandModalOperator op;
    ArgandKeyChord op_key;
    size_t line;
    ArgandEditorSelection selection;
    uint64_t serial;
} Saved;

ArgandResult argand_modal_editor_input(ArgandModalEditor *m, const ArgandEvent *event, const ArgandModalView *view, bool *handled)
{
    if (!m || !event || !handled) return ARGAND_RESULT_INVALID_ARGUMENT;
    *handled = false;
    if (event->kind != ARGAND_EVENT_KEY && event->kind != ARGAND_EVENT_TEXT && event->kind != ARGAND_EVENT_PASTE)
        return ARGAND_RESULT_OK;
    if (event->kind == ARGAND_EVENT_KEY && event->data.key.state == ARGAND_KEY_RELEASE) return ARGAND_RESULT_OK;
    Doc d;
    ArgandResult r = doc_load(m,&d);
    if (r != ARGAND_RESULT_OK) return r;
    const Saved saved = {m->mode,m->count,m->op_count,m->name,m->operating,m->naming,m->op,m->op_key,m->line.count,
                         argand_editor_selection(m->editor),argand_editor_change_serial(m->editor)};
    const ArgandModalMode *mode = &m->modes[m->mode];
    if (mode->command_line && event->kind != ARGAND_EVENT_PASTE) {
        *handled = true;
        r = command_line_key(m,&d,event);
    } else if (event->kind == ARGAND_EVENT_PASTE || (event->kind == ARGAND_EVENT_TEXT && mode->inserts)) {
        if (!mode->inserts) r = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        else { *handled = true; r = insert_text(m,&d,event->data.text); }
    } else if (event->kind == ARGAND_EVENT_TEXT) {
        size_t at = 0;
        uint32_t scalar;
        if (argand_utf8_decode(event->data.text,&at,&scalar) != ARGAND_RESULT_OK || at != event->data.text.count)
            r = ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
        else r = key(m,&d,view,(ArgandKeyChord){.key=scalar,.modifiers=0},handled);
    } else {
        r = key(m,&d,view,(ArgandKeyChord){.key=event->data.key.key,.modifiers=event->data.key.modifiers & ~(uint32_t)(ARGAND_MOD_CAPS_LOCK |
                                                                                                  ARGAND_MOD_NUM_LOCK)},handled);
    }
    if (r != ARGAND_RESULT_OK && argand_editor_change_serial(m->editor) == saved.serial) {
        /* A rejected key changes nothing. */
        m->mode = saved.mode; m->count = saved.count; m->op_count = saved.op_count; m->name = saved.name;
        m->operating = saved.operating; m->naming = saved.naming; m->op = saved.op; m->op_key = saved.op_key;
        m->line.count = saved.line;
        argand_editor_set_selection(m->editor,saved.selection);
        *handled = false;
    }
    doc_free(&d);
    m->last = r;
    return r;
}

/* ---- Construction and queries --------------------------------------------- */

ArgandResult argand_modal_editor_create(const ArgandAllocator *allocator, ArgandEditor *editor, const ArgandModalOptions *options,
                         ArgandModalEditor **out)
{
    if (!editor || !options || !out || !options->mode_count || !options->modes ||
        options->initial_mode >= options->mode_count)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    size_t total = 0;
    for (size_t i = 0; i < options->mode_count; ++i) {
        const ArgandModalMode *mode = &options->modes[i];
        if ((mode->count && !mode->bindings) || mode->return_mode > options->mode_count ||
            (mode->label.count && !mode->label.data))
            return ARGAND_RESULT_INVALID_ARGUMENT;
        for (size_t k = 0; k < mode->count; ++k) {
            const ArgandModalBinding *b = &mode->bindings[k];
            if (b->action > ARGAND_MODAL_ENTER || b->next_mode > options->mode_count ||
                (b->action == ARGAND_MODAL_MOVE && b->value > ARGAND_TEXT_MOVE_WORD_END) ||
                (b->action == ARGAND_MODAL_OPERATOR && b->value > ARGAND_MODAL_YANK) ||
                (b->action == ARGAND_MODAL_COMMAND && b->value > ARGAND_MODAL_SELECT_ALL))
                return ARGAND_RESULT_INVALID_ARGUMENT;
        }
        total += mode->count;
    }
    ArgandAllocator resolved;
    if (!argand_allocator_get(allocator,&resolved)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandAllocator *chosen = &resolved;
    ArgandModalEditor *m = argand_allocate(chosen,sizeof(*m),ARGAND_ALIGNMENT(ArgandModalEditor));
    if (!m) return ARGAND_RESULT_ALLOCATION_FAILED;
    *m = (ArgandModalEditor){.allocator = resolved, .editor = editor, .options = *options, .mode = options->initial_mode};
    m->modes = argand_allocate(chosen,options->mode_count * sizeof(ArgandModalMode),ARGAND_ALIGNMENT(ArgandModalMode));
    m->bindings = total ? argand_allocate(chosen,total * sizeof(ArgandModalBinding),ARGAND_ALIGNMENT(ArgandModalBinding)) : NULL;
    if (!m->modes || (total && !m->bindings)) { argand_modal_editor_destroy(m); return ARGAND_RESULT_ALLOCATION_FAILED; }
    m->binding_total = total;
    size_t at = 0;
    for (size_t i = 0; i < options->mode_count; ++i) {
        m->modes[i] = options->modes[i];
        if (options->modes[i].count) memcpy(m->bindings + at,options->modes[i].bindings,options->modes[i].count * sizeof(ArgandModalBinding));
        m->modes[i].bindings = m->bindings ? m->bindings + at : NULL;
        at += options->modes[i].count;
    }
    m->options.modes = m->modes;
    *out = m;
    return ARGAND_RESULT_OK;
}

void argand_modal_editor_destroy(ArgandModalEditor *m)
{
    if (!m) return;
    const ArgandAllocator allocator = m->allocator;
    Buffer *buffers[] = {&m->unnamed,&m->line,&m->search,&m->message};
    for (size_t i = 0; i < 4; ++i) if (buffers[i]->bytes) argand_release(&allocator,buffers[i]->bytes,buffers[i]->capacity,1);
    for (size_t i = 0; i < SLOTS; ++i) if (m->slots[i].bytes) argand_release(&allocator,m->slots[i].bytes,m->slots[i].capacity,1);
    if (m->modes) argand_release(&allocator,m->modes,m->options.mode_count * sizeof(ArgandModalMode),ARGAND_ALIGNMENT(ArgandModalMode));
    if (m->back) argand_release(&allocator,m->back,m->history_capacity * sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    if (m->forward) argand_release(&allocator,m->forward,m->history_capacity * sizeof(size_t),ARGAND_ALIGNMENT(size_t));
    if (m->bindings) argand_release(&allocator,m->bindings,m->binding_total * sizeof(ArgandModalBinding),ARGAND_ALIGNMENT(ArgandModalBinding));
    argand_release(&allocator,m,sizeof(*m),ARGAND_ALIGNMENT(ArgandModalEditor));
}

uint32_t argand_modal_editor_mode(const ArgandModalEditor *m) { return m ? m->mode : 0; }

ArgandResult argand_modal_editor_set_mode(ArgandModalEditor *m, uint32_t mode)
{
    if (!m || mode >= m->options.mode_count) return ARGAND_RESULT_INVALID_ARGUMENT;
    m->mode = mode;
    cancel_pending(m);
    return ARGAND_RESULT_OK;
}

const ArgandModalMode *argand_modal_editor_mode_record(const ArgandModalEditor *m, uint32_t mode)
{
    return m && mode < m->options.mode_count ? &m->modes[mode] : NULL;
}

ArgandByteView argand_modal_editor_command_line(const ArgandModalEditor *m)
{
    return m ? (ArgandByteView){m->line.bytes,m->line.count} : (ArgandByteView){0};
}

ArgandByteView argand_modal_editor_message(const ArgandModalEditor *m)
{
    return m ? (ArgandByteView){m->message.bytes,m->message.count} : (ArgandByteView){0};
}

ArgandResult argand_modal_editor_set_message(ArgandModalEditor *m, ArgandByteView message)
{
    if (!m || (message.count && !message.data) || message.count > MESSAGE_LIMIT ||
        argand_utf8_validate(message,NULL) != ARGAND_RESULT_OK)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    return buffer_set(m,&m->message,message,false);
}

ArgandResult argand_modal_editor_register(const ArgandModalEditor *m, uint32_t name, ArgandByteView *text, bool *linewise)
{
    if (!m || !text) return ARGAND_RESULT_INVALID_ARGUMENT;
    const Buffer *b = name == 0 || name == m->options.unnamed_register ? &m->unnamed : slot_for((ArgandModalEditor *)m,name);
    if (!b) return ARGAND_RESULT_OUT_OF_RANGE;
    *text = (ArgandByteView){b->bytes,b->count};
    if (linewise) *linewise = b->linewise;
    return ARGAND_RESULT_OK;
}

ArgandModalPending argand_modal_editor_pending(const ArgandModalEditor *m)
{
    return m ? (ArgandModalPending){.count=m->count,.register_name=m->name,.operating=m->operating,.naming=m->naming} : (ArgandModalPending){0};
}

ArgandResult argand_modal_editor_last_result(const ArgandModalEditor *m) { return m ? m->last : ARGAND_RESULT_INVALID_ARGUMENT; }
