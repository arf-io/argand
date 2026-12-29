#ifndef ARGAND_GPU_H
#define ARGAND_GPU_H

#include <argand/shader.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The graphics processor, without a window: what it draws is read back and
 * shown in cells, so it serves a terminal as well as a window. It is
 * OpenGL, found while the program runs: OpenGL ES 3 through EGL, or on macOS
 * the OpenGL 4.1 that the system has. A program that has this library runs
 * where there is neither. Linked as Argand::gpu.
 *
 * One thread uses it. Every call makes its own context current and puts
 * back the one that was, so it lives beside a toolkit that draws with
 * OpenGL too. */
typedef struct ArgandGpu ArgandGpu;

typedef struct ArgandGpuOptions {
    bool hardware_only;             /* Refuse one that draws with the processor, as Mesa's llvmpipe does. */
    const ArgandAllocator *allocator;
} ArgandGpuOptions;

typedef struct ArgandGpuInfo {
    char renderer[128], version[128];   /* What the driver calls itself. */
    bool software;                      /* It draws with the processor. */
} ArgandGpuInfo;

/* UNSUPPORTED_CAPABILITY where there is none to open. */
ArgandResult argand_gpu_open(const ArgandGpuOptions *options, ArgandGpu **out);
/* Close what it made first: every shader drawn with it. */
void argand_gpu_close(ArgandGpu *gpu);
ArgandResult argand_gpu_info(const ArgandGpu *gpu, ArgandGpuInfo *out);

/* For ArgandShaderOptions. Its context is the gpu. */
ArgandShaderPainter argand_gpu_shader_painter(ArgandGpu *gpu);

#ifdef __cplusplus
}
#endif
#endif
