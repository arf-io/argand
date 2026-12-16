/* Literals a reader can get wrong, in C. */
#include <stdio.h>
#pragma once
#define DOC "{\"size\":[30,10],\"steps\":[{\"op\":\"panel\",\"id\":\"root\"},[{\"op\":\"label\",\"id\":\"a\",\"parent\":\"root\",\"text\":\"x\"}],7]}"

static const char octal[] = "{\"op\":\"label\",\"id\":\"octal\",\"parent\":\"root\",\"text\":\"\101\102\x43\u00e9\U0001F319\?\'\"}";
static const char wide[] = u8"{\"op\":\"label\",\"id\":\"wide\",\"parent\":\"root\",\"text\":\"u8\"}";
static const char apostrophe = '\'';
static const char *half = "{\"op\":\"label\",\"id\":\"half\",";

void make(char *b, size_t n, const char *op, const char *who)
{
    snprintf(b, n, "{\"op\":\"%s\",\"id\":\"x\"}", op);
    snprintf(b, n, "{\"op\":\"label\",\"id\":\"%s\"}", who);
    snprintf(b, n, "{\"op\":\"label\",\"id\":\"named\",\"text\":\"%5.1f %*d %ls\"}", 1.0, 3, 4, L"w");
    printf("%s", "{\"op\":\"label\",\"id\":\"plain\"}");
    (void)apostrophe; (void)half; (void)octal; (void)wide;
}
