#include "spatial_projection_internal.h"
#include "spatial_mesh_internal.h"

#include <float.h>
#include <string.h>

typedef struct ObjLine { const char *at, *end; } ObjLine;
typedef struct ObjCounts {
    size_t positions, textures, normals, vertices, faces;
    size_t corners;                /* The most corners of any one face. */
    bool colored, bytes;           /* bytes: some color channel exceeds one, so the file counts to 255. */
} ObjCounts;
/* Why a file was refused, and the line that says it, for the scene's message. */
typedef struct ObjProblem { const char *line; const char *reason; } ObjProblem;
typedef struct ObjModel {
    ObjProblem *problem;
    ArgandSpatialMesh *mesh;
    ArgandVec3 *positions;
    ArgandPoint *textures;
    ArgandRgba *colors;            /* Per position, when any vertex carries a color. */
    ObjCounts used;
    bool strict, bytes;
    size_t most;                   /* bytes in a number or an index: max_number_bytes */
    ArgandPoint *flat;             /* Room to cut the largest face: its corners flattened, */
    unsigned *order;               /* and their order as ears are cut. */
} ObjModel;

ARGAND_DECLARE_ALIGNMENT(ArgandVec3);
ARGAND_DECLARE_ALIGNMENT(ArgandPoint);
ARGAND_DECLARE_ALIGNMENT(ArgandRgba);
ARGAND_DECLARE_ALIGNMENT(unsigned);

static bool space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r';
}

/* The end of a line: "\n", "\r\n" or, from old Mac programs, "\r" alone. How many bytes it takes, or 0. */
static size_t line_end(const char *at, const char *end)
{
    if (at == end) return 0;
    if (*at == '\n') return 1;
    if (*at != '\r') return 0;
    return at+1 < end && at[1] == '\n' ? 2 : 1;
}

/* A backslash before the end of a line carries the statement on to the next one: how many bytes that takes, or 0. */
static size_t carried_on(const char *at, const char *end)
{
    if (at == end || *at != '\\') return 0;
    const size_t ending = line_end(at+1,end);
    return ending ? ending+1 : 0;
}

static ArgandByteView word(ObjLine *line)
{
    while (line->at < line->end) {
        const size_t carried = carried_on(line->at,line->end);
        if (!carried && !space(*line->at)) break;
        line->at += carried ? carried : 1;
    }
    const char *start = line->at;
    while (line->at < line->end && !space(*line->at) && *line->at != '#' && !carried_on(line->at,line->end)) ++line->at;
    return (ArgandByteView){start, (size_t)(line->at-start)};
}

static ObjLine next_line(ObjLine *input)
{
    const char *start = input->at;
    bool comment = false;          /* A comment ends with its line, whatever it ends in. */
    size_t ending = 0;
    while (input->at < input->end && !(ending = line_end(input->at,input->end))) {
        comment = comment || *input->at == '#';
        const size_t carried = comment ? 0 : carried_on(input->at,input->end);
        input->at += carried ? carried : 1;
    }
    const ObjLine line = {start,input->at};
    input->at += ending;
    return line;
}

static bool token(ArgandByteView actual, const char *name)
{
    return actual.count == strlen(name) && !memcmp(actual.data,name,actual.count);
}

/* Statements that say nothing about the faces: names and groups, materials and textures, how a renderer should
 * treat the object, and the loose points and edges exporters write beside them. A curve or a surface is none of
 * these: a file that has one would be drawn without it, so it is refused. */
static bool passed_over(ArgandByteView name)
{
    static const char *const names[] = {"o","g","s","usemtl","mtllib","p","l","mg","bevel","c_interp","d_interp","lod",
                                        "maplib","usemap","shadow_obj","trace_obj"};
    for (size_t i = 0; i < sizeof(names)/sizeof(*names); ++i) if (token(name,names[i])) return true;
    return false;
}

static ArgandResult number(ArgandByteView field, size_t most, double *out);

