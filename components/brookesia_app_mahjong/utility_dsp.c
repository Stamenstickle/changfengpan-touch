#include "utility_dsp.h"
#include <math.h>
int utility_mp3_frame(const uint8_t *data,size_t length,size_t *frame_length)
{
    static const int rates[]={44100,48000,32000};
    static const int bitrate1[]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320};
    static const int bitrate2[]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160};
    if(!data || !frame_length) return -1;
    if(length<4) return 0;
    int version=(data[1]>>3)&3,layer=(data[1]>>1)&3,bitrate=data[2]>>4,rate=(data[2]>>2)&3;
    if(data[0]!=0xFF || (data[1]&0xE0)!=0xE0 || version==1 || layer!=1 || !bitrate || bitrate==15 || rate==3) return -1;
    int sample_rate=rates[rate]/(version==3?1:version==2?2:4);
    *frame_length=(version==3?144000:72000)*(version==3?bitrate1[bitrate]:bitrate2[bitrate])/sample_rate+((data[2]>>1)&1);
    return length>=*frame_length?1:0;
}
bool utility_riichi_chime_needed(uint8_t before,uint8_t after)
{ return (after & (uint8_t)~before & 0x0f)!=0; }
size_t utility_resample(utility_resampler_t *s,const int16_t *pcm,size_t frames,int channels,int16_t *out,size_t capacity)
{
    if(!s || !pcm || !out || s->rate<8000 || s->rate>48000 || channels<1 || channels>2 || capacity<(frames*16000+s->rate-1)/s->rate+2) return 0;
    size_t n=0;
    for(size_t i=0;i<frames;i++) {
        int value=channels==2?((int)pcm[2*i]+pcm[2*i+1])/2:pcm[i];
        uint64_t now=s->input_count*16000;
        while(s->next_output<=now) {
            int64_t fraction=(int64_t)s->next_output-(int64_t)now+16000;
            int sample=s->input_count?(s->previous+(int64_t)(value-s->previous)*fraction/16000):value;
            out[n++]=(int16_t)sample;s->next_output+=s->rate;
        }
        s->previous=value;s->input_count++;
    }
    return n;
}
void utility_spectrum(const int16_t samples[256],uint8_t bars[16])
{
    static const int bins[16]={2,3,4,6,8,11,16,22,30,42,56,72,88,104,116,124};
    float mean=0;for(int i=0;i<256;i++) mean+=samples[i]/256.0f;
    for(int b=0;b<16;b++) {
        float c=2*cos(6.28318530718*bins[b]/256),a=0,z=0;
        for(int i=0;i<256;i++) {float v=samples[i]-mean+c*a-z;z=a;a=v;}
        float power=fmaxf(0,a*a+z*z-c*a*z)/(256.0f*256.0f);
        float db=10*log10(power+1);
        int value=(int)((db-12)*1.6f);bars[b]=value<0?0:value>100?100:value;
    }
}
