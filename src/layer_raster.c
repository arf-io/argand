#include <argand/layer_raster.h>

#include "glyphs_internal.h"
#include "allocator.h"
#include "canvas_internal.h"
#include "layer_raster_internal.h"
#include "component_internal.h"
#include "surface_internal.h"

#include <limits.h>
#include <math.h>
#include <string.h>

/* Each product rounds on its own: coverage at a sample center must not
 * depend on whether a compiler fuses multiply-adds. */
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

enum { MAX_LAYERS = 64 };

typedef struct Fragment {
    int32_t depth;
    uint32_t rgb, owner;
    uint16_t alpha;
    uint8_t role, priority, sampling;
} Fragment;

struct ArgandLayerRaster {
    ArgandAllocator allocator;
    ArgandCellSize cells, samples;
    uint32_t layers, kept;
    double depth_scale;
    uint32_t merge;
    ArgandGlyphStyle sampling;
    ArgandGlyphStyle glyphs;
    size_t count;
    uint32_t *background;
    uint8_t *counts;
    Fragment *fragments;
};

const ArgandAllocator *argand_layer_raster_allocator_(const ArgandLayerRaster *raster) { return &raster->allocator; }

ARGAND_DECLARE_ALIGNMENT(ArgandLayerRaster);
ARGAND_DECLARE_ALIGNMENT(Fragment);
ARGAND_DECLARE_ALIGNMENT(uint32_t);

static const unsigned dots[8] = {1,8,2,16,4,32,64,128};

static uint32_t pack(ArgandRgba c) { return (uint32_t)c.red<<16 | (uint32_t)c.green<<8 | c.blue; }
static ArgandRgba unpack(uint32_t v) { return (ArgandRgba){(uint8_t)(v>>16),(uint8_t)(v>>8),(uint8_t)v,255}; }
static double clamp(double v, double l, double h) { return v < l ? l : v > h ? h : v; }

static uint32_t mix(uint32_t a, uint32_t b, double t)
{
    t = clamp(t,0,1);
    uint32_t out = 0;
    for (int k = 0; k < 3; ++k) {
        const int shift = k*8;
        const double x = (a>>shift)&255, y = (b>>shift)&255;
        out |= (uint32_t)(x+(y-x)*t+.5)<<shift;
    }
    return out;
}

static bool valid_mode(ArgandGlyphStyle mode)
{
    return argand_sampling_valid(mode);
}

void argand_layer_raster_destroy(ArgandLayerRaster *raster)
{
    if (!raster) return;
    const ArgandAllocator allocator = raster->allocator;
    argand_release(&allocator,raster->fragments,raster->count*raster->layers*sizeof(Fragment),ARGAND_ALIGNMENT(Fragment));
    argand_release(&allocator,raster->counts,raster->count,1);
    argand_release(&allocator,raster->background,raster->count*sizeof(uint32_t),ARGAND_ALIGNMENT(uint32_t));
    argand_release(&allocator,raster,sizeof(*raster),ARGAND_ALIGNMENT(ArgandLayerRaster));
}