static ArgandResult refuse(ObjProblem *problem, const char *line, const char *reason, ArgandResult status)
{
    if (problem) *problem = (ObjProblem){line, reason};
    return status;
}

static ArgandResult count_model(ObjLine input, size_t most, size_t most_corners, ObjCounts *out, ObjProblem *problem)
{
    ObjCounts counts = {0};
    while (input.at < input.end) {
        ObjLine line = next_line(&input);
        const char *start = line.at;
        const ArgandByteView name = word(&line);
        if (!name.count || passed_over(name)) continue;
        if (token(name,"v")) {
            ++counts.positions;
            size_t fields = 0;
            ArgandByteView field;
            double value, above = 0;
            while ((field = word(&line)).count)
                if (++fields > 3 && number(field,most,&value) == ARGAND_RESULT_OK && value > above) above = value;
            /* Four numbers are "x y z w": the weight is for curves, and no color. */
            if (fields > 4 && above > 1) counts.bytes = true;
            if (fields == 6) counts.colored = true;
        } else if (token(name,"vt")) ++counts.textures;
        else if (token(name,"vn")) ++counts.normals;
        else if (token(name,"f")) {
            size_t corners = 0;
            while (word(&line).count) {
                if (++corners > most_corners)
                    return refuse(problem, start, "a face has more corners than maxFaceVertices (256 unless set)",
                                  ARGAND_RESULT_OUT_OF_RANGE);
            }
            if (corners < 3) return refuse(problem, start, "a face has fewer than three corners", ARGAND_RESULT_INVALID_ARGUMENT);
            if (corners > counts.corners) counts.corners = corners;
            counts.vertices += corners;
            counts.faces += corners-2;
        } else return refuse(problem, start, "a statement this reader does not take (curves and surfaces have to be exported as faces)",
                             ARGAND_RESULT_UNSUPPORTED_CAPABILITY);
    }
    if (!argand_spatial_mesh_counts_valid(counts.vertices, counts.faces) ||
        counts.positions > UINT32_MAX || counts.positions > SIZE_MAX/sizeof(ArgandVec3) ||
        counts.textures > UINT32_MAX || counts.textures > SIZE_MAX/sizeof(ArgandPoint) ||
        counts.normals > UINT32_MAX) return refuse(problem, NULL, "the model has more vertices or faces than a mesh holds", ARGAND_RESULT_OUT_OF_RANGE);
    *out = counts;
    return ARGAND_RESULT_OK;
}

static bool digit(char ch)
{
    return ch >= '0' && ch <= '9';
}

static bool sign(ArgandByteView field, size_t *i)
{
    if (*i == field.count || (field.data[*i] != '+' && field.data[*i] != '-')) return false;
    return field.data[(*i)++] == '-';
}

static void power_of_ten(unsigned exponent, ArgandSpatialExact *out)
{
    ArgandSpatialExact base, product;
    argand_spatial_exact_number(&base,10,0);
    argand_spatial_exact_number(out,1,0);
    while (exponent) {
        if (exponent%2) {
            argand_spatial_exact_multiply(&product,out,&base);
            argand_spatial_exact_copy(out,&product);
        }
        exponent /= 2;
        if (exponent) {
            argand_spatial_exact_multiply(&product,&base,&base);
            argand_spatial_exact_copy(&base,&product);
        }
    }
}

/* Significant digits read exactly. Past 767 a decimal digit cannot change how a number rounds to a double except by
 * not being zero, so the digits after these are kept as one more digit, 1, when any of them is not zero. */
enum { KEPT_DIGITS = 800 };

