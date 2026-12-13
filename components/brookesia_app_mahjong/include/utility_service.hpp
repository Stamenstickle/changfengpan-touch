#pragma once
#include <memory>
#include <string>
#include <cstdlib>
#include <cstdint>
namespace utilities {
enum class Kind { IDLE, GRAVITY, SPECTRUM, PHOTOS, MUSIC };
struct Photo { uint8_t *pixels=nullptr; size_t bytes=0; ~Photo(){free(pixels);} };
struct Snapshot {
    Kind kind=Kind::IDLE;
    std::string message,filename;
    int index=0,count=0;
    float x=0,y=0;
    uint8_t bars[16]{};
    bool playing=false;
    std::shared_ptr<Photo> photo;
};
bool start();
void select(Kind kind);
void stop(Kind owner);
void step(int delta);
void toggle_music();
void request_riichi_chime();
void stop_riichi_music(); // Stops this playback/pending request; the next riichi can play.
Snapshot snapshot();
int battery_mv(); // -1 when calibrated ADC is unavailable
}
