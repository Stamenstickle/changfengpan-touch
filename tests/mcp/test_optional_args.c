#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "esp_mcp_item.h"
#include "esp_mcp_property_priv.h"
#include "esp_log.h"
#include "cJSON.h"
/* Generated verbatim from the compiled SDK: test the real dispatcher and
 * required-property logic, with real SDK property creation/storage. */
#include "mcp_args_under_test.h"

static void check(const char *args,const char *expected_limit,int points,bool success)
{
    esp_mcp_property_t *definitions[]={
        esp_mcp_property_create_with_range("winner",1,4),
        esp_mcp_property_create_with_int_and_range("points",0,0,99900),
        esp_mcp_property_create_with_string("limit",""),
        esp_mcp_property_create_with_int("han",11),
        esp_mcp_property_create_with_bool("enabled",true),
        esp_mcp_property_create_with_float("ratio",0.5f),
        esp_mcp_property_create_with_array("array","[1,2]"),
        esp_mcp_property_create_with_object("object","{\"a\":1}"),
    };
    cJSON *json=cJSON_Parse(args),*required=cJSON_CreateArray();
    esp_mcp_property_list_t *values=esp_mcp_property_list_create();
    esp_mcp_property_foreach_ctx_t context={.list=values,.arg=json};
    esp_mcp_property_foreach_ctx_t schema={.arg=required};
    bool passed=true;
    for(size_t i=0;i<sizeof(definitions)/sizeof(definitions[0]);++i) {
        assert(esp_mcp_tool_required_props_cb(definitions[i],&schema)==ESP_OK);
        if(passed && esp_mcp_tool_args_cb(definitions[i],&context)!=ESP_OK) passed=false;
        esp_mcp_property_destroy(definitions[i]);
    }
    assert(cJSON_GetArraySize(required)==1);
    assert(!strcmp(cJSON_GetArrayItem(required,0)->valuestring,"winner"));
    assert(passed==success);
    assert(context.has_error==!success);
    if(success) {
        assert(esp_mcp_property_list_get_property_int(values,"winner")==4);
        assert(esp_mcp_property_list_get_property_int(values,"points")==points);
        assert(!strcmp(esp_mcp_property_list_get_property_string(values,"limit"),expected_limit));
        assert(esp_mcp_property_list_get_property_int(values,"han")==11);
        assert(esp_mcp_property_list_get_property_bool(values,"enabled"));
        assert(esp_mcp_property_list_get_property_float(values,"ratio")==0.5f);
        assert(!strcmp(esp_mcp_property_list_get_property_array(values,"array"),"[1,2]"));
        assert(!strcmp(esp_mcp_property_list_get_property_object(values,"object"),"{\"a\":1}"));
    }
    cJSON_Delete(json);cJSON_Delete(required);esp_mcp_property_list_destroy(values);
}
int main(void)
{
    check("{\"winner\":4,\"limit\":\"baiman\"}","baiman",0,true);
    check("{\"winner\":4,\"limit\":\"sanbaiman\"}","sanbaiman",0,true);
    check("{\"winner\":4,\"points\":3900}","",3900,true);
    check("{\"limit\":\"sanbaiman\"}","",0,false);
    check("{\"winner\":4,\"points\":100000}","",0,false);
    puts("PASS real MCP dispatcher: optional defaults, required schema, bounds and named tiers");
    return 0;
}