static ArgandResult number(ArgandByteView field, size_t most, double *out)
{
    if (!field.count) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (field.count > most) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t i = 0;
    const bool negative = sign(field,&i);
    bool decimal = false, seen_digit = false, dropped = false;
    long long shift = 0;       /* the power of ten the kept digits are to be scaled by */
    size_t kept = 0;
    ArgandSpatialExact mantissa, ten, value, scaled;
    argand_spatial_exact_number(&mantissa,0,0);
    argand_spatial_exact_number(&ten,10,0);
    for (; i < field.count; ++i) {
        const char ch = field.data[i];
        if (!decimal && ch == '.') { decimal = true; continue; }
        if (!digit(ch)) break;
        seen_digit = true;
        if (kept == KEPT_DIGITS) {
            /* Past the kept digits: one before the point is a power of ten more, and any not zero is kept as one. */
            shift += !decimal;
            dropped = dropped || ch != '0';
            continue;
        }
        shift -= decimal;
        if (!kept && ch == '0') continue;
        ++kept;
        argand_spatial_exact_number(&value,ch-'0',0);
        argand_spatial_exact_multiply(&scaled,&mantissa,&ten);
        argand_spatial_exact_add(&mantissa,&scaled,&value);
    }
    if (!seen_digit) return ARGAND_RESULT_INVALID_ARGUMENT;
    if (dropped) {
        /* Between the kept digits and the next number they make, as the number itself is. */
        argand_spatial_exact_number(&value,1,0);
        argand_spatial_exact_multiply(&scaled,&mantissa,&ten);
        argand_spatial_exact_add(&mantissa,&scaled,&value);
        ++kept;
        --shift;
    }
    long long exponent = 0;
    if (i < field.count && (field.data[i]=='e' || field.data[i]=='E')) {
        ++i;
        const bool below = sign(field,&i);
        if (i == field.count || !digit(field.data[i])) return ARGAND_RESULT_INVALID_ARGUMENT;
        /* Held at 10^15 once past it: more than any count of digits before or after the point can offset. */
        for (; i < field.count && digit(field.data[i]); ++i)
            if (exponent < 1000000000000000LL) exponent = exponent*10+field.data[i]-'0';
        if (below) exponent = -exponent;
    }
    if (i != field.count) return ARGAND_RESULT_INVALID_ARGUMENT;
    exponent += shift;
    /* The number is below 10^(kept + exponent), and at least 10^(kept - 1 + exponent): below 10^-324 it is
     * nearer zero than the least double, and at 10^310 or more it is past the largest. */
    if (!kept || (long long)kept + exponent < -324) {
        *out = negative ? -0.0 : 0.0;
        return ARGAND_RESULT_OK;
    }
    if ((long long)kept - 1 + exponent > 309) return ARGAND_RESULT_OUT_OF_RANGE;
    power_of_ten((unsigned)(exponent < 0 ? -exponent : exponent),&ten);
    double result;
    if (exponent < 0) {
        result = argand_spatial_exact_quotient(&mantissa,&ten);
    } else {
        argand_spatial_exact_multiply(&scaled,&mantissa,&ten);
        argand_spatial_exact_number(&value,1,0);
        result = argand_spatial_exact_quotient(&scaled,&value);
        if (!isfinite(result)) {
            /* Values just above DBL_MAX still round to it. The overflow
             * midpoint is half a final spacing past DBL_MAX. */
            argand_spatial_exact_number(&value,DBL_MAX,0);
            argand_spatial_exact_number(&ten,1,DBL_MAX_EXP-DBL_MANT_DIG-1);
            argand_spatial_exact_add(&mantissa,&value,&ten);
            if (argand_spatial_exact_compare(&scaled,&mantissa) >= 0) return ARGAND_RESULT_OUT_OF_RANGE;
            result = DBL_MAX;
        }
    }
    *out = negative ? -result : result;
    return ARGAND_RESULT_OK;
}

static ArgandResult coordinates(ObjLine *line, size_t most, size_t minimum, double values[3])
{
    for (size_t i = 0; i < 3; ++i) {
        const ArgandByteView field = word(line);
        if (!field.count && i >= minimum) break;
        const ArgandResult status = number(field,most,&values[i]);
        if (status != ARGAND_RESULT_OK) return status;
    }
    return ARGAND_RESULT_OK;
}

