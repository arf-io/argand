/* Letters that leave their place (<argand/text_path.h>): where each kind of
 * point is, the ways between them, who begins when, what stands in for a
 * letter, lights, sparks and extras; that the end is the plain text, that
 * hiding is the same backwards, and that nothing depends on the past. */
#include <argand/paint_view.h>
#include <argand/scene.h>
#include <argand/text_effect.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr,"text path line %d: %s\n",__LINE__,#test); exit(EXIT_FAILURE); } } while (0)
#define OK(call) CHECK((call) == ARGAND_RESULT_OK)
#define COUNT(list) (sizeof(list)/sizeof *(list))
#define TEXT(s) ((ArgandByteView){(s),sizeof(s)-1})
#define COLUMNS 40
#define ROWS 12
enum { MOST = 256 };

static const ArgandRgba ground = {16,19,25,255}, ink = {200,200,200,255}, red = {255,0,0,255}, blue = {0,0,255,255};

static ArgandByteView bytes(const char *s) { return (ArgandByteView){s,strlen(s)}; }

static ArgandTextLayout *layout_of(const char *text)
{
    const ArgandTextLayoutOptions options = {.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4};
    ArgandTextLayout *out;
    OK(argand_text_layout_create_borrowed(NULL,bytes(text),&options,&out));
    return out;
}

typedef struct Screen { ArgandFrame *frame; ArgandSurfaceView view; } Screen;

static Screen screen_new(void)
{
    Screen s;
    OK(argand_frame_create(NULL,(ArgandCellSize){COLUMNS,ROWS},&s.frame));
    OK(argand_surface_root(s.frame,&s.view));
    return s;
}

static const ArgandTextPaintOptions *plain(ArgandTimeUs at)
{
    static ArgandTextPaintOptions options;
    options = (ArgandTextPaintOptions){.base={.color={.foreground=ink}},.elapsed_us=at};
    return &options;
}

static void clear(Screen *s)
{
    /* A ground laid over a letter keeps the letter: blanks take it away. */
    for (int32_t y = 0; y < ROWS; ++y) for (int32_t x = 0; x < COLUMNS; ++x)
        OK(argand_surface_glyph(&s->view,(ArgandCellPoint){x,y},(ArgandByteView){" ",1},1,(ArgandCellStyle){.foreground=ground,.background=ground},0));
}

static void paint(Screen *s, const ArgandTextLayout *layout, const ArgandTextEffect *effect, const ArgandTextPaintOptions *options)
{
    clear(s);
    if (effect) OK(argand_text_effect_paint(&s->view,(ArgandCellPoint){10,4},layout,options,effect));
    else OK(argand_text_paint(&s->view,(ArgandCellPoint){10,4},layout,options));
}

static ArgandCellView cell(const Screen *s, int32_t x, int32_t y)
{
    ArgandCellView out;
    OK(argand_frame_cell(s->frame,(ArgandCellPoint){x,y},&out));
    return out;
}

static bool has(const Screen *s, int32_t x, int32_t y, const char *glyph)
{
    const ArgandCellView c = cell(s,x,y);
    return c.glyph.count == strlen(glyph) && !memcmp(c.glyph.data,glyph,c.glyph.count);
}

static bool same_view(ArgandByteView a, ArgandByteView b) { return a.count == b.count && (!a.count || !memcmp(a.data,b.data,a.count)); }

static bool same(const Screen *a, const Screen *b)
{
    for (int32_t y = 0; y < ROWS; ++y) for (int32_t x = 0; x < COLUMNS; ++x) {
        const ArgandCellView p = cell(a,x,y), q = cell(b,x,y);
        if (!same_view(p.glyph,q.glyph) || !same_view(p.link,q.link) || p.lead.x != q.lead.x || p.glyph_columns != q.glyph_columns ||
            memcmp(&p.style,&q.style,sizeof p.style) || p.owner != q.owner) return false;
    }
    return true;
}

static int glyphs(const Screen *s, const char *glyph)
{
    int count = 0;
    for (int32_t y = 0; y < ROWS; ++y) for (int32_t x = 0; x < COLUMNS; ++x) count += has(s,x,y,glyph);
    return count;
}

/* What the transform sees of every letter. */
typedef struct Seen { ArgandTextPose pose[MOST]; ArgandTextEffectSample sample[MOST]; bool here[MOST]; } Seen;

static ArgandResult look(void *context, const ArgandTextEffectSample *sample, ArgandTextPose *pose)
{
    Seen *seen = context;
    CHECK(sample->visual_index < MOST);
    if (sample->trail) return ARGAND_RESULT_OK;
    seen->pose[sample->visual_index] = *pose;
    seen->sample[sample->visual_index] = *sample;
    seen->here[sample->visual_index] = true;
    return ARGAND_RESULT_OK;
}

static Seen seen;

static void watch(const char *text, ArgandTextEffect effect, ArgandTimeUs at)
{
    ArgandTextLayout *layout = layout_of(text);
    Screen s = screen_new();
    memset(&seen,0,sizeof seen);
    effect.transform = look;
    effect.transform_all = true;
    effect.context = &seen;
    paint(&s,layout,&effect,plain(at));
    argand_text_layout_destroy(layout);
    argand_frame_destroy(s.frame);
}

static ArgandTimeUs length(const char *text, const ArgandTextEffect *effect)
{
    ArgandTextLayout *layout = layout_of(text);
    ArgandTimeUs out = 77;
    OK(argand_text_effect_measure(NULL,layout,effect,&out));
    argand_text_layout_destroy(layout);
    return out;
}

static bool near(double a, double b) { return fabs(a-b) < 1e-6; }
static bool at(size_t i, double x, double y) { return seen.here[i] && near(seen.pose[i].offset.x,x) && near(seen.pose[i].offset.y,y); }
static double column(size_t i) { return seen.sample[i].cluster.position.x+seen.pose[i].offset.x; }
static double row(size_t i) { return seen.sample[i].cluster.position.y+seen.pose[i].offset.y; }

#define PATH(...) (ArgandTextEffect){.seed=11,.path=(ArgandTextPath){__VA_ARGS__}}

/* ---- orders ---- */

static const char block[] = "abcd\nefgh\nijkl";

static void ranks(const char *text, ArgandTextEffect effect, size_t *out, size_t *count)
{
    watch(text,effect,0);
    *count = seen.sample[0].count;
    for (size_t i = 0; i < *count; ++i) { CHECK(seen.here[i]); out[i] = seen.sample[i].rank; }
}

