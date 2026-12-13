#pragma once
#define ESP_RETURN_ON_FALSE(cond,err,...) do {if (!(cond)) return (err);} while(0)
#define ESP_RETURN_ON_ERROR(expr,...) do {int e=(expr);if(e) return e;} while(0)
