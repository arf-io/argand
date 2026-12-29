/* The stock text transitions whose letters leave their place: each a row of
 * data for <argand/text_path.h>, which a run's options stretch. */
#include <math.h>
#include <string.h>

#include "text_transition_internal.h"

#define COUNT(list) (sizeof(list)/sizeof *(list))
#define GLYPH(text) {(text),sizeof(text)-1}
#define HOME ARGAND_TEXT_PLACE_HOME
#define BOX ARGAND_TEXT_PLACE_BOX
#define RING ARGAND_TEXT_PLACE_RING
#define HERE ARGAND_TEXT_PLACE_HERE
#define OTHER ARGAND_TEXT_PLACE_OTHER
#define LEGS(list) .legs = (list), .count = COUNT(list)
#define POINTS(list) .points = (list), .count = COUNT(list)
#define GLYPHS(list) .glyphs = (list), .glyph_count = COUNT(list)
#define COLORS(list) .colors = (list), .color_count = COUNT(list)

typedef struct Stock {
    const char *name, *description;
    ArgandTextEffectOrder order;
    ArgandTimeUs span_us;           /* From the first beginning to the last, unless a stagger is asked for. */
    ArgandTimeUs typical_us;        /* What a letter takes, for the options' variation. */
    ArgandTextPath path;
    ArgandTextLight light;
    ArgandTextSparks sparks;
    const ArgandTextExtra *extra;
} Stock;

/* The marks are one column wide under every width policy. */
static const ArgandByteView flecks[] = {GLYPH("*"),GLYPH("+"),GLYPH("\xe2\x88\x99")};
static const ArgandByteView ink[] = {GLYPH("\xe2\x88\x99"),GLYPH(":"),GLYPH("\xe2\x81\x98")};
static const ArgandByteView drop[] = {GLYPH("|")}, splash[] = {GLYPH("'"),GLYPH(".")}, slanting[] = {GLYPH("/")};
static const ArgandByteView tail[] = {GLYPH("*"),GLYPH("+"),GLYPH("-"),GLYPH("-"),GLYPH("\xe2\x88\x99")};
static const ArgandByteView block[] = {GLYPH("\xe2\x96\xae")};

static const ArgandRgba white[] = {{255,255,255,255},{255,255,255,0}};
static const ArgandRgba cooling[] = {{255,255,255,255},{255,214,110,255},{240,96,32,200},{150,30,20,0}};
static const ArgandRgba glowing[] = {{255,255,255,255},{255,214,110,255},{240,96,32,255},{150,40,30,255}};
static const ArgandRgba water[] = {{130,170,255,255},{130,170,255,220}}, rain[] = {{120,140,180,200}}, printed[] = {{255,255,255,220},{255,255,255,0}};
static const ArgandRgba head[] = {{235,235,235,255}};

static const ArgandTextWaypoint bow[] = {{.across=HERE,.down=HERE,.share={.5,.5},.stray={9,4}}};
static const ArgandTextWaypoint aside[] = {{.across=HERE,.down=HERE,.share={.5,.5},.stray={3,2}}};
static const ArgandTextWaypoint jitter[] = {{.scatter={6,0}}};
static const ArgandTextWaypoint round_it[] = {{.across=RING,.down=RING}};
static const ArgandTextWaypoint gust[] = {{.across=HERE,.down=HERE,.share={.6,.6},.stray={4,3}}};
static const ArgandTextWaypoint swarming[] = {
    {.across=BOX,.down=BOX,.share={.7,.9},.scatter={8,4},.stray={2,1}},
    {.across=BOX,.down=BOX,.share={-.8,.6},.scatter={8,4},.stray={3,1}},
    {.across=BOX,.down=BOX,.share={-.2,-1},.scatter={8,4},.stray={2,1}}};
static const ArgandTextWaypoint floor_of[] = {{.down=BOX,.share={0,1},.offset={0,2},.stray={2,0}}};

static const ArgandTextLeg gathering[] = {{POINTS(bow),.way=ARGAND_TEXT_WAY_CURVED,.duration_us=1100000,.easing=ARGAND_CUBIC_IN_OUT}};
static const ArgandTextLeg bursting[] = {{.duration_us=1100000,.easing=ARGAND_SPRING,COLORS(white)}};
static const ArgandTextLeg tumbling[] = {{.duration_us=1100000,.easing=ARGAND_BOUNCE_OUT}};
static const ArgandTextLeg orbiting[] = {{.way=ARGAND_TEXT_WAY_AROUND,.turns=1,.duration_us=1600000,.easing=ARGAND_EASE_OUT}};
static const ArgandTextLeg trading[] = {{POINTS(aside),.way=ARGAND_TEXT_WAY_CURVED,.duration_us=1200000,.easing=ARGAND_CUBIC_IN_OUT}};
static const ArgandTextLeg cools[] = {{.duration_us=600000,COLORS(cooling)}};
static const ArgandTextLeg soaking[] = {{.duration_us=350000,GLYPHS(ink)}};
static const ArgandTextLeg jittering[] = {{POINTS(jitter),.duration_us=70000,.easing=ARGAND_STEP_END,.repeat=5},{.duration_us=140000,.easing=ARGAND_EASE_OUT}};
static const ArgandTextLeg turning[] = {
    {POINTS(round_it),.way=ARGAND_TEXT_WAY_AROUND,.turns=1,.turns_step=1,.counter=true,.duration_us=2200000},
    {.duration_us=800000,.easing=ARGAND_CUBIC_IN_OUT}};