/* The optional "r g b" tail of a vertex. Channels run from 0 to 1, or
 * from 0 to 255 in a file where any channel exceeds one. One number alone is
 * the weight a curve would use; faces have no use for it. */
static ArgandResult vertex_color(ObjLine *line, size_t most, bool bytes, bool *present, ArgandRgba *out)
{
    const double top = bytes ? 255 : 1, scale = bytes ? 1 : 255;
    double channel[3];
    size_t count = 0;
    for (ArgandByteView field; count < 3 && (field = word(line)).count; ++count) {
        const ArgandResult status = number(field,most,&channel[count]);
        if (status != ARGAND_RESULT_OK) return status;
    }
    *present = false;
    if (count < 2) return ARGAND_RESULT_OK;
    for (size_t i = 0; i < 3; ++i)
        if (i == count || !(channel[i] >= 0 && channel[i] <= top)) return ARGAND_RESULT_INVALID_ARGUMENT;
    *present = true;
    *out = (ArgandRgba){(uint8_t)(channel[0]*scale+.5),(uint8_t)(channel[1]*scale+.5),
                        (uint8_t)(channel[2]*scale+.5),255};
    return ARGAND_RESULT_OK;
}

static ArgandResult index_of(ArgandByteView field, size_t most, size_t count, size_t *out)
{
    if (field.count > most) return ARGAND_RESULT_OUT_OF_RANGE;
    size_t i = 0;
    const bool relative = sign(field,&i);
    const size_t begin = i;
    uint32_t index = 0;
    for (; i < field.count && digit(field.data[i]); ++i) {
        const unsigned value = (unsigned)(field.data[i]-'0');
        if (index > (UINT32_MAX-value)/10) return ARGAND_RESULT_INVALID_ARGUMENT;
        index = index*10+value;
    }
    if (i == begin || i != field.count || !index || index > count) return ARGAND_RESULT_INVALID_ARGUMENT;
    *out = relative ? count-index : index-1;
    return ARGAND_RESULT_OK;
}

static ArgandByteView part(ArgandByteView *field)
{
    const char *slash = memchr(field->data,'/',field->count);
    const size_t length = slash ? (size_t)(slash-field->data) : field->count;
    const ArgandByteView result = {field->data,length};
    *field = slash ? (ArgandByteView){slash+1,field->count-length-1} : (ArgandByteView){0};
    return result;
}

static ArgandResult vertex(ObjModel *model, ArgandByteView field, ArgandSpatialVertex *out)
{
    size_t position, uv, normal;
    ArgandResult status = index_of(part(&field),model->most,model->used.positions,&position);
    if (status != ARGAND_RESULT_OK) return status;
    *out = (ArgandSpatialVertex){.position=model->positions[position]};
    if (model->colors) model->mesh->vertex_colors[model->used.vertices] = model->colors[position];
    if (!field.data) return ARGAND_RESULT_OK;
    const ArgandByteView texture = part(&field);
    if (texture.count) {
        status = index_of(texture,model->most,model->used.textures,&uv);
        if (status != ARGAND_RESULT_OK) return status;
        out->uv = model->textures[uv];
    } else if (!field.data) return ARGAND_RESULT_INVALID_ARGUMENT;
    return field.data ? index_of(field,model->most,model->used.normals,&normal) : ARGAND_RESULT_OK;
}

