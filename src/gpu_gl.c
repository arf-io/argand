/* The graphics processor through OpenGL, found while the program runs: OpenGL ES 3 and EGL, or on macOS the core profile
 * and CGL, which Apple draws with Metal. Neither needs a window or a display.
 *
 * The header that gives a source Shadertoy's names, the noise in its channels, the uniforms a shader declares itself and
 * the pass that gives variables their zero are shadyterm's (https://github.com/arf-io/shadyterm), by DLV, Apache-2.0,
 * written again in C. */
#include <argand/gpu.h>

#include "allocator.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include <dlfcn.h>
#define GPU_CGL 1
#endif
#elif defined(__unix__) && !defined(__EMSCRIPTEN__)
#include <dlfcn.h>
#define GPU_EGL 1
#endif

#if !defined(GPU_EGL) && !defined(GPU_CGL)

ArgandResult argand_gpu_open(const ArgandGpuOptions *options, ArgandGpu **out)
{
    (void)options;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
}
void argand_gpu_close(ArgandGpu *gpu) { (void)gpu; }
ArgandResult argand_gpu_info(const ArgandGpu *gpu, ArgandGpuInfo *out) { (void)gpu; (void)out; return ARGAND_RESULT_INVALID_ARGUMENT; }
ArgandShaderPainter argand_gpu_shader_painter(ArgandGpu *gpu) { (void)gpu; return (ArgandShaderPainter){0}; }

#else

/* ---- the two libraries ------------------------------------------------ */

typedef void *Handle;
typedef intptr_t Attribute;
typedef unsigned int Enum;
typedef void (*Function)(void);

enum {
    EGL_NONE = 0x3038, EGL_SURFACE_TYPE = 0x3033, EGL_PBUFFER_BIT = 1, EGL_RENDERABLE_TYPE = 0x3040, EGL_ES3_BIT = 0x40, EGL_ES_API = 0x30A0,
    EGL_CONTEXT_MAJOR = 0x3098, EGL_WIDTH = 0x3057, EGL_HEIGHT = 0x3056, EGL_DRAW = 0x3059, EGL_READ = 0x305A,
    EGL_PLATFORM_SURFACELESS = 0x31DD, EGL_PLATFORM_DEVICE = 0x313F,
    GL_RGBA = 0x1908, GL_RGBA8 = 0x8058, GL_UNSIGNED_BYTE = 0x1401, GL_TEXTURE_2D = 0x0DE1, GL_TEXTURE0 = 0x84C0, GL_FRAMEBUFFER = 0x8D40,
    GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_FRAMEBUFFER_COMPLETE = 0x8CD5, GL_VERTEX_SHADER = 0x8B31, GL_FRAGMENT_SHADER = 0x8B30,
    GL_COMPILE_STATUS = 0x8B81, GL_LINK_STATUS = 0x8B82, GL_ACTIVE_UNIFORMS = 0x8B86, GL_TRIANGLES = 4, GL_DITHER = 0x0BD0,
    GL_RENDERER = 0x1F01, GL_VERSION = 0x1F02, GL_TEXTURE_MIN_FILTER = 0x2801, GL_LINEAR_MIPMAP_LINEAR = 0x2703, GL_PACK_ALIGNMENT = 0x0D05,
    GL_FLOAT = 0x1406, GL_FLOAT_VEC2 = 0x8B50, GL_FLOAT_VEC3 = 0x8B51, GL_FLOAT_VEC4 = 0x8B52,
    GL_LINES = 1, GL_POINTS = 0, GL_ARRAY_BUFFER = 0x8892, GL_STATIC_DRAW = 0x88E4, GL_RENDERBUFFER = 0x8D41, GL_DEPTH_ATTACHMENT = 0x8D00,
    GL_DEPTH_COMPONENT24 = 0x81A6, GL_DEPTH_TEST = 0x0B71, GL_LEQUAL = 0x0203, GL_COLOR_BUFFER_BIT = 0x4000, GL_DEPTH_BUFFER_BIT = 0x0100,
    GL_INT = 0x1404, GL_INT_VEC2 = 0x8B53, GL_INT_VEC3 = 0x8B54, GL_INT_VEC4 = 0x8B55,
    GL_PROGRAM_POINT_SIZE = 0x8642,
    NOISE = 256
};

#ifdef GPU_CGL
enum { CGL_COLOR_SIZE = 8, CGL_ACCELERATED = 73, CGL_OFFLINE = 96, CGL_PROFILE = 99, CGL_CORE_4 = 0x4100 };
#define WINDOW_FUNCTIONS(F) \
    F(int, ChoosePixelFormat, (const int *, Handle *, int *)) F(int, DestroyPixelFormat, (Handle)) F(int, CreateContext, (Handle, Handle, Handle *)) \
    F(int, DestroyContext, (Handle)) F(int, SetCurrentContext, (Handle)) F(Handle, GetCurrentContext, (void))
#define WINDOW(name) cgl##name
#define GLSL "#version 410 core\n"     /* What GLSL ES 3.00 has, it has too. */
#else
#define WINDOW(name) egl##name
#define GLSL "#version 300 es\n"
#define WINDOW_FUNCTIONS(F) \
    F(Handle, GetDisplay, (Handle)) F(Handle, GetPlatformDisplay, (Enum, Handle, const Attribute *)) F(unsigned, Initialize, (Handle, int *, int *)) \
    F(unsigned, BindAPI, (Enum)) F(Enum, QueryAPI, (void)) F(unsigned, ChooseConfig, (Handle, const int *, Handle *, int, int *)) \
    F(Handle, CreateContext, (Handle, Handle, Handle, const int *)) F(unsigned, DestroyContext, (Handle, Handle)) \
    F(Handle, CreatePbufferSurface, (Handle, Handle, const int *)) F(unsigned, DestroySurface, (Handle, Handle)) \
    F(unsigned, MakeCurrent, (Handle, Handle, Handle, Handle)) F(Handle, GetCurrentContext, (void)) F(Handle, GetCurrentDisplay, (void)) \
    F(Handle, GetCurrentSurface, (int))
