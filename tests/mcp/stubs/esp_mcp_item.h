#pragma once
/* Only the SDK property's storage and OS boundaries are replaced on the host. */
#include <stdlib.h>
#include "esp_mcp_data.h"
#include "esp_mcp_property.h"
#define portMAX_DELAY 0
#define pdTRUE 1
static inline void *xSemaphoreCreateMutex(void) {return malloc(1);}
static inline int xSemaphoreTake(void *m,int ticks) {(void)ticks;return m!=NULL;}
static inline void xSemaphoreGive(void *m) {(void)m;}
static inline void vSemaphoreDelete(void *m) {free(m);}
#define SLIST_HEAD(name,type) struct name {struct type *first;}
#define SLIST_ENTRY(type) struct {struct type *next;}
#define SLIST_INIT(head) ((head)->first=NULL)
#define SLIST_INSERT_HEAD(head,item,field) do {(item)->field.next=(head)->first;(head)->first=(item);} while(0)
#define SLIST_FOREACH(item,head,field) for((item)=(head)->first;(item);(item)=(item)->field.next)
#define SLIST_FOREACH_SAFE(item,head,field,tmp) for((item)=(head)->first;(item)&&((tmp)=(item)->field.next,1);(item)=(tmp))
#define SLIST_REMOVE(head,item,type,field) do {struct type **link=&(head)->first;while(*link && *link!=(item)) link=&(*link)->field.next;if(*link) *link=(item)->field.next;} while(0)
struct esp_mcp_property_s {
    char *name;
    esp_mcp_property_type_t type;
    esp_mcp_value_data_t default_value;
    bool has_default_value;
    int min_value,max_value;
    bool has_range;
};
typedef struct esp_mcp_property_item_s {
    esp_mcp_property_t *property;
    SLIST_ENTRY(esp_mcp_property_item_s) next;
} esp_mcp_property_item_t;
struct esp_mcp_property_list_s {
    SLIST_HEAD(property_table_t,esp_mcp_property_item_s) properties;
    void *mutex;
};
