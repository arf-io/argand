#include "table_cells.h"

#include <stdio.h>
#include <string.h>

static ArgandResult block(ArgandPaintContext *paint, uint32_t x, uint32_t y, unsigned char last, char plain, bool ascii, ArgandCellStyle colors)
{
    const char eighths[3] = {(char)0xe2,(char)0x96,(char)last};
    const ArgandByteView glyph = ascii ? (ArgandByteView){&plain,1} : (ArgandByteView){eighths,3};
    return argand_paint_glyph(paint, (ArgandCellPoint){(int32_t)x,(int32_t)y}, glyph, 1, colors);
}

ArgandResult argand_cells_bar(ArgandPaintContext *paint, uint32_t x, uint32_t y, uint32_t columns, double share, bool ascii,
                              ArgandCellStyle colors)
{
    share = share > 0 ? share < 1 ? share : 1 : 0;
    const uint32_t whole = ascii ? 1 : 8, parts = (uint32_t)(share * columns * whole + 0.5);
    ArgandResult result = ARGAND_RESULT_OK;
    for (uint32_t at = 0; result == ARGAND_RESULT_OK && at * whole < parts; ++at) {
        const uint32_t left = parts - at * whole, part = left < whole ? left : whole;
        result = block(paint, x + at, y, (unsigned char)(0x88 + 8 - (ascii ? 8 : part)), '#', ascii, colors);
    }
    return result;
}

ArgandResult argand_cells_column(ArgandPaintContext *paint, uint32_t x, uint32_t y, uint32_t level, bool ascii, ArgandCellStyle colors)
{
    if (level > 7) level = 7;
    return block(paint, x, y, (unsigned char)(0x81 + level), "_.-=+*%#"[level], ascii, colors);
}

uint32_t argand_time_text(double seconds, uint32_t decimals, uint32_t room, char out[ARGAND_TIME_BYTES])
{
    if (!(seconds > -1e12 && seconds < 1e12)) return 0;
    const char *sign = seconds < 0 ? "-" : "";
    if (decimals > 6) decimals = 6;
    for (;; decimals = 0) {
        double scaled = seconds < 0 ? -seconds : seconds;
        uint64_t scale = 1;
        for (uint32_t i = 0; i < decimals; ++i) scale *= 10;
        const uint64_t parts = (uint64_t)(scaled * (double)scale + 0.5), whole = parts / scale;
        if (!parts) sign = "";
        const unsigned long long days = whole / 86400, hours = whole / 3600 % 24, minutes = whole / 60 % 60, rest = whole % 60;
        char fraction[8] = "";
        if (decimals) fraction[0] = '.';
        uint64_t part = parts % scale;
        for (uint32_t i = decimals; i; --i, part /= 10) fraction[i] = (char)('0' + part % 10);
        char forms[4][ARGAND_TIME_BYTES] = {{0}};
        if (days) {
            snprintf(forms[0], sizeof forms[0], "%s%llud %02llu:%02llu:%02llu%s", sign, days, hours, minutes, rest, fraction);
            snprintf(forms[1], sizeof forms[1], "%s%llud %02lluh", sign, days, hours);
            snprintf(forms[2], sizeof forms[2], "%s%llud", sign, days);
        } else if (hours) {
            snprintf(forms[0], sizeof forms[0], "%s%llu:%02llu:%02llu%s", sign, hours, minutes, rest, fraction);
            snprintf(forms[1], sizeof forms[1], "%s%lluh %02llum", sign, hours, minutes);
            snprintf(forms[2], sizeof forms[2], "%s%lluh", sign, hours);
        } else {
            snprintf(forms[0], sizeof forms[0], "%s%llu:%02llu%s", sign, minutes, rest, fraction);
            if (minutes) snprintf(forms[1], sizeof forms[1], "%s%llum", sign, minutes);
        }
        for (unsigned i = 0; i < 4 && (!decimals || !i); ++i) {
            const size_t count = strlen(forms[i]);
            if (!count || count > room) continue;
            memcpy(out, forms[i], count + 1);
            return (uint32_t)count;
        }
        if (!decimals) return 0;
    }
}
