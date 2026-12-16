#ifndef ARGAND_INTERNAL_TIMELINE_H
#define ARGAND_INTERNAL_TIMELINE_H

#include <argand/timeline.h>

/* Creation validates a full mapping before the retained timeline uses it. */
ArgandResult argand_track_time_validated(const ArgandTrackTime *timing, ArgandTimeUs elapsed, ArgandTimeUs *out);

#endif