static ArgandResult append_face(ObjModel *model, ObjLine line)
{
    const size_t base = model->used.vertices;
    const char *start = line.at;
    ArgandByteView field;
    while ((field=word(&line)).count) {
        ArgandSpatialVertex *out = &model->mesh->vertices[model->used.vertices];
        const ArgandResult status = vertex(model,field,out);
        if (status != ARGAND_RESULT_OK)
            return refuse(model->problem, start, "a face names a vertex, texture coordinate or normal the file has not defined", status);
        ++model->used.vertices;
    }
    const size_t count = model->used.vertices-base;
    if (!argand_spatial_polygon_triangulate(model->mesh,base,count,model->used.faces,model->strict,model->flat,model->order))
        return refuse(model->problem, start, model->strict ? "a polygon is not flat or crosses itself" :
                      "a polygon cannot be cut into triangles", ARGAND_RESULT_INVALID_ARGUMENT);
    model->used.faces += count-2;
    return ARGAND_RESULT_OK;
}

static ArgandResult read_model(ObjLine input, ObjModel *model)
{
    while (input.at < input.end) {
        ObjLine line = next_line(&input);
        const char *start = line.at;
        const ArgandByteView name = word(&line);
        if (!name.count || passed_over(name)) continue;
        if (token(name,"f")) {
            const ArgandResult status = append_face(model,line);
            if (status != ARGAND_RESULT_OK) return status;
            continue;
        }
        const bool texture = token(name,"vt"), position = token(name,"v");
        double values[3] = {0};
        ArgandResult status = coordinates(&line,model->most,texture ? 1u : 3u,values);
        if (status != ARGAND_RESULT_OK)
            return refuse(model->problem, start, status == ARGAND_RESULT_OUT_OF_RANGE ? "a number is longer than maxNumberBytes or too large" :
                          "a coordinate is missing or is not a number", status);
        if (position) {
            bool colored = false;
            ArgandRgba color = {255,255,255,255};
            status = vertex_color(&line,model->most,model->bytes,&colored,&color);
            if (status != ARGAND_RESULT_OK)
                return refuse(model->problem, start, "a vertex colour needs three channels, each 0 to 1, or 0 to 255 in a file that uses 255", status);
            if (model->colors) model->colors[model->used.positions] = color;
        }
        if (word(&line).count) return refuse(model->problem, start, "the line has more values than it takes", ARGAND_RESULT_INVALID_ARGUMENT);
        if (texture) model->textures[model->used.textures++] = (ArgandPoint){values[0],values[1]};
        else if (position)
            model->positions[model->used.positions++] = (ArgandVec3){values[0],values[1],values[2]};
        else ++model->used.normals;
    }
    return ARGAND_RESULT_OK;
}

ArgandResult argand_spatial_mesh_decode_obj(const ArgandAllocator *allocator, ArgandByteView source, ArgandSpatialMesh **out)
{
    return argand_spatial_mesh_decode_obj_with(allocator,source,NULL,out);
}

ArgandResult argand_spatial_mesh_decode_obj_with(const ArgandAllocator *allocator, ArgandByteView source,
                                                 const ArgandSpatialObjOptions *options, ArgandSpatialMesh **out)
{
    return spatial_obj_decode(allocator, source, options, out, NULL, NULL);
}