#endif
#define GL_FUNCTIONS(F) \
    F(const unsigned char *, GetString, (Enum)) F(Enum, GetError, (void)) F(void, Disable, (Enum)) F(void, Viewport, (int, int, int, int)) \
    F(void, PixelStorei, (Enum, int)) F(void, ReadPixels, (int, int, int, int, Enum, Enum, void *)) F(void, DrawArrays, (Enum, int, int)) \
    F(void, GenTextures, (int, unsigned *)) F(void, DeleteTextures, (int, const unsigned *)) F(void, BindTexture, (Enum, unsigned)) \
    F(void, ActiveTexture, (Enum)) F(void, TexImage2D, (Enum, int, int, int, int, int, Enum, Enum, const void *)) F(void, TexParameteri, (Enum, Enum, int)) \
    F(void, GenerateMipmap, (Enum)) F(void, GenFramebuffers, (int, unsigned *)) F(void, DeleteFramebuffers, (int, const unsigned *)) \
    F(void, BindFramebuffer, (Enum, unsigned)) F(void, FramebufferTexture2D, (Enum, Enum, Enum, unsigned, int)) F(Enum, CheckFramebufferStatus, (Enum)) \
    F(void, GenVertexArrays, (int, unsigned *)) F(void, DeleteVertexArrays, (int, const unsigned *)) F(void, BindVertexArray, (unsigned)) \
    F(unsigned, CreateShader, (Enum)) F(void, DeleteShader, (unsigned)) F(void, ShaderSource, (unsigned, int, const char *const *, const int *)) \
    F(void, CompileShader, (unsigned)) F(void, GetShaderiv, (unsigned, Enum, int *)) F(void, GetShaderInfoLog, (unsigned, int, int *, char *)) \
    F(unsigned, CreateProgram, (void)) F(void, DeleteProgram, (unsigned)) F(void, AttachShader, (unsigned, unsigned)) F(void, LinkProgram, (unsigned)) \
    F(void, UseProgram, (unsigned)) F(void, GetProgramiv, (unsigned, Enum, int *)) F(void, GetProgramInfoLog, (unsigned, int, int *, char *)) \
    F(void, GetActiveUniform, (unsigned, unsigned, int, int *, int *, Enum *, char *)) F(int, GetUniformLocation, (unsigned, const char *)) \
    F(void, Uniform1f, (int, float)) F(void, Uniform3f, (int, float, float, float)) F(void, Uniform1i, (int, int)) \
    F(void, Uniform1fv, (int, int, const float *)) F(void, Uniform2fv, (int, int, const float *)) F(void, Uniform3fv, (int, int, const float *)) \
    F(void, Uniform4fv, (int, int, const float *)) F(void, Uniform1iv, (int, int, const int *)) F(void, Uniform2iv, (int, int, const int *)) \
    F(void, Uniform3iv, (int, int, const int *)) F(void, Uniform4iv, (int, int, const int *)) \
    F(void, UniformMatrix4fv, (int, int, unsigned char, const float *)) F(void, Enable, (Enum)) F(void, DepthFunc, (Enum)) \
    F(void, ClearColor, (float, float, float, float)) F(void, Clear, (unsigned)) \
    F(void, GenBuffers, (int, unsigned *)) F(void, DeleteBuffers, (int, const unsigned *)) F(void, BindBuffer, (Enum, unsigned)) \
    F(void, BufferData, (Enum, intptr_t, const void *, Enum)) F(void, EnableVertexAttribArray, (unsigned)) \
    F(void, VertexAttribPointer, (unsigned, int, Enum, unsigned char, int, const void *)) \
    F(void, GenRenderbuffers, (int, unsigned *)) F(void, DeleteRenderbuffers, (int, const unsigned *)) F(void, BindRenderbuffer, (Enum, unsigned)) \
    F(void, RenderbufferStorage, (Enum, Enum, int, int)) F(void, FramebufferRenderbuffer, (Enum, Enum, Enum, unsigned))

struct ArgandGpu {
    ArgandAllocator allocator;
    ArgandGpuInfo info;
    void *window_library, *gl_library;  /* One library on macOS, the first. */
    Function (*find)(const char *);
#define MEMBER(type, name, arguments) type (*WINDOW(name)) arguments;
    WINDOW_FUNCTIONS(MEMBER)
#undef MEMBER
#define MEMBER(type, name, arguments) type (*gl##name) arguments;
    GL_FUNCTIONS(MEMBER)
#undef MEMBER
    Handle display, context, surface;
    unsigned array, framebuffer, texture, depth, noise;
    struct { unsigned name; int view, project, tint, point, light, ambient, lit; } models;     /* The program that draws them. */
    uint32_t columns, rows;             /* of the texture that is drawn to */
};
ARGAND_DECLARE_ALIGNMENT(ArgandGpu);

/* A pointer to a function, from one to an object: POSIX has them alike, and C does not let one be cast to the other. */
static bool function_at(const ArgandGpu *gpu, const char *name, void *out)
{
    Function function = gpu->find ? gpu->find(name) : NULL;
    if (!function) {
        void *address = dlsym(!strncmp(name, "egl", 3) || !gpu->gl_library ? gpu->window_library : gpu->gl_library, name);
        memcpy(&function, &address, sizeof function);
    }
    memcpy(out, &function, sizeof function);
    return function != NULL;
}

#ifdef GPU_CGL
/* Whose context was current, so that it is again when this one is done. */
typedef struct Before { Handle context; } Before;

static Before current(const ArgandGpu *gpu) { return (Before){gpu->cglGetCurrentContext()}; }

static bool enter(ArgandGpu *gpu, Before *before)
{
    *before = current(gpu);
    return !gpu->cglSetCurrentContext(gpu->context);
}

static void leave(ArgandGpu *gpu, const Before *before) { gpu->cglSetCurrentContext(before->context); }

/* The graphics processor, one that has no display of its own too, and then whatever draws. */
static bool open_any(ArgandGpu *gpu)
{
    static const int wanted[2][8] = {{CGL_PROFILE, CGL_CORE_4, CGL_COLOR_SIZE, 24, CGL_ACCELERATED, CGL_OFFLINE, 0},
                                     {CGL_PROFILE, CGL_CORE_4, CGL_COLOR_SIZE, 24, 0}};
    for (int i = 0; i < 2 && !gpu->context; ++i) {
        Handle format = NULL, context = NULL;
        int count = 0;
        if (gpu->cglChoosePixelFormat(wanted[i], &format, &count) || !format) continue;
        if (!gpu->cglCreateContext(format, NULL, &context) && context) {
            if (gpu->cglSetCurrentContext(context)) gpu->cglDestroyContext(context);
            else gpu->context = context;
        }
        gpu->cglDestroyPixelFormat(format);
    }
    return gpu->context != NULL;
}