static void orders(void)
{
    static const struct { ArgandTextEffectOrder order; ArgandPoint from; size_t ranks[12]; } known[] = {
        {ARGAND_TEXT_EFFECT_LOGICAL,{0},{0,1,2,3,4,5,6,7,8,9,10,11}},
        {ARGAND_TEXT_EFFECT_REVERSE_VISUAL,{0},{11,10,9,8,7,6,5,4,3,2,1,0}},
        {ARGAND_TEXT_EFFECT_ROWS,{0},{0,0,0,0,1,1,1,1,2,2,2,2}},
        {ARGAND_TEXT_EFFECT_COLUMNS,{0},{0,1,2,3,0,1,2,3,0,1,2,3}},
        {ARGAND_TEXT_EFFECT_DIAGONALS,{0},{0,1,2,3,2,3,4,5,4,5,6,7}},
        {ARGAND_TEXT_EFFECT_RINGS,{0},{1,1,1,1,1,0,0,1,1,1,1,1}},
        {ARGAND_TEXT_EFFECT_RINGS,{-1,-1},{0,1,1,2,1,1,1,2,2,2,2,3}},
    };
    size_t got[MOST], other[MOST], n;
    for (size_t i = 0; i < COUNT(known); ++i) {
        ArgandTextEffect effect = {.duration_us=1000,.order=known[i].order,.order_from=known[i].from};
        ranks(block,effect,got,&n);
        CHECK(n == 12);
        size_t last = 0;
        for (size_t k = 0; k < n; ++k) {
            if (got[k] != known[i].ranks[k]) fprintf(stderr,"order %zu letter %zu: %zu, not %zu\n",i,k,got[k],known[i].ranks[k]);
            CHECK(got[k] == known[i].ranks[k]);
            if (got[k] > last) last = got[k];
        }
        effect.order_reverse = true;
        ranks(block,effect,other,&n);
        for (size_t k = 0; k < n; ++k) CHECK(other[k] == last-got[k]);
    }
    /* One by one: every rank once, another seed another shuffle, the same seed the same. */
    for (int order = ARGAND_TEXT_EFFECT_SPIRAL; order <= ARGAND_TEXT_EFFECT_SPREAD; ++order) {
        ArgandTextEffect effect = {.duration_us=1000,.order=(ArgandTextEffectOrder)order,.seed=5};
        ranks(block,effect,got,&n);
        bool used[12] = {0};
        for (size_t k = 0; k < n; ++k) { CHECK(got[k] < 12 && !used[got[k]]); used[got[k]] = true; }
        ranks(block,effect,other,&n);
        CHECK(!memcmp(got,other,n*sizeof *got));
        effect.seed = 6;
        ranks(block,effect,other,&n);
        CHECK((memcmp(got,other,n*sizeof *got) != 0) == (order != ARGAND_TEXT_EFFECT_SPIRAL));
        if (order == ARGAND_TEXT_EFFECT_RANDOM) continue;
        /* They grow from where they are told to: every letter has a neighbor that came before it. */
        effect.order_from = (ArgandPoint){1,1};
        ranks(block,effect,got,&n);
        CHECK(got[11] == 0);
        for (size_t k = 0; k < n && order == ARGAND_TEXT_EFFECT_SPREAD; ++k) {
            const size_t x = k%4, y = k/4;
            CHECK(!got[k] || (x && got[k-1] < got[k]) || (x < 3 && got[k+1] < got[k]) || (y && got[k-4] < got[k]) || (y < 2 && got[k+4] < got[k]));
        }
    }
    /* Rows with a gap between them and of unequal length are reached as well. */
    ranks("a\n\nsome longer row\nb",(ArgandTextEffect){.duration_us=1,.order=ARGAND_TEXT_EFFECT_SPREAD},got,&n);
    bool used[MOST] = {0};
    for (size_t k = 0; k < n; ++k) { CHECK(got[k] < n && !used[got[k]]); used[got[k]] = true; }
    /* The span lies between the first and the last beginning, whatever the stagger says, batch by batch. */
    ArgandTextEffect effect = {.duration_us=1000,.schedule={.stagger_us=7},.order_span_us=1100};
    watch(block,effect,0);
    for (size_t k = 0; k < 12; ++k) CHECK(seen.sample[k].start_us == 100.0*k);
    CHECK(length(block,&effect) == 2100);
    effect.schedule.batch_size = 6;
    watch(block,effect,0);
    for (size_t k = 0; k < 12; ++k) CHECK(seen.sample[k].start_us == (k < 6 ? 0 : 1100));
    effect.order_span_us = 0;
    CHECK(length(block,&effect) == 1007);
    OK(argand_text_effect_measure(NULL,layout_of(""),&effect,&(ArgandTimeUs){0}));
}

/* ---- places ---- */

static void places(void)
{
    const ArgandTextLeg leg = {.duration_us=1000};
    /* The box of the block: columns 0..3, rows 0..2. */
    ArgandTextEffect e = PATH(.start={.across=ARGAND_TEXT_PLACE_BOX,.down=ARGAND_TEXT_PLACE_BOX,.share={-1,1},.offset={0,2}},.legs=&leg,.count=1);
    watch(block,e,0);
    for (size_t i = 0; i < 12; ++i) CHECK(near(column(i),0) && near(row(i),4));
    e.path.start = (ArgandTextWaypoint){.offset={3,-2}};
    watch(block,e,0);
    for (size_t i = 0; i < 12; ++i) CHECK(at(i,3,-2));
    watch(block,e,500);
    for (size_t i = 0; i < 12; ++i) CHECK(at(i,1.5,-1) && seen.pose[i].opacity == 1);
    watch(block,e,1000);
    for (size_t i = 0; i < 12; ++i) CHECK(at(i,0,0) && seen.sample[i].phase == ARGAND_FINISHED);
    /* One row: the box is half a row high to either side, so shares lead out of it. */
    e.path.start = (ArgandTextWaypoint){.down=ARGAND_TEXT_PLACE_BOX,.share={0,-4}};
    watch("abc",e,0);
    CHECK(at(0,0,-2) && at(2,0,-2));
    /* A circle in rows; twice as many columns. */
    e.path.start = (ArgandTextWaypoint){.across=ARGAND_TEXT_PLACE_RING,.down=ARGAND_TEXT_PLACE_RING,.radius=5};
    watch(block,e,0);
    for (size_t i = 0; i < 12; ++i) CHECK(near(column(i),1.5+10) && near(row(i),1));
    e.path.start.angle_degrees = 90;
    watch(block,e,0);
    CHECK(near(column(3),1.5) && near(row(3),6));
    e.path.start.angle_scatter_degrees = 180;
    watch(block,e,0);
    int left = 0, above = 0;
    for (size_t i = 0; i < 12; ++i) {
        CHECK(near(hypot((column(i)-1.5)/2,row(i)-1),5));
        left += column(i) < 1.5;
        above += row(i) < 1;
    }
    CHECK(left > 1 && left < 11 && above > 1 && above < 11);
    e.path.start.radius = 0;
    watch(block,e,0);
    for (size_t i = 0; i < 12; ++i) CHECK(near(hypot((column(i)-1.5)/2,row(i)-1),hypot(.75,1)+1));
    /* Circles of their own: three, the outer ones with more letters, side by side. */
    e.path.start = (ArgandTextWaypoint){.across=ARGAND_TEXT_PLACE_RING,.down=ARGAND_TEXT_PLACE_RING,.radius=6};
    e.path.rings = 3;
    watch(block,e,0);
    int on[4] = {0};
    for (size_t i = 0; i < 12; ++i) {
        const double r = hypot((column(i)-1.5)/2,row(i)-1);
        CHECK(near(r,2) || near(r,4) || near(r,6));
        ++on[(int)round(r/2)];
        for (size_t k = 0; k < i; ++k) CHECK(!near(column(i),column(k)) || !near(row(i),row(k)));
    }
    CHECK(on[1] == 2 && on[2] == 4 && on[3] == 6);
    e.path.rings = 0;
    /* The place of another: everyone's is taken, nobody's by himself. */
    e.path.start = (ArgandTextWaypoint){.across=ARGAND_TEXT_PLACE_OTHER,.down=ARGAND_TEXT_PLACE_OTHER};
    for (uint64_t seed = 0; seed < 20; ++seed) {
        e.seed = seed;
        watch("ab c\nde",e,0);
        bool taken[3][5] = {{0}};
        for (size_t i = 0; i < seen.sample[0].count; ++i) {
            if (seen.sample[i].cluster.glyph.data[0] == ' ' || !seen.pose[i].opacity) continue;
            const int x = (int)round(column(i)), y = (int)round(row(i));
            CHECK(!taken[y][x] && !at(i,0,0));
            taken[y][x] = true;
        }
        CHECK(taken[0][0] && taken[0][1] && !taken[0][2] && taken[0][3] && taken[1][0] && taken[1][1]);
    }
    watch("a",e,0);
    CHECK(at(0,0,0));
    /* Whole lines trade theirs. */
    e.path.start = (ArgandTextWaypoint){.across=ARGAND_TEXT_PLACE_OTHER_ROW,.down=ARGAND_TEXT_PLACE_OTHER_ROW};
    watch(block,e,0);
    for (size_t r = 0; r < 3; ++r) {
        CHECK(!near(row(4*r),(double)r) && row(4*r) >= 0 && row(4*r) <= 2 && !near(row(4*r),row(4*((r+1)%3))));
        for (size_t x = 1; x < 4; ++x) CHECK(near(row(4*r+x),row(4*r)) && near(column(4*r+x),(double)x));
    }
    /* HERE is where the leg begins: half the way home, then the rest. */
    const ArgandTextWaypoint half = {.across=ARGAND_TEXT_PLACE_HERE,.down=ARGAND_TEXT_PLACE_HERE,.share={.5,.25}};
    const ArgandTextLeg legs[] = {{.points=&half,.count=1,.duration_us=1000},{.wait_us=200,.duration_us=800}};
    e = PATH(.start={.offset={8,4}},.legs=legs,.count=2);
    watch("abc",e,1000);
    CHECK(at(0,4,3) && at(2,4,3));
    watch("abc",e,1199);
    CHECK(at(0,4,3));
    watch("abc",e,1600);
    CHECK(at(0,2,1.5));
}

