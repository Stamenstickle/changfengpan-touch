#include "portal_dns.h"
#include <string.h>

size_t portal_dns_reply(const uint8_t *q, size_t n, uint8_t *r, size_t cap)
{
    if (!q || !r || n < 17 || (q[2] & 0xf8) || q[4] || q[5] != 1 || q[6] || q[7]) return 0;
    size_t p = 12;
    while (p < n && q[p]) {
        size_t count = q[p++];
        if (count > 63 || count > n - p || p + count > 266) return 0;
        p += count;
    }
    if (p >= n || n - p < 5) return 0;
    p++;
    int answer = q[p] == 0 && q[p+1] == 1 && q[p+2] == 0 && q[p+3] == 1;
    size_t end = p + 4, total = end + (answer ? 16 : 0);
    if (cap < total) return 0;
    memcpy(r, q, end);
    r[2] = 0x81; r[3] = 0x80;
    r[6] = 0; r[7] = (uint8_t)answer;
    r[8] = r[9] = r[10] = r[11] = 0;
    if (answer) {
        static const uint8_t record[] = {0xc0,0x0c,0,1,0,1,0,0,0,0,0,4,192,168,4,1};
        memcpy(r + end, record, sizeof(record));
    }
    return total;
}
