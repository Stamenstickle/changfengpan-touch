#ifndef TEST_ESP_MCP_MGR_H
#define TEST_ESP_MCP_MGR_H
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
// Host handles must hold host pointers; firmware SDK uses 32-bit handles.
typedef uintptr_t esp_mcp_mgr_handle_t;
typedef uintptr_t esp_mcp_transport_handle_t;
typedef struct {
    esp_err_t (*init)(esp_mcp_mgr_handle_t,esp_mcp_transport_handle_t *);
    esp_err_t (*deinit)(esp_mcp_transport_handle_t);
    esp_err_t (*start)(esp_mcp_transport_handle_t,void *);
    esp_err_t (*stop)(esp_mcp_transport_handle_t);
    esp_err_t (*create_config)(const void *,void **);
    esp_err_t (*delete_config)(void *);
    esp_err_t (*register_endpoint)(esp_mcp_transport_handle_t,const char *,void *);
    esp_err_t (*unregister_endpoint)(esp_mcp_transport_handle_t,const char *);
} esp_mcp_transport_t;
esp_err_t esp_mcp_mgr_req_handle(esp_mcp_mgr_handle_t,const char *,const uint8_t *,uint16_t,uint8_t **,uint16_t *);
esp_err_t esp_mcp_mgr_req_destroy_response(esp_mcp_mgr_handle_t,uint8_t *);
#endif
