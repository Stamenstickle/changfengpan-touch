#include "utility_dsp.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void resampling(void)
{
    int16_t input[2304],whole[4096],split[4096];
    for(int i=0;i<2304;i++) input[i]=(i%128)*90-5700;
    const int rates[]={8000,16000,22050,44100,48000};
    for(int r=0;r<5;r++) for(int channels=1;channels<=2;channels++) {
        utility_resampler_t a={0},b={0};a.rate=b.rate=rates[r];
        size_t n=utility_resample(&a,input,1152,channels,whole,4096);
        size_t first=utility_resample(&b,input,487,channels,split,4096);
        size_t last=utility_resample(&b,input+487*channels,1152-487,channels,split+first,4096-first);
        assert(n==first+last);assert(!memcmp(whole,split,n*2));
        assert(n==(1151*16000ULL)/rates[r]+1);
        assert(a.input_count==1152);
    }
    utility_resampler_t s={0};s.rate=16000;
    assert(utility_resample(&s,input,1152,1,whole,4096)==1152);
    assert(!memcmp(input,whole,2304));
    s=(utility_resampler_t){0};s.rate=44100;
    assert(!utility_resample(&s,input,1152,2,whole,2));assert(!s.input_count);
    for(int i=0;i<1152;i++) {input[2*i]=1000;input[2*i+1]=-1000;}
    assert(utility_resample(&s,input,1152,2,whole,4096)>0);
    for(size_t i=0;i<(1151*16000ULL)/44100+1;i++) assert(whole[i]==0);
}
static void spectrum(void)
{
    int16_t samples[256]={0};uint8_t bars[16];
    utility_spectrum(samples,bars);for(int b=0;b<16;b++) assert(!bars[b]);
    for(int i=0;i<256;i++) samples[i]=1200; // Reject the DC component.
    utility_spectrum(samples,bars);for(int b=0;b<16;b++) assert(!bars[b]);
    for(int i=0;i<256;i++) samples[i]=(int16_t)(6000*sin(6.28318530718*16*i/256));
    utility_spectrum(samples,bars);assert(bars[6]>70);
    for(int b=0;b<16;b++) if(b!=6) assert(bars[b]<bars[6]);
}
static void mp3_frames(void)
{
    uint8_t data[2000]={0xFF,0xFB,0x90,0x00};size_t length=0;
    assert(utility_mp3_frame(data,2000,&length)==1 && length==417); // MPEG1 128k 44.1k
    assert(utility_mp3_frame(data,416,&length)==0);
    data[2]=0x92;assert(utility_mp3_frame(data,2000,&length)==1 && length==418);
    data[1]=0xF3;data[2]=0x80;assert(utility_mp3_frame(data,2000,&length)==1 && length==208); // MPEG2 64k 22.05k
    data[1]=0xE3;assert(utility_mp3_frame(data,2000,&length)==1 && length==417); // MPEG2.5
    data[1]=0xEB;assert(utility_mp3_frame(data,2000,&length)==-1); // Reserved version
    data[1]=0xFB;data[2]=0x9C;assert(utility_mp3_frame(data,2000,&length)==-1); // Reserved rate
    data[2]=0xF0;assert(utility_mp3_frame(data,2000,&length)==-1); // Reserved bitrate
    data[2]=0;assert(utility_mp3_frame(data,2000,&length)==-1); // Unsupported free bitrate
    data[1]=0xFD;data[2]=0x90;assert(utility_mp3_frame(data,2000,&length)==-1); // Layer II
}
static void riichi_chime(void)
{
    assert(!utility_riichi_chime_needed(0x01,0x01));
    assert(!utility_riichi_chime_needed(0x03,0x01)); /* cancellation is silent */
    assert(utility_riichi_chime_needed(0x01,0x03));
    assert(utility_riichi_chime_needed(0x00,0x08));
}
int main(void) {resampling();spectrum();mp3_frames();riichi_chime();puts("PASS utility resampling, spectrum, MP3 frames and riichi chime");return 0;}