ArgandResult argand_layer_raster_create(const ArgandAllocator *allocator, const ArgandLayerRasterOptions *options,
                                        ArgandLayerRaster **out)
{
    ArgandAllocator resolved;
    if (!out || !options || !argand_allocator_get(allocator,&resolved) || !valid_mode(options->sampling) || !argand_glyphs_whole(options->glyphs) ||
        !(options->depth_scale >= 0) || !isfinite(options->depth_scale))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t layers = options->layers ? options->layers : 6;
    const uint32_t kept = options->kept_layers ? options->kept_layers : 3;
    if (layers > MAX_LAYERS || kept > layers) return ARGAND_RESULT_OUT_OF_RANGE;
    if (options->cells.columns > (uint32_t)INT32_MAX/2 || options->cells.rows > (uint32_t)INT32_MAX/4)
        return ARGAND_RESULT_OUT_OF_RANGE;
    const ArgandCellSize samples = {options->cells.columns*2,options->cells.rows*4};
    if (samples.columns && samples.rows > SIZE_MAX/samples.columns/layers/sizeof(Fragment))
        return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t count = (size_t)samples.columns*samples.rows;
    ArgandLayerRaster *r = argand_allocate(&resolved,sizeof(*r),ARGAND_ALIGNMENT(ArgandLayerRaster));
    if (!r) return ARGAND_RESULT_ALLOCATION_FAILED;
    *r = (ArgandLayerRaster){.allocator=resolved,.cells=options->cells,.samples=samples,.layers=layers,.kept=kept,
                             .depth_scale=options->depth_scale ? options->depth_scale : 1024,
                             .merge=options->merge_depth ? options->merge_depth : 2,
                             .sampling=options->sampling,.glyphs=options->glyphs,.count=count};
    if (count) {
        r->background = argand_allocate(&resolved,count*sizeof(uint32_t),ARGAND_ALIGNMENT(uint32_t));
        r->counts = argand_allocate(&resolved,count,1);
        r->fragments = argand_allocate(&resolved,count*layers*sizeof(Fragment),ARGAND_ALIGNMENT(Fragment));
        if (!r->background || !r->counts || !r->fragments) {
            argand_layer_raster_destroy(r);
            return ARGAND_RESULT_ALLOCATION_FAILED;
        }
        memset(r->background,0,count*sizeof(uint32_t));
        memset(r->counts,0,count);
    }
    *out = r;
    return ARGAND_RESULT_OK;
}

ArgandCellSize argand_layer_raster_samples(const ArgandLayerRaster *raster)
{
    return raster ? raster->samples : (ArgandCellSize){0,0};
}

ArgandResult argand_layer_raster_clear(ArgandLayerRaster *raster, ArgandRgba background)
{
    if (!raster) return ARGAND_RESULT_INVALID_ARGUMENT;
    const uint32_t v = pack(background);
    for (size_t i = 0; i < raster->count; ++i) raster->background[i] = v;
    if (raster->count) memset(raster->counts,0,raster->count);
    return ARGAND_RESULT_OK;
}

static bool inside(const ArgandLayerRaster *r, int64_t x, int64_t y)
{
    return x >= 0 && y >= 0 && x < (int64_t)r->samples.columns && y < (int64_t)r->samples.rows;
}

ArgandResult argand_layer_raster_background(ArgandLayerRaster *raster, ArgandCellPoint sample, ArgandRgba color)
{
    if (!raster) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!inside(raster,sample.x,sample.y)) return ARGAND_RESULT_OUT_OF_RANGE;
    raster->background[(size_t)sample.y*raster->samples.columns+(size_t)sample.x] = pack(color);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layer_raster_background_at(const ArgandLayerRaster *raster, ArgandCellPoint sample, ArgandRgba *out)
{
    if (!raster || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!inside(raster,sample.x,sample.y)) return ARGAND_RESULT_OUT_OF_RANGE;
    *out = unpack(raster->background[(size_t)sample.y*raster->samples.columns+(size_t)sample.x]);
    return ARGAND_RESULT_OK;
}

static bool valid_tag(ArgandLayerTag tag)
{
    return valid_mode(tag.sampling) && (tag.role == ARGAND_LAYER_FILL || tag.role == ARGAND_LAYER_DETAIL ||
                                        tag.role == ARGAND_LAYER_BLADE);
}

static void place(ArgandLayerRaster *r, int64_t x, int64_t y, double depth, uint32_t rgb, double alpha, ArgandLayerTag tag)
{
    if (!inside(r,x,y) || !(alpha > 0)) return;
    const size_t index = (size_t)y*r->samples.columns+(size_t)x;
    Fragment *list = r->fragments+index*r->layers;
    const int count = r->counts[index];
    const Fragment f = {(int32_t)(clamp(depth,0,100000)*r->depth_scale),rgb,tag.owner,
                        (uint16_t)(clamp(alpha,0,1)*65535+.5),(uint8_t)tag.role,tag.priority,(uint8_t)tag.sampling};
    for (int k = 0; k < count; ++k) {
        Fragment *old = &list[k];
        if (f.owner && old->owner == f.owner && old->role == f.role && old->sampling == f.sampling &&
            old->rgb == f.rgb && fabs((double)old->depth-f.depth) <= r->merge) {
            if (f.alpha > old->alpha) old->alpha = f.alpha;
            return;
        }
    }
    if (!f.alpha) return;
    int at = 0;
    while (at < count && list[at].depth <= f.depth) ++at;
    if (at >= (int)r->layers) return;
    if (count < (int)r->layers) r->counts[index]++;
    for (int k = count < (int)r->layers ? count : (int)r->layers-1; k > at; --k) list[k] = list[k-1];
    list[at] = f;
}

