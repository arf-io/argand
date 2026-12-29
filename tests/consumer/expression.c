#include <argand/expression.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr,"expression consumer line %d: %s\n",__LINE__,#condition); \
    exit(EXIT_FAILURE); \
} } while (0)

static ArgandStore *store;
static ArgandJsonWriter *out;

static ArgandJson *doc(const char *text)
{
    ArgandJson *json = NULL;
    if (argand_json_parse(NULL,(ArgandByteView){text,strlen(text)},NULL,&json,NULL)) {
        fprintf(stderr,"bad test JSON %s\n",text);
        exit(EXIT_FAILURE);
    }
    return json;
}

/* Evaluate under a language; NULL expected means compile or evaluation fails. */
static void expect(ArgandExpressionLanguage language, const char *source, const char *expected,
                   const ArgandExpressionIntent *intent, const ArgandExpressionHost *host)
{
    ArgandJson *json = doc(source);
    ArgandExpression *e = NULL;
    ArgandResult r = argand_expression_compile(NULL,store,language,json,0,host,&e);
    argand_json_writer_reset(out);
    if (!r) r = argand_expression_evaluate(e,store,intent,host,out);
    const ArgandByteView v = argand_json_writer_view(out);
    const bool ok = expected ? r == ARGAND_RESULT_OK && v.count == strlen(expected) && !memcmp(v.data,expected,v.count) : r != ARGAND_RESULT_OK;
    if (!ok) {
        fprintf(stderr,"%s %s: expected %s, got %d %.*s\n",language ? "data" : "numeric",source,
                expected ? expected : "failure",(int)r,(int)v.count,v.data);
        exit(EXIT_FAILURE);
    }
    argand_expression_destroy(e);
    argand_json_destroy(json);
}
#define NUM(s, e) expect(ARGAND_EXPRESSION_NUMERIC,s,e,NULL,NULL)
#define DATA(s, e) expect(ARGAND_EXPRESSION_DATA,s,e,NULL,NULL)

static ArgandResult host_compile(void *context, const ArgandJson *json, uint32_t token, bool *claimed, bool *numeric,
                                 uint64_t *reference)
{
    (void)context;
    const uint32_t clock = argand_json_field(json,token,"clock");
    if (clock != ARGAND_JSON_NONE) { *claimed = true; *numeric = true; *reference = 1; return ARGAND_RESULT_OK; }
    const uint32_t name = argand_json_field(json,token,"name");
    if (name != ARGAND_JSON_NONE) { *claimed = true; *numeric = false; *reference = 2; return ARGAND_RESULT_OK; }
    return ARGAND_RESULT_OK;
}

static ArgandResult host_evaluate(void *context, const ArgandJson *json, uint32_t token, uint64_t reference, ArgandJsonWriter *w)
{
    (void)context;
    if (reference == 2 && argand_json_field(json,token,"name") == ARGAND_JSON_NONE) return ARGAND_RESULT_INVALID_ARGUMENT;
    return reference == 1 ? argand_json_write_number(w,1500) : argand_json_write_text(w,"lamp");
}

