#include <assert.h>
#include <string.h>
#include "riichi_radio.h"
int main(void)
{
    rr_packet_t p={0xabcddcba,0x10203040,RR_REQUEST,2,0},out={0};
    uint8_t bytes[RR_PACKET_SIZE],bad[RR_PACKET_SIZE],mac[6];
    rr_encode(bytes,&p);assert(rr_decode(&out,bytes,sizeof(bytes)));assert(rr_same_event(&out,&p));
    assert(!rr_decode(&out,bytes,sizeof(bytes)-1));
    for(unsigned i=0;i<8;i++) {
        memcpy(bad,bytes,sizeof(bad));bad[i]=255;assert(!rr_decode(&out,bad,sizeof(bad)));
    }
    p.type=RR_ACK;
    for(unsigned i=0;i<4;i++){p.status=i;rr_encode(bytes,&p);assert(rr_decode(&out,bytes,sizeof(bytes)));assert(out.status==i);}
    p.type=RR_CANCEL;p.status=0;
    rr_encode(bytes,&p);assert(rr_decode(&out,bytes,sizeof(bytes)));assert(out.type==RR_CANCEL);
    p.status=1;rr_encode(bytes,&p);assert(!rr_decode(&out,bytes,sizeof(bytes)));
    p.type=RR_PROBE;p.player=0;p.status=0;
    rr_encode(bytes,&p);assert(rr_decode(&out,bytes,sizeof(bytes)));
    p.type=RR_PROBE_ACK;rr_encode(bytes,&p);assert(rr_decode(&out,bytes,sizeof(bytes)));
    p.player=1;rr_encode(bytes,&p);assert(!rr_decode(&out,bytes,sizeof(bytes)));
    p.player=0;p.status=1;rr_encode(bytes,&p);assert(!rr_decode(&out,bytes,sizeof(bytes)));
    p.status=0;p.type=RR_REQUEST;rr_encode(bytes,&p);assert(!rr_decode(&out,bytes,sizeof(bytes)));
    p.type=RR_ACK;rr_encode(bytes,&p);assert(!rr_decode(&out,bytes,sizeof(bytes)));
    for(unsigned known=1;known<=13;known++) {
        unsigned seen=0;
        for(unsigned n=0;n<30;n++) {
            unsigned ch=rr_retry_channel(known,n);assert(ch>=1 && ch<=13);
            if(n<4)assert(ch==known);
            seen|=1u<<(ch-1);
        }
        assert(seen==0x1fff); // A failed learned channel still sweeps every channel.
        assert(rr_retry_channel(known,30)==(known%13)+1);
    }
    assert(rr_retry_channel(0,0)==1);assert(rr_retry_channel(255,0)==1);
    assert(rr_parse_mac("ATOM_STA_MAC",mac));assert(mac[0]==0xc8 && mac[5]==0x9c);
    assert(!rr_parse_mac("ff:ff:ff:ff:ff:ff",mac));
    assert(!rr_parse_mac("00:00:00:00:00:00",mac));
    assert(!rr_parse_mac("28:84:85:56:ee",mac));
    assert(!rr_parse_mac("28-84:85:56:ee:10",mac));
    rr_reed_t r;
    rr_reed_init(&r,true,0); // Power-on magnet must never declare riichi.
    for(unsigned t=0;t<1000;t++)assert(!rr_reed_update(&r,true,t));
    assert(!rr_reed_update(&r,false,1000));assert(!rr_reed_update(&r,false,1499));
    assert(rr_reed_update(&r,false,1500)==RR_OPENED);
    assert(!rr_reed_update(&r,true,1510));assert(!rr_reed_update(&r,false,1520));
    assert(!rr_reed_update(&r,true,1530));assert(!rr_reed_update(&r,true,1589));
    assert(rr_reed_update(&r,true,1590)==RR_CLOSED);
    for(unsigned t=1591;t<2000;t++)assert(!rr_reed_update(&r,true,t));
    // A 223 ms release like the captured repro must not cancel/re-arm.
    assert(!rr_reed_update(&r,false,2000));assert(!rr_reed_update(&r,false,2222));
    assert(!rr_reed_update(&r,true,2223));assert(!rr_reed_update(&r,true,2283));
    assert(!rr_reed_update(&r,false,2300));assert(!rr_reed_update(&r,false,2799));
    assert(rr_reed_update(&r,false,2800)==RR_OPENED);
    assert(!rr_reed_update(&r,false,2801));
    assert(!rr_reed_update(&r,true,2810));assert(rr_reed_update(&r,true,2870)==RR_CLOSED);
    rr_reed_init(&r,false,0xffffffd0U);
    assert(!rr_reed_update(&r,false,0x1c3));
    assert(rr_reed_update(&r,false,0x1c4)==RR_OPENED); // Startup OPEN, 500 ms across wrap.
    assert(!rr_reed_update(&r,false,0x1c5)); // Announce only once.
    assert(!rr_reed_update(&r,true,0x200));assert(rr_reed_update(&r,true,0x23c)==RR_CLOSED);
    assert(!rr_reed_update(&r,false,0xfffffff0U));
    assert(!rr_reed_update(&r,false,0x1e3));
    assert(rr_reed_update(&r,false,0x1e4)==RR_OPENED);
    rr_queue_t q={0};rr_event_t e={.packet={.boot=1,.sequence=1,.type=RR_REQUEST,.player=1},.at=100},next;
    rr_queue_put(&q,e);
    e.packet.player=2;e.packet.sequence++;rr_queue_put(&q,e);
    e.packet.player=1;e.packet.type=RR_CANCEL;e.packet.sequence++;rr_queue_put(&q,e);
    assert(q.count==2); // A queued declaration must not apply after removal.
    assert(rr_queue_take(&q,200,&next) && next.packet.player==2);
    assert(rr_queue_take(&q,200,&next) && next.packet.player==1 && next.packet.type==RR_CANCEL);
    assert(!rr_queue_take(&q,200,&next));
    for(unsigned i=1;i<=4;i++){e.packet.player=i;rr_queue_put(&q,e);}
    for(unsigned i=1;i<=4;i++){e.packet.player=i;e.packet.type=RR_REQUEST;rr_queue_put(&q,e);}
    assert(q.count==4);
    for(unsigned i=1;i<=4;i++)assert(rr_queue_take(&q,200,&next) && next.packet.player==i && next.packet.type==RR_REQUEST);
    e.at=0xffffffd0U;rr_queue_put(&q,e);assert(rr_queue_take(&q,0x10,&next));
    e.at=100;rr_queue_put(&q,e);assert(!rr_queue_take(&q,3100,&next));
    return 0;
}