/* Who shares a chance. */
static void groups(void)
{
    const ArgandTextLeg leg = {.duration_us=1000};
    const char text[] = "ab cd\nef";
    /*                   01234   56, without the line's end */
    static const struct { ArgandTextGroup group; size_t alike[4], unlike[4]; } known[] = {
        {ARGAND_TEXT_GROUP_LETTER,{0},{0,1,3,4}}, {ARGAND_TEXT_GROUP_WORD,{0,1,3,4},{1,3,4,0}},
        {ARGAND_TEXT_GROUP_ROW,{0,4,1,3},{0}}, {ARGAND_TEXT_GROUP_COLUMN,{0},{0,1,3,4}}, {ARGAND_TEXT_GROUP_ALL,{0,4,1,3},{0}},
    };
    for (size_t i = 0; i < COUNT(known); ++i) {
        ArgandTextEffect e = PATH(.start={.scatter={9,5}},.legs=&leg,.count=1,.group=known[i].group);
        watch(text,e,0);
        for (size_t k = 0; k < 4; k += 2) {
            const size_t *a = &known[i].alike[k], *b = &known[i].unlike[k];
            CHECK(near(seen.pose[a[0]].offset.x,seen.pose[a[1]].offset.x) && near(seen.pose[a[0]].offset.y,seen.pose[a[1]].offset.y));
            CHECK(b[0] == b[1] || !near(seen.pose[b[0]].offset.x,seen.pose[b[1]].offset.x));
        }
        size_t first = 0;
        while (seen.sample[first].cluster.position.y == 0) ++first;
        const bool below = near(seen.pose[0].offset.x,seen.pose[first].offset.x);
        CHECK(below == (known[i].group == ARGAND_TEXT_GROUP_COLUMN || known[i].group == ARGAND_TEXT_GROUP_ALL));
        CHECK(fabs(seen.pose[0].offset.x) <= 9 && fabs(seen.pose[0].offset.y) <= 5);
        /* Each strays from the others all the same. */
        e.path.start = (ArgandTextWaypoint){.stray={9,5}};
        watch(text,e,0);
        CHECK(!near(seen.pose[0].offset.x,seen.pose[1].offset.x) && !near(seen.pose[0].offset.y,seen.pose[1].offset.y));
    }
}

/* ---- ways ---- */

static void ways(void)
{
    /* Speed: 8 columns and 3 rows are a way of ten. */
    ArgandTextLeg leg = {.speed=20};
    ArgandTextEffect e = PATH(.start={.offset={8,3}},.legs=&leg,.count=1);
    CHECK(length("a b",&e) == 500000);
    e.path.start.offset = (ArgandPoint){0};
    CHECK(length("a b",&e) == 0);
    /* The effect's duration is the time for all of it, and shared evenly by legs that name none. */
    e.path.start.offset = (ArgandPoint){8,3};
    e.duration_us = 1000;
    CHECK(length("a b",&e) == 1000);
    watch("a b",e,250);
    CHECK(at(0,6,2.25));
    const ArgandTextWaypoint aside = {.offset={-4,0}};
    ArgandTextLeg two[] = {{.points=&aside,.count=1,.repeat=3},{0}};
    e = PATH(.start={.offset={8,0}},.legs=two,.count=2);
    CHECK(length("a",&e) == 0);
    e.duration_us = 4000;
    watch("a",e,500);
    CHECK(at(0,2,0));
    watch("a",e,1500);
    CHECK(at(0,-4,0));
    watch("a",e,3500);
    CHECK(at(0,-2,0));
    two[0].duration_us = 1000;
    two[0].wait_us = 1000;
    two[1].duration_us = 2000;
    CHECK(length("a",&e) == 4000);
    e.duration_us = 0;
    CHECK(length("a",&e) == 8000);
    /* Each repeat has chances of its own. */
    const ArgandTextWaypoint anywhere = {.scatter={10,0}};
    ArgandTextLeg many[] = {{.points=&anywhere,.count=1,.duration_us=100,.repeat=3},{.duration_us=100}};
    e = PATH(.legs=many,.count=2);
    double x[3];
    for (int i = 0; i < 3; ++i) { watch("a",e,(ArgandTimeUs)(100*(i+1))); x[i] = seen.pose[0].offset.x; }
    CHECK(!near(x[0],x[1]) && !near(x[1],x[2]) && !near(x[0],x[2]));
    /* A bow goes through its points; a straight way is its chord. */
    const ArgandTextWaypoint corner = {.offset={0,-5}};
    leg = (ArgandTextLeg){.points=&corner,.count=1,.duration_us=1000};
    e = PATH(.start={.offset={10,-5}},.legs=&leg,.count=1);
    watch("a",e,500);
    CHECK(at(0,0,-5));
    watch("a",e,250);
    CHECK(at(0,5,-5));
    leg.way = ARGAND_TEXT_WAY_CURVED;
    watch("a",e,500);
    CHECK(at(0,0,-5));
    watch("a",e,250);
    CHECK(seen.pose[0].offset.y < -5.3 && seen.pose[0].offset.x < 6 && seen.pose[0].offset.x > 3);
    leg = (ArgandTextLeg){.points=&corner,.count=1,.way=ARGAND_TEXT_WAY_CURVED,.speed=10};
    CHECK(length("a",&e) > 2000000 && length("a",&e) < 2400000);
    /* Points on one another take no way, and nothing is divided by it. */
    const ArgandTextWaypoint still[3] = {{.offset={4,0}},{.offset={4,0}},{.offset={4,0}}};
    for (int way = ARGAND_TEXT_WAY_STRAIGHT; way <= ARGAND_TEXT_WAY_AROUND; ++way) {
        leg = (ArgandTextLeg){.points=still,.count=3,.way=(ArgandTextWay)way,.duration_us=1000,.easing=ARGAND_BOUNCE_OUT};
        e = PATH(.start={.offset={4,0}},.legs=&leg,.count=1);
        for (ArgandTimeUs t = 0; t <= 1000; t += 50) { watch("ab",e,t); CHECK(isfinite(seen.pose[0].offset.x) && isfinite(seen.pose[1].offset.y)); }
        watch("ab",e,0);
        CHECK(at(0,4,0) && at(1,4,0));
        leg.count = 0;
        e.path.start.offset = (ArgandPoint){0};
        watch("ab",e,400);
        CHECK(at(0,0,0) && at(1,0,0));
    }
    /* Around the middle the distance goes from one to the other; whole turns are added. */
    leg = (ArgandTextLeg){.way=ARGAND_TEXT_WAY_AROUND,.duration_us=1000,.turns=1};
    e = PATH(.legs=&leg,.count=1);
    watch("abcde",e,250); /* e is two columns right of the middle, so a quarter on it is one row under it. */
    CHECK(near(column(4),2) && near(row(4),1) && near(column(2),2) && near(row(2),0));
    leg.turns = -1;
    watch("abcde",e,250);
    CHECK(near(column(4),2) && near(row(4),-1));
    leg.turns = 0;
    e.path.start = (ArgandTextWaypoint){.across=ARGAND_TEXT_PLACE_RING,.down=ARGAND_TEXT_PLACE_RING,.radius=1,.angle_degrees=-90};
    watch("abcde",e,500); /* The shorter side of it. */
    CHECK(near(column(4),2+sqrt(2)) && near(row(4),-sqrt(.5)));
    /* Rings: more turns further out, every second one against the others. */
    leg = (ArgandTextLeg){.way=ARGAND_TEXT_WAY_AROUND,.duration_us=1000,.turns=1,.turns_step=1,.counter=true};
    const ArgandTextLeg stay[] = {leg,{.duration_us=1000}};
    e = PATH(.start={.across=ARGAND_TEXT_PLACE_RING,.down=ARGAND_TEXT_PLACE_RING,.radius=4},.legs=stay,.count=2,.rings=2);
    watch(block,e,0);
    double before[12];
    for (size_t i = 0; i < 12; ++i) before[i] = atan2(row(i)-1,(column(i)-1.5)/2);
    watch(block,e,10);
    int with = 0, against = 0;
    for (size_t i = 0; i < 12; ++i) {
        const double turned = remainder(atan2(row(i)-1,(column(i)-1.5)/2)-before[i],6.283185307179586);
        if (near(turned,.01*6.283185307179586)) ++with;
        else if (near(turned,-.02*6.283185307179586)) ++against;
    }
    CHECK(with == 4 && against == 8);
    /* An easing that goes past the end leaves the last point behind it for a while, and every one ends on it. */
    leg = (ArgandTextLeg){.duration_us=1000,.easing=ARGAND_SPRING};
    e = PATH(.start={.offset={10,0}},.legs=&leg,.count=1);
    bool past = false;
    for (ArgandTimeUs t = 0; t < 1000; t += 10) { watch("a",e,t); past |= seen.pose[0].offset.x < -.1; }
    CHECK(past);
    /* The schedule's variation makes some quicker, and all still arrive. */
    e.schedule.duration_variation_us = 600;
    leg.easing = ARGAND_LINEAR;
    watch("abcdef",e,200);
    CHECK(!near(seen.pose[0].offset.x,seen.pose[1].offset.x));
    watch("abcdef",e,length("abcdef",&e));
    for (size_t i = 0; i < 6; ++i) CHECK(at(i,0,0));
}