int main(void)
{
    CHECK(argand_store_create(NULL,&store) == ARGAND_RESULT_OK);
    CHECK(argand_json_writer_create(NULL,0,&out) == ARGAND_RESULT_OK);
    uint32_t a, b, flag, name, data;
    CHECK(argand_store_define(store,"/a",ARGAND_DATA_NUMBER,(ArgandByteView){"2",1},&a) == ARGAND_RESULT_OK && a == 0);
    CHECK(argand_store_define(store,"/b",ARGAND_DATA_NUMBER,(ArgandByteView){0},&b) == ARGAND_RESULT_OK && b == 1);
    CHECK(argand_store_define(store,"/a",ARGAND_DATA_NUMBER,(ArgandByteView){0},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_store_define(store,"rel",ARGAND_DATA_NUMBER,(ArgandByteView){0},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_store_define(store,"/big",ARGAND_DATA_NUMBER,(ArgandByteView){"1e13",4},NULL) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_store_define(store,"/flag",ARGAND_DATA_BOOLEAN,(ArgandByteView){"true",4},&flag) == ARGAND_RESULT_OK);
    CHECK(argand_store_define(store,"/name",ARGAND_DATA_STRING,(ArgandByteView){"\"Lu\\u0063\"",10},&name) == ARGAND_RESULT_OK);
    CHECK(argand_store_define(store,"/bad",ARGAND_DATA_STRING,(ArgandByteView){"3",1},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    const char *payload = "{\"list\":[10,20,{\"k~/\":5}],\"s\":\"x\"}";
    CHECK(argand_store_define(store,"/data",ARGAND_DATA_JSON,(ArgandByteView){payload,strlen(payload)},&data) == ARGAND_RESULT_OK);
    CHECK(argand_store_define(store,"/deep",ARGAND_DATA_JSON,(ArgandByteView){"[[[[[[[[1]]]]]]]]",17},NULL) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_store_set_number(store,b,1e12) == ARGAND_RESULT_OK && argand_store_set_number(store,b,1.5e12) == ARGAND_RESULT_OUT_OF_RANGE);
    CHECK(argand_store_set_number(store,flag,1) == ARGAND_RESULT_INVALID_ARGUMENT);
    CHECK(argand_store_set_number(store,b,-3) == ARGAND_RESULT_OK);

    /* Numeric language: every operator and its failure modes. */
    NUM("3","3");
    NUM("1e13",NULL);
    NUM("{\"add\":[1,2,3.5]}","6.5");
    NUM("{\"add\":[1]}",NULL);
    NUM("{\"subtract\":[{\"path\":\"/a\"},5]}","-3");
    NUM("{\"subtract\":[1,2,3]}",NULL);
    NUM("{\"multiply\":[{\"path\":\"/b\"},{\"path\":\"/a\"},2]}","-12");
    NUM("{\"divide\":[1,0]}",NULL);
    NUM("{\"divide\":[1,4]}","0.25");
    NUM("{\"min\":[4,-2,9]}","-2");
    NUM("{\"max\":[4,-2,9]}","9");
    NUM("{\"negate\":4}","-4");
    NUM("{\"abs\":{\"negate\":0}}","0");
    NUM("{\"abs\":-7}","7");
    NUM("{\"clamp\":{\"value\":5,\"min\":0,\"max\":2}}","2");
    NUM("{\"clamp\":{\"value\":5,\"min\":3,\"max\":2}}",NULL);
    NUM("{\"floor\":-0.5}","-1");
    NUM("{\"ceil\":-0.5}","-0.0");
    NUM("{\"round\":-2.5}","-2");
    NUM("{\"round\":2.5}","3");
    NUM("{\"lerp\":{\"from\":2,\"to\":4,\"amount\":0.25}}","2.5");
    NUM("{\"remap\":{\"value\":5,\"inMin\":0,\"inMax\":10,\"outMin\":100,\"outMax\":200}}","150");
    NUM("{\"remap\":{\"value\":5,\"inMin\":1,\"inMax\":1,\"outMin\":0,\"outMax\":1}}",NULL);
    NUM("{\"convert\":{\"value\":212,\"from\":\"fahrenheit\",\"to\":\"celsius\"}}","100.00000000000005684341886080801486968994140625");
    NUM("{\"convert\":{\"value\":1,\"from\":\"meters\",\"to\":\"seconds\"}}",NULL);
    NUM("{\"multiply\":[1000000,1000000,2]}",NULL);
    NUM("{\"path\":\"/flag\"}",NULL);
    NUM("{\"path\":\"/missing\"}",NULL);
    NUM("{\"add\":[1,2],\"extra\":1}",NULL);
    NUM("{\"intentField\":\"value\"}",NULL);
    NUM("\"text\"",NULL);

    /* Data language. */
    DATA("\"text\"","\"text\"");
    DATA("[1]",NULL);
    DATA("{\"literal\":[1,{\"a\":2}]}","[1,{\"a\":2}]");
    DATA("{\"path\":\"/name\"}","\"Lu\\u0063\"");
    DATA("{\"path\":\"/data\",\"pointer\":\"/list/2/k~0~1\"}","5");
    DATA("{\"path\":\"/data\",\"pointer\":\"/list/01\"}",NULL);
    DATA("{\"path\":\"/a\",\"pointer\":\"\"}",NULL);
    DATA("{\"concat\":[{\"path\":\"/name\"},\"-\",\"\\u00e9\"]}","\"Lu\\u0063-\\u00e9\"");
    DATA("{\"concat\":[\"a\",1]}",NULL);

    /* A number as text: the shortest form, or a fixed count of decimals. */
    DATA("{\"text\":12.5}","\"12.5\"");
    DATA("{\"text\":{\"path\":\"/a\"}}","\"2\"");
    DATA("{\"text\":0.1}","\"0.1\"");
    DATA("{\"text\":-14.2}","\"-14.2\"");
    DATA("{\"text\":{\"add\":[0.1,0.2]}}","\"0.30000000000000004\"");
    DATA("{\"text\":0.00001}","\"0.00001\"");
    DATA("{\"text\":120000}","\"120000\"");
    DATA("{\"text\":999999999999.5}","\"999999999999.5\"");
    DATA("{\"text\":-0.0}","\"0\"");
    DATA("{\"text\":{\"multiply\":[{\"path\":\"/a\"},1.5]},\"decimals\":2}","\"3.00\"");
    DATA("{\"concat\":[\"Wind \",{\"text\":31.25,\"decimals\":1},\" kn\"]}","\"Wind 31.3 kn\"");
    DATA("{\"text\":-0.04,\"decimals\":1}","\"0.0\"");
    DATA("{\"text\":-0.06,\"decimals\":1}","\"-0.1\"");
    DATA("{\"text\":0.996,\"decimals\":2}","\"1.00\"");
    DATA("{\"text\":-2.5,\"decimals\":0}","\"-3\"");
    DATA("{\"text\":999999999999,\"decimals\":9}","\"999999999999.000000000\"");
    DATA("{\"text\":0.000000001,\"decimals\":9}","\"0.000000001\"");
    DATA("{\"text\":\"a\"}",NULL);
    DATA("{\"text\":true}",NULL);
    DATA("{\"text\":1,\"decimals\":10}",NULL);
    DATA("{\"text\":1,\"decimals\":-1}",NULL);
    DATA("{\"text\":1,\"decimals\":1.5}",NULL);
    DATA("{\"text\":1,\"decimals\":\"2\"}",NULL);
    DATA("{\"text\":1,\"places\":2}",NULL);
    DATA("{\"decimals\":2}",NULL);
    NUM("{\"text\":1}",NULL);
    DATA("{\"and\":[true,false,true]}","false");
    DATA("{\"or\":[false,true]}","true");
    DATA("{\"and\":[false,1]}",NULL);           /* no short circuit */
    DATA("{\"not\":false}","true");
    DATA("{\"equal\":[{\"literal\":{\"x\":[1,\"A\"],\"y\":null}},{\"object\":{\"y\":null,\"x\":{\"array\":[1.0,\"\\u0041\"]}}}]}","true");
    DATA("{\"equal\":[1,\"1\"]}","false");
    DATA("{\"if\":{\"condition\":true,\"then\":1,\"else\":{\"divide\":[1,0]}}}","1");  /* lazy */
    DATA("{\"if\":{\"condition\":1,\"then\":1,\"else\":2}}",NULL);
    DATA("{\"array\":[]}","[]");
    DATA("{\"array\":[{\"add\":[0.1,0.2]},true]}","[0.3000000000000000444089209850062616169452667236328125,true]");
    DATA("{\"object\":{\"k\":{\"path\":\"/flag\"}}}","{\"k\":true}");
    DATA("{\"lessThan\":[1,2]}","true");
    DATA("{\"lessOrEqual\":[2,2]}","true");
    DATA("{\"greaterThan\":[1,2]}","false");
    DATA("{\"greaterOrEqual\":[2,3]}","false");
    DATA("{\"lessThan\":[1,\"2\"]}",NULL);
    DATA("{\"add\":[{\"path\":\"/data\",\"pointer\":\"/list/0\"},1]}","11");
    DATA("{\"add\":[{\"path\":\"/name\"},1]}",NULL);
    DATA("1e50","1e50");
    DATA("{\"add\":[1e50,1]}",NULL);
    DATA("{\"intentPath\":\"/x\"}",NULL);

    /* Intents. */
    ArgandJson *intent_payload = doc("{\"x\":4,\"tag\":\"go\"}");
    const ArgandExpressionIntent intent = {.id=7,.message_sequence=2,.at_us=1000,.value=3.5,.message_id=0,.action_id=0,.payload=intent_payload};
    expect(ARGAND_EXPRESSION_NUMERIC,"{\"add\":[{\"intentField\":\"value\"},{\"intentField\":\"id\"},{\"intentPath\":\"/x\"}]}","14.5",&intent,NULL);
    expect(ARGAND_EXPRESSION_NUMERIC,"{\"intentField\":\"atUs\"}","1000",&intent,NULL);
    expect(ARGAND_EXPRESSION_DATA,"{\"intentPath\":\"/tag\"}","\"go\"",&intent,NULL);
    expect(ARGAND_EXPRESSION_DATA,"{\"multiply\":[{\"intentPath\":\"/x\"},2]}","8",&intent,NULL);
    expect(ARGAND_EXPRESSION_NUMERIC,"{\"intentPath\":\"/tag\"}",NULL,&intent,NULL);

    /* Host leaves: a numeric clock inside arithmetic, a text leaf in concat. */
    const ArgandExpressionHost host = {.context=NULL,.compile=host_compile,.evaluate=host_evaluate};
    expect(ARGAND_EXPRESSION_NUMERIC,"{\"divide\":[{\"clock\":\"ms\"},1000]}","1.5",NULL,&host);
    expect(ARGAND_EXPRESSION_DATA,"{\"concat\":[{\"name\":1},\"!\"]}","\"lamp!\"",NULL,&host);
    expect(ARGAND_EXPRESSION_NUMERIC,"{\"name\":1}",NULL,NULL,&host);

    /* Bounds: 31 nodes and 8 levels. */
    DATA("{\"add\":[1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1]}","16");
    NUM("{\"add\":[{\"add\":[1,1,1,1,1,1,1,1,1,1,1,1,1,1,1]},{\"add\":[1,1,1,1,1,1,1,1,1,1,1,1,1]}]}","28");
    NUM("{\"add\":[{\"add\":[1,1,1,1,1,1,1,1,1,1,1,1,1,1,1]},{\"add\":[1,1,1,1,1,1,1,1,1,1,1,1,1,1]}]}",NULL);

    /* The levels are the formula's, not those of the JSON it is written in: eight operators, each an object and a list. */
    #define OF7(x) "{\"add\":[1,{\"add\":[1,{\"add\":[1,{\"add\":[1,{\"add\":[1,{\"add\":[1,{\"add\":[1," x "]}]}]}]}]}]}]}"
    NUM(OF7("{\"path\":\"/a\"}"),"9");
    DATA(OF7("{\"path\":\"/a\"}"),"9");
    DATA(OF7("{\"negate\":1}"),NULL);
    expect(ARGAND_EXPRESSION_DATA,"{\"multiply\":[{\"max\":[0,{\"floor\":{\"divide\":[{\"clock\":\"ms\"},1000]}}]},1000]}","1000",NULL,&host);
    /* A literal has the eight levels of a value, wherever it stands. */
    DATA("{\"literal\":[[[[[[[1]]]]]]]}","[[[[[[[1]]]]]]]");
    DATA("{\"if\":{\"condition\":true,\"then\":{\"literal\":[[[[[[[1]]]]]]]},\"else\":0}}","[[[[[[[1]]]]]]]");
    DATA("{\"literal\":[[[[[[[[1]]]]]]]]}",NULL);
    #undef OF7

    /* A clone keeps slots; an expression sees the store it evaluates. */
    ArgandStore *copy;
    CHECK(argand_store_clone(store,&copy) == ARGAND_RESULT_OK);
    CHECK(argand_store_set_number(copy,a,10) == ARGAND_RESULT_OK && argand_store_number(store,a) == 2);
    CHECK(argand_store_find(copy,"/data") == data && argand_store_json(copy,data) != argand_store_json(store,data));
    argand_store_destroy(copy);

    /* Conditions with Schmitt hysteresis and every leaf evaluated. */
    ArgandJson *tree = doc("{\"any\":[{\"path\":\"/a\",\"comparison\":\"above\",\"value\":5,\"hysteresis\":1},"
                           "{\"not\":{\"path\":\"/b\",\"comparison\":\"between\",\"min\":-10,\"max\":0}}]}");
    ArgandCondition *c;
    CHECK(argand_condition_compile(NULL,store,tree,0,&c) == ARGAND_RESULT_OK && argand_condition_nodes(c) == 4);
    CHECK(argand_condition_uses_slot(c,a) && argand_condition_uses_slot(c,b) && !argand_condition_uses_slot(c,flag));
    CHECK(!argand_condition_evaluate(c,store,NULL));
    CHECK(argand_store_set_number(store,a,6) == ARGAND_RESULT_OK && argand_condition_evaluate(c,store,NULL));
    CHECK(argand_store_set_number(store,a,4.5) == ARGAND_RESULT_OK && argand_condition_evaluate(c,store,NULL));  /* held by hysteresis */
    CHECK(argand_store_set_number(store,a,4) == ARGAND_RESULT_OK && !argand_condition_evaluate(c,store,NULL));
    CHECK(argand_store_set_number(store,a,4.5) == ARGAND_RESULT_OK && !argand_condition_evaluate(c,store,NULL));
    bool states[8];
    CHECK(argand_condition_state(c,states,8) == 4 && !states[0] && !states[1] && states[3] && !states[2]);
    argand_condition_destroy(c);
    argand_json_destroy(tree);
    static const char *const invalid[] = {
        "{\"path\":\"/a\",\"comparison\":\"equal\",\"value\":1,\"hysteresis\":1}",
        "{\"path\":\"/a\",\"comparison\":\"between\",\"min\":2,\"max\":1}",
        "{\"path\":\"/a\",\"comparison\":\"above\",\"value\":2000000}",
        "{\"path\":\"/flag\",\"comparison\":\"above\",\"value\":0}",
        "{\"all\":[],\"any\":[]}",
        "{\"all\":[]}",
        "{\"intentValue\":{\"comparison\":\"above\",\"value\":0,\"hysteresis\":1}}",
        "{\"path\":\"/a\",\"comparison\":\"sideways\",\"value\":0}",
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; i++) {
        ArgandJson *j = doc(invalid[i]);
        c = NULL;
        CHECK(argand_condition_compile(NULL,store,j,0,&c) == ARGAND_RESULT_INVALID_ARGUMENT && !c);
        argand_json_destroy(j);
    }
    ArgandJson *iv = doc("{\"intentValue\":{\"comparison\":\"at-least\",\"value\":3}}");
    CHECK(argand_condition_compile(NULL,store,iv,0,&c) == ARGAND_RESULT_OK && argand_condition_uses_intent(c));
    CHECK(argand_condition_evaluate(c,store,&intent) && !argand_condition_evaluate(c,store,NULL));
    argand_condition_destroy(c);
    argand_json_destroy(iv);

    argand_json_destroy(intent_payload);
    argand_json_writer_destroy(out);
    argand_store_destroy(store);
    puts("expression ok");
    return 0;
}
