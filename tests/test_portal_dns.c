#include "portal_dns.h"
#include <assert.h>
#include <string.h>
int main(void)
{
    uint8_t q[] = {0x12,0x34,1,0,0,1,0,0,0,0,0,0,3,'a','b','c',0,0,1,0,1};
    uint8_t r[128];
    size_t n = portal_dns_reply(q,sizeof(q),r,sizeof(r));
    assert(n==sizeof(q)+16 && r[0]==0x12 && r[1]==0x34 && r[7]==1);
    assert(!memcmp(r+n-4,(uint8_t[]){192,168,4,1},4));
    for(size_t i=0;i<sizeof(q);i++) assert(!portal_dns_reply(q,i,r,sizeof(r)));
    assert(!portal_dns_reply(q,sizeof(q),r,n-1));
    q[18]=28; assert(portal_dns_reply(q,sizeof(q),r,sizeof(r))==sizeof(q) && r[7]==0);
    q[18]=1; q[12]=0xc0; assert(!portal_dns_reply(q,sizeof(q),r,sizeof(r)));
    q[12]=3; q[5]=2; assert(!portal_dns_reply(q,sizeof(q),r,sizeof(r)));
    q[5]=1; q[2]=0x81; assert(!portal_dns_reply(q,sizeof(q),r,sizeof(r)));
    return 0;
}