/* ---- what a letter looks like on its way ---- */

static bool stands(size_t i, const char *glyph) { return same_view(seen.pose[i].glyph,bytes(glyph)); }

static void looks(void)
{
    const ArgandByteView marks[] = {TEXT("1"),TEXT("2"),{0},TEXT("\xe4\xba\x8c")};
    const ArgandRgba colors[] = {red,{0,0,255,0}};
    ArgandTextLeg leg = {.duration_us=1000,.glyphs=marks,.glyph_count=4,.colors=colors,.color_count=2,.dim=.5};
    ArgandTextEffect e = PATH(.start={.offset={0,2}},.legs=&leg,.count=1);
    /* Over the way: each a quarter of it; an empty one and one of another width leave the letter. */
    watch("a \xe4\xb8\x80",e,0);
    CHECK(stands(0,"1") && stands(1," ") && stands(2,"\xe4\xb8\x80") && !memcmp(&seen.pose[0].tint,&red,sizeof red));
    watch("a \xe4\xb8\x80",e,250);
    CHECK(stands(0,"2"));
    watch("a \xe4\xb8\x80",e,500);
    CHECK(stands(0,"a") && near(seen.pose[0].opacity,.75) && seen.pose[0].tint.alpha == 128 && seen.pose[0].tint.red == 255);
    watch("a \xe4\xb8\x80",e,800);
    CHECK(stands(0,"a") && stands(2,"\xe4\xba\x8c"));
    /* In steps of time they come round again. */
    leg.glyph_us = 100;
    leg.color_us = 100;
    watch("a",e,410);
    CHECK(stands(0,"1") && seen.pose[0].tint.alpha > 200);
    watch("a",e,500);
    CHECK(stands(0,"2") && seen.pose[0].tint.alpha == 0);
    /* On the screen: the color lies over the letter's own, and is gone at the end. */
    ArgandTextLayout *layout = layout_of("a");
    Screen s = screen_new();
    leg = (ArgandTextLeg){.duration_us=1000,.colors=&blue,.color_count=1};
    paint(&s,layout,&e,plain(100));
    CHECK(has(&s,10,6,"a") && cell(&s,10,6).style.foreground.blue == 255 && !cell(&s,10,6).style.foreground.red);
    paint(&s,layout,&e,plain(1000));
    CHECK(has(&s,10,4,"a") && cell(&s,10,4).style.foreground.red == ink.red);
    /* Shown before it sets out, as itself, or not. */
    e.delay_us = 500;
    leg.glyphs = marks;
    leg.glyph_count = 1;
    paint(&s,layout,&e,plain(499));
    CHECK(!glyphs(&s,"a") && !glyphs(&s,"1"));
    e.path.shown = true;
    paint(&s,layout,&e,plain(499));
    CHECK(has(&s,10,6,"a") && cell(&s,10,6).style.foreground.red == ink.red);
    /* It fades in over a share of the way, or is there at once. */
    e = PATH(.start={.offset={0,2}},.legs=&leg,.count=1,.fade=.5);
    watch("a",e,250);
    CHECK(near(seen.pose[0].opacity,.5));
    watch("a",e,500);
    CHECK(near(seen.pose[0].opacity,1));
    e.path.fade = 0;
    watch("a",e,1);
    CHECK(near(seen.pose[0].opacity,1));
    /* The one on its way is above the one that stands. */
    leg = (ArgandTextLeg){.duration_us=1000};
    const ArgandTextLayout *pair = layout_of("ab");
    e = PATH(.start={.offset={1,0}},.legs=&leg,.count=1);
    e.order_reverse = true;
    e.schedule.stagger_us = 1000;
    paint(&s,pair,&e,plain(1001));
    CHECK(has(&s,11,4,"a") && glyphs(&s,"b") == 0);
    argand_text_layout_destroy((ArgandTextLayout *)pair);
    argand_text_layout_destroy(layout);
    argand_frame_destroy(s.frame);
}

/* ---- lights, sparks and extras ---- */

/* A cell keeps how strong its ink is beside the ink's color. */
static double strength(const Screen *s, int32_t x, int32_t y) { return cell(s,x,y).style.foreground.alpha/255.; }

static void lights(void)
{
    static const char wide[] = "ffffffffffffffffffffffffffff\nffffffffffffffffffffffffffff\nffffffffffffffffffffffffffff";
    ArgandTextLayout *layout = layout_of(wide);
    Screen s = screen_new();
    ArgandTextEffect e = {.seed=3,.light={.count=1,.radius=4,.duration_us=2000000,.open_us=500000,.wander_us=300000}};
    CHECK(length(wide,&e) == 2500000);
    int lit = 0, dark = 0, moved = 0;
    double last = 0;
    for (ArgandTimeUs t = 0; t < 2000000; t += 100000) {
        paint(&s,layout,&e,plain(t));
        double sum = 0, weight = 0;
        for (int32_t x = 10; x < 38; ++x) for (int32_t y = 4; y < 7; ++y) {
            const bool shines = has(&s,x,y,"f");
            CHECK(!shines || strength(&s,x,y) > .98);
            lit += shines;
            dark += !shines;
            sum += shines ? x : 0;
            weight += shines;
        }
        CHECK(weight > 0);
        moved += t && fabs(sum/weight-last) > .5;
        last = sum/weight;
    }
    CHECK(lit > 0 && dark > lit && moved > 8);
    /* It opens until everything is lit. */
    int before = 0;
    for (ArgandTimeUs t = 2000000; t <= 2500000; t += 100000) {
        paint(&s,layout,&e,plain(t));
        const int now = glyphs(&s,"f");
        CHECK(now >= before);
        before = now;
    }
    CHECK(before == 84);
    /* What is left where no light falls, a soft edge, and the light's color. */
    e.light.rest = .25;
    e.light.soft = 1;
    e.light.color = blue;
    e.light.color.alpha = 255;
    paint(&s,layout,&e,plain(700000));
    int rest = 0, between = 0;
    CHECK(glyphs(&s,"f") == 84);
    for (int32_t x = 10; x < 38; ++x) for (int32_t y = 4; y < 7; ++y) {
        const ArgandCellView c = cell(&s,x,y);
        if (c.style.foreground.red == ink.red && c.style.foreground.blue == ink.blue) rest += fabs(strength(&s,x,y)-.25) < .01;
        else ++between;
    }
    CHECK(rest > 20 && between > 4);
    /* Flashes alone: dark, lit at once, fading, one in each stretch of time. */
    e.light = (ArgandTextLight){.rest=.2,.flash_every_us=400000,.flash_us=100000,.duration_us=2000000};
    int bright = 0, flashes = 0;
    bool on = false;
    for (ArgandTimeUs t = 0; t < 2000000; t += 5000) {
        paint(&s,layout,&e,plain(t));
        const bool now = strength(&s,10,4) > .55;
        CHECK(fabs(strength(&s,10,4)-strength(&s,37,6)) < 1e-9);
        flashes += now && !on;
        bright += now;
        on = now;
    }
    CHECK(flashes == 5 && bright > 40 && bright < 120);
    /* Without an end of its own it lasts until the letters have arrived, and stays out of a plain text's way. */
    e.light = (ArgandTextLight){.count=2};
    CHECK(length(wide,&e) == 0);
    e.duration_us = 5000;
    CHECK(length(wide,&e) == 5000);
    argand_text_layout_destroy(layout);
    argand_frame_destroy(s.frame);
}

