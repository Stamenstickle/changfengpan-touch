#pragma once
#include <stddef.h>
#include <stdint.h>
/* Replies to one uncompressed DNS question; malformed packets produce no reply. */
size_t portal_dns_reply(const uint8_t *query, size_t length, uint8_t *reply, size_t capacity);
