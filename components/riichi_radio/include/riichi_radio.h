#ifndef RIICHI_RADIO_H
#define RIICHI_RADIO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { RR_PACKET_SIZE=16, RR_REQUEST=1, RR_ACK=2, RR_PROBE=3, RR_PROBE_ACK=4, RR_CANCEL=5 };
enum { RR_APPLIED=0, RR_ALREADY=1, RR_BUSY=2, RR_REJECTED=3 };
typedef struct { uint32_t boot, sequence; uint8_t type, player, status; } rr_packet_t;
bool rr_decode(rr_packet_t *out, const uint8_t *data, size_t size);
void rr_encode(uint8_t data[RR_PACKET_SIZE], const rr_packet_t *packet);
bool rr_same_event(const rr_packet_t *a, const rr_packet_t *b);
bool rr_parse_mac(const char *text, uint8_t mac[6]);
/* First four retries stay on the learned channel; then two per channel. */
uint8_t rr_retry_channel(uint8_t known_channel, unsigned attempt);
/* CLOSE requires 60 ms, OPEN 500 ms (release hysteresis). Boot closed is unarmed. */
typedef struct { bool raw, stable, armed; uint32_t changed_at; } rr_reed_t;
void rr_reed_init(rr_reed_t *reed, bool closed, uint32_t now);
enum { RR_NO_EDGE=0, RR_CLOSED=1, RR_OPENED=2 };
unsigned rr_reed_update(rr_reed_t *reed, bool closed, uint32_t now);
/* Latest unsent edge per player; in-flight events must finish before taking another. */
typedef struct { rr_packet_t packet; uint32_t at; } rr_event_t;
typedef struct { rr_event_t events[4]; unsigned count; } rr_queue_t;
void rr_queue_put(rr_queue_t *queue, rr_event_t event);
bool rr_queue_take(rr_queue_t *queue, uint32_t now, rr_event_t *event);
#ifdef __cplusplus
}
#endif
#endif
