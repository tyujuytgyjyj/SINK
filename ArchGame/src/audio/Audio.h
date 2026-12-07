// 3D audio: procedurally synthesised sound bank (explosions, material breaks,
// weapons, ambience, UI), a software mixer with distance attenuation, stereo
// panning, distance low-pass and speed-of-sound delay, and an output backend
// (waveOut on Windows, silent on other platforms).
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "core/Math.h"

namespace ag {

enum Snd : int {
    SND_EXPLOSION_SMALL, SND_EXPLOSION_MEDIUM, SND_EXPLOSION_LARGE, SND_DISTANT_BOOM,
    SND_BREAK_CONCRETE, SND_BREAK_CONCRETE2, SND_BREAK_BRICK, SND_GLASS1, SND_GLASS2, SND_GLASS3,
    SND_METAL1, SND_METAL2, SND_WOOD1, SND_WOOD2, SND_SOFT, SND_COLLAPSE, SND_IMPACT_HEAVY, SND_IMPACT_LIGHT,
    SND_DEBRIS1, SND_DEBRIS2, SND_DEBRIS3,
    SND_RIFLE, SND_ROCKET_LAUNCH, SND_ROCKET_LOOP, SND_C4_PLACE, SND_C4_BEEP, SND_BALL_HIT, SND_BALL_WHOOSH,
    SND_CAR_LAUNCH, SND_HAMMER, SND_RELOAD, SND_EMPTY, SND_FIRE_LOOP, SND_FIRE_START, SND_SPLASH,
    SND_STEP1, SND_STEP2, SND_STEP3, SND_LAND,
    SND_WIND_LOOP, SND_OCEAN_LOOP, SND_CITY_LOOP,
    SND_UI_CLICK, SND_UI_HOVER, SND_UI_BACK,
    SND_PROP_LOOP, SND_JET_LOOP, SND_AB_LOOP, SND_AIRFLOW_LOOP, SND_MG_SHOT, SND_CANNON_LOOP, SND_BOMB_WHISTLE,
    SND_GRAD_LAUNCH, SND_ICBM_LAUNCH,
    SND_THUNDER_CRACK, SND_THUNDER_ROLL, SND_RAIN_LOOP, SND_RAIN_ROOF_LOOP, SND_LIGHTNING_SIZZLE,
    SND_WAVE_CRASH, SND_WATERFALL_LOOP, SND_STRUCT_CREAK, SND_STRUCT_GROAN,
    // F-16 Avionics / Betty & AN/ALR-56M RWR (loaded externally from encrypted data/audio/f16_avionics.mbsin3)
    SND_BETTY_PULL_UP, SND_BETTY_OVER_G, SND_BETTY_G_LIMIT, SND_BETTY_AOA_OVER, SND_BETTY_MAX_AOA,
    SND_BETTY_MAX_SPEED, SND_BETTY_MIN_SPEED, SND_BETTY_BINGO_FUEL, SND_BETTY_BINGO,
    SND_BETTY_GEAR_DOWN, SND_BETTY_GEAR_UP, SND_BETTY_WARNING, SND_BETTY_STALL_HORN,
    SND_RWR_SEARCH, SND_RWR_LOCK, SND_RWR_LAUNCH,
    SND_AIM9_GROWL, SND_AIM9_LOCK, SND_AIM9_LAUNCH, SND_FLARE_POP, SND_SONIC_BOOM, SND_GBU_RELEASE,
    SND_COUNT
};

enum class SndCat : uint8_t { Effects, Ambience, UI };

struct Sound {
    std::vector<float> data;   // mono, 44.1 kHz
    bool loop = false;
};

class Audio {
public:
    static constexpr int kRate = 44100;
    Audio();
    ~Audio();
    bool start();          // opens the output device (no-op without a backend)
    void stop();

    // Spatial one-shot. Volume 0..1+, pitch ratio. Returns a voice id (0 = not played).
    uint32_t play(Snd s, const Vec3& pos, float vol = 1.0f, float pitch = 1.0f, SndCat cat = SndCat::Effects,
                  float minDist = 4.0f);
    uint32_t play2D(Snd s, float vol = 1.0f, float pitch = 1.0f, SndCat cat = SndCat::UI);
    // Spatial one-shot that starts exactly delaySeconds from now (thunder: distance / 343 m/s);
    // no extra distance delay is added.
    uint32_t playDelayed(Snd s, const Vec3& pos, float vol, float pitch, SndCat cat, float minDist, float delaySeconds);
    // Seconds until a voice starts (0 when playing or unknown); for tests.
    float voiceDelay(uint32_t id);
    uint32_t loop(Snd s, const Vec3& pos, float vol, bool spatial, SndCat cat, float minDist = 6.0f);
    void setVoice(uint32_t id, const Vec3& pos, float vol, float pitch = 1.0f);
    void stopVoice(uint32_t id, float fadeSeconds = 0.1f);
    void setListener(const Vec3& pos, const Vec3& forward, const Vec3& up);
    void setVolumes(float master, float effects, float ambience, float ui);
    void setMuted(bool m) { muted_ = m; }
    int activeVoices() const { return active_.load(); }
    bool backendRunning() const { return running_.load(); }

    // Renders interleaved stereo float frames (used by the backend; also by tests).
    void mix(float* out, int frames);

private:
    struct Voice {
        uint32_t id = 0;
        const Sound* snd = nullptr;
        double pos = 0;
        float pitch = 1, vol = 1, gl = 0, gr = 0, lp = 0, lpL = 0, lpR = 0;
        Vec3 p;
        float minDist = 4;
        bool spatial = false, loop = false;
        SndCat cat = SndCat::Effects;
        int delay = 0;          // samples before it starts (speed of sound)
        float fade = 1, fadeStep = 0;
        bool active = false;
    };
    void synthesize();
    Voice* alloc(float priority);
    void backendLoop();

    std::vector<Sound> bank_;
    std::vector<Voice> voices_;
    std::mutex mtx_;
    Vec3 lpos_, lfwd_{0, 0, -1}, lright_{1, 0, 0};
    float master_ = 0.8f, cat_[3] = {0.9f, 0.7f, 0.7f};
    bool muted_ = false;
    uint32_t nextId_ = 1;
    std::atomic<int> active_{0};
    std::atomic<bool> running_{false}, quit_{false};
    std::thread thread_;
    void* device_ = nullptr;
};

}  // namespace ag
