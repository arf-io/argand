#include "kit_pace.h"

static ArgandTimeUs time_of(const ArgandKitPace *pace, uint64_t beat) { return pace->from + (ArgandTimeUs)(beat * 1000000 / ARGAND_KIT_PACE_SECOND); }

ArgandTimeUs argand_kit_pace_due(const ArgandKitPace *pace) { return pace->every ? time_of(pace, pace->beat) : 0; }

ArgandTimeUs argand_kit_pace_at(const ArgandKitPace *pace, ArgandTimeUs now)
{
    const ArgandTimeUs due = argand_kit_pace_due(pace);
    return pace->every && now >= due && now - due < 1000000 / ARGAND_KIT_PACE_SECOND ? due : now;
}

ArgandTimeUs argand_kit_pace_step(const ArgandKitPace *pace, ArgandTimeUs usual)
{
    if (!pace->every) return usual;
    const ArgandTimeUs picture = pace->every * (ArgandTimeUs)1000000 / ARGAND_KIT_PACE_SECOND, pictures = pace->every > 1 ? 1 : (usual + picture / 2) / picture;
    return (pictures ? pictures : 1) * picture - picture / 2;
}

/* How many beats a picture that takes so long needs. */
static unsigned beats_for(ArgandTimeUs took)
{
    const uint64_t beats = took * ARGAND_KIT_PACE_SECOND / 1000000 + 1;
    return beats > ARGAND_KIT_PACE_MOST ? ARGAND_KIT_PACE_MOST : (unsigned)beats;
}

/* How many beats leave it a quarter of their time to spare. */
static unsigned roomy_for(ArgandTimeUs took) { return beats_for(took + took / 3); }

void argand_kit_pace_done(ArgandKitPace *pace, ArgandTimeUs began, ArgandTimeUs done)
{
    if (done < began) done = began;
    if (!pace->every) *pace = (ArgandKitPace){.from = began, .every = 1, .wait = ARGAND_KIT_PACE_SPARE};
    const unsigned needs = beats_for(done - began);
    if (needs > pace->every) {
        pace->late += ARGAND_KIT_PACE_LATE;
        if (!pace->need || needs < pace->need) pace->need = needs;
    } else if (pace->late && !--pace->late) {
        pace->need = 0;
    }
    if (pace->late >= ARGAND_KIT_PACE_TURN) {
        pace->every = pace->need;
        pace->late = pace->need = pace->spare = pace->fit = 0;
        const bool lasted = !pace->quicker || done - pace->quicker >= (ArgandTimeUs)ARGAND_KIT_PACE_LASTED * 1000000 / ARGAND_KIT_PACE_SECOND;
        pace->wait = lasted ? ARGAND_KIT_PACE_SPARE : pace->wait * 2 < ARGAND_KIT_PACE_SPARE_MOST ? pace->wait * 2 : ARGAND_KIT_PACE_SPARE_MOST;
    }
    /* Quicker only where nearly every picture would have a quarter of its time to spare there: a beat that changes back
     * and forth is the thing to avoid. */
    const unsigned roomy = roomy_for(done - began);
    if (roomy < pace->every) {
        ++pace->spare;
        if (roomy > pace->fit) pace->fit = roomy;
    } else {
        pace->spare -= pace->spare < 2 * ARGAND_KIT_PACE_LATE ? pace->spare : 2 * ARGAND_KIT_PACE_LATE;
    }
    if (!pace->spare) pace->fit = 0;
    if (pace->fit && pace->spare >= pace->wait / pace->every) {
        pace->every = pace->fit;
        pace->late = pace->need = pace->spare = pace->fit = 0;
        pace->quicker = done;
    }
    /* Between beats, after a key on a picture that stood still, the beat that was next stays next. */
    if (began >= argand_kit_pace_due(pace)) pace->beat += pace->every;
    if (done >= argand_kit_pace_due(pace)) pace->beat = (uint64_t)(done - pace->from) * ARGAND_KIT_PACE_SECOND / 1000000 + 1;
    while (argand_kit_pace_due(pace) <= done) ++pace->beat;
}