static const ArgandTextLeg raining[] = {{.speed=44,.easing=ARGAND_LINEAR,GLYPHS(drop),COLORS(water)}};
static const ArgandTextLeg storming[] = {{POINTS(gust),.way=ARGAND_TEXT_WAY_CURVED,.duration_us=900000,.easing=ARGAND_EASE_OUT}};
static const ArgandTextLeg flying[] = {{POINTS(swarming),.way=ARGAND_TEXT_WAY_CURVED,.duration_us=2400000,.easing=ARGAND_EASE_IN_OUT}};
static const ArgandTextLeg shuffling[] = {{.duration_us=900000,.easing=ARGAND_CUBIC_IN_OUT}};
static const ArgandTextLeg printing[] = {{.duration_us=160000,COLORS(printed)}};
static const ArgandTextLeg falling[] = {
    {POINTS(floor_of),.duration_us=900000,.easing=ARGAND_BOUNCE_OUT},{.wait_us=400000,.duration_us=1100000,.easing=ARGAND_SPRING}};
static const ArgandTextLeg pouring[] = {{.speed=70}};

static const ArgandTextExtra comet_head = {GLYPHS(tail),.count=5,.writes=true,COLORS(glowing),.dim=.6};
static const ArgandTextExtra print_head = {GLYPHS(block),.count=1,.writes=true,COLORS(head)};
static const ArgandTextExtra slanting_rain = {GLYPHS(slanting),.count=70,.step_us=30000,.jitter_us=60000,COLORS(rain),
    .path={.start={.down=BOX,.share={0,-1},.offset={5,-5}},LEGS(pouring)}};

static const Stock stocks[] = {
    {.name="gather",.description="Letters fly in from far around on curved ways of their own.",
     .order=ARGAND_TEXT_EFFECT_RANDOM,.span_us=700000,.typical_us=1100000,
     .path={.start={.across=RING,.down=RING,.angle_scatter_degrees=180},LEGS(gathering),.fade=.3}},
    {.name="burst",.description="All letters fly out of the middle at once and swing into place.",
     .order=ARGAND_TEXT_EFFECT_RINGS,.typical_us=1100000,.path={.start={.across=BOX,.down=BOX},LEGS(bursting)}},
    {.name="tumble",.description="Letters fall from above in a seeded order and bounce.",
     .order=ARGAND_TEXT_EFFECT_RANDOM,.span_us=800000,.typical_us=1100000,.path={.start={.offset={0,-13},.stray={3,3}},LEGS(tumbling),.fade=.15}},
    {.name="orbit-in",.description="Letters circle the text once and settle.",
     .order=ARGAND_TEXT_EFFECT_RANDOM,.span_us=500000,.typical_us=1600000,
     .path={.start={.across=RING,.down=RING,.angle_scatter_degrees=180},LEGS(orbiting),.fade=.25}},
    {.name="trade-places",.description="The letters stand in each other's places and change back.",
     .order=ARGAND_TEXT_EFFECT_RANDOM,.span_us=900000,.typical_us=1200000,.path={.start={.across=OTHER,.down=OTHER},LEGS(trading),.shown=true}},
    {.name="comet",.description="One light runs along the lines and writes them; what it wrote cools behind it.",
     .order=ARGAND_TEXT_EFFECT_VISUAL,.span_us=1600000,.typical_us=600000,.path={LEGS(cools)},
     .sparks={.count=1,.every=2,.life_us=350000,.speed=10,GLYPHS(flecks),COLORS(cooling)},.extra=&comet_head},
    {.name="spread",.description="The text soaks in like ink, from one letter to its neighbors.",
     .order=ARGAND_TEXT_EFFECT_SPREAD,.span_us=1400000,.typical_us=350000,.path={LEGS(soaking)}},
    {.name="line-jitter",.description="Whole lines jump sideways a few times, then lock.",
     .order=ARGAND_TEXT_EFFECT_ROWS,.span_us=300000,.typical_us=490000,.path={.start={.scatter={6,0}},LEGS(jittering),.group=ARGAND_TEXT_GROUP_ROW}},
    {.name="spotlights",.description="Three lights wander over the dark text, then open until all is lit.",
     .order=ARGAND_TEXT_EFFECT_LOGICAL,.typical_us=2600000,.light={.count=3,.soft=.4,.duration_us=2600000,.open_us=900000}},
    {.name="rings",.description="The letters turn in four rings, each with its own speed and direction, then go home.",
     .order=ARGAND_TEXT_EFFECT_LOGICAL,.typical_us=3000000,.path={.start={.across=RING,.down=RING},LEGS(turning),.rings=4,.fade=.1}},
    {.name="rain-in",.description="Drops fall, and where one lands it splashes and leaves its letter.",
     .order=ARGAND_TEXT_EFFECT_RANDOM,.span_us=1500000,.typical_us=600000,.path={.start={.down=BOX,.share={0,-1},.offset={0,-13}},LEGS(raining)},
     .sparks={.count=2,.life_us=250000,.speed=8,.spread_degrees=120,.gravity=30,GLYPHS(splash),COLORS(water)}},
    {.name="storm",.description="A storm drives the letters in from the right, through slanting rain and lightning.",
     .order=ARGAND_TEXT_EFFECT_RANDOM,.span_us=1800000,.typical_us=900000,
     .path={.start={.across=BOX,.share={1,0},.offset={10,-4},.stray={8,4}},LEGS(storming),.fade=.2},
     .light={.rest=.35,.flash_every_us=900000,.flash_us=180000,.open_us=300000},.extra=&slanting_rain},
    {.name="swarm",.description="Words fly in as swarms, over and around the text, and settle.",
     .order=ARGAND_TEXT_EFFECT_LOGICAL,.span_us=500000,.typical_us=2400000,
     .path={.start={.across=BOX,.down=BOX,.share={1.2,-1.4},.scatter={16,6},.stray={3,2}},LEGS(flying),.group=ARGAND_TEXT_GROUP_WORD,.fade=.1}},
    {.name="row-shuffle",.description="The lines stand in the wrong order and slide into the right one.",
     .order=ARGAND_TEXT_EFFECT_ROWS,.span_us=500000,.typical_us=900000,
     .path={.start={.down=ARGAND_TEXT_PLACE_OTHER_ROW,.scatter={8,0}},LEGS(shuffling),.group=ARGAND_TEXT_GROUP_ROW,.shown=true}},
    {.name="print-head",.description="A print head runs along the lines and leaves the letters behind it.",
     .order=ARGAND_TEXT_EFFECT_VISUAL,.span_us=1800000,.typical_us=160000,.path={LEGS(printing)},.extra=&print_head},
    {.name="fall-and-return",.description="The text drops to the floor, lies there and springs back up.",
     .order=ARGAND_TEXT_EFFECT_RANDOM,.span_us=600000,.typical_us=2400000,.path={LEGS(falling),.shown=true}},
};