static void close_window(ArgandGpu *gpu) { gpu->cglDestroyContext(gpu->context); }

static bool load_window(ArgandGpu *gpu)
{
    gpu->window_library = dlopen("/System/Library/Frameworks/OpenGL.framework/OpenGL", RTLD_NOW | RTLD_LOCAL);
    if (!gpu->window_library) return false;
    bool all = true;
#define FIND(type, name, arguments) all &= function_at(gpu, "CGL" #name, &gpu->cgl##name);
    WINDOW_FUNCTIONS(FIND)
#undef FIND
    return all;
}
#else
/* Whose context was current, so that it is again when this one is done. */
typedef struct Before { Handle display, context, draw, read; Enum api; } Before;

static Before current(const ArgandGpu *gpu)
{
    Before before = {.api = gpu->eglQueryAPI()};
    before.display = gpu->eglGetCurrentDisplay();
    before.draw = gpu->eglGetCurrentSurface(EGL_DRAW);
    before.read = gpu->eglGetCurrentSurface(EGL_READ);
    before.context = gpu->eglGetCurrentContext();
    return before;
}

static bool enter(ArgandGpu *gpu, Before *before)
{
    *before = current(gpu);
    return gpu->eglBindAPI(EGL_ES_API) && gpu->eglMakeCurrent(gpu->display, gpu->surface, gpu->surface, gpu->context);
}

static void leave(ArgandGpu *gpu, const Before *before)
{
    if (gpu->display) gpu->eglMakeCurrent(gpu->display, NULL, NULL, NULL);
    if (before->api) gpu->eglBindAPI(before->api);
    if (before->context) gpu->eglMakeCurrent(before->display, before->draw, before->read, before->context);
}

static bool open_on(ArgandGpu *gpu, Handle display)
{
    static const int wanted[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_ES3_BIT, EGL_NONE};
    static const int version[] = {EGL_CONTEXT_MAJOR, 3, EGL_NONE}, one[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    int major, minor, count = 0;
    Handle config;
    if (!display || !gpu->eglInitialize(display, &major, &minor) || !gpu->eglBindAPI(EGL_ES_API) ||
        !gpu->eglChooseConfig(display, wanted, &config, 1, &count) || count < 1) return false;
    const Handle context = gpu->eglCreateContext(display, config, NULL, version);
    if (!context) return false;
    Handle surface = NULL;
    if (!gpu->eglMakeCurrent(display, NULL, NULL, context)) {
        surface = gpu->eglCreatePbufferSurface(display, config, one);
        if (!surface || !gpu->eglMakeCurrent(display, surface, surface, context)) {
            if (surface) gpu->eglDestroySurface(display, surface);
            gpu->eglDestroyContext(display, context);
            return false;
        }
    }
    gpu->display = display;
    gpu->context = context;
    gpu->surface = surface;
    return true;
}

/* Without a display server first, then by device, which is how a driver that does not know the first is asked, then whatever
 * there is. */
static bool open_any(ArgandGpu *gpu)
{
    if (gpu->eglGetPlatformDisplay) {
        if (open_on(gpu, gpu->eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS, NULL, NULL))) return true;
        unsigned (*devices)(int, Handle *, int *) = NULL;
        Handle found[8];
        int count = 0;
        if (function_at(gpu, "eglQueryDevicesEXT", &devices) && devices(8, found, &count))
            for (int i = 0; i < count && i < 8; ++i)
                if (open_on(gpu, gpu->eglGetPlatformDisplay(EGL_PLATFORM_DEVICE, found[i], NULL))) return true;
    }
    return open_on(gpu, gpu->eglGetDisplay(NULL));
}

static void close_window(ArgandGpu *gpu)
{
    if (gpu->surface) gpu->eglDestroySurface(gpu->display, gpu->surface);
    gpu->eglDestroyContext(gpu->display, gpu->context);
}

static bool load_window(ArgandGpu *gpu)
{
    gpu->window_library = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!gpu->window_library) return false;
    gpu->gl_library = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
    void *address = dlsym(gpu->window_library, "eglGetProcAddress");
    memcpy(&gpu->find, &address, sizeof address);
    bool all = true;
#define FIND(type, name, arguments) all &= function_at(gpu, "egl" #name, &gpu->egl##name) || !strcmp(#name, "GetPlatformDisplay");
    WINDOW_FUNCTIONS(FIND)
#undef FIND
    return all;
}
#endif

static void say(char *out, size_t capacity, const unsigned char *words)
{
    snprintf(out, capacity, "%s", words ? (const char *)words : "unknown");
}

static bool prepare(ArgandGpu *gpu)
{
    say(gpu->info.renderer, sizeof gpu->info.renderer, gpu->glGetString(GL_RENDERER));
    say(gpu->info.version, sizeof gpu->info.version, gpu->glGetString(GL_VERSION));
    static const char *const processors[] = {"llvmpipe", "softpipe", "SwiftShader", "Software"};
    for (size_t i = 0; i < sizeof processors / sizeof *processors; ++i) gpu->info.software |= strstr(gpu->info.renderer, processors[i]) != NULL;
    gpu->glGenVertexArrays(1, &gpu->array);
    gpu->glGenFramebuffers(1, &gpu->framebuffer);
    gpu->glGenTextures(1, &gpu->texture);
    gpu->glGenRenderbuffers(1, &gpu->depth);
    gpu->glGenTextures(1, &gpu->noise);
    /* What Shadertoy's own pictures are not here for: noise, in all four channels. */
    const size_t bytes = NOISE * NOISE * 4;
    uint8_t *noise = argand_allocate(&gpu->allocator, bytes, 1);
    if (!noise) return false;
    uint32_t state = 0x9E3779B9u;
    for (size_t i = 0; i < bytes; ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        noise[i] = (uint8_t)(state >> 24);
    }
    gpu->glBindTexture(GL_TEXTURE_2D, gpu->noise);
    gpu->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, NOISE, NOISE, 0, GL_RGBA, GL_UNSIGNED_BYTE, noise);
    argand_release(&gpu->allocator, noise, bytes, 1);
    gpu->glGenerateMipmap(GL_TEXTURE_2D);
    gpu->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gpu->glDisable(GL_DITHER);
#ifdef GPU_CGL
    gpu->glEnable(GL_PROGRAM_POINT_SIZE);       /* OpenGL ES always takes a point's size from the shader. */
