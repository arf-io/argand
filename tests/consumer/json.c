#include <argand/json.h>

#include "colliding_keys.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"json consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandResult parse(const char *text, ArgandJson **out, ArgandJsonError *error)
{
    return argand_json_parse(NULL,(ArgandByteView){text,strlen(text)},NULL,out,error);
}

static void reject(const char *text, const char *message)
{
    ArgandJson *json = NULL;
    ArgandJsonError error;
    const ArgandResult result = parse(text,&json,&error);
    if (result == ARGAND_RESULT_OK || json || (message && strcmp(error.message,message))) {
        fprintf(stderr,"expected rejection of %s with '%s', got %d '%s'\n",text,message ? message : "",
                (int)result,error.message);
        exit(EXIT_FAILURE);
    }
}

static void reject_bytes(const char *text, size_t count)
{
    ArgandJson *json = NULL;
    CHECK(argand_json_parse(NULL,(ArgandByteView){text,count},NULL,&json,NULL) != ARGAND_RESULT_OK && !json);
}

static uint64_t bits_of(double v) { uint64_t b; memcpy(&b,&v,sizeof b); return b; }

static void decimal(const char *text, uint64_t expected)
{
    double v;
    CHECK(argand_json_decimal((ArgandByteView){text,strlen(text)},&v) == ARGAND_RESULT_OK);
    if (bits_of(v) != expected) {
        fprintf(stderr,"%s: expected %016llx got %016llx\n",text,(unsigned long long)expected,(unsigned long long)bits_of(v));
        exit(EXIT_FAILURE);
    }
}

static void format(double v, const char *expected)
{
    char text[1100];
    size_t n;
    CHECK(argand_json_number_format(v,text,sizeof text,&n) == ARGAND_RESULT_OK);
    if (strcmp(text,expected) || n != strlen(expected)) {
        fprintf(stderr,"format: expected %s got %s\n",expected,text);
        exit(EXIT_FAILURE);
    }
}

static uint64_t state = 0x9e3779b97f4a7c15ull;
static uint64_t next(void) { state ^= state << 13; state ^= state >> 7; state ^= state << 17; return state; }

#ifndef __has_feature
#define __has_feature(x) 0
#endif
#if defined(__SANITIZE_ADDRESS__) || __has_feature(address_sanitizer)
enum { SANITIZED = 1 };
#else
enum { SANITIZED = 0 };
#endif