size_t argand_text_transition_path_count_(void) { return COUNT(stocks); }

void argand_text_transition_path_info_(size_t index, const char **name, const char **description)
{
    *name = stocks[index].name;
    *description = stocks[index].description;
}

static void stretch(ArgandTextWaypoint *point, const ArgandTextTransitionPathTune *tune)
{
    point->offset.x *= tune->across;
    point->scatter.x *= tune->across;
    point->stray.x *= tune->across;
    point->offset.y *= tune->down;
    point->scatter.y *= tune->down;
    point->stray.y *= tune->down;
    point->radius *= tune->down;
}

/* The stock's legs in the run's own memory, with the options in them. */
static void lay(const ArgandTextPath *stock, const ArgandTextTransitionPathTune *tune, ArgandTextTransitionPathRoom *room, ArgandTextPath *out)
{
    *out = *stock;
    stretch(&out->start,tune);
    out->start.offset.x += tune->wind;
    size_t used = 0;
    for (size_t i = 0; i < stock->count; ++i) {
        ArgandTextLeg leg = stock->legs[i];
        ArgandTextWaypoint *points = room->points + used;
        for (size_t k = 0; k < leg.count; ++k) {
            points[k] = leg.points[k];
            stretch(&points[k],tune);
        }
        used += leg.count;
        leg.points = leg.count ? points : NULL;
        if (tune->turned && leg.way == ARGAND_TEXT_WAY_AROUND) leg.turns = tune->turns;
        if (tune->eased) leg.easing = tune->easing;
        room->legs[i] = leg;
    }
    out->legs = stock->count ? room->legs : NULL;
}

void argand_text_transition_path_lay_(size_t index, const ArgandTextTransitionPathTune *tune, ArgandTextTransitionPathStore *store,
                                      ArgandTextEffect *effect)
{
    const Stock *stock = &stocks[index];
    lay(&stock->path,tune,&store->way,&effect->path);
    effect->order = tune->random ? ARGAND_TEXT_EFFECT_RANDOM : stock->order;
    effect->duration_us = tune->timed ? tune->duration_us : 0;
    if (tune->staggered) effect->schedule.stagger_us = tune->stagger_us;
    else effect->order_span_us = stock->span_us;
    const double typical = tune->timed ? (double)tune->duration_us : (double)stock->typical_us;
    effect->schedule.duration_variation_us = (ArgandTimeUs)(tune->variation*typical);
    effect->light = stock->light;
    if (tune->timed && stock->light.duration_us) effect->light.duration_us = tune->duration_us;
    effect->sparks = stock->sparks;
    if (stock->extra) {
        store->extra = *stock->extra;
        lay(&stock->extra->path,tune,&store->extra_way,&store->extra.path);
        effect->extras = &store->extra;
        effect->extra_count = 1;
    }
}
