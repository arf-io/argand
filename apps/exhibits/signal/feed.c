/* Signal Desk: the feed. A feed only ever sends scene commands, so it reads
 * the same in every language: build some JSON, hand it to the scene. */
#include "exhibit_embed.h"

#include <argand/numeric.h>

#include <stdio.h>

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    if (exhibit->last_feed && now - exhibit->last_feed < ARGAND_FRAME_US) return;
    exhibit->last_feed = now;
    const double t = (double)now / 1e6;

    /* A rolling window of throughput: 72 samples of layered noise. */
    char wave[4096];
    int n = 0;
    for (int i = 0; i < 72; ++i) {
        const double x = t * 0.9 + i * 0.11;
        const double y = 6.0 + 3.2 * argand_kit_noise(x, 0.0, 0.0) + 1.6 * argand_kit_noise(x * 3.1, 4.0, 0.0) + 0.5 * argand_sin(x * 2.0);
        n += snprintf(wave + n, sizeof wave - (size_t)n, "%s{\"x\":%d,\"y\":%.3f}", i ? "," : "", i, y);
    }

    char bars[512];
    static const char *const colors[6] = {"#f0434f", "#c465f5", "#ff8b3d", "#ff5c9e", "#8a5be8", "#f0434f"};
    n = 0;
    for (int i = 0; i < 6; ++i)
        n += snprintf(bars + n, sizeof bars - (size_t)n, "%s{\"y\":%.2f,\"color\":\"%s\"}", i ? "," : "",
                      2.0 + 7.0 * argand_kit_noise(t * 0.35 + i * 1.7, i * 3.3, 0.0), colors[i]);

    const double latency = 96.0 + 60.0 * argand_kit_noise(t * 0.5, 9.0, 0.0);
    const int load = (int)(35.0 + 55.0 * argand_kit_noise(t * 0.2, 2.0, 0.0));
    exhibit_command(exhibit,
        "[{\"op\":\"plot\",\"id\":\"wave\",\"data\":[%s]},"
        "{\"op\":\"plot\",\"id\":\"bars\",\"data\":[%s]},"
        "{\"op\":\"digits\",\"id\":\"lat\",\"value\":%d},"
        "{\"op\":\"progress\",\"id\":\"load\",\"value\":%d},"
        "{\"op\":\"label\",\"id\":\"hint\",\"text\":\"capacity %d%%   \\u00b7   p50 %.1f ms\"}]",
        wave, bars, (int)(latency * 10.0), load, load, latency);
}

const ExhibitSpec exhibit_signal = {
    .id = "signal", .title = "SIGNAL DESK",
    .line = "A control desk for a network that does not exist. Its wave, bars and big digits all move sixty times a second.",
    .medium = "panel \xc2\xb7 plot (braille line, half-block bars) \xc2\xb7 digits \xc2\xb7 progress \xc2\xb7 paint",
    .story = ARGAND_KIT_STORY_DESERT, .document = doc_signal, .feed = feed, .code = EXHIBIT_SOURCES_signal,
};