static double seconds_now(void)
{
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* Objects of many members are read in time in proportion to them: duplicates are found by their unescaped text
 * whatever the count, and 500,000 members are read in under 10 s (100 s with the sanitizers). */
static void many_members(void)
{
    enum { MEMBERS = 500000 };
    const ArgandJsonLimits limits = {.bytes = 64u << 20, .tokens = 1u << 21, .depth = 24};
    const size_t room = (size_t)MEMBERS * 16 + 16;
    char *text = malloc(room);
    CHECK(text != NULL);
    for (int duplicate = 0; duplicate < 3; ++duplicate) {
        /* 0: all different; 1: the last is "k3" written as "\u006b3"; 2: the last is "k500" again. */
        size_t n = 0;
        text[n++] = '{';
        const int members = duplicate ? 1000 : MEMBERS;
        for (int k = 0; k < members; ++k) {
            if (k == members - 1 && duplicate == 1) n += (size_t)snprintf(text + n, room - n, "\"\\u006b3\":0");
            else if (k == members - 1 && duplicate == 2) n += (size_t)snprintf(text + n, room - n, "\"k500\":0");
            else n += (size_t)snprintf(text + n, room - n, "%s\"k%d\":0", k ? "," : "", k);
            if (duplicate && k == members - 2) text[n++] = ',';
        }
        text[n++] = '}';
        ArgandJson *json = NULL;
        ArgandJsonError error = {0};
        const double start = seconds_now();
        const ArgandResult result = argand_json_parse(NULL, (ArgandByteView){text, n}, &limits, &json, &error);
        const double took = seconds_now() - start;
        if (!duplicate) {
            CHECK(result == ARGAND_RESULT_OK && argand_json_token(json, 0)->count == MEMBERS);
            CHECK(argand_json_field(json, 0, "k499999") != ARGAND_JSON_NONE && argand_json_field(json, 0, "k500000") == ARGAND_JSON_NONE);
            printf("json: %d members in %.2f s\n", MEMBERS, took);
            CHECK(took < (SANITIZED ? 100.0 : 10.0));
        } else {
            CHECK(result != ARGAND_RESULT_OK && json == NULL && !strcmp(error.message, "Duplicate object key"));
        }
        argand_json_destroy(json);
    }
    free(text);
}

/* 100,000 keys chosen to collide in a hash of keys (colliding_keys.h): read in under 5 s (50 s with the sanitizers),
 * as ordinary keys are; and a repeat among them is still found. */
static void colliding_members(void)
{
    enum { MEMBERS = 100000 };
    const ArgandJsonLimits limits = {.bytes = 64u << 20, .tokens = 1u << 21, .depth = 24};
    const size_t room = (size_t)MEMBERS * 17 + 64;
    char *text = malloc(room);
    CHECK(text != NULL);
    text[0] = '{';
    const size_t made = colliding_keys(text + 1, MEMBERS);
    CHECK(made == MEMBERS);
    size_t n = strlen(text);
    text[1] = ' ';       /* the first member's comma */
    for (int repeat = 0; repeat < 2; ++repeat) {
        size_t length = n;
        if (repeat) {
            /* The 50,000th key again, at the end. */
            const char *key = text + 1 + 17 * 49999 + 1;
            length += (size_t)snprintf(text + length, room - length, ",%.14s:1", key);
        }
        text[length] = '}';
        ArgandJson *json = NULL;
        ArgandJsonError error = {0};
        const double start = seconds_now();
        const ArgandResult result = argand_json_parse(NULL, (ArgandByteView){text, length + 1}, &limits, &json, &error);
        const double took = seconds_now() - start;
        if (!repeat) {
            CHECK(result == ARGAND_RESULT_OK && argand_json_token(json, 0)->count == MEMBERS);
            printf("json: %d colliding members in %.2f s\n", MEMBERS, took);
        } else CHECK(result != ARGAND_RESULT_OK && !strcmp(error.message, "Duplicate object key"));
        CHECK(took < (SANITIZED ? 50.0 : 5.0));
        argand_json_destroy(json);
    }
    free(text);
}

int main(void)
{
    many_members();
    colliding_members();
    ArgandJson *json = NULL;
    ArgandJsonError error;
    const char *doc = "{\"op\":\"set\",\"path\":\"/a\\u00e9\",\"list\":[1,2.5,{\"k\":null}],\"t\":true}";
    CHECK(parse(doc,&json,&error) == ARGAND_RESULT_OK);
    CHECK(argand_json_token(json,0)->type == ARGAND_JSON_OBJECT && argand_json_token(json,0)->count == 4);
    const uint32_t list = argand_json_field(json,0,"list");
    CHECK(list != ARGAND_JSON_NONE && argand_json_token(json,list)->count == 3);
    uint32_t item = argand_json_first(json,list);
    CHECK(argand_json_token(json,item)->number == 1);
    item = argand_json_after(json,list,item);
    CHECK(argand_json_token(json,item)->number == 2.5);
    item = argand_json_after(json,list,item);
    CHECK(argand_json_token(json,item)->type == ARGAND_JSON_OBJECT);
    CHECK(argand_json_after(json,list,item) == ARGAND_JSON_NONE);
    char text[16];
    size_t length;
    CHECK(argand_json_string(json,argand_json_field(json,0,"path"),text,sizeof text,&length) == ARGAND_RESULT_OK);
    CHECK(length == 4 && !strcmp(text,"/a\xc3\xa9"));
    CHECK(argand_json_string(json,argand_json_field(json,0,"path"),text,4,NULL) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    CHECK(argand_json_string_equal(json,argand_json_field(json,0,"op"),"set"));
    CHECK(argand_json_field(json,0,"missing") == ARGAND_JSON_NONE && argand_json_field(json,list,"op") == ARGAND_JSON_NONE);
    ArgandByteView span = argand_json_span(json,list);
    CHECK(span.count == 18 && !memcmp(span.data,"[1,2.5,{\"k\":null}]",18));
    argand_json_destroy(json);

    /* Deep equality ignores member order and escaping, but not type. */
    ArgandJson *a = NULL, *b = NULL;
    CHECK(parse("{\"x\":[1,\"\\u0041\"],\"y\":{\"z\":false}}",&a,NULL) == ARGAND_RESULT_OK);
    CHECK(parse("{\"y\":{\"z\":false},\"x\":[1.0,\"A\"]}",&b,NULL) == ARGAND_RESULT_OK);
    CHECK(argand_json_equal(a,0,b,0));
    argand_json_destroy(b);
    CHECK(parse("{\"y\":{\"z\":0},\"x\":[1,\"A\"]}",&b,NULL) == ARGAND_RESULT_OK);
    CHECK(!argand_json_equal(a,0,b,0));
    argand_json_destroy(a);
    argand_json_destroy(b);

    /* Hostile and malformed input. */
    reject("","Missing JSON value");
    reject("{\"a\":1,}","Invalid number");
    reject("{\"a\":1,\"a\":2}","Duplicate object key");
    reject("{\"a\":1,\"\\u0061\":2}","Duplicate object key");
    reject("{1:2}","Object key must be string");
    reject("{\"a\" 1}","Missing colon");
    reject("[1 2]","Missing comma");
    reject("[1,2","Unclosed container");
    reject("\"abc","Unclosed string");
    reject("\"\\ud800\"","Invalid Unicode or JSON escape");
    reject("\"\\udc00\"","Invalid Unicode or JSON escape");
    reject("\"\\ud800\\u0041\"","Invalid Unicode or JSON escape");
    reject("\"\xc0\xaf\"","Invalid Unicode or JSON escape");
    reject("\"\xed\xa0\x80\"","Invalid Unicode or JSON escape");
    reject("\"\xf4\x90\x80\x80\"","Invalid Unicode or JSON escape");
    reject("\"a\tb\"","Invalid Unicode or JSON escape");
    reject("\"\\x\"","Invalid Unicode or JSON escape");
    reject("01","Unexpected text after JSON value");
    reject("1.","Invalid decimal");
    reject("1e","Invalid exponent");
    reject("1e+","Invalid exponent");
    reject("-","Invalid number");
    reject("+1","Invalid number");
    reject(".5","Invalid number");
    reject("nul","Invalid literal");
    reject("truex","Unexpected text after JSON value");
    reject("[1] [2]","Unexpected text after JSON value");
    reject("1e400","Nonfinite number or numeric range");
    reject("-1e101","Nonfinite number or numeric range");
    reject("1.000000000000001e100","Nonfinite number or numeric range");
    reject("NaN","Invalid number");
    reject_bytes("[1]\0",4);
    reject_bytes("\"a\0b\"",5);
    /* Depth: 24 values deep pass, 25 fail. */
    char deep[64];
    memset(deep,'[',23); deep[23] = '1'; memset(deep + 24,']',23); deep[47] = 0;
    CHECK(parse(deep,&json,NULL) == ARGAND_RESULT_OK);
    argand_json_destroy(json);
    memset(deep,'[',24); deep[24] = '1'; memset(deep + 25,']',24); deep[49] = 0;
    reject(deep,"JSON depth/token capacity");
    /* Token and byte limits. */
    const ArgandJsonLimits tight = {.bytes=64,.tokens=4,.depth=0};
    CHECK(argand_json_parse(NULL,(ArgandByteView){"[1,2,3]",7},&tight,&json,NULL) == ARGAND_RESULT_OK);
    argand_json_destroy(json);
    CHECK(argand_json_parse(NULL,(ArgandByteView){"[1,2,3,4]",9},&tight,&json,&error) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(!strcmp(error.message,"JSON depth/token capacity") && error.offset == 7);
    CHECK(argand_json_parse(NULL,(ArgandByteView){"[1,2,3,4]",9},&(ArgandJsonLimits){.bytes=8,.tokens=0,.depth=0},&json,&error) == ARGAND_RESULT_OUT_OF_RANGE);
    /* The stock holds 65536 tokens: an array of one fewer passes, and one more is refused. */
    {
        const size_t items = 65536;
        char *many = malloc(items * 2 + 2);
        CHECK(many != NULL);
        for (size_t i = 0; i < items; ++i) { many[i * 2] = i ? ',' : '['; many[i * 2 + 1] = '1'; }
        many[items * 2] = ']';
        CHECK(argand_json_parse(NULL,(ArgandByteView){many,items * 2 + 1},NULL,&json,&error) == ARGAND_RESULT_INVALID_ARGUMENT);
        CHECK(!strcmp(error.message,"JSON depth/token capacity"));
        many[items * 2 - 2] = ']';
        CHECK(argand_json_parse(NULL,(ArgandByteView){many,items * 2 - 1},NULL,&json,NULL) == ARGAND_RESULT_OK);
        CHECK(argand_json_token(json,0)->count == items - 1);
        argand_json_destroy(json);
        free(many);
    }
    /* A large document of distinct keys stays linear enough and is accepted. */
    {
        const size_t keys = 4000;
        char *big = malloc(keys * 16 + 8);
        size_t at = 0;
        big[at++] = '{';
        for (size_t i = 0; i < keys; i++) at += (size_t)snprintf(big + at,keys * 16 + 8 - at,"%s\"k%zu\":%zu",i ? "," : "",i,i);
        big[at++] = '}';
        CHECK(argand_json_parse(NULL,(ArgandByteView){big,at},NULL,&json,NULL) == ARGAND_RESULT_OK);
        CHECK(argand_json_token(json,argand_json_field(json,0,"k3999"))->number == 3999);
        argand_json_destroy(json);
        free(big);
    }
    /* Error offsets point at the failing byte. */
    CHECK(parse("[1, tru]",&json,&error) != ARGAND_RESULT_OK && error.offset == 4);

    /* Exact decimal conversion. */
    decimal("0.1",0x3fb999999999999aull);
    decimal("2.2250738585072011e-308",0x000fffffffffffffull);
    decimal("2.2250738585072012e-308",0x0010000000000000ull);
    decimal("9007199254740993",0x4340000000000000ull);
    decimal("9007199254740995",0x4340000000000002ull);
    decimal("4.9406564584124654e-324",1);
    decimal("2.4703282292062327e-324",0);
    decimal("2.4703282292062328e-324",1);
    decimal("1e-400",0);
    decimal("-1e-400",0x8000000000000000ull);
    decimal("-0",0x8000000000000000ull);
    decimal("1e100",0x54b249ad2594c37dull);
    decimal("0.000000000000000000000000000000000000000000000000000000000000000001",0x323af5bf109550f2ull);
    {
        /* 9007199254740993 followed by 800 zeros and a final one rounds up (sticky). */
        char digits[1000] = "9007199254740993.";
        size_t n = strlen(digits);
        memset(digits + n,'0',800); digits[n + 800] = '1'; digits[n + 801] = 0;
        decimal(digits,0x4340000000000001ull);
        digits[n + 800] = '0';
        decimal(digits,0x4340000000000000ull);
    }
    format(0,"0");
    format(-0.0,"-0.0");
    format(1,"1");
    format(-42,"-42");
    format(0.5,"0.5");
    format(0.1,"0.1000000000000000055511151231257827021181583404541015625");
    format(1e21,"1000000000000000000000");
    {
        char tiny[1100];
        size_t n;
        CHECK(argand_json_number_format(5e-324,tiny,sizeof tiny,&n) == ARGAND_RESULT_OK && n == 1076 && strlen(tiny) == n);
        CHECK(!memcmp(tiny,"0.",2) && strspn(tiny + 2,"0") == 323 && !memcmp(tiny + 325,"4940656458",10));
        CHECK(!strcmp(tiny + n - 9,"447265625"));
    }
    CHECK(argand_json_number_format(1e101,text,sizeof text,NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_json_number_format(0.1,text,8,NULL) == ARGAND_RESULT_INSUFFICIENT_BUFFER);
    /* Every formatted finite value reads back to the same bits. */
    for (int i = 0; i < 20000; i++) {
        uint64_t bits = next();
        double v;
        memcpy(&v,&bits,sizeof v);
        if (!(v >= -1e100 && v <= 1e100)) continue;
        char out[1100];
        size_t n;
        CHECK(argand_json_number_format(v,out,sizeof out,&n) == ARGAND_RESULT_OK);
        double back;
        CHECK(argand_json_decimal((ArgandByteView){out,n},&back) == ARGAND_RESULT_OK && bits_of(back) == bits);
    }

    /* Writer: commas, escapes, nesting and sticky failure. */
    ArgandJsonWriter *w = NULL;
    CHECK(argand_json_writer_create(NULL,0,&w) == ARGAND_RESULT_OK);
    argand_json_write_begin(w,'{');
    argand_json_write_key(w,"a"); argand_json_write_number(w,0.5);
    argand_json_write_key(w,"b\"q"); argand_json_write_begin(w,'[');
    argand_json_write_integer(w,-3); argand_json_write_bool(w,true); argand_json_write_null(w);
    argand_json_write_text(w,"x\n\x01\xc3\xa9");
    argand_json_write_end(w);
    argand_json_write_key(w,"c"); argand_json_write_raw(w,(ArgandByteView){"{\"z\":1}",7});
    argand_json_write_end(w);
    CHECK(argand_json_writer_status(w) == ARGAND_RESULT_OK);
    const ArgandByteView view = argand_json_writer_view(w);
    const char *expected = "{\"a\":0.5,\"b\\\"q\":[-3,true,null,\"x\\n\\u0001\xc3\xa9\"],\"c\":{\"z\":1}}";
    CHECK(view.count == strlen(expected) && !memcmp(view.data,expected,view.count));
    CHECK(parse(view.data,&json,NULL) == ARGAND_RESULT_OK);
    argand_json_destroy(json);
    argand_json_writer_reset(w);
    CHECK(argand_json_write_string(w, (ArgandByteView){NULL, 0}) == ARGAND_RESULT_OK);
    CHECK(argand_json_writer_view(w).count == 2 && !memcmp(argand_json_writer_view(w).data, "\"\"", 2));
    argand_json_writer_reset(w);
    CHECK(argand_json_write_text(w,"\xff") == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_json_write_integer(w,1) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_json_writer_destroy(w);
    CHECK(argand_json_writer_create(NULL,8,&w) == ARGAND_RESULT_OK);
    CHECK(argand_json_write_text(w,"123456789") == ARGAND_RESULT_OUT_OF_RANGE);
    argand_json_writer_destroy(w);
    puts("json ok");
    return 0;
}
