// CPU particle system (smoke, dust, fire, sparks, shockwaves, splashes,
// tracers, muzzle flashes) plus short-lived dynamic lights for the renderer.
// Turns destruction FX events into visuals. Particle budget follows quality.
#pragma once

#include <cstdint>
#include <vector>

#include "core/Math.h"
#include "core/Settings.h"

namespace ag {

enum class PType : uint8_t { Smoke, Dust, Fire, Spark, Shock, Splash, Tracer, Flash, Ember, Debris };

struct Particle {
    Vec3 p, v;
    float life = 0, maxLife = 1;
    float size = 1, grow = 0;           // size grows by `grow` m/s
    float rot = 0, spin = 0;
    float drag = 0.5f, gravity = 0;     // gravity factor (negative = rises)
    uint32_t c0 = 0xFFFFFFFF, c1 = 0x00FFFFFF;   // RGBA8 start/end (A in high byte)
    PType type = PType::Smoke;
    uint8_t additive = 0;
};

struct DynLight {
    Vec3 p;
    Vec3 color;        // linear, pre-multiplied by intensity
    float radius = 10;
    float life = 0, maxLife = 0.2f;
};

// One renderable instance (built each frame).
struct ParticleInstance {
    float x, y, z, size;
    float dx, dy, dz, rot;     // stretch direction (tracers / sparks) and rotation
    uint32_t color;            // RGBA8 premultiplied-ready
    uint32_t flags;            // bit0 additive, bits 8-15 type
};

struct FxEvent;
class Particles {
public:
    void setLimit(int n) { limit_ = n; }
    void setTeardownMode(bool on) { teardownVfx_ = on; }
    void setEffects(const EffectsSettings& e);
    void setEffects(int smoke, int dust, int fire, int sparks, int lights);
    bool teardownMode() const { return teardownVfx_; }
    int limit() const { return limit_; }
    void update(float dt, const Vec3& wind);
    void clear() { items_.clear(); lights_.clear(); }

    // emitters
    void explosion(const Vec3& p, float radius);
    void dust(const Vec3& p, float size, uint32_t rgba, int count);
    void sparks(const Vec3& p, const Vec3& n, int count, float speed);
    void glass(const Vec3& p, int count);
    void flame(const Vec3& p, const Vec3& dir, float size);
    void smokePuff(const Vec3& p, float size, float darkness);
    void splash(const Vec3& p, float size);
    // A wave front breaking on a wall: a sheet of spray thrown up and back, white foam, mist.
    void waveSpray(const Vec3& p, const Vec3& flowDir, float strength);
    // Water pouring over an edge: a falling sheet of drops from top to land, splash and mist below.
    void waterStream(const Vec3& top, const Vec3& land, float flow);
    void muzzle(const Vec3& p, const Vec3& dir);
    void tracer(const Vec3& a, const Vec3& b);
    void aircraftTracer(const Vec3& head, const Vec3& vel, float lengthM, bool cannon);
    void vaporCone(const Vec3& pos, const Vec3& vel, const Vec3& fwd, const Vec3& right, const Vec3& up, float radius, float intensity);
    void wingCloud(const Vec3& pos, const Vec3& vel, const Vec3& right, const Vec3& up, const Vec3& fwd, float halfSpan, float strength);
    void wingtipVapor(const Vec3& pos, const Vec3& vel, float strength);
    void flareTrail(const Vec3& pos, const Vec3& vel);
    void rocketTrail(const Vec3& p, const Vec3& v);
    void gradBackblast(const Vec3& breech, const Vec3& muzzle, const Vec3& dir);
    void icbmPadTrench(const Vec3& padPos);
    void rocketTrail(const Vec3& pos, const Vec3& dir, bool isIcbm, bool reentry = false);
    void collapseDust(const Vec3& p, float size, uint32_t rgba, int count = -1);
    void crater(const Vec3& p, float size);
    void light(const Vec3& p, const Vec3& color, float radius, float life);

    const std::vector<Particle>& items() const { return items_; }
    const std::vector<DynLight>& lights() const { return lights_; }
    // Builds instances: additive ones first (unsorted), then alpha ones back-to-front.
    void buildInstances(const Vec3& camPos, std::vector<ParticleInstance>& out, uint32_t& additiveCount) const;

private:
    bool teardownVfx_ = true;
    int fxSmoke_ = 2;
    int fxDust_ = 2;
    int fxFire_ = 2;
    int fxSparks_ = 2;
    int fxLights_ = 2;
    static int scaleCount(int base, int level);
    static float scaleChance(float base, int level);
    Particle& add();
    std::vector<Particle> items_;
    std::vector<DynLight> lights_;
    int limit_ = 2000;
    Rng rng_{0x5EED};
};

uint32_t rgba(float r, float g, float b, float a);
uint32_t lerpColor(uint32_t a, uint32_t b, float t);

}  // namespace ag
