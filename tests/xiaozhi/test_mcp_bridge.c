// Exercise the actual firmware bridge with fake manager and network boundaries.
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "cJSON.h"
#include "esp_xiaozhi_mcp.h"
static esp_err_t manager_ret,send_ret;
static const char *response;
static int sent,released;
static char *wire;
esp_err_t esp_mcp_mgr_req_handle(esp_mcp_mgr_handle_t h,const char *ep,const uint8_t *in,uint16_t len,uint8_t **out,uint16_t *outlen)
{
    assert(h==7 && ep && in && len);
    *out=NULL;*outlen=0;
    if(response) {
        *outlen=(uint16_t)strlen(response);
        // Deliberately no NUL: the bridge must respect the supplied byte length.
        *out=malloc(*outlen ? *outlen : 1);assert(*out);
        memcpy(*out,response,*outlen);
    }
    return manager_ret;
}
esp_err_t esp_mcp_mgr_req_destroy_response(esp_mcp_mgr_handle_t h,uint8_t *buf)
{assert(h==7 && buf);free(buf);++released;return ESP_OK;}
esp_err_t esp_xiaozhi_transport_init(esp_xiaozhi_transport_handle_t *h) {*h=1;return ESP_OK;}
esp_err_t esp_xiaozhi_transport_deinit(esp_xiaozhi_transport_handle_t h) {(void)h;return ESP_OK;}
esp_err_t esp_xiaozhi_transport_stop(esp_xiaozhi_transport_handle_t h) {(void)h;return ESP_OK;}
esp_err_t esp_xiaozhi_transport_start(esp_xiaozhi_transport_handle_t h,bool mqtt,const esp_xiaozhi_transport_callbacks_t *c)
{(void)h;(void)mqtt;(void)c;return ESP_OK;}
esp_err_t esp_xiaozhi_transport_send_text(esp_xiaozhi_transport_handle_t h,const char *text)
{assert(h==1);++sent;free(wire);wire=malloc(strlen(text)+1);strcpy(wire,text);return send_ret;}
static void reset(const char *json,esp_err_t ret)
{response=json;manager_ret=ret;send_ret=ESP_OK;sent=released=0;free(wire);wire=NULL;}
static esp_err_t handle(void)
{return esp_xiaozhi_mcp_handle_message(7,"mcp_server","{}",2,"audio-session");}
int main(void)
{
    esp_mcp_transport_handle_t transport;
    assert(esp_mcp_transport_xiaozhi.init(7,&transport)==ESP_OK);
    reset("{\"jsonrpc\":\"2.0\",\"id\":4,\"error\":{\"code\":-32600,\"message\":\"initialize first\"}}",ESP_ERR_INVALID_STATE);
    assert(handle()==ESP_ERR_INVALID_STATE && sent==1 && released==1);
    cJSON *root=cJSON_Parse(wire);assert(root);
    assert(strcmp(cJSON_GetObjectItem(root,"session_id")->valuestring,"audio-session")==0);
    assert(strcmp(cJSON_GetObjectItem(root,"type")->valuestring,"mcp")==0);
    cJSON *payload=cJSON_GetObjectItem(root,"payload");
    assert(cJSON_GetObjectItem(payload,"id")->valueint==4);
    assert(cJSON_GetObjectItem(cJSON_GetObjectItem(payload,"error"),"code")->valueint==-32600);
    cJSON_Delete(root);
    reset("{\"jsonrpc\":\"2.0\",\"id\":5,\"result\":{}}",ESP_OK);
    assert(handle()==ESP_OK && sent==1 && released==1);
    reset(NULL,ESP_OK);assert(handle()==ESP_OK && sent==0 && released==0); // notification
    reset(NULL,ESP_ERR_INVALID_STATE);assert(handle()==ESP_ERR_INVALID_STATE && sent==0 && released==0);
    reset("{}",ESP_OK);send_ret=ESP_FAIL;assert(handle()==ESP_FAIL && sent==1 && released==1);
    reset("invalid-json",ESP_OK);assert(handle()!=ESP_OK && sent==0 && released==1);
    reset("",ESP_ERR_INVALID_STATE);assert(handle()==ESP_ERR_INVALID_STATE && sent==0 && released==1);
    assert(esp_mcp_transport_xiaozhi.deinit(transport)==ESP_OK);
    free(wire);puts("PASS MCP error/success/notification/send-failure/invalid response ownership");
    return 0;
}
