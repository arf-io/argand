#ifndef ARGAND_PICTURE_ASK_H
#define ARGAND_PICTURE_ASK_H

#include <argand/input.h>
#include <argand/present.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Asking a terminal how it shows pictures. The terminal host (posix_host.h) does this for ARGAND_PICTURES_ASK; these are
 * for a host of your own that reads its input with a decoder.
 *
 * The questions go to the terminal, and its answers come in with the input, where the decoder keeps them: they never
 * become events. A terminal that gives its name is asked a second time, about the kitty protocol, placeholders, the
 * files of iTerm2 and the limits of its sixels; one that only says that it has sixels, about those. tmux and screen are
 * not asked further, for they say nothing about the terminal around them: name the way yourself if you know it. */
ArgandResult argand_pictures_ask_terminal(ArgandInputDecoder *decoder, ArgandTimeUs now, ArgandOutputWrite write,
                                          void *context);

/* Call it after reading input, and when argand_input_deadline says that time is up. WAITING: not yet; it may have asked
 * again. ANSWERED or SILENT: out->way is the best way the terminal knows, characters if none, out->cell the pixels of
 * its cells, and out->colors and out->image_pixels the limits of its sixels, each zero if it did not say. The other
 * members and, before that, all of *out stay as they are. UNASKED: nobody asked. SILENT may only mean slow: call it
 * after later input too, and an answer that comes late counts, with WAITING again if there is more to ask. */
ArgandResult argand_pictures_answered(ArgandInputDecoder *decoder, ArgandTimeUs now, ArgandOutputWrite write, void *context,
                                      ArgandTerminalAnswer *answer, ArgandTerminalPictures *out);

#ifdef __cplusplus
}
#endif
#endif