ArgandResult argand_layer_raster_fragment(ArgandLayerRaster *raster, const ArgandLayerFragment *fragment)
{
    if (!raster || !fragment || !valid_tag(fragment->tag) || isnan(fragment->depth) || isnan(fragment->alpha))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    place(raster,fragment->sample.x,fragment->sample.y,fragment->depth,pack(fragment->color),fragment->alpha,fragment->tag);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layer_raster_nearest(const ArgandLayerRaster *raster, ArgandCellPoint sample, bool *found, double *depth,
                                         ArgandLayerTag *tag)
{
    if (!raster || !found || !depth) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (!inside(raster,sample.x,sample.y)) return ARGAND_RESULT_OUT_OF_RANGE;
    const size_t index = (size_t)sample.y*raster->samples.columns+(size_t)sample.x;
    *found = raster->counts[index] > 0;
    if (!*found) return ARGAND_RESULT_OK;
    const Fragment *f = raster->fragments+index*raster->layers;
    *depth = f->depth/raster->depth_scale;
    if (tag) *tag = (ArgandLayerTag){.owner=f->owner,.role=(ArgandLayerRole)f->role,.priority=f->priority,.sampling=(ArgandGlyphStyle)f->sampling};
    return ARGAND_RESULT_OK;
}

static ArgandVec3 sub(ArgandVec3 a, ArgandVec3 b) { return (ArgandVec3){a.x-b.x,a.y-b.y,a.z-b.z}; }
static double dot(ArgandVec3 a, ArgandVec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }

static bool valid_view(const ArgandLayerCamera *v)
{
    return v && isfinite(v->focal) && isfinite(v->scale) && isfinite(v->near_plane) && isfinite(v->far_plane) &&
        isfinite(v->center.x) && isfinite(v->center.y) && isfinite(v->position.x) && isfinite(v->position.y) &&
        isfinite(v->position.z);
}

static bool valid_ink(ArgandLayerInk ink)
{
    return valid_tag(ink.tag) && !isnan(ink.alpha);
}

static bool project(const ArgandLayerCamera *v, ArgandVec3 p, double *x, double *y, double *z)
{
    const ArgandVec3 d = sub(p,v->position);
    *z = dot(d,v->forward);
    if (*z < v->near_plane || *z > v->far_plane) return false;
    const double f = v->orthographic ? v->scale : v->focal / *z;
    *x = v->center.x+dot(d,v->right)*f;
    *y = v->center.y-dot(d,v->up)*f;
    return true;
}

static void projected(ArgandLayerRaster *r, const ArgandLayerCamera *v, ArgandVec3 a, ArgandVec3 b, ArgandVec3 c, uint32_t rgb,
                      double alpha, ArgandLayerTag tag)
{
    double x[3], y[3], z[3];
    if (!project(v,a,&x[0],&y[0],&z[0]) || !project(v,b,&x[1],&y[1],&z[1]) || !project(v,c,&x[2],&y[2],&z[2]))
        return;
    const double area = (x[1]-x[0])*(y[2]-y[0])-(y[1]-y[0])*(x[2]-x[0]);
    if (fabs(area) < 1e-9) return;
    double minx = x[0], maxx = x[0], miny = y[0], maxy = y[0];
    for (int k = 1; k < 3; ++k) {
        if (x[k] < minx) minx = x[k];
        if (x[k] > maxx) maxx = x[k];
        if (y[k] < miny) miny = y[k];
        if (y[k] > maxy) maxy = y[k];
    }
    const double w = (double)r->samples.columns-1, h = (double)r->samples.rows-1;
    if (w < 0 || h < 0) return;
    const int64_t x0 = (int64_t)clamp(floor(minx),0,w), x1 = (int64_t)clamp(maxx+1,0,w);
    const int64_t y0 = (int64_t)clamp(floor(miny),0,h), y1 = (int64_t)clamp(maxy+1,0,h);
    for (int64_t yy = y0; yy <= y1; ++yy)
        for (int64_t xx = x0; xx <= x1; ++xx) {
            const double px = (double)xx+.5, py = (double)yy+.5;
            const double u = ((x[1]-px)*(y[2]-py)-(y[1]-py)*(x[2]-px))/area;
            const double t = ((x[2]-px)*(y[0]-py)-(y[2]-py)*(x[0]-px))/area;
            const double s = 1-u-t;
            if (u >= 0 && t >= 0 && s >= 0) {
                const double depth = v->orthographic ? u*z[0]+t*z[1]+s*z[2] : 1/(u/z[0]+t/z[1]+s/z[2]);
                place(r,xx,yy,depth,rgb,alpha,tag);
            }
        }
}

ArgandResult argand_layer_raster_triangle(ArgandLayerRaster *raster, const ArgandLayerCamera *view,
                                          const ArgandVec3 points[3], ArgandLayerInk ink)
{
    if (!raster || !points || !valid_view(view) || !valid_ink(ink)) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandVec3 in[8] = {points[0],points[1],points[2]}, out[8];
    int n = 3;
    for (int plane = 0; plane < 2; ++plane) {
        int count = 0;
        const double bound = plane ? view->far_plane : view->near_plane+1e-7;
        for (int i = 0; i < n; ++i) {
            const ArgandVec3 a = in[i], b = in[(i+1)%n];
            const double da = dot(sub(a,view->position),view->forward)-bound;
            const double db = dot(sub(b,view->position),view->forward)-bound;
            const bool ai = plane ? da <= 0 : da >= 0, bi = plane ? db <= 0 : db >= 0;
            if (ai) out[count++] = a;
            if (ai != bi) {
                const double t = da/(da-db);
                out[count++] = (ArgandVec3){a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t};
            }
        }
        n = count;
        if (n < 3) return ARGAND_RESULT_OK;
        memcpy(in,out,(size_t)n*sizeof(ArgandVec3));
    }
    const uint32_t rgb = pack(ink.color);
    for (int i = 1; i < n-1; ++i) projected(raster,view,in[0],in[i],in[i+1],rgb,ink.alpha,ink.tag);
    return ARGAND_RESULT_OK;
}

static bool clip_segment(double *x0, double *y0, double *x1, double *y1, double w, double h,
                         double *start, double *end)
{
    const double dx = *x1-*x0, dy = *y1-*y0;
    double t0 = 0, t1 = 1;
    const double p[4] = {-dx,dx,-dy,dy}, q[4] = {*x0,w-1-*x0,*y0,h-1-*y0};
    for (int i = 0; i < 4; ++i) {
        if (fabs(p[i]) < 1e-12) {
            if (q[i] < 0) return false;
        } else {
            const double ratio = q[i]/p[i];
            if (p[i] < 0) {
                if (ratio > t1) return false;
                if (ratio > t0) t0 = ratio;
            } else {
                if (ratio < t0) return false;
                if (ratio < t1) t1 = ratio;
            }
        }
    }
    const double x = *x0, y = *y0;
    *x0 = x+dx*t0;
    *y0 = y+dy*t0;
    *x1 = x+dx*t1;
    *y1 = y+dy*t1;
    *start = t0;
    *end = t1;
    return true;
}

ArgandResult argand_layer_raster_line(ArgandLayerRaster *raster, const ArgandLayerCamera *view,
                                      ArgandVec3 a, ArgandVec3 b, ArgandLayerInk ink)
{
    if (!raster || !valid_view(view) || !valid_ink(ink)) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandLayerCamera *p = view;
    double da = dot(sub(a,p->position),p->forward), db = dot(sub(b,p->position),p->forward);
    if ((da < p->near_plane && db < p->near_plane) || (da > p->far_plane && db > p->far_plane)) return ARGAND_RESULT_OK;
    const ArgandVec3 d = sub(b,a);
    if (da < p->near_plane) {
        const double t = (p->near_plane-da)/(db-da);
        a = (ArgandVec3){a.x+d.x*t,a.y+d.y*t,a.z+d.z*t};
        da = p->near_plane;
    } else if (db < p->near_plane) {
        const double t = (p->near_plane-da)/(db-da);
        b = (ArgandVec3){a.x+d.x*t,a.y+d.y*t,a.z+d.z*t};
        db = p->near_plane;
    }
    if (da > p->far_plane) {
        const ArgandVec3 e = sub(b,a);
        const double t = (p->far_plane-da)/(db-da);
        a = (ArgandVec3){a.x+e.x*t,a.y+e.y*t,a.z+e.z*t};
    } else if (db > p->far_plane) {
        const ArgandVec3 e = sub(b,a);
        const double t = (p->far_plane-da)/(db-da);
        b = (ArgandVec3){a.x+e.x*t,a.y+e.y*t,a.z+e.z*t};
    }
    double x0, y0, z0, x1, y1, z1, start, end;
    if (!project(p,a,&x0,&y0,&z0) || !project(p,b,&x1,&y1,&z1)) return ARGAND_RESULT_OK;
    if (!clip_segment(&x0,&y0,&x1,&y1,raster->samples.columns,raster->samples.rows,&start,&end)) return ARGAND_RESULT_OK;
    const double dx = x1-x0, dy = y1-y0;
    const int steps = (int)(fabs(dx) > fabs(dy) ? fabs(dx) : fabs(dy))+1;
    const uint32_t rgb = pack(ink.color);
    for (int i = 0; i <= steps; ++i) {
        const double t = i/(double)steps;
        const double u = start+(end-start)*t;
        const double depth = p->orthographic ? z0+(z1-z0)*u : 1/((1-u)/z0+u/z1);
        place(raster,(int64_t)(int)(x0+dx*t+.5),(int64_t)(int)(y0+dy*t+.5),depth,rgb,ink.alpha,ink.tag);
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layer_raster_point(ArgandLayerRaster *raster, const ArgandLayerCamera *view,
                                       ArgandVec3 point, double size, ArgandLayerInk ink)
{
    if (!raster || !valid_view(view) || !valid_ink(ink) || !isfinite(size)) return ARGAND_RESULT_INVALID_ARGUMENT;
    double x, y, z;
    if (!project(view,point,&x,&y,&z)) return ARGAND_RESULT_OK;
    const double radius = clamp(size*(view->orthographic ? view->scale : view->focal/z),.45,12);
    const int r = (int)radius+1;
    const uint32_t rgb = pack(ink.color);
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r; dx <= r; ++dx) {
            const double d = sqrt((double)(dx*dx+dy*dy));
            if (d <= radius+.5)
                place(raster,(int64_t)(int)x+dx,(int64_t)(int)y+dy,z,rgb,ink.alpha*clamp(radius+.5-d,0,1),ink.tag);
        }
    return ARGAND_RESULT_OK;
}

static uint32_t average(const uint32_t *values, unsigned mask)
{
    unsigned r = 0, g = 0, b = 0, n = 0;
    for (int i = 0; i < 8; ++i)
        if (mask & dots[i]) {
            const uint32_t v = values[i];
            r += (v>>16)&255; g += (v>>8)&255; b += v&255; ++n;
        }
    if (!n) return 0;
    return ((r+n/2)/n)<<16 | ((g+n/2)/n)<<8 | (b+n/2)/n;
}

static void encode(uint32_t codepoint, ArgandSampledCell *out)
{
    if (codepoint < 0x80) {
        out->glyph[0] = (char)codepoint;
        out->glyph_size = 1;
    } else {
        out->glyph[0] = (char)(0xe0 | codepoint>>12);
        out->glyph[1] = (char)(0x80 | ((codepoint>>6)&63));
        out->glyph[2] = (char)(0x80 | (codepoint&63));
        out->glyph_size = 3;
    }
    out->glyph[out->glyph_size] = 0;
}

static void resolve_samples(ArgandSampledCell *out, const uint32_t *pixels, const uint32_t *background,
                            unsigned coverage, int sampling)
{
    const uint32_t glyphs = argand_sampling_glyphs((ArgandGlyphStyle)sampling);
    if (glyphs) {
        ArgandRgba colors[8];
        for (int i = 0; i < 8; ++i) colors[i] = unpack(pixels[i]);
        if (argand_cell_fit(colors,(ArgandCellSize){2,4},glyphs,out) == ARGAND_RESULT_OK) return;
    }
    uint32_t glyph = 32, fg = 0xcdd9d1, bg = average(pixels,255);
    if (sampling == ARGAND_GLYPHS_HALF_BLOCK) {
        glyph = 0x2580; fg = average(pixels,27); bg = average(pixels,228);
    } else if ((sampling == ARGAND_GLYPHS_BRAILLE || sampling == ARGAND_GLYPHS_HYBRID) && coverage) {
        glyph = 0x2800+(coverage&255); fg = average(pixels,coverage&255); bg = average(background,255);
    } else if (sampling == ARGAND_GLYPHS_BRAILLE || sampling == ARGAND_GLYPHS_HYBRID) {
        double lum[8], mean = 0, variance = 0;
        unsigned mask = 0;
        for (int i = 0; i < 8; ++i) {
            lum[i] = ((pixels[i]>>16)&255)*.3+((pixels[i]>>8)&255)*.59+(pixels[i]&255)*.11;
            mean += lum[i]/8;
        }
        for (int i = 0; i < 8; ++i) {
            variance += fabs(lum[i]-mean);
            if (lum[i] > mean+1) mask |= dots[i];
        }
        if (variance > 12 && mask && mask != 255) {
            glyph = 0x2800+mask; fg = average(pixels,mask); bg = average(pixels,255^mask);
        } else if (sampling == ARGAND_GLYPHS_HYBRID) {
            glyph = 0x2580; fg = average(pixels,27); bg = average(pixels,228);
        }
    }
    encode(glyph,out);
    out->style = (ArgandCellStyle){.foreground=unpack(fg),.background=unpack(bg)};
}

static void resolve(const ArgandLayerRaster *r, ArgandGlyphStyle glyphs, uint32_t x, uint32_t y, ArgandSampledCell *out)
{
    const Fragment *lists[8];
    int counts[8];
    for (int k = 0; k < 8; ++k) {
        const size_t index = (size_t)(y*4+(uint32_t)k/2)*r->samples.columns+x*2+(uint32_t)k%2;
        lists[k] = r->fragments+index*r->layers;
        counts[k] = r->counts[index];
        bool blade = false;
        for (int j = 0; j < counts[k]; ++j)
            if (lists[k][j].role == ARGAND_LAYER_BLADE && lists[k][j].sampling == ARGAND_GLYPHS_BRAILLE) blade = true;
        if (!blade && counts[k] > (int)r->kept) counts[k] = (int)r->kept;
    }
    uint32_t owner = 0;
    int32_t nearest = INT32_MAX;
    int chosen = -1, sampling = (int)r->sampling, best = -1;
    /* The highest priority with any visible owned fragment decides; within
     * it the nearest fragment, then the smaller owner. */
    for (int k = 0; k < 8; ++k) {
        double transmission = 1;
        for (int j = 0; j < counts[k]; ++j) {
            const Fragment *f = &lists[k][j];
            if (f->alpha && transmission > 1e-9 && f->owner && f->priority > best) best = f->priority;
            transmission *= 1-f->alpha/65535.0;
        }
    }
    if (best >= 0)
        for (int k = 0; k < 8; ++k) {
            double transmission = 1;
            for (int j = 0; j < counts[k]; ++j) {
                const Fragment *f = &lists[k][j];
                if (f->alpha && transmission > 1e-9 && f->priority == best && f->owner &&
                    (f->depth < nearest || (f->depth == nearest && f->owner < owner))) {
                    owner = f->owner; nearest = f->depth; sampling = f->sampling; chosen = f->role;
                }
                transmission *= 1-f->alpha/65535.0;
            }
        }
    sampling = (int)argand_glyph_style_or(glyphs,(ArgandGlyphStyle)sampling);
    bool blade = false, outline = false;
    if (sampling == ARGAND_GLYPHS_BRAILLE && owner)
        for (int k = 0; k < 8; ++k) {
            double transmission = 1;
            for (int j = 0; j < counts[k]; ++j) {
                const Fragment *f = &lists[k][j];
                if (f->owner == owner && f->role == ARGAND_LAYER_BLADE) blade = true;
                if (f->owner == owner && f->role == ARGAND_LAYER_DETAIL && f->alpha && transmission > 1e-9) outline = true;
                transmission *= 1-f->alpha/65535.0;
            }
        }
    if (blade && outline) chosen = ARGAND_LAYER_DETAIL;
    uint32_t pixels[8], base[8];
    unsigned coverage = 0;
    for (int k = 0; k < 8; ++k) {
        const size_t index = (size_t)(y*4+(uint32_t)k/2)*r->samples.columns+x*2+(uint32_t)k%2;
        pixels[k] = base[k] = r->background[index];
        for (int j = counts[k]-1; j >= 0; --j) {
            const Fragment *f = &lists[k][j];
            pixels[k] = mix(pixels[k],f->rgb,f->alpha/65535.0);
            if (f->owner != owner || (!blade && f->role != chosen)) base[k] = mix(base[k],f->rgb,f->alpha/65535.0);
        }
        double transmission = 1;
        for (int j = 0; j < counts[k]; ++j) {
            const Fragment *f = &lists[k][j];
            if (f->owner == owner && f->role == chosen && f->alpha && transmission > 1e-9) coverage |= dots[k];
            transmission *= 1-f->alpha/65535.0;
        }
        if (!(coverage & dots[k]) && !blade) base[k] = pixels[k];
    }
    resolve_samples(out,pixels,base,coverage,sampling);
    out->owner = owner;
}

static ArgandResult custom(const ArgandLayerRaster *r, ArgandGlyphStyle glyphs, uint32_t x, uint32_t y, ArgandLayerResolve rule, void *user,
                           ArgandSampledCell *out)
{
    ArgandLayerFragment storage[8*MAX_LAYERS];
    ArgandLayerResolveCell view;
    memset(&view,0,sizeof(view));
    view.cell = (ArgandCellPoint){(int32_t)x,(int32_t)y};
    view.sampling = argand_glyph_style_or(glyphs,r->sampling);
    for (int k = 0; k < 8; ++k) {
        const size_t index = (size_t)(y*4+(uint32_t)k/2)*r->samples.columns+x*2+(uint32_t)k%2;
        const Fragment *list = r->fragments+index*r->layers;
        int count = r->counts[index];
        bool blade = false;
        for (int j = 0; j < count; ++j)
            if (list[j].role == ARGAND_LAYER_BLADE && list[j].sampling == ARGAND_GLYPHS_BRAILLE) blade = true;
        if (!blade && count > (int)r->kept) count = (int)r->kept;
        ArgandLayerFragment *mine = storage+k*MAX_LAYERS;
        for (int j = 0; j < count; ++j)
            mine[j] = (ArgandLayerFragment){.sample={(int32_t)(x*2+(uint32_t)k%2),(int32_t)(y*4+(uint32_t)k/2)},
                                            .depth=list[j].depth/r->depth_scale,.color=unpack(list[j].rgb),.alpha=list[j].alpha/65535.0,
                                            .tag={.owner=list[j].owner,.role=(ArgandLayerRole)list[j].role,.priority=list[j].priority,
                                         .sampling=(ArgandGlyphStyle)list[j].sampling}};
        view.samples[k] = (ArgandLayerSampleView){.background=unpack(r->background[index]),.fragments=mine,.count=(size_t)count};
    }
    ArgandSampledCell cell = {0};
    if (rule(user,&view,&cell) != ARGAND_RESULT_OK || cell.glyph_size > 4 || !cell.glyph_size)
        return ARGAND_RESULT_CALLBACK_FAILED;
    *out = cell;
    return ARGAND_RESULT_OK;
}

static ArgandResult resolve_with(const ArgandLayerRaster *r, ArgandGlyphStyle glyphs, uint32_t x, uint32_t y, ArgandLayerResolve rule,
                                 void *user, ArgandSampledCell *out)
{
    if (rule) return custom(r,glyphs,x,y,rule,user,out);
    resolve(r,glyphs,x,y,out);
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layer_raster_cell_with(const ArgandLayerRaster *raster, ArgandCellPoint cell, ArgandLayerResolve rule, void *user,
                                           ArgandSampledCell *out)
{
    if (!raster || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (cell.x < 0 || cell.y < 0 || (uint32_t)cell.x >= raster->cells.columns || (uint32_t)cell.y >= raster->cells.rows)
        return ARGAND_RESULT_OUT_OF_RANGE;
    return resolve_with(raster,raster->glyphs,(uint32_t)cell.x,(uint32_t)cell.y,rule,user,out);
}

ArgandResult argand_layer_raster_cell(const ArgandLayerRaster *raster, ArgandCellPoint cell, ArgandSampledCell *out)
{
    return argand_layer_raster_cell_with(raster,cell,NULL,NULL,out);
}

ArgandResult argand_layer_raster_frame(const ArgandLayerRaster *raster, const ArgandAllocator *allocator, ArgandFrame **out)
{
    return argand_layer_raster_frame_with(raster,NULL,NULL,allocator,out);
}

ArgandResult argand_layer_raster_frame_with(const ArgandLayerRaster *raster, ArgandLayerResolve rule, void *user,
                                            const ArgandAllocator *allocator, ArgandFrame **out)
{
    if (!raster || !out) return ARGAND_RESULT_INVALID_ARGUMENT;
    ArgandFrame *frame = NULL;
    ArgandResult result = argand_frame_create(allocator,raster->cells,&frame);
    if (result != ARGAND_RESULT_OK) return result;
    for (uint32_t y = 0; y < raster->cells.rows && result == ARGAND_RESULT_OK; ++y)
        for (uint32_t x = 0; x < raster->cells.columns && result == ARGAND_RESULT_OK; ++x) {
            ArgandSampledCell cell = {0};
            result = resolve_with(raster,raster->glyphs,x,y,rule,user,&cell);
            if (result == ARGAND_RESULT_OK)
                result = argand_frame_write_sampled_cell(frame,(ArgandCellPoint){(int32_t)x,(int32_t)y},&cell);
        }
    if (result != ARGAND_RESULT_OK) {
        argand_frame_destroy(frame);
        return result;
    }
    *out = frame;
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layer_raster_paint(const ArgandLayerRaster *raster, ArgandPaintContext *paint, ArgandCellPoint origin,
                                       ArgandLayerResolve rule, void *user)
{
    if (!raster || !paint) return ARGAND_RESULT_INVALID_ARGUMENT;
    const ArgandGlyphStyle glyphs = raster->glyphs ? raster->glyphs : argand_paint_glyph_style(paint);
    const ArgandCellRect clip = argand_paint_clip(paint);
    const int64_t left = origin.x > clip.origin.x ? origin.x : clip.origin.x;
    const int64_t top = origin.y > clip.origin.y ? origin.y : clip.origin.y;
    const int64_t right_raster = (int64_t)origin.x+raster->cells.columns;
    const int64_t bottom_raster = (int64_t)origin.y+raster->cells.rows;
    const int64_t right_clip = (int64_t)clip.origin.x+clip.size.columns, bottom_clip = (int64_t)clip.origin.y+clip.size.rows;
    const int64_t right = right_raster < right_clip ? right_raster : right_clip;
    const int64_t bottom = bottom_raster < bottom_clip ? bottom_raster : bottom_clip;
    for (int64_t y = top; left < right && y < bottom; ++y)
        for (int64_t x = left; x < right; ++x) {
            ArgandSampledCell cell;
            ArgandResult status = resolve_with(raster,glyphs,(uint32_t)(x-origin.x),(uint32_t)(y-origin.y),rule,user,&cell);
            if (status != ARGAND_RESULT_OK) return status;
            status = argand_surface_write_glyph(paint->surface,(ArgandCellPoint){(int32_t)x,(int32_t)y},
                                                (ArgandByteView){cell.glyph,cell.glyph_size},1,cell.style,paint->owner,true);
            if (status != ARGAND_RESULT_OK) return status;
        }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_layer_camera_project(const ArgandLayerCamera *view, ArgandVec3 point, bool *visible, ArgandPoint *sample, double *depth)
{
    if (!view || !visible || !sample || !depth) return ARGAND_RESULT_INVALID_ARGUMENT;
    double x, y, z;
    *visible = project(view,point,&x,&y,&z);
    if (*visible) {
        *sample = (ArgandPoint){x,y};
        *depth = z;
    }
    return ARGAND_RESULT_OK;
}