static void sparks_and_extras(void)
{
    ArgandTextLayout *layout = layout_of("ab cd");
    Screen s = screen_new();
    const ArgandTextLeg leg = {.duration_us=100000};
    ArgandTextEffect e = PATH(.start={.offset={0,-3}},.legs=&leg,.count=1);
    e.sparks = (ArgandTextSparks){.count=8,.speed=30,.spread_degrees=360};
    CHECK(length("ab cd",&e) == 500000);
    paint(&s,layout,&e,plain(99999));
    CHECK(!glyphs(&s,"\xc2\xb7"));
    paint(&s,layout,&e,plain(200000));
    const int dots = glyphs(&s,"\xc2\xb7");
    CHECK(dots > 8 && dots <= 32);
    e.sparks.every = 5;
    paint(&s,layout,&e,plain(200000));
    CHECK(glyphs(&s,"\xc2\xb7") > 0 && glyphs(&s,"\xc2\xb7") <= 8);
    e.sparks.every = 0;
    e.sparks.life_us = 50000;
    paint(&s,layout,&e,plain(150000));
    CHECK(!glyphs(&s,"\xc2\xb7") && length("ab cd",&e) == 150000);
    /* Their characters and colors over their life, and up, unless they fall. */
    const ArgandByteView two[] = {TEXT("*"),TEXT(".")};
    e.sparks = (ArgandTextSparks){.count=16,.speed=40,.spread_degrees=90,.glyphs=two,.glyph_count=2,.colors=&red,.color_count=1};
    paint(&s,layout,&e,plain(220000));
    CHECK(glyphs(&s,"*") > 0 && !glyphs(&s,"."));
    for (int32_t x = 0; x < COLUMNS; ++x) for (int32_t y = 0; y < ROWS; ++y)
        if (has(&s,x,y,"*")) CHECK(y <= 4 && cell(&s,x,y).style.foreground.red > cell(&s,x,y).style.foreground.green);
    paint(&s,layout,&e,plain(320000));
    CHECK(!glyphs(&s,"*") && glyphs(&s,".") > 0);
    e.sparks.gravity = 200;
    paint(&s,layout,&e,plain(400000));
    for (int32_t x = 0; x < COLUMNS; ++x) for (int32_t y = 0; y < 5; ++y) CHECK(!has(&s,x,y,"."));
    /* A head that writes: on the letter that began last, its tail behind it, away with the last. */
    const ArgandByteView marks[] = {TEXT("#"),TEXT("=")};
    ArgandTextExtra head = {.glyphs=marks,.glyph_count=2,.writes=true,.count=2};
    e = (ArgandTextEffect){.duration_us=100,.schedule={.stagger_us=100},.extras=&head,.extra_count=1};
    CHECK(length("ab cd",&e) == 500);
    paint(&s,layout,&e,plain(0));
    CHECK(has(&s,10,4,"#") && !glyphs(&s,"="));
    paint(&s,layout,&e,plain(250));
    CHECK(has(&s,12,4,"#") && has(&s,11,4,"="));
    paint(&s,layout,&e,plain(499));
    CHECK(has(&s,14,4,"#") && has(&s,13,4,"="));
    paint(&s,layout,&e,plain(500));
    CHECK(!glyphs(&s,"#") && !glyphs(&s,"=") && has(&s,14,4,"d"));
    head.offset = (ArgandPoint){1,-1};
    paint(&s,layout,&e,plain(100));
    CHECK(has(&s,12,3,"#") && has(&s,11,3,"="));
    /* Drops fall onto letters by chance, one after the other, and are gone there. */
    const ArgandTextLeg fall = {.speed=40};
    ArgandTextExtra drops = {.glyphs=marks,.glyph_count=1,.count=20,.step_us=10000,.start_us=5000,.colors=&blue,.color_count=1,
        .path={.start={.down=ARGAND_TEXT_PLACE_BOX,.share={0,-9}},.legs=&fall,.count=1}};
    e = (ArgandTextEffect){.seed=4,.extras=&drops,.extra_count=1};
    CHECK(length("ab cd",&e) == 5000+190000+225000);
    paint(&s,layout,&e,plain(0));
    CHECK(!glyphs(&s,"#"));
    paint(&s,layout,&e,plain(200000));
    CHECK(glyphs(&s,"#") > 5 && has(&s,10,4,"a"));
    int blues = 0;
    for (int32_t x = 0; x < COLUMNS; ++x) for (int32_t y = 0; y < ROWS; ++y) if (has(&s,x,y,"#")) {
        CHECK(x >= 10 && x < 15 && y < 5);
        blues += cell(&s,x,y).style.foreground.blue == 255;
    }
    CHECK(blues == glyphs(&s,"#"));
    paint(&s,layout,&e,plain(length("ab cd",&e)));
    CHECK(!glyphs(&s,"#"));
    argand_text_layout_destroy(layout);
    argand_frame_destroy(s.frame);
}

/* ---- the whole ---- */

static const ArgandByteView stars[] = {TEXT("*"),{0},TEXT("+")}, dot[] = {TEXT("o")};
static const ArgandRgba warm[] = {{255,200,90,255},{255,90,20,120},{90,20,10,0}};

/* An effect with everything in it; the numbers choose its parts. */
static ArgandTextEffect full(unsigned pick, ArgandTextLeg legs[2], ArgandTextWaypoint points[2], ArgandTextLeg *flight, ArgandTextExtra extras[2])
{
    points[0] = (ArgandTextWaypoint){.across=(ArgandTextPlace)(pick%6),.down=(ArgandTextPlace)(pick/6%6),.share={.4,-.8},.scatter={6,2},.stray={2,1},
        .angle_scatter_degrees=120};
    points[1] = (ArgandTextWaypoint){.across=ARGAND_TEXT_PLACE_HERE,.down=ARGAND_TEXT_PLACE_HERE,.share={.6,.3},.scatter={3,1}};
    legs[0] = (ArgandTextLeg){.points=points,.count=2,.way=(ArgandTextWay)(pick%3),.wait_us=20000,.duration_us=pick%2 ? 300000 : 0,.speed=60,
        .turns=1,.turns_step=1,.counter=true,.easing=(ArgandEasing)(pick%(ARGAND_SPRING+1)),.repeat=1+pick%3,.glyphs=stars,.glyph_count=3,
        .glyph_us=pick%2 ? 40000 : 0,.colors=warm,.color_count=3,.dim=.3};
    legs[1] = (ArgandTextLeg){.way=(ArgandTextWay)((pick+1)%3),.duration_us=250000,.easing=ARGAND_SPRING};
    *flight = (ArgandTextLeg){.duration_us=150000};
    extras[0] = (ArgandTextExtra){.glyphs=dot,.glyph_count=1,.count=9,.step_us=20000,.jitter_us=5000,.path={.start={.offset={9,-5}},.legs=flight,.count=1}};
    extras[1] = (ArgandTextExtra){.glyphs=stars,.glyph_count=1,.count=3,.writes=true,.dim=.5};
    return (ArgandTextEffect){.seed=pick,.order=(ArgandTextEffectOrder)(pick%11),.order_reverse=pick%2,.delay_us=10000,
        .schedule={.stagger_us=9000,.jitter_us=7000,.duration_variation_us=30000,.seed=pick},.order_span_us=pick%4 ? 0 : 200000,
        .trails=pick%5 ? (ArgandTextTrails){0} : (ArgandTextTrails){.count=2,.spacing_us=30000,.decay=.5},
        .path={.start=points[0],.legs=legs,.count=2,.group=(ArgandTextGroup)(pick%5),.rings=pick%4,.shown=pick%3 == 0,.fade=.2},
        .light={.count=pick%3,.soft=.5,.rest=.4,.color={255,255,200,90},.open_us=100000,.flash_every_us=pick%2 ? 200000 : 0},
        .sparks={.count=pick%4,.gravity=9},.extras=extras,.extra_count=2};
}

