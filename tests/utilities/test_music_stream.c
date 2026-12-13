#include "utility_dsp.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define ESP_AUDIO_ERR_OK 0
#define ESP_LOGI(...) ((void)0)
typedef struct {uint8_t *buffer;size_t len,consumed;} esp_audio_dec_in_raw_t;
typedef struct {uint8_t *buffer;size_t len,decoded_size;} esp_audio_dec_out_frame_t;
typedef struct {int bits_per_sample,channel,sample_rate;} esp_audio_dec_info_t;
static FILE *file;
static uint8_t input[8192],pcm[8192];static int16_t output[4096];
static size_t used;static bool eof,playing,finished,decoded_audio,stack_reported;
static utility_resampler_t resampler;
static void *decoder;
static bool bad_decode,bad_sink;
static unsigned plays;
static void stop(void) {playing=false;finished=false;decoded_audio=false;used=0;eof=false;}
static void publish_message(const char *message) {(void)message;}
static bool audio_play(const int16_t *samples,size_t count) {(void)samples;(void)count;plays++;return !bad_sink;}
static int esp_mp3_dec_decode(void *d,esp_audio_dec_in_raw_t *r,esp_audio_dec_out_frame_t *f,esp_audio_dec_info_t *info)
{
    (void)d;r->consumed=r->len;
    if(bad_decode)return -1;
    memset(f->buffer,0,2304);f->decoded_size=2304;
    info->bits_per_sample=16;info->channel=1;info->sample_rate=44100;
    return ESP_AUDIO_ERR_OK;
}
#include "music_tick_under_test.h"
static void start(unsigned frames,bool truncated)
{
    if(file)fclose(file);
    file=tmpfile();assert(file);
    uint8_t frame[417]={0xFF,0xFB,0x90,0x00};
    for(unsigned i=0;i<frames;i++)assert(fwrite(frame,1,417,file)==417);
    if(truncated)assert(fwrite(frame,1,20,file)==20);
    rewind(file);stop();playing=true;bad_decode=bad_sink=false;plays=0;
    resampler=(utility_resampler_t){0};
}
int main(void)
{
    start(2,false);tick();assert(playing && !finished);tick();assert(plays==2);
    tick();assert(!playing && finished); /* Valid EOF permits looping same track. */
    stop();assert(!finished); /* Explicit stop never looks like EOF. */
    start(0,false);tick();assert(!playing && !finished); /* Empty: no retry loop. */
    start(0,true);tick();assert(!playing && !finished); /* No complete decoded frame. */
    start(2,false);bad_decode=true;tick();assert(!playing && !finished);
    start(2,false);bad_sink=true;tick();assert(!playing && !finished);
    start(1,true);tick();assert(playing);tick();assert(!playing && finished);
    fclose(file);
    puts("PASS production MP3 streaming EOF, empty/truncated files, decoder/sink failures and stop");
    return 0;
}
