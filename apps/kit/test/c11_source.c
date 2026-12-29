/* What GLib's macros can make of a line in kit_glib.c and kit_gtk.c: a C11 static assertion.
   g_clear_object is one, with a compiler that knows them. This file is compiled with the settings of
   those two sources on every system, with or without GTK, and stops the build when they are C99. */
_Static_assert(sizeof(void *) == sizeof(char *), "a pointer is a pointer");

int argand_kit_c11_source(void);
int argand_kit_c11_source(void) { return 0; }