static void whole(void)
{
    /* A colored word, a link, a wide letter, a combining mark, a tab and a second row. */
    static const char text[] = "say \xe4\xb8\x80 cafe\xcc\x81\n\tnow go";
    const ArgandTextPaintSpan spans[] = {
        {.source={0,3},.style={.color={.foreground={255,120,0,255},.background={20,60,20,255}}}},
        {.source={8,13},.style={.color={.foreground={0,160,255,255}},.link=TEXT("https://example.org/a")}}};
    ArgandTextLayout *layout = layout_of(text);
    Screen a = screen_new(), b = screen_new();
    ArgandTextPaintOptions options = {.base={.color={.foreground=ink}},.spans=spans,.count=2};
    for (unsigned pick = 0; pick < 36; ++pick) {
        ArgandTextLeg legs[2], flight;
        ArgandTextWaypoint points[2];
        ArgandTextExtra extras[2];
        ArgandTextEffect e = full(pick,legs,points,&flight,extras);
        const ArgandTimeUs end = length(text,&e);
        CHECK(end > 250000 && end < 20000000);
        /* The last picture is the plain text, then and ever after; and with reduced motion at once. */
        options.elapsed_us = end;
        paint(&a,layout,NULL,&options);
        paint(&b,layout,&e,&options);
        CHECK(same(&a,&b));
        options.elapsed_us = 3*end;
        paint(&b,layout,&e,&options);
        CHECK(same(&a,&b));
        options.elapsed_us = end/2;
        paint(&b,layout,&e,&options);
        CHECK(!same(&a,&b));
        options.motion = ARGAND_MOTION_REDUCED;
        paint(&b,layout,&e,&options);
        CHECK(same(&a,&b));
        options.motion = ARGAND_MOTION_FULL;
        /* Hiding is that backwards, picture for picture, and then nothing. */
        ArgandTextEffect hide = e;
        hide.visibility = ARGAND_TEXT_HIDE;
        CHECK(length(text,&hide) == end);
        for (unsigned k = 0; k <= 10; ++k) {
            const ArgandTimeUs at_us = (end*((k*7)%11))/10 < end ? (end*((k*7)%11))/10 : end;
            options.elapsed_us = at_us;
            paint(&a,layout,&hide,&options);
            options.elapsed_us = end-at_us;
            if (at_us == end) clear(&b);
            else paint(&b,layout,&e,&options);
            CHECK(same(&a,&b));
        }
        options.motion = ARGAND_MOTION_REDUCED;
        paint(&a,layout,&hide,&options);
        clear(&b);
        CHECK(same(&a,&b));
        options.motion = ARGAND_MOTION_FULL;
        /* Another seed is another flight. */
        options.elapsed_us = end/3;
        paint(&a,layout,&e,&options);
        e.seed += 1000;
        paint(&b,layout,&e,&options);
        CHECK(!same(&a,&b));
        /* Always visible: the letters are there from the start. */
        e.visibility = ARGAND_TEXT_VISIBLE;
        e.light = (ArgandTextLight){0};
        options.elapsed_us = 0;
        paint(&a,layout,&e,&options);
        CHECK(glyphs(&a,"s")+glyphs(&a,"a")+glyphs(&a,"o") > 0);
    }
    argand_text_layout_destroy(layout);
    argand_frame_destroy(a.frame);
    argand_frame_destroy(b.frame);
}

/* ---- what is refused ---- */

static ArgandTextEffect valid;
static ArgandTextLeg valid_leg, valid_flight;
static ArgandTextWaypoint valid_point;
static ArgandTextExtra valid_extra;

static ArgandTextEffect *fresh(void)
{
    valid_point = (ArgandTextWaypoint){.offset={1,0}};
    valid_leg = (ArgandTextLeg){.points=&valid_point,.count=1,.duration_us=10,.glyphs=stars,.glyph_count=3,.colors=warm,.color_count=3};
    valid_flight = (ArgandTextLeg){.duration_us=10};
    valid_extra = (ArgandTextExtra){.glyphs=dot,.glyph_count=1,.path={.legs=&valid_flight,.count=1}};
    valid = (ArgandTextEffect){.path={.legs=&valid_leg,.count=1},.light={.count=1},.sparks={.count=1,.glyphs=dot,.glyph_count=1,.colors=warm,.color_count=3},
        .extras=&valid_extra,.extra_count=1};
    return &valid;
}

static bool refused(void)
{
    ArgandTextLayout *layout = layout_of("abc");
    Screen s = screen_new();
    clear(&s);
    ArgandTimeUs out;
    const ArgandResult a = argand_text_effect_measure(NULL,layout,&valid,&out);
    const ArgandResult b = argand_text_effect_paint(&s.view,(ArgandCellPoint){0},layout,plain(0),&valid);
    CHECK(a == b);
    CHECK(a == ARGAND_RESULT_OK || !glyphs(&s,"a"));
    argand_text_layout_destroy(layout);
    argand_frame_destroy(s.frame);
    return a == ARGAND_RESULT_INVALID_ARGUMENT;
}

#define REFUSED(change) do { fresh(); change; CHECK(refused()); } while (0)