#endif
    gpu->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    return gpu->glGetError() == 0;
}

static bool load(ArgandGpu *gpu)
{
    bool all = load_window(gpu);
    if (!gpu->window_library) return false;
#define FIND(type, name, arguments) all &= function_at(gpu, "gl" #name, &gpu->gl##name);
    GL_FUNCTIONS(FIND)
#undef FIND
    return all;
}

ArgandResult argand_gpu_open(const ArgandGpuOptions *options, ArgandGpu **out)
{
    ArgandAllocator allocator;
    if (!out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = NULL;
    if (!argand_allocator_get(options ? options->allocator : NULL, &allocator)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandGpu *gpu = argand_allocate(&allocator, sizeof *gpu, ARGAND_ALIGNMENT(ArgandGpu));
    if (!gpu) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(gpu, 0, sizeof *gpu);
    gpu->allocator = allocator;
    bool ready = load(gpu);
    if (ready) {
        const Before before = current(gpu);
        ready = open_any(gpu);
        if (ready) ready = prepare(gpu) && !(gpu->info.software && options && options->hardware_only);
        leave(gpu, &before);
    }
    if (!ready) {
        argand_gpu_close(gpu);
        return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    }
    *out = gpu;
    return ARGAND_RESULT_OK;
}

void argand_gpu_close(ArgandGpu *gpu)
{
    if (!gpu) return;
    Before before;
    if (gpu->context) {
        if (enter(gpu, &before)) {
            gpu->glDeleteTextures(1, &gpu->noise);
            gpu->glDeleteTextures(1, &gpu->texture);
            gpu->glDeleteRenderbuffers(1, &gpu->depth);
            if (gpu->models.name) gpu->glDeleteProgram(gpu->models.name);
            gpu->glDeleteFramebuffers(1, &gpu->framebuffer);
            gpu->glDeleteVertexArrays(1, &gpu->array);
        }
        leave(gpu, &before);
        close_window(gpu);
        /* An EGL display is the process's, and others may use it: it is not terminated. The libraries stay loaded for the same
         * reason, and since a driver may have threads in them. */
    }
    argand_release(&gpu->allocator, gpu, sizeof *gpu, ARGAND_ALIGNMENT(ArgandGpu));
}

ArgandResult argand_gpu_info(const ArgandGpu *gpu, ArgandGpuInfo *out)
{
    if (!gpu || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = gpu->info;
    return ARGAND_RESULT_OK;
}

/* ---- variables that begin at zero -------------------------------------- */

/* WebGL gives a variable without a value zero, and many shaders count on it; OpenGL does not. A source is read word by
 * word and `= type(0)` is put after the names that have none, and into a function for its out parameters. Lines keep
 * their numbers. Arrays, structs and what a macro declares are left alone. */

typedef struct Word { size_t at, count; } Word;
typedef struct Text { const ArgandAllocator *allocator; char *bytes; size_t count, capacity; bool failed; } Text;

static void put(Text *text, const char *bytes, size_t count)
{
    if (text->failed) return;
    if (count > text->capacity - text->count) {
        size_t capacity = text->capacity ? text->capacity : 4096;
        while (capacity - text->count < count) capacity *= 2;
        char *room = argand_allocate(text->allocator, capacity, 1);
        if (!room) { text->failed = true; return; }
        if (text->count) memcpy(room, text->bytes, text->count);
        argand_release(text->allocator, text->bytes, text->capacity, 1);
        text->bytes = room;
        text->capacity = capacity;
    }
    memcpy(text->bytes + text->count, bytes, count);
    text->count += count;
}

static bool word_character(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

/* The next word at `at` that is no space, comment or directive; those are skipped. Count 0 at the end. */
static Word next(ArgandByteView source, size_t at)
{
    const char *s = source.data;
    for (;;) {
        while (at < source.count && (s[at] == ' ' || s[at] == '\t' || s[at] == '\r' || s[at] == '\n')) ++at;
        if (at >= source.count) return (Word){source.count, 0};
        if (s[at] == '/' && at + 1 < source.count && s[at + 1] == '/') {
            while (at < source.count && s[at] != '\n') ++at;
        } else if (s[at] == '/' && at + 1 < source.count && s[at + 1] == '*') {
            at += 2;
            while (at < source.count && !(s[at] == '/' && s[at - 1] == '*')) ++at;
            at += at < source.count;
        } else if (s[at] == '#') {
            while (at < source.count && !(s[at] == '\n' && s[at - 1] != '\\' && !(s[at - 1] == '\r' && s[at - 2] == '\\'))) ++at;
        } else {
            size_t end = at + 1;
            if (word_character(s[at])) while (end < source.count && word_character(s[end])) ++end;
            return (Word){at, end - at};
        }
    }
}

static bool is(ArgandByteView source, Word word, const char *text)
{
    return word.count == strlen(text) && !memcmp(source.data + word.at, text, word.count);
}
static Word after(ArgandByteView source, Word word) { return next(source, word.at + word.count); }
static bool is_word(ArgandByteView source, Word word) { return word.count && word_character(source.data[word.at]); }
static bool is_precision(ArgandByteView source, Word word) { return is(source, word, "highp") || is(source, word, "mediump") || is(source, word, "lowp"); }

static bool is_type(ArgandByteView source, Word word)
{
    static const char types[] = " float int uint bool vec2 vec3 vec4 ivec2 ivec3 ivec4 uvec2 uvec3 uvec4 bvec2 bvec3 bvec4 mat2 mat3 mat4 mat2x2 "
                                "mat2x3 mat2x4 mat3x2 mat3x3 mat3x4 mat4x2 mat4x3 mat4x4 ";
    char name[12] = " ";
    if (!word.count || word.count > 6) return false;
    memcpy(name + 1, source.data + word.at, word.count);
    name[word.count + 1] = ' ';
    return strstr(types, name) != NULL;
}

/* The source up to the end of `word`, and then `= type(0)`. */
static void zero(Text *out, ArgandByteView source, size_t *copied, Word word, Word type)
{
    put(out, source.data + *copied, word.at + word.count - *copied);
    *copied = word.at + word.count;
    put(out, "=", 1);
    put(out, source.data + type.at, type.count);
    put(out, "(0)", 3);
}

static void with_zeroes(Text *out, ArgandByteView source)
{
    enum { WAITING = 16 };
    Word names[WAITING], types[WAITING], before = {0, 0};
    size_t waiting = 0, copied = 0;
    bool begins = true, record = false;
    for (Word word = next(source, 0); word.count; before = word, word = after(source, word)) {
        if (is(source, word, "struct")) record = true;
        else if (is(source, word, "}")) record = false;
        else if (is(source, word, "out")) {
            Word type = after(source, word);
            if (is_precision(source, type)) type = after(source, type);
            const Word name = after(source, type);
            if (is_type(source, type) && is_word(source, name) && !is(source, after(source, name), "[") && waiting < WAITING) {
                names[waiting] = name;
                types[waiting++] = type;
            }
        } else if (is(source, word, ";")) waiting = 0;
        else if (is(source, word, "{") && waiting) {
            put(out, source.data + copied, word.at + 1 - copied);
            copied = word.at + 1;
            for (size_t i = 0; i < waiting; ++i) {
                put(out, source.data + names[i].at, names[i].count);
                put(out, "=", 1);
                put(out, source.data + types[i].at, types[i].count);
                put(out, "(0);", 4);
            }
            waiting = 0;
        } else if (begins && !record && is_type(source, word)) {
            /* Each name up to the semicolon: `float a, b = f(1, 2), c;` */
            for (Word name = after(source, word); is_word(source, name);) {
                Word end = after(source, name);
                if (is(source, end, ",") || is(source, end, ";")) zero(out, source, &copied, name, word);
                else if (is(source, end, "=") || is(source, end, "[")) {
                    int depth = 0;
                    for (; end.count && (depth > 0 || !(is(source, end, ",") || is(source, end, ";"))); end = after(source, end)) {
                        const char c = source.data[end.at];
                        if (c == '(' || c == '[' || c == '{') ++depth;
                        if (c == ')' || c == ']' || c == '}') --depth;
                    }
                } else break;       /* a function */
                if (!is(source, end, ",")) break;
                name = after(source, end);
            }
        }
        begins = is(source, word, ";") || is(source, word, "{") || is(source, word, "}") || (is(source, word, "(") && is(source, before, "for")) ||
                 (begins && is_precision(source, word));
    }
    put(out, source.data + copied, source.count - copied);
}

/* ---- programs --------------------------------------------------------- */

static const char vertex_source[] =
    GLSL
    "void main() {\n"
    "    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"     /* one triangle over all of it */
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char header[] =
    GLSL
    "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
    "uniform vec3 iResolution;\nuniform float iTime;\nuniform float iTimeDelta;\nuniform float iFrameRate;\nuniform int iFrame;\n"
    "uniform float iChannelTime[4];\nuniform vec3 iChannelResolution[4];\nuniform vec4 iMouse;\nuniform vec4 iDate;\nuniform float iSampleRate;\n"
    "uniform sampler2D iChannel0;\nuniform sampler2D iChannel1;\nuniform sampler2D iChannel2;\nuniform sampler2D iChannel3;\n"
    "uniform float argand_Scale;\nout vec4 argand_Color;\nfloat iSurface = 1.0;\n"
    "#line 1\n";
static const char footer[] =
    "\nvoid main() {\n"
    "    vec4 color = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "    mainImage(color, gl_FragCoord.xy / argand_Scale);\n"
    "    argand_Color = vec4(clamp(color.rgb, 0.0, 1.0), clamp(iSurface, 0.0, 1.0));\n"
    "}\n";

typedef struct Own { char name[72]; int location, length; Enum type; } Own;
typedef struct Program {
    unsigned name;
    int resolution, time, delta, rate, frame, channel_time, scale;
    size_t count, capacity;
    Own *own;                       /* The program's own uniforms, capacity of them, from the allocator. */
} Program;
ARGAND_DECLARE_ALIGNMENT(Program);
ARGAND_DECLARE_ALIGNMENT(Own);
ARGAND_DECLARE_ALIGNMENT(int);

static void forget_program(ArgandGpu *gpu, Program *program)
{
    if (program->own) argand_release(&gpu->allocator, program->own, program->capacity * sizeof *program->own, ARGAND_ALIGNMENT(Own));
    argand_release(&gpu->allocator, program, sizeof *program, ARGAND_ALIGNMENT(Program));
}

/* The driver's words, without the marks at the end. */
static void why_of(char *why, size_t capacity, const char *before, const char *log)
{
    if (!capacity) return;
    snprintf(why, capacity, "%s%s", before, log);
    size_t end = strlen(why);
    while (end && (why[end - 1] == '\n' || why[end - 1] == '\r' || why[end - 1] == ' ')) why[--end] = 0;
}

static unsigned stage(ArgandGpu *gpu, Enum kind, const char *const *parts, const int *counts, int count, char *why, size_t capacity)
{
    const unsigned shader = gpu->glCreateShader(kind);
    int made = 0;
    gpu->glShaderSource(shader, count, parts, counts);
    gpu->glCompileShader(shader);
    gpu->glGetShaderiv(shader, GL_COMPILE_STATUS, &made);
    if (made) return shader;
    char log[ARGAND_SHADER_WHY_BYTES] = {0};
    gpu->glGetShaderInfoLog(shader, sizeof log, NULL, log);
    why_of(why, capacity, "", log);
    gpu->glDeleteShader(shader);
    return 0;
}

/* A program of two stages, which are let go; either may be 0, and then there is none. */
static ArgandResult join(ArgandGpu *gpu, unsigned vertex, unsigned fragment, unsigned *name, char *why, size_t capacity)
{
    int linked = 0;
    if (vertex && fragment) {
        *name = gpu->glCreateProgram();
        gpu->glAttachShader(*name, vertex);
        gpu->glAttachShader(*name, fragment);
        gpu->glLinkProgram(*name);
        gpu->glGetProgramiv(*name, GL_LINK_STATUS, &linked);
        if (!linked) {
            char log[ARGAND_SHADER_WHY_BYTES] = {0};
            gpu->glGetProgramInfoLog(*name, sizeof log, NULL, log);
            why_of(why, capacity, "It does not link: ", log);
            gpu->glDeleteProgram(*name);
            *name = 0;
        }
    }
    if (vertex) gpu->glDeleteShader(vertex);
    if (fragment) gpu->glDeleteShader(fragment);
    return linked ? ARGAND_RESULT_OK : ARGAND_RESULT_INVALID_ARGUMENT;
}

static ArgandResult build(ArgandGpu *gpu, ArgandByteView source, Program *program, char *why, size_t capacity)
{
    Text text = {.allocator = &gpu->allocator};
    with_zeroes(&text, source);
    if (text.failed) {
        argand_release(&gpu->allocator, text.bytes, text.capacity, 1);
        return ARGAND_RESULT_ALLOCATION_FAILED;
    }
    const char *const vertex_part = vertex_source, *const parts[3] = {header, text.bytes, footer};
    const int vertex_count = sizeof vertex_source - 1, counts[3] = {sizeof header - 1, (int)text.count, sizeof footer - 1};
    const unsigned vertex = stage(gpu, GL_VERTEX_SHADER, &vertex_part, &vertex_count, 1, why, capacity);
    const unsigned fragment = vertex ? stage(gpu, GL_FRAGMENT_SHADER, parts, counts, 3, why, capacity) : 0;
    argand_release(&gpu->allocator, text.bytes, text.capacity, 1);
    return join(gpu, vertex, fragment, &program->name, why, capacity);
}

static int components(Enum type)
{
    switch (type) {
    case GL_FLOAT: case GL_INT: return 1;
    case GL_FLOAT_VEC2: case GL_INT_VEC2: return 2;
    case GL_FLOAT_VEC3: case GL_INT_VEC3: return 3;
    case GL_FLOAT_VEC4: case GL_INT_VEC4: return 4;
    default: return 0;
    }
}

/* What this file gives its value in each picture, or once. */
static bool given(const char *name)
{
    static const char names[] = " iResolution iTime iTimeDelta iFrameRate iFrame iChannelTime iChannelResolution iSampleRate argand_Scale ";
    char word[80];
    snprintf(word, sizeof word, " %s ", name);
    return strstr(names, word) != NULL;
}

static ArgandResult compile(void *context, ArgandByteView source, void **out, char *why, size_t capacity)
{
    ArgandGpu *gpu = context;
    Before before;
    if (!gpu) return ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    Program *program = argand_allocate(&gpu->allocator, sizeof *program, ARGAND_ALIGNMENT(Program));
    if (!program) return ARGAND_RESULT_ALLOCATION_FAILED;
    memset(program, 0, sizeof *program);
    ArgandResult result = enter(gpu, &before) ? build(gpu, source, program, why, capacity) : ARGAND_RESULT_UNSUPPORTED_CAPABILITY;
    if (result == ARGAND_RESULT_OK) {
        const unsigned name = program->name;
#define AT(field, word) program->field = gpu->glGetUniformLocation(name, word);
        AT(resolution, "iResolution") AT(time, "iTime") AT(delta, "iTimeDelta") AT(rate, "iFrameRate") AT(frame, "iFrame") AT(scale, "argand_Scale")
        AT(channel_time, "iChannelTime")
#undef AT
        gpu->glUseProgram(name);
        for (int i = 0; i < 4; ++i) {
            char channel[12];
            snprintf(channel, sizeof channel, "iChannel%d", i);
            gpu->glUniform1i(gpu->glGetUniformLocation(name, channel), i);
        }
        static const float sizes[12] = {NOISE, NOISE, 1, NOISE, NOISE, 1, NOISE, NOISE, 1, NOISE, NOISE, 1};
        gpu->glUniform3fv(gpu->glGetUniformLocation(name, "iChannelResolution"), 4, sizes);
        gpu->glUniform1f(gpu->glGetUniformLocation(name, "iSampleRate"), 44100);
        int count = 0;
        gpu->glGetProgramiv(name, GL_ACTIVE_UNIFORMS, &count);
        if (count > 0) {
            program->own = argand_allocate(&gpu->allocator, (size_t)count * sizeof *program->own, ARGAND_ALIGNMENT(Own));
            if (program->own) program->capacity = (size_t)count; else result = ARGAND_RESULT_ALLOCATION_FAILED;
        }
        for (int i = 0; i < count && program->count < program->capacity; ++i) {
            Own own = {0};
            gpu->glGetActiveUniform(name, (unsigned)i, sizeof own.name, NULL, &own.length, &own.type, own.name);
            own.location = gpu->glGetUniformLocation(name, own.name);
            char *array = strstr(own.name, "[0]");
            if (array && !array[3]) *array = 0;
            if (own.location >= 0 && components(own.type) && !given(own.name)) program->own[program->count++] = own;
        }
        if (gpu->glGetError() && result == ARGAND_RESULT_OK) result = ARGAND_RESULT_TRANSPORT_FAILED;
        if (result != ARGAND_RESULT_OK) gpu->glDeleteProgram(name);
    }
    leave(gpu, &before);
    if (result != ARGAND_RESULT_OK) {
        forget_program(gpu, program);
        return result;
    }
    *out = program;
    return ARGAND_RESULT_OK;
}

static void release(void *context, void *address)
{
    ArgandGpu *gpu = context;
    Program *program = address;
    Before before;
    if (!gpu || !program) return;
    if (enter(gpu, &before)) gpu->glDeleteProgram(program->name);
    leave(gpu, &before);
    forget_program(gpu, program);
}

static void set_own(ArgandGpu *gpu, const Own *own, const ArgandShaderValue *value)
{
    const int each = components(own->type);
    int count = (int)(value->count / (size_t)each);
    if (count > own->length) count = own->length;
    if (!count) return;
    if (own->type == GL_INT || own->type == GL_INT_VEC2 || own->type == GL_INT_VEC3 || own->type == GL_INT_VEC4) {
        /* Rounded into whole numbers: on the stack up to the stock limit, from the allocator past it. */
        int local[ARGAND_SHADER_COMPONENT_LIMIT], *whole = local;
        const size_t numbers = (size_t)count * (size_t)each;
        if (numbers > ARGAND_SHADER_COMPONENT_LIMIT && !(whole = argand_allocate(&gpu->allocator, numbers * sizeof *whole, ARGAND_ALIGNMENT(int)))) return;
        for (size_t i = 0; i < numbers; ++i) {
            const float v = value->values[i];
            whole[i] = v >= 2147483520.f ? 2147483520 : v <= -2147483520.f ? -2147483520 : (int)(v < 0 ? v - .5f : v + .5f);
        }
        void (*const set[4])(int, int, const int *) = {gpu->glUniform1iv, gpu->glUniform2iv, gpu->glUniform3iv, gpu->glUniform4iv};
        set[each - 1](own->location, count, whole);
        if (whole != local) argand_release(&gpu->allocator, whole, numbers * sizeof *whole, ARGAND_ALIGNMENT(int));
    } else {
        void (*const set[4])(int, int, const float *) = {gpu->glUniform1fv, gpu->glUniform2fv, gpu->glUniform3fv, gpu->glUniform4fv};
        set[each - 1](own->location, count, value->values);
    }
}

/* The texture that is drawn to, at least so large. */
static bool target(ArgandGpu *gpu, uint32_t columns, uint32_t rows)
{
    gpu->glBindFramebuffer(GL_FRAMEBUFFER, gpu->framebuffer);
    if (columns <= gpu->columns && rows <= gpu->rows) return true;
    if (columns < gpu->columns) columns = gpu->columns;
    if (rows < gpu->rows) rows = gpu->rows;
    gpu->glActiveTexture(GL_TEXTURE0 + 4);
    gpu->glBindTexture(GL_TEXTURE_2D, gpu->texture);
    gpu->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (int)columns, (int)rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    gpu->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gpu->texture, 0);
    gpu->glBindRenderbuffer(GL_RENDERBUFFER, gpu->depth);
    gpu->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, (int)columns, (int)rows);
    gpu->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, gpu->depth);
    if (gpu->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    gpu->columns = columns;
    gpu->rows = rows;
    return true;
}

/* OpenGL reads the lowest row first. */
static void turn_over(ArgandRgba *pixels, size_t columns, size_t rows)
{
    ArgandRgba held[256];
    for (size_t y = 0; y < rows / 2; ++y) {
        ArgandRgba *upper = pixels + y * columns, *lower = pixels + (rows - 1 - y) * columns;
        for (size_t x = 0; x < columns;) {
            const size_t n = columns - x < 256 ? columns - x : 256;
            memcpy(held, upper + x, n * sizeof *held);
            memcpy(upper + x, lower + x, n * sizeof *held);
            memcpy(lower + x, held, n * sizeof *held);
            x += n;
        }
    }
}

static ArgandResult draw(void *context, void *address, const ArgandShaderFrame *frame, ArgandRgba *pixels)
{
    ArgandGpu *gpu = context;
    const Program *program = address;
    Before before;
    if (!gpu || !program || !frame || !pixels || !frame->columns || !frame->rows || !frame->scale) return ARGAND_RESULT_INVALID_ARGUMENT;
    bool drawn = enter(gpu, &before) && target(gpu, frame->columns, frame->rows);
    if (drawn) {
        const float time = (float)frame->time, channels[4] = {time, time, time, time};
        gpu->glDisable(GL_DEPTH_TEST);
        gpu->glUseProgram(program->name);
        gpu->glBindVertexArray(gpu->array);
        for (unsigned i = 0; i < 4; ++i) {
            gpu->glActiveTexture(GL_TEXTURE0 + i);
            gpu->glBindTexture(GL_TEXTURE_2D, gpu->noise);
        }
        gpu->glUniform3f(program->resolution, (float)(frame->columns / frame->scale), (float)(frame->rows / frame->scale), 1);
        gpu->glUniform1f(program->scale, (float)frame->scale);
        gpu->glUniform1f(program->time, time);
        gpu->glUniform1f(program->delta, (float)frame->delta);
        gpu->glUniform1f(program->rate, frame->delta > 0 ? (float)(1 / frame->delta) : 60);
        gpu->glUniform1i(program->frame, (int)(frame->frame & 0x7fffffff));
        gpu->glUniform1fv(program->channel_time, 4, channels);
        for (size_t i = 0; i < frame->value_count; ++i)
            for (size_t k = 0; k < program->count; ++k)
                if (strlen(program->own[k].name) == frame->values[i].name.count &&
                    !memcmp(program->own[k].name, frame->values[i].name.data, frame->values[i].name.count)) set_own(gpu, &program->own[k], &frame->values[i]);
        gpu->glViewport(0, 0, (int)frame->columns, (int)frame->rows);
        gpu->glDrawArrays(GL_TRIANGLES, 0, 3);
        gpu->glReadPixels(0, 0, (int)frame->columns, (int)frame->rows, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        drawn = !gpu->glGetError();
    }
    leave(gpu, &before);
    if (!drawn) return ARGAND_RESULT_TRANSPORT_FAILED;
    turn_over(pixels, frame->columns, frame->rows);
    return ARGAND_RESULT_OK;
}

/* ---- models ------------------------------------------------------------ */

/* The shaders are those of gallery/web/painter.mjs. A model is drawn upside down, since the lowest row is read first. Light is
 * added up in linear light. */
static const char model_vertex_source[] =
    GLSL
    "precision highp float;\n"
    "layout(location = 0) in vec3 position;\n"
    "layout(location = 1) in vec3 normal;\n"
    "layout(location = 2) in vec4 color;\n"
    "uniform mat4 view, project;\n"
    "uniform vec3 tint;\n"
    "uniform float point;\n"
    "out vec3 eye, facing, surface;\n"
    "vec3 linear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)); }\n"
    "void main() {\n"
    "    vec4 at = view * vec4(position, 1.0);\n"
    "    eye = at.xyz;\n"
    "    facing = mat3(view) * normal;\n"
    "    surface = linear(color.rgb) * linear(tint);\n"
    "    gl_Position = project * at;\n"
    "    gl_Position.y = -gl_Position.y;\n"
    "    gl_PointSize = point;\n"
    "}\n";
static const char model_fragment_source[] =
    GLSL
    "precision highp float;\n"
    "in vec3 eye, facing, surface;\n"
    "uniform vec3 light;\n"
    "uniform float ambient;\n"
    "uniform bool lit;\n"
    "out vec4 color;\n"
    "vec3 encoded(vec3 c) { return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }\n"
    "void main() {\n"
    "    float level = 1.0;\n"
    "    if (lit) {\n"
    "        vec3 side = -cross(dFdx(eye), dFdy(eye)), n = normalize(facing);\n"
    "        if (dot(n, side) < 0.0) n = -n;\n"
    "        level = ambient + (1.0 - ambient) * max(dot(n, light), 0.0);\n"
    "    }\n"
    "    color = vec4(encoded(clamp(surface * level, 0.0, 1.0)), 1.0);\n"
    "}\n";

typedef struct Model { unsigned array, buffer; Enum kind; int count; } Model;
ARGAND_DECLARE_ALIGNMENT(Model);

static bool models_ready(ArgandGpu *gpu)
{
    if (gpu->models.name) return true;
    const char *const vertex_part = model_vertex_source, *const fragment_part = model_fragment_source;
    const int vertex_count = sizeof model_vertex_source - 1, fragment_count = sizeof model_fragment_source - 1;
    const unsigned vertex = stage(gpu, GL_VERTEX_SHADER, &vertex_part, &vertex_count, 1, NULL, 0);
    const unsigned fragment = stage(gpu, GL_FRAGMENT_SHADER, &fragment_part, &fragment_count, 1, NULL, 0);
    if (join(gpu, vertex, fragment, &gpu->models.name, NULL, 0) != ARGAND_RESULT_OK) return false;
#define AT(word) gpu->models.word = gpu->glGetUniformLocation(gpu->models.name, #word);
    AT(view) AT(project) AT(tint) AT(point) AT(light) AT(ambient) AT(lit)
#undef AT
    return true;
}

static void forget_model(ArgandGpu *gpu, const Model *model)
{
    gpu->glDeleteVertexArrays(1, &model->array);
    gpu->glDeleteBuffers(1, &model->buffer);
}

static ArgandResult load_model(void *context, ArgandPaintedKind kind, const ArgandPaintedVertex *vertices, size_t count, void **out)
{
    ArgandGpu *gpu = context;
    Before before;
    if (!gpu || !out || (count && !vertices) || kind < ARGAND_PAINTED_TRIANGLES || kind > ARGAND_PAINTED_POINTS) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (count > INT32_MAX / sizeof *vertices) return ARGAND_RESULT_OUT_OF_RANGE;
    Model *model = argand_allocate(&gpu->allocator, sizeof *model, ARGAND_ALIGNMENT(Model));
    if (!model) return ARGAND_RESULT_ALLOCATION_FAILED;
    *model = (Model){.array = 0, .buffer = 0, .kind = kind == ARGAND_PAINTED_TRIANGLES ? GL_TRIANGLES : kind == ARGAND_PAINTED_LINES ? GL_LINES : GL_POINTS, .count = (int)count};
    bool taken = enter(gpu, &before) && models_ready(gpu);
    if (taken) {
        gpu->glGenVertexArrays(1, &model->array);
        gpu->glGenBuffers(1, &model->buffer);
        gpu->glBindVertexArray(model->array);
        gpu->glBindBuffer(GL_ARRAY_BUFFER, model->buffer);
        gpu->glBufferData(GL_ARRAY_BUFFER, (intptr_t)(count * sizeof *vertices), vertices, GL_STATIC_DRAW);
        const int each = sizeof *vertices;
        gpu->glVertexAttribPointer(0, 3, GL_FLOAT, 0, each, (const void *)offsetof(ArgandPaintedVertex, position));
        gpu->glVertexAttribPointer(1, 3, GL_FLOAT, 0, each, (const void *)offsetof(ArgandPaintedVertex, normal));
        gpu->glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, each, (const void *)offsetof(ArgandPaintedVertex, color));
        for (unsigned i = 0; i < 3; ++i) gpu->glEnableVertexAttribArray(i);
        taken = !gpu->glGetError();
        if (!taken) forget_model(gpu, model);
    }
    leave(gpu, &before);
    if (!taken) {
        argand_release(&gpu->allocator, model, sizeof *model, ARGAND_ALIGNMENT(Model));
        return ARGAND_RESULT_TRANSPORT_FAILED;
    }
    *out = model;
    return ARGAND_RESULT_OK;
}

static ArgandResult draw_model(void *context, void *address, const ArgandPaintedView *view, ArgandRgba *pixels)
{
    ArgandGpu *gpu = context;
    const Model *model = address;
    Before before;
    if (!gpu || !model || !view || !pixels || !view->columns || !view->rows || view->columns > 16384 || view->rows > 16384 || view->point > 256)
        return ARGAND_RESULT_INVALID_ARGUMENT;
    bool drawn = enter(gpu, &before) && target(gpu, view->columns, view->rows);
    if (drawn) {
        const ArgandRgba ground = view->background, tint = view->tint;
        const float *light = view->light;
        gpu->glEnable(GL_DEPTH_TEST);
        gpu->glDepthFunc(GL_LEQUAL);
        gpu->glViewport(0, 0, (int)view->columns, (int)view->rows);
        gpu->glClearColor(ground.red / 255.f, ground.green / 255.f, ground.blue / 255.f, ground.alpha / 255.f);
        gpu->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        gpu->glUseProgram(gpu->models.name);
        gpu->glBindVertexArray(model->array);
        gpu->glUniformMatrix4fv(gpu->models.view, 1, 0, view->view);
        gpu->glUniformMatrix4fv(gpu->models.project, 1, 0, view->project);
        gpu->glUniform3f(gpu->models.tint, tint.red / 255.f, tint.green / 255.f, tint.blue / 255.f);
        gpu->glUniform3f(gpu->models.light, light[0], light[1], light[2]);
        gpu->glUniform1f(gpu->models.ambient, view->ambient);
        gpu->glUniform1i(gpu->models.lit, model->kind == GL_TRIANGLES && (light[0] != 0 || light[1] != 0 || light[2] != 0));
        gpu->glUniform1f(gpu->models.point, (float)(view->point ? view->point : 1));
        gpu->glDrawArrays(model->kind, 0, model->count);
        gpu->glReadPixels(0, 0, (int)view->columns, (int)view->rows, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        drawn = !gpu->glGetError();
    }
    leave(gpu, &before);
    return drawn ? ARGAND_RESULT_OK : ARGAND_RESULT_TRANSPORT_FAILED;
}

static void release_model(void *context, void *address)
{
    ArgandGpu *gpu = context;
    Model *model = address;
    Before before;
    if (!gpu || !model) return;
    if (enter(gpu, &before)) forget_model(gpu, model);
    leave(gpu, &before);
    argand_release(&gpu->allocator, model, sizeof *model, ARGAND_ALIGNMENT(Model));
}

ArgandShaderPainter argand_gpu_shader_painter(ArgandGpu *gpu)
{
    return gpu ? (ArgandShaderPainter){.context = gpu, .compile = compile, .draw = draw, .release = release,
                                       .load_model = load_model, .draw_model = draw_model, .release_model = release_model} : (ArgandShaderPainter){0};
}
#endif