ArgandResult spatial_obj_decode(const ArgandAllocator *allocator, ArgandByteView source, const ArgandSpatialObjOptions *options,
                                ArgandSpatialMesh **out, size_t *line_number, const char **reason)
{
    ObjProblem problem = {0};
    if (reason) *reason = NULL;
    if (line_number) *line_number = 0;
    ArgandAllocator resolved;
    if (!out || !argand_allocator_get(allocator,&resolved) || (source.count && !source.data))
        return ARGAND_RESULT_INVALID_ARGUMENT;
    if (source.count > PTRDIFF_MAX) return ARGAND_RESULT_OUT_OF_RANGE;
    const char *start = source.data ? source.data : "";
    if (memchr(start,0,source.count)) {
        if (reason) *reason = "the file holds a NUL byte, so it is not OBJ text";
        return ARGAND_RESULT_INVALID_ARGUMENT;
    }
    /* Windows programs may start the file with a byte order mark. */
    const size_t mark = source.count >= 3 && !memcmp(start,"\xef\xbb\xbf",3) ? 3 : 0;
    const ObjLine input = {start+mark,start+source.count};
    ObjCounts counts;
    const size_t most = options && options->max_number_bytes ? options->max_number_bytes : ARGAND_SPATIAL_OBJ_MAX_NUMBER_BYTES;
    const size_t most_corners = options && options->max_face_vertices ? options->max_face_vertices : ARGAND_SPATIAL_OBJ_MAX_FACE_VERTICES;
    ArgandResult status = count_model(input,most,most_corners,&counts,&problem);
    if (status != ARGAND_RESULT_OK) goto explain;

    ObjModel model = {.problem = &problem, .strict = options && options->strict_polygons, .bytes = counts.bytes, .most = most};
    status = argand_spatial_mesh_allocate(&resolved,counts.vertices,counts.faces,&model.mesh);
    if (status != ARGAND_RESULT_OK) return status;
    const size_t vertex_bytes = counts.positions*sizeof(model.positions[0]);
    const size_t texture_bytes = counts.textures*sizeof(model.textures[0]);
    const size_t color_bytes = counts.colored ? counts.positions*sizeof(model.colors[0]) : 0;
    /* A face's corners are vertices of the mesh, so its count already fits in memory; flat and order are smaller. */
    const size_t flat_bytes = counts.corners*sizeof(model.flat[0]), order_bytes = counts.corners*sizeof(model.order[0]);
    if (flat_bytes) model.flat = argand_allocate(&resolved,flat_bytes,ARGAND_ALIGNMENT(ArgandPoint));
    if (order_bytes) model.order = argand_allocate(&resolved,order_bytes,ARGAND_ALIGNMENT(unsigned));
    if (vertex_bytes) model.positions = argand_allocate(&resolved,vertex_bytes,ARGAND_ALIGNMENT(ArgandVec3));
    if (texture_bytes) model.textures = argand_allocate(&resolved,texture_bytes,ARGAND_ALIGNMENT(ArgandPoint));
    if (color_bytes) model.colors = argand_allocate(&resolved,color_bytes,ARGAND_ALIGNMENT(ArgandRgba));
    if ((vertex_bytes && !model.positions) || (texture_bytes && !model.textures) ||
        (flat_bytes && !model.flat) || (order_bytes && !model.order) ||
        (color_bytes && (!model.colors || argand_spatial_mesh_color_vertices(model.mesh) != ARGAND_RESULT_OK))) {
        status = ARGAND_RESULT_ALLOCATION_FAILED;
    } else {
        fenv_t saved;
        if (!argand_begin_standard_fp(&saved)) status = ARGAND_RESULT_OUT_OF_RANGE;
        else {
            status = read_model(input,&model);
            if (!argand_finish_standard_fp(&saved)) status = ARGAND_RESULT_OUT_OF_RANGE;
        }
    }
    argand_release(&resolved,model.colors,color_bytes,ARGAND_ALIGNMENT(ArgandRgba));
    argand_release(&resolved,model.textures,texture_bytes,ARGAND_ALIGNMENT(ArgandPoint));
    argand_release(&resolved,model.positions,vertex_bytes,ARGAND_ALIGNMENT(ArgandVec3));
    argand_release(&resolved,model.order,order_bytes,ARGAND_ALIGNMENT(unsigned));
    argand_release(&resolved,model.flat,flat_bytes,ARGAND_ALIGNMENT(ArgandPoint));
    if (status != ARGAND_RESULT_OK) argand_spatial_mesh_destroy(model.mesh);
    else *out = model.mesh;
explain:
    if (status != ARGAND_RESULT_OK && reason) {
        *reason = problem.reason;
        if (problem.line && line_number) {
            size_t n = 1;
            for (const char *p = start; p < problem.line;) {
                const size_t ending = line_end(p,problem.line);
                n += ending != 0;
                p += ending ? ending : 1;
            }
            *line_number = n;
        }
    }
    return status;
}