static void refusals(void)
{
    static const ArgandByteView broken[] = {{NULL,1}}, control[] = {TEXT("\x1b")}, wide[] = {TEXT("\xe4\xb8\x80")};
    fresh();
    CHECK(!refused());
    REFUSED(valid.order = (ArgandTextEffectOrder)11);
    REFUSED(valid.order = (ArgandTextEffectOrder)-1);
    REFUSED(valid.order_from.x = NAN);
    REFUSED(valid.path.legs = NULL);
    REFUSED(valid.path.count = 17);
    REFUSED(valid.path.group = (ArgandTextGroup)5);
    REFUSED(valid.path.rings = 65);
    REFUSED(valid.path.fade = 1.5);
    REFUSED(valid.path.start.share.y = INFINITY);
    REFUSED(valid_point.across = (ArgandTextPlace)6);
    REFUSED(valid_point.down = (ArgandTextPlace)-1);
    REFUSED(valid_point.offset.x = 2e6);
    REFUSED(valid_point.scatter.y = NAN);
    REFUSED(valid_point.stray.x = -INFINITY);
    REFUSED(valid_point.radius = -1);
    REFUSED(valid_point.angle_degrees = NAN);
    REFUSED(valid_point.angle_scatter_degrees = NAN);
    REFUSED(valid_leg.points = NULL);
    REFUSED(valid_leg.count = 17);
    REFUSED(valid_leg.way = (ArgandTextWay)3);
    REFUSED(valid_leg.turns = INT32_MIN);
    REFUSED(valid_leg.turns_step = 2000000);
    REFUSED(valid_leg.speed = -1);
    REFUSED(valid_leg.easing = (ArgandEasing)99);
    REFUSED(valid_leg.repeat = 65);
    REFUSED(valid_leg.glyphs = NULL);
    REFUSED(valid_leg.glyph_count = 257);
    REFUSED((valid_leg.glyphs = broken,valid_leg.glyph_count = 1));
    REFUSED((valid_leg.glyphs = control,valid_leg.glyph_count = 1));
    REFUSED(valid_leg.colors = NULL);
    REFUSED(valid_leg.color_count = 17);
    REFUSED(valid_leg.dim = 1.1);
    REFUSED(valid.light.count = 17);
    REFUSED(valid.light.radius = -1);
    REFUSED(valid.light.soft = 2);
    REFUSED(valid.light.rest = NAN);
    REFUSED(valid.light.flash_every_us = 100);
    REFUSED(valid.sparks.count = 17);
    REFUSED(valid.sparks.speed = -1);
    REFUSED(valid.sparks.spread_degrees = NAN);
    REFUSED(valid.sparks.gravity = INFINITY);
    REFUSED(valid.sparks.glyphs = wide);
    REFUSED(valid.sparks.glyphs = NULL);
    REFUSED(valid.sparks.colors = NULL);
    REFUSED(valid.extras = NULL);
    REFUSED(valid.extra_count = 17);
    REFUSED(valid_extra.glyph_count = 0);
    REFUSED(valid_extra.glyphs = wide);
    REFUSED(valid_extra.count = 1025);
    REFUSED(valid_extra.offset.x = NAN);
    REFUSED(valid_extra.dim = -.1);
    REFUSED(valid_extra.color_count = 1);
    REFUSED(valid_flight.speed = NAN);
    REFUSED((valid_flight.glyphs = wide,valid_flight.glyph_count = 1));
    /* Times that no clock holds. */
    ArgandTextLayout *layout = layout_of("abc");
    ArgandTimeUs out;
    fresh();
    valid_leg.duration_us = UINT64_MAX;
    CHECK(argand_text_effect_measure(NULL,layout,&valid,&out) == ARGAND_RESULT_OUT_OF_RANGE);
    fresh();
    valid_flight.wait_us = UINT64_MAX;
    CHECK(argand_text_effect_measure(NULL,layout,&valid,&out) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_text_effect_measure(NULL,NULL,fresh(),&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_effect_measure(NULL,layout,NULL,&out) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_text_effect_measure(NULL,layout,&valid,NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    argand_text_layout_destroy(layout);
}

/* ---- in a view, whose memory runs out, and changed while it runs ---- */

typedef struct Memory { size_t used, left; } Memory;
static void *get(void *context, size_t size, size_t alignment)
{
    Memory *m = context;
    (void)alignment;
    if (!m->left) return NULL;
    if (m->left != SIZE_MAX) --m->left;
    m->used += size;
    return malloc(size);
}
static void put(void *context, void *memory, size_t size, size_t alignment)
{
    (void)alignment;
    ((Memory *)context)->used -= size;
    free(memory);
}

static void views(void)
{
    static const char text[] = "north wind\nand sun";
    ArgandTextLeg legs[2], flight;
    ArgandTextWaypoint points[2];
    ArgandTextExtra extras[2];
    ArgandTextEffectViewOptions options = {.text=bytes(text),.layout={.width={.ambiguous=ARGAND_WIDTH_ONE,.emoji=ARGAND_WIDTH_TWO},.tab_stop=4},.paint={.base={.color={.foreground=ink}}}};
    Memory memory = {.left=SIZE_MAX};
    const ArgandAllocator allocator = {&memory,get,put};
    ArgandTextLayout *layout = layout_of(text);
    ArgandTree *tree;
    ArgandNodeId node;
    OK(argand_tree_create(&allocator,&tree));
    options.effect = full(7,legs,points,&flight,extras);
    OK(argand_text_effect_view_mount(tree,(ArgandNodeId){0},(ArgandMountOptions){.enabled=true},&options,&node));
    OK(argand_tree_tick(tree,0,ARGAND_MOTION_FULL));
    for (unsigned pick = 0; pick < 14; ++pick) {
        /* Another effect while it runs; what it was told is not needed any more. */
        ArgandByteView own[3];
        char written[3][2] = {"x","y","z"};
        for (int i = 0; i < 3; ++i) own[i] = (ArgandByteView){written[i],1};
        options.effect = full(pick,legs,points,&flight,extras);
        legs[0].glyphs = own;
        extras[0].glyphs = own;
        if (pick%2) options.effect.visibility = ARGAND_TEXT_HIDE;
        const ArgandTextEffect kept = options.effect;
        OK(argand_text_effect_view_set(tree,node,&options));
        ArgandTextLeg kept_legs[2] = {legs[0],legs[1]}, kept_flight = flight;
        ArgandTextWaypoint kept_points[2] = {points[0],points[1]};
        ArgandTextExtra kept_extras[2] = {extras[0],extras[1]};
        memset(legs,0xee,sizeof legs); memset(points,0xee,sizeof points); memset(extras,0xee,sizeof extras); memset(&flight,0xee,sizeof flight);
        memset(own,0xee,sizeof own); memset(written,0xee,sizeof written);
        const ArgandByteView own_kept[3] = {TEXT("x"),TEXT("y"),TEXT("z")};
        kept_legs[0].points = kept_points; kept_legs[0].glyphs = own_kept;
        kept_extras[0].glyphs = own_kept; kept_extras[0].path.legs = &kept_flight;
        ArgandTextEffect e = kept;
        e.path.legs = kept_legs;
        e.extras = kept_extras;
        const ArgandTimeUs now = 100000*(pick+1);
        OK(argand_tree_tick(tree,now,ARGAND_MOTION_FULL));
        OK(argand_tree_publish(tree,(ArgandCellSize){COLUMNS,ROWS}));
        Screen s = screen_new();
        OK(argand_text_effect_paint(&s.view,(ArgandCellPoint){0},layout,plain(now),&e));
        for (int32_t y = 0; y < ROWS; ++y) for (int32_t x = 0; x < COLUMNS; ++x) {
            ArgandCellView shown;
            OK(argand_frame_cell(argand_tree_frame(tree),(ArgandCellPoint){x,y},&shown));
            const ArgandCellView c = cell(&s,x,y);
            CHECK(same_view(shown.glyph,c.glyph) && (!c.glyph.count || !memcmp(&shown.style.foreground,&c.style.foreground,sizeof c.style.foreground)));
        }
        argand_frame_destroy(s.frame);
    }
    /* Refused, or without memory for it: it stays as it was. */
    options.effect = *fresh();
    options.effect.path.fade = 7;
    CHECK(argand_text_effect_view_set(tree,node,&options) == ARGAND_RESULT_INVALID_ARGUMENT);
    options.effect = *fresh();
    bool done = false;
    for (size_t n = 0; n < 200 && !done; ++n) {
        const size_t used = memory.used;
        memory.left = n;
        const ArgandResult r = argand_text_effect_view_set(tree,node,&options);
        memory.left = SIZE_MAX;
        CHECK(r == ARGAND_RESULT_OK || (r == ARGAND_RESULT_ALLOCATION_FAILED && memory.used == used));
        done = r == ARGAND_RESULT_OK;
    }
    CHECK(done);
    OK(argand_tree_publish(tree,(ArgandCellSize){COLUMNS,ROWS}));
    argand_tree_destroy(tree);
    CHECK(!memory.used);
    /* Painting without memory leaves the picture alone. */
    done = false;
    for (size_t n = 0; n < 200 && !done; ++n) {
        ArgandFrame *frame;
        ArgandSurfaceView view;
        memory.left = SIZE_MAX;
        OK(argand_frame_create(&allocator,(ArgandCellSize){COLUMNS,ROWS},&frame));
        OK(argand_surface_root(frame,&view));
        ArgandTextEffect e = full(10,legs,points,&flight,extras);
        memory.left = n;
        const ArgandResult r = argand_text_effect_paint(&view,(ArgandCellPoint){0},layout,plain(300000),&e);
        memory.left = SIZE_MAX;
        CHECK(r == ARGAND_RESULT_OK || r == ARGAND_RESULT_ALLOCATION_FAILED);
        done = r == ARGAND_RESULT_OK;
        argand_frame_destroy(frame);
        CHECK(!memory.used);
    }
    CHECK(done);
    argand_text_layout_destroy(layout);
}

/* ---- the same in a scene's words ---- */

static ArgandResult told(ArgandScene *scene, const char *json) { return argand_scene_command(scene,bytes(json)); }

static ArgandScene *scene_of(const char *effect)
{
    ArgandScene *scene;
    const size_t room = strlen(effect)+512;
    char *doc = malloc(room);
    CHECK(doc != NULL);
    OK(argand_scene_create(NULL,NULL,&scene));
    OK(argand_scene_register_stock(scene));
    snprintf(doc,room,"[{\"op\":\"panel\",\"id\":\"p\",\"fill\":\"#101319\"},{\"op\":\"text-effect\",\"id\":\"t\",\"parent\":\"p\",\"text\":\"now we go\\nand stay\","
        "\"layout\":{\"tabStop\":4},\"position\":{\"x\":10,\"y\":4},\"foreground\":\"#c8c8c8\",\"effect\":{%s}}]",effect);
    const ArgandResult result = told(scene,doc);
    free(doc);
    if (!result) return scene;
    argand_scene_destroy(scene);
    return NULL;
}

/* How many of ten moments of the effect show something else than the plain text; each has to be the C call's picture. */
static int scene_paints(const char *json, const ArgandTextEffect *effect)
{
    ArgandScene *scene = scene_of(json);
    ArgandTextLayout *layout = layout_of("now we go\nand stay");
    Screen a = screen_new(), b = screen_new();
    ArgandTimeUs end;
    int moving = 0;
    CHECK(scene != NULL);
    OK(argand_text_effect_measure(NULL,layout,effect,&end));
    for (unsigned k = 0; k <= 10; ++k) {
        const ArgandFrame *view;
        paint(&a,layout,effect,plain(end*k/10));
        paint(&b,layout,NULL,plain(0));
        moving += !same(&a,&b);
        OK(argand_scene_advance(scene,end*k/10,ARGAND_MOTION_FULL));
        OK(argand_scene_render(scene,(ArgandCellSize){COLUMNS,ROWS},&view));
        for (int32_t y = 0; y < ROWS; ++y) for (int32_t x = 0; x < COLUMNS; ++x) {
            ArgandCellView c, d = cell(&a,x,y);
            OK(argand_frame_cell(view,(ArgandCellPoint){x,y},&c));
            const bool blank = (!c.glyph.count || *c.glyph.data == ' ') && (!d.glyph.count || *d.glyph.data == ' ');
            CHECK(blank || (c.glyph.count == d.glyph.count && !memcmp(c.glyph.data,d.glyph.data,c.glyph.count) &&
                            !memcmp(&c.style.foreground,&d.style.foreground,sizeof(ArgandRgba))));
        }
    }
    argand_scene_destroy(scene);
    argand_text_layout_destroy(layout);
    argand_frame_destroy(a.frame);
    argand_frame_destroy(b.frame);
    return moving;
}

static void scenes(void)
{
    /* Every word, each with a number of its own. */
    const ArgandTextWaypoint start = {.across=ARGAND_TEXT_PLACE_BOX,.down=ARGAND_TEXT_PLACE_RING,.share={1.2,-.5},.offset={2,-1},.scatter={6,2},.stray={2,1},
        .radius=5,.angle_degrees=40,.angle_scatter_degrees=70};
    const ArgandTextWaypoint first[] = {{.across=ARGAND_TEXT_PLACE_HERE,.down=ARGAND_TEXT_PLACE_OTHER_ROW,.share={.5,0},.offset={0,2}},
        {.across=ARGAND_TEXT_PLACE_OTHER,.offset={1,-2}}};
    const ArgandTextLeg legs[] = {{.points=first,.count=2,.way=ARGAND_TEXT_WAY_CURVED,.wait_us=20000,.speed=70,.easing=ARGAND_SINE,.repeat=2,.glyphs=stars,
        .glyph_count=3,.glyph_us=30000,.colors=warm,.color_count=3,.color_us=50000,.dim=.4},
        {.way=ARGAND_TEXT_WAY_AROUND,.turns=1,.turns_step=-1,.counter=true,.duration_us=300000,.easing=ARGAND_SPRING}};
    const ArgandTextLeg flight = {.duration_us=200000}, drop = {.speed=30};
    const ArgandTextExtra extras[] = {
        {.glyphs=dot,.glyph_count=1,.count=5,.path={.start={.offset={9,-3}},.legs=&flight,.count=1},.start_us=10000,.step_us=30000,.jitter_us=9000,.colors=&blue,.color_count=1,.dim=.3},
        {.glyphs=stars,.glyph_count=1,.glyph_us=20000,.count=2,.writes=true,.offset={1,-1}}};
    const ArgandTextEffect all = {.seed=9,.delay_us=5000,.order=ARGAND_TEXT_EFFECT_RINGS,.order_from={-1,.5},.order_reverse=true,.order_span_us=250000,
        .path={.start=start,.legs=legs,.count=2,.group=ARGAND_TEXT_GROUP_WORD,.rings=3,.shown=true,.fade=.2},
        .light={.count=2,.radius=5,.soft=.5,.rest=.2,.color={255,255,200,90},.wander_us=300000,.duration_us=700000,.open_us=200000,.flash_every_us=400000,.flash_us=90000},
        .sparks={.count=3,.every=2,.life_us=250000,.speed=20,.spread_degrees=90,.gravity=12,.glyphs=dot,.glyph_count=1,.colors=warm,.color_count=3},
        .extras=extras,.extra_count=2};
    CHECK(scene_paints("\"seed\":9,\"delayUs\":5000,\"order\":\"rings\",\"orderFrom\":{\"x\":-1,\"y\":0.5},\"orderReverse\":true,\"orderSpanUs\":250000,"
        "\"path\":{\"start\":{\"across\":\"box\",\"down\":\"ring\",\"share\":{\"x\":1.2,\"y\":-0.5},\"offset\":{\"x\":2,\"y\":-1},\"scatter\":{\"x\":6,\"y\":2},"
        "\"stray\":{\"x\":2,\"y\":1},\"radius\":5,\"angle\":40,\"angleScatter\":70},\"legs\":[{\"points\":[{\"across\":\"here\",\"down\":\"other-row\",\"share\":{\"x\":0.5},"
        "\"offset\":{\"y\":2}},{\"across\":\"other\",\"offset\":{\"x\":1,\"y\":-2}}],\"way\":\"curved\",\"waitUs\":20000,\"speed\":70,\"easing\":\"sine\",\"repeat\":2,"
        "\"glyphs\":[\"*\",\"\",\"+\"],\"glyphUs\":30000,\"colors\":[\"#ffc85a\",\"#ff5a1478\",\"#5a140a00\"],\"colorUs\":50000,\"dim\":0.4},"
        "{\"way\":\"around\",\"turns\":1,\"turnsStep\":-1,\"counter\":true,\"durationUs\":300000,\"easing\":\"spring\"}],\"group\":\"word\",\"rings\":3,\"shown\":true,\"fade\":0.2},"
        "\"light\":{\"count\":2,\"radius\":5,\"soft\":0.5,\"rest\":0.2,\"color\":\"#ffffc85a\",\"wanderUs\":300000,\"durationUs\":700000,\"openUs\":200000,\"flashEveryUs\":400000,\"flashUs\":90000},"
        "\"sparks\":{\"count\":3,\"every\":2,\"lifeUs\":250000,\"speed\":20,\"spread\":90,\"gravity\":12,\"glyphs\":[\"o\"],\"colors\":[\"#ffc85a\",\"#ff5a1478\",\"#5a140a00\"]},"
        "\"extras\":[{\"glyphs\":[\"o\"],\"count\":5,\"path\":{\"start\":{\"offset\":{\"x\":9,\"y\":-3}},\"legs\":[{\"durationUs\":200000}]},\"startUs\":10000,\"stepUs\":30000,\"jitterUs\":9000,"
        "\"colors\":[\"#0000ff\"],\"dim\":0.3},{\"glyphs\":[\"*\"],\"glyphUs\":20000,\"count\":2,\"writes\":true,\"offset\":{\"x\":1,\"y\":-1}}]",&all) >= 8);
    /* Each order by its word. */
    static const char *const orders[] = {"rows","columns","diagonals","rings","spiral","random","spread"};
    for (unsigned k = 0; k < COUNT(orders); ++k) {
        char json[256];
        const ArgandTextEffect e = {.order=(ArgandTextEffectOrder)(ARGAND_TEXT_EFFECT_ROWS+k),.order_span_us=400000,.path={.start={.offset={3,1}},.legs=&drop,.count=1}};
        snprintf(json,sizeof json,"\"order\":\"%s\",\"orderSpanUs\":400000,\"path\":{\"start\":{\"offset\":{\"x\":3,\"y\":1}},\"legs\":[{\"speed\":30}]}",orders[k]);
        CHECK(scene_paints(json,&e) >= 8);
    }
    /* What a scene refuses, and one change while it runs. */
    static const char *const bad[] = {"\"order\":\"sideways\"","\"path\":{\"legs\":[{\"way\":\"home\"}]}","\"path\":{\"start\":{\"across\":\"there\"}}",
        "\"path\":{\"legs\":[{\"repeat\":65}]}","\"path\":{\"fade\":2}","\"path\":{\"rings\":65}","\"light\":{\"count\":17}","\"light\":{\"soft\":1.5}","\"sparks\":{\"count\":17}",
        "\"extras\":[{\"count\":1025,\"glyphs\":[\"o\"]}]","\"path\":{\"legs\":[{\"dim\":-1}]}","\"path\":{\"speed\":3}"};
    for (unsigned k = 0; k < COUNT(bad); ++k) CHECK(!scene_of(bad[k]));
}

/* The effect every language's test builds from its own words, and what it has
 * to look like. A change here has to be made in all of them. */
static void languages(void)
{
    static const ArgandByteView x[] = {TEXT("x")}, caret[] = {TEXT("^")}, bar[] = {TEXT("|")};
    const ArgandTextLeg legs[] = {{.duration_us=100,.glyphs=x,.glyph_count=1,.colors=&red,.color_count=1},{.duration_us=100}};
    const ArgandTextExtra extras[] = {{.glyphs=bar,.glyph_count=1,.writes=true,.offset={6,0}}};
    const ArgandTextEffect effect = {
        .path={.start={.offset={4,0}},.legs=legs,.count=2,.shown=true},
        .sparks={.count=1,.every=2,.life_us=100,.speed=.001,.glyphs=caret,.glyph_count=1},
        .extras=extras,.extra_count=1
    };
    static const struct { ArgandTimeUs at; const char *row; } frames[] = {{50,"    xx |"}, {150,"  ab   |"}, {250,"^b      "}, {300,"ab      "}};
    ArgandTextLayout *layout = layout_of("ab");
    Screen screen = screen_new();
    for (size_t i = 0; i < COUNT(frames); ++i) {
        paint(&screen,layout,&effect,plain(frames[i].at));
        char row[9] = {0};
        for (int32_t c = 0; c < 8; ++c) row[c] = cell(&screen,10+c,4).glyph.count ? cell(&screen,10+c,4).glyph.data[0] : ' ';
        if (strcmp(row,frames[i].row)) fprintf(stderr,"languages at %d: \"%s\"\n",(int)frames[i].at,row);
        CHECK(!strcmp(row,frames[i].row));
        if (!i) { const ArgandCellView first = cell(&screen,14,4); CHECK(!memcmp(&first.style.foreground,&red,sizeof red)); }
    }
    CHECK(length("ab",&effect) == 300);
    argand_text_layout_destroy(layout);
    argand_frame_destroy(screen.frame);
}

int main(void)
{
    orders();
    places();
    groups();
    ways();
    looks();
    lights();
    sparks_and_extras();
    whole();
    refusals();
    views();
    scenes();
    languages();
    puts("text path ok");
    return 0;
}
