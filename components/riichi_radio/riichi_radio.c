#include "riichi_radio.h"
#include <string.h>
static uint32_t read32(const uint8_t *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
static void write32(uint8_t *p, uint32_t n)
{ for(unsigned i=0;i<4;i++) p[i]=(uint8_t)(n>>(i*8)); }
bool rr_decode(rr_packet_t *out, const uint8_t *data, size_t size)
{
    if(!out || !data || size!=RR_PACKET_SIZE || memcmp(data,"CFR1",4) || data[7]) return false;
    const bool probe=data[4]==RR_PROBE || data[4]==RR_PROBE_ACK;
    if(probe) {
        // Discovery is explicitly separate from a player event: it cannot score.
        if(data[5]!=0 || data[6]!=0)return false;
    } else if((data[4]!=RR_REQUEST && data[4]!=RR_CANCEL && data[4]!=RR_ACK) || data[5]<1 || data[5]>4 ||
              data[6]>RR_REJECTED || (data[4]!=RR_ACK && data[6])) return false;
    out->type=data[4];out->player=data[5];out->status=data[6];
    out->boot=read32(data+8);out->sequence=read32(data+12);
    return out->boot!=0 && out->sequence!=0;
}
void rr_encode(uint8_t data[RR_PACKET_SIZE], const rr_packet_t *p)
{
    memcpy(data,"CFR1",4);data[4]=p->type;data[5]=p->player;data[6]=p->status;data[7]=0;
    write32(data+8,p->boot);write32(data+12,p->sequence);
}
bool rr_same_event(const rr_packet_t *a, const rr_packet_t *b)
{ return a->boot==b->boot && a->sequence==b->sequence && a->player==b->player; }
uint8_t rr_retry_channel(uint8_t known, unsigned attempt)
{
    if(known<1 || known>13)known=1;
    unsigned offset=attempt<4?0:1+(attempt-4)/2;
    return (uint8_t)((known-1+offset)%13+1);
}
static int hex(char c)
{ if(c>='0' && c<='9')return c-'0';if(c>='a' && c<='f')return c-'a'+10;if(c>='A' && c<='F')return c-'A'+10;return -1; }
bool rr_parse_mac(const char *s, uint8_t mac[6])
{
    if(!s || strlen(s)!=17) return false;
    unsigned any=0;
    for(unsigned i=0;i<6;i++) {
        int a=hex(s[i*3]),b=hex(s[i*3+1]);
        if(a<0 || b<0 || (i<5 && s[i*3+2]!=':'))return false;
        mac[i]=(uint8_t)((a<<4)|b);any|=mac[i];
    }
    return any!=0 && !(mac[0]&1);
}
void rr_reed_init(rr_reed_t *r, bool closed, uint32_t now)
{ r->raw=r->stable=closed;r->armed=false;r->changed_at=now; }
unsigned rr_reed_update(rr_reed_t *r, bool closed, uint32_t now)
{
    if(closed!=r->raw) {r->raw=closed;r->changed_at=now;}
    if((uint32_t)(now-r->changed_at)<(closed?60U:500U))return RR_NO_EDGE;
    if(r->stable==closed) {
        // Announce an initially OPEN input once as well. Otherwise saved riichi
        // can survive an Atom restart with the magnet already removed.
        if(!closed && !r->armed) {r->armed=true;return RR_OPENED;}
        return RR_NO_EDGE;
    }
    r->stable=closed;
    if(!closed) {r->armed=true;return RR_OPENED;}
    if(!r->armed)return RR_NO_EDGE;
    r->armed=false;return RR_CLOSED;
}
void rr_queue_put(rr_queue_t *q, rr_event_t event)
{
    if(event.packet.player<1 || event.packet.player>4)return;
    /* Remove the superseded edge, then append: preserve chronological order. */
    for(unsigned i=0;i<q->count;i++)if(q->events[i].packet.player==event.packet.player) {
        memmove(&q->events[i],&q->events[i+1],(q->count-i-1)*sizeof(q->events[0]));
        q->count--;break;
    }
    if(q->count<4)q->events[q->count++]=event;
}
bool rr_queue_take(rr_queue_t *q, uint32_t now, rr_event_t *event)
{
    while(q->count) {
        *event=q->events[0];
        memmove(&q->events[0],&q->events[1],(--q->count)*sizeof(q->events[0]));
        if((uint32_t)(now-event->at)<3000)return true;
    }
    return false;
}
