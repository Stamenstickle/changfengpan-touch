#include "utility_service.hpp"
#include "utility_dsp.h"
#include "riichi_music.h"
#include "mahjong_services.hpp"
#include "bsp/esp-bsp.h"
#include "driver/i2c_master.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_log.h"
#include "esp_jpeg_dec.h"
#include "esp_mp3_dec.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>

extern "C" {
extern const uint8_t _binary_riichi_zh_pcm_start[];
extern const uint8_t _binary_riichi_zh_pcm_end[];
}

namespace utilities {
namespace {
std::mutex mutex;
Kind requested=Kind::IDLE;
unsigned revision=0;
int step_request=0;
bool toggle_request=false;
riichi_music_command_t riichi_command{};
Snapshot state;
std::atomic<int> battery{-1};
TaskHandle_t task=nullptr;
constexpr int AUDIO_OWNER=3;
adc_oneshot_unit_handle_t adc=nullptr;
adc_cali_handle_t calibration=nullptr;
i2c_master_dev_handle_t imu=nullptr;
bool imu_ready=false;

void battery_init()
{
    // Official 01_factory: GPIO1 = ADC1_CH0; voltage divider ratio 3:1.
    adc_oneshot_unit_init_cfg_t cfg{};cfg.unit_id=ADC_UNIT_1;
    if(adc_oneshot_new_unit(&cfg,&adc)!=ESP_OK) return;
    adc_oneshot_chan_cfg_t chan{};chan.atten=ADC_ATTEN_DB_12;chan.bitwidth=ADC_BITWIDTH_DEFAULT;
    if(adc_oneshot_config_channel(adc,ADC_CHANNEL_0,&chan)!=ESP_OK) return;
    adc_cali_curve_fitting_config_t cal{};cal.unit_id=ADC_UNIT_1;cal.chan=ADC_CHANNEL_0;
    cal.atten=ADC_ATTEN_DB_12;cal.bitwidth=ADC_BITWIDTH_DEFAULT;
    if(adc_cali_create_scheme_curve_fitting(&cal,&calibration)!=ESP_OK) calibration=nullptr;
}
void battery_read()
{
    int raw=0,mv=0;long sum=0;
    if(!adc || !calibration) return;
    for(int i=0;i<8;i++) {if(adc_oneshot_read(adc,ADC_CHANNEL_0,&raw)!=ESP_OK) return;sum+=raw;}
    if(adc_cali_raw_to_voltage(calibration,sum/8,&mv)==ESP_OK) battery=mv*3;
}
bool reg_read(uint8_t reg,uint8_t *data,size_t size) {return i2c_master_transmit_receive(imu,&reg,1,data,size,40)==ESP_OK;}
bool reg_write(uint8_t reg,uint8_t value) {uint8_t data[]={reg,value};return i2c_master_transmit(imu,data,2,40)==ESP_OK;}
bool imu_init()
{
    if(imu_ready) return true;
    if(!imu) {
        i2c_device_config_t cfg{};cfg.dev_addr_length=I2C_ADDR_BIT_LEN_7;cfg.device_address=0x6B;cfg.scl_speed_hz=400000;
        if(i2c_master_bus_add_device(bsp_i2c_get_handle(),&cfg,&imu)!=ESP_OK) return false;
    }
    uint8_t id=0;if(!reg_read(0,&id,1) || id!=0x05) return false;
    if(!reg_write(0x60,0xB0)) return false;
    vTaskDelay(pdMS_TO_TICKS(100));
    // Same ranges and ODR as the vendor QMI8658 example. Reuse the BSP I2C bus.
    imu_ready=reg_write(2,0x40)&&reg_write(8,0x03)&&reg_write(3,0x95)&&reg_write(4,0xD5);
    return imu_ready;
}
void publish_message(const char *message) {std::lock_guard<std::mutex> lock(mutex);state.message=message;}
std::vector<std::string> list_files(Kind kind)
{
    std::vector<std::string> names;
    std::string dir=std::string(BSP_SD_MOUNT_POINT)+(kind==Kind::PHOTOS?"/photo":"/music");
    auto d=opendir(dir.c_str());if(!d) return names;
    while(auto e=readdir(d)) {
        const char *ext=strrchr(e->d_name,'.');
        if(!ext || e->d_name[0]=='.') continue;
        bool valid=kind==Kind::PHOTOS?(!strcasecmp(ext,".jpg")||!strcasecmp(ext,".jpeg")):!strcasecmp(ext,".mp3");
        struct stat st{};
        if(valid && stat((dir+"/"+e->d_name).c_str(),&st)==0 && S_ISREG(st.st_mode)) names.emplace_back(e->d_name);
        if(names.size()>=64) break;
    }
    closedir(d);std::sort(names.begin(),names.end());return names;
}
std::shared_ptr<Photo> read_photo(const std::string &name)
{
    auto f=fopen((std::string(BSP_SD_MOUNT_POINT)+"/photo/"+name).c_str(),"rb");
    if(!f) {publish_message("图片读取失败");return {};}
    fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
    if(size<=0 || size>512*1024) {fclose(f);publish_message("图片过大或无效");return {};}
    auto data=static_cast<uint8_t *>(heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!data) {fclose(f);publish_message("图片内存不足");return {};}
    bool read=fread(data,1,size,f)==static_cast<size_t>(size);fclose(f);
    jpeg_dec_handle_t decoder=nullptr;std::shared_ptr<Photo> photo;
    jpeg_dec_config_t cfg=DEFAULT_JPEG_DEC_CONFIG();cfg.output_type=JPEG_PIXEL_FORMAT_RGB565_LE;
    jpeg_dec_io_t io{};io.inbuf=data;io.inbuf_len=size;
    jpeg_dec_header_info_t info{};int bytes=0;
    if(read && jpeg_dec_open(&cfg,&decoder)==JPEG_ERR_OK && jpeg_dec_parse_header(decoder,&io,&info)==JPEG_ERR_OK) {
        if(info.width!=240 || info.height!=240) publish_message("请使用 240x240 JPG 图片");
        else if(jpeg_dec_get_outbuf_len(decoder,&bytes)==JPEG_ERR_OK && bytes>0 && bytes<=240*240*3) {
            photo=std::make_shared<Photo>();
            photo->pixels=static_cast<uint8_t *>(heap_caps_aligned_alloc(16,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));photo->bytes=bytes;
            io.outbuf=photo->pixels;
            if(!photo->pixels || jpeg_dec_process(decoder,&io)!=JPEG_ERR_OK) {photo.reset();publish_message("JPG 解码失败");}
        }
    } else publish_message("JPG 格式不支持");
    if(decoder) jpeg_dec_close(decoder);
    free(data);
    if(photo) publish_message("");
    return photo;
}

struct Music {
    FILE *file=nullptr;void *decoder=nullptr;
    uint8_t *input=nullptr,*pcm=nullptr;int16_t *output=nullptr;
    size_t used=0;bool eof=false,playing=false,lease=false;
    bool stack_reported=false,finished=false,decoded_audio=false;
    utility_resampler_t resampler{};
    void stop() {
        if(file) fclose(file);
        file=nullptr;
        if(decoder) esp_mp3_dec_close(decoder);
        decoder=nullptr;
        free(input);free(pcm);free(output);input=pcm=nullptr;output=nullptr;used=0;eof=false;playing=false;resampler={};
        if(lease) mahjong::audio_release(AUDIO_OWNER);
        lease=false;finished=false;decoded_audio=false;
    }
    void finish() {
        const bool valid=decoded_audio;
        stop();finished=valid;
        publish_message("播放结束");
    }
    bool open(const std::string &name,bool *audio_busy=nullptr) {
        if(audio_busy) *audio_busy=false;
        stop();
        file=fopen((std::string(BSP_SD_MOUNT_POINT)+"/music/"+name).c_str(),"rb");
        if(!file) {publish_message("音乐读取失败");return false;}
        // Skip ID3v2 tags without loading potentially large album art.
        unsigned char tag[10];size_t got=fread(tag,1,10,file);rewind(file);
        if(got==10 && !memcmp(tag,"ID3",3) && !(tag[6]&128) && !(tag[7]&128) && !(tag[8]&128) && !(tag[9]&128)) {
            long offset=10+((tag[6]<<21)|(tag[7]<<14)|(tag[8]<<7)|tag[9]);
            if(tag[3]==4 && (tag[5]&16)) offset+=10;
            if(fseek(file,offset,SEEK_SET)!=0) {publish_message("音乐文件无效");stop();return false;}
        }
        input=static_cast<uint8_t *>(heap_caps_malloc(8192,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        pcm=static_cast<uint8_t *>(heap_caps_malloc(8192,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        output=static_cast<int16_t *>(heap_caps_malloc(8192,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if(!input || !pcm || !output || esp_mp3_dec_open(nullptr,0,&decoder)!=ESP_AUDIO_ERR_OK) {publish_message("音乐解码内存不足");stop();return false;}
        lease=mahjong::audio_claim(AUDIO_OWNER);
        if(!lease) {if(audio_busy) *audio_busy=true;publish_message("音频忙，请稍后重试");stop();return false;}
        playing=true;publish_message("正在播放");return true;
    }
    void tick() {
        if(!playing || !file) return;
        if(!eof && used<8192) {
            size_t n=fread(input+used,1,8192-used,file);used+=n;eof=feof(file);
            if(ferror(file)) {stop();publish_message("音乐读取失败");return;}
        }
        if(!used) {finish();return;}
        // The direct codec accepts whole frames; find boundaries before decoding.
        size_t skip=0,frame_length=0;
        while(skip+4<=used && utility_mp3_frame(input+skip,used-skip,&frame_length)<0) skip++;
        if(skip) {used-=skip;memmove(input,input+skip,used);}
        int ready=utility_mp3_frame(input,used,&frame_length);
        if(ready!=1) {
            if(eof) finish();
            return;
        }
        esp_audio_dec_in_raw_t raw{};raw.buffer=input;raw.len=frame_length;
        esp_audio_dec_out_frame_t frame{};frame.buffer=pcm;frame.len=8192;
        esp_audio_dec_info_t info{};
        auto error=esp_mp3_dec_decode(decoder,&raw,&frame,&info);
        if(raw.consumed>used) {stop();publish_message("MP3 解码失败");return;}
        if(raw.consumed) {used-=raw.consumed;memmove(input,input+raw.consumed,used);}
        if(error==ESP_AUDIO_ERR_OK && frame.decoded_size) {
            if(!stack_reported) {ESP_LOGI("desktop_utilities","MP3 stack minimum free: %u",static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));stack_reported=true;}
            if(info.bits_per_sample!=16 || info.channel<1 || info.channel>2 || info.sample_rate<8000 || info.sample_rate>48000) {stop();publish_message("音乐格式不支持");return;}
            if(resampler.rate!=info.sample_rate) {resampler={};resampler.rate=info.sample_rate;}
            size_t count=utility_resample(&resampler,reinterpret_cast<int16_t *>(pcm),frame.decoded_size/2/info.channel,info.channel,output,4096);
            for(size_t pos=0;pos<count;pos+=1920) if(!mahjong::audio_play(output+pos,std::min<size_t>(1920,count-pos))) {stop();publish_message("音频播放失败");return;}
            decoded_audio=true;
        } else if(error!=ESP_AUDIO_ERR_OK || !raw.consumed) {stop();publish_message("MP3 解码失败");}
    }
};

bool riichi_command_current(uint32_t generation)
{
    std::lock_guard<std::mutex> lock(mutex);
    return riichi_command.generation==generation;
}
bool play_embedded_riichi_voice(uint32_t generation)
{
    const size_t bytes=static_cast<size_t>(
        _binary_riichi_zh_pcm_end-_binary_riichi_zh_pcm_start);
    if(bytes<2 || (bytes&1) || !mahjong::audio_claim(AUDIO_OWNER)) return false;
    int16_t pcm[1920];
    size_t offset=0,total=bytes/sizeof(int16_t);bool ok=true;
    while(offset<total) {
        if(!riichi_command_current(generation)) {ok=false;break;}
        size_t count=std::min(total-offset,sizeof(pcm)/sizeof(pcm[0]));
        std::memcpy(pcm,_binary_riichi_zh_pcm_start+offset*sizeof(int16_t),
                    count*sizeof(int16_t));
        if(!mahjong::audio_play(pcm,count)) {ok=false;break;}
        offset+=count;
    }
    mahjong::audio_release(AUDIO_OWNER);
    return ok;
}

void worker(void *)
{
    battery_init();int64_t battery_at=0;
    Kind current=Kind::IDLE;unsigned seen=0;std::vector<std::string> files;int index=0;
    bool spectrum_lease=false;Music music;
    riichi_music_player_t riichi_player{};
    bool riichi_source_checked=false;
    std::string riichi_track;
    auto samples=static_cast<int16_t *>(heap_caps_malloc(256*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    while(true) {
        Kind mode;unsigned rev;int delta;bool toggle;
        {std::lock_guard<std::mutex> lock(mutex);mode=requested;rev=revision;delta=step_request;step_request=0;toggle=toggle_request;toggle_request=false;}
        bool changed=rev!=seen;
        if(changed) {
            music.stop();riichi_player.active=false;if(spectrum_lease) mahjong::audio_release(AUDIO_OWNER);spectrum_lease=false;
            current=mode;seen=rev;files.clear();index=0;
            {std::lock_guard<std::mutex> lock(mutex);state=Snapshot{};state.kind=current;}
            if(current==Kind::GRAVITY) publish_message(imu_init()?"倾斜设备让小球移动":"重力传感器不可用");
            if(current==Kind::SPECTRUM) {
                spectrum_lease=samples && mahjong::audio_claim(AUDIO_OWNER);
                publish_message(spectrum_lease?"对着麦克风说话":"音频忙，请退出后重试");
            }
            if(current==Kind::PHOTOS || current==Kind::MUSIC) {
                if(!bsp_sdcard_get_handle()) bsp_sdcard_mount();
                files=list_files(current);
                publish_message(files.empty()?(current==Kind::PHOTOS?"请插入 SD 卡\n在 photo 放入 240x240 JPG":"请插入 SD 卡\n在 music 放入 MP3"):"正在读取");
            }
        }
        if((changed || delta) && !files.empty()) {
            music.stop();index=(index+delta%static_cast<int>(files.size())+files.size())%files.size();
            {std::lock_guard<std::mutex> lock(mutex);state.filename=files[index];state.count=files.size();state.index=index;}
            if(current==Kind::PHOTOS) {
                auto photo=read_photo(files[index]);std::lock_guard<std::mutex> lock(mutex);state.photo=photo;
            } else music.open(files[index]);
        }
        if(current==Kind::GRAVITY && imu_ready) {
            uint8_t data[6];
            if(reg_read(0x35,data,6)) {
                int16_t x=static_cast<int16_t>(data[0]|data[1]<<8),y=static_cast<int16_t>(data[2]|data[3]<<8);
                std::lock_guard<std::mutex> lock(mutex);state.x=x/8192.0f;state.y=y/8192.0f;
            } else {imu_ready=false;publish_message("重力传感器读取失败");}
        }
        if(current==Kind::SPECTRUM && spectrum_lease && samples) {
            uint8_t bars[16];
            if(mahjong::audio_read(samples,256)) {utility_spectrum(samples,bars);std::lock_guard<std::mutex> lock(mutex);memcpy(state.bars,bars,16);}
            else {mahjong::audio_release(AUDIO_OWNER);spectrum_lease=false;publish_message("麦克风读取失败");}
        }
        if(current==Kind::MUSIC) {
            if(toggle && !files.empty()) {
                if(!music.file) music.open(files[index]);
                else {music.playing=!music.playing;publish_message(music.playing?"正在播放":"已暂停");}
            }
            music.tick();
            std::lock_guard<std::mutex> lock(mutex);state.playing=music.playing;
        }
        int64_t now=esp_timer_get_time();
        riichi_music_command_t command;
        {
            std::lock_guard<std::mutex> lock(mutex);
            command=riichi_command;
        }
        if(command.generation!=riichi_player.generation) {
            riichi_source_checked=false;riichi_track.clear();
        }
        unsigned actions=riichi_music_poll(&riichi_player,&command,now,
            current==Kind::MUSIC || current==Kind::SPECTRUM || spectrum_lease);
        if(actions&RIICHI_MUSIC_INTERRUPT) {
            music.stop();ESP_LOGI("desktop_utilities","Riichi music interrupted");
        }
        if(actions&RIICHI_MUSIC_EXPIRED) {
            std::lock_guard<std::mutex> lock(mutex);
            riichi_music_finish(&riichi_command,command.generation);
        }
        if(actions&RIICHI_MUSIC_PLAY) {
            if(!riichi_source_checked) {
                riichi_source_checked=true;
                if(!bsp_sdcard_get_handle()) bsp_sdcard_mount();
                if(bsp_sdcard_get_handle()) {
                    auto tracks=list_files(Kind::MUSIC);
                    if(!tracks.empty()) {
                        riichi_track=tracks[esp_random()%tracks.size()];
                        ESP_LOGI("desktop_utilities","Riichi random MP3: %s (%u tracks)",
                            riichi_track.c_str(),static_cast<unsigned>(tracks.size()));
                    }
                }
            }
            if(!riichi_track.empty()) {
                bool audio_busy=false;
                if(music.open(riichi_track,&audio_busy)) {
                    {std::lock_guard<std::mutex> lock(mutex);
                    riichi_player.active=riichi_music_finish(&riichi_command,command.generation);}
                    if(!riichi_player.active) music.stop();
                } else if(!audio_busy) {
                    riichi_track.clear(); // Missing or invalid MP3: use the spoken cue.
                }
            }
            if(riichi_track.empty() && play_embedded_riichi_voice(command.generation)) {
                std::lock_guard<std::mutex> lock(mutex);
                riichi_music_finish(&riichi_command,command.generation);
            }
        }
        if(riichi_player.active) {
            // Only a natural EOF after decoded audio loops; errors stay stopped.
            music.tick();
            if(music.finished && riichi_command_current(riichi_player.generation)) {
                ESP_LOGI("desktop_utilities","Riichi MP3 loop: %s",riichi_track.c_str());
                music.open(riichi_track);
            }
            if(!music.playing) riichi_player.active=false;
        }
        if(now>=battery_at) {battery_read();battery_at=now+2000000;}
        vTaskDelay(pdMS_TO_TICKS(music.playing?1:20));
    }
}
}
bool start() {
    if(task) return true;
    // MP3 needs a large stack; keep it off the internal heap used by LVGL/I2S.
    const bool ok=xTaskCreateWithCaps(worker,"desktop_utilities",32768,nullptr,3,&task,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)==pdPASS;
    ESP_LOGI("desktop_utilities","Worker PSRAM stack: %s",ok?"ready":"allocation failed");
    return ok;
}
void select(Kind kind) {
    std::lock_guard<std::mutex> lock(mutex);requested=kind;revision++;step_request=0;toggle_request=false;
    if(!task) {state=Snapshot{};state.kind=kind;state.message="后台启动失败，请重启";}
}
void stop(Kind owner) {std::lock_guard<std::mutex> lock(mutex);if(requested==owner) {requested=Kind::IDLE;revision++;step_request=0;toggle_request=false;}}
void step(int delta) {std::lock_guard<std::mutex> lock(mutex);step_request+=delta;}
void toggle_music() {std::lock_guard<std::mutex> lock(mutex);toggle_request=!toggle_request;}
void request_riichi_chime()
{
    std::lock_guard<std::mutex> lock(mutex);
    riichi_music_request(&riichi_command,esp_timer_get_time());
}
void stop_riichi_music()
{
    std::lock_guard<std::mutex> lock(mutex);
    riichi_music_stop(&riichi_command);
}
Snapshot snapshot() {std::lock_guard<std::mutex> lock(mutex);return state;}
int battery_mv() {return battery.load();}
}
