#include "fx/Particles.h"

#include <algorithm>
#include <cmath>

namespace ag {

uint32_t rgba(float r, float g, float b, float a) {
    auto c = [](float v) { return (uint32_t)std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f); };
    return c(r) | (c(g) << 8) | (c(b) << 16) | (c(a) << 24);
}

uint32_t lerpColor(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int i = 0; i < 4; ++i) {
        float x = (float)((a >> (i * 8)) & 255), y = (float)((b >> (i * 8)) & 255);
        out |= (uint32_t)std::lround(x + (y - x) * t) << (i * 8);
    }
    return out;
}

int Particles::scaleCount(int base, int level) {
    if (level <= 0 || base <= 0) return 0;
    if (level == 1) return std::max(1, (int)std::lround(base * 0.4f));
    if (level >= 3) return (int)std::lround(base * 1.5f);
    return base;
}

float Particles::scaleChance(float base, int level) {
    if (level <= 0) return 0.0f;
    if (level == 1) return base * 0.4f;
    if (level >= 3) return std::min(1.0f, base * 1.5f);
    return base;
}

void Particles::setEffects(const EffectsSettings& e) {
    setEffects(e.effectiveSmoke(), e.effectiveDust(), e.effectiveFire(), e.effectiveSparks(), e.effectiveLights());
}

void Particles::setEffects(int smoke, int dust, int fire, int sparks, int lights) {
    fxSmoke_ = std::clamp(smoke, 0, 3);
    fxDust_ = std::clamp(dust, 0, 3);
    fxFire_ = std::clamp(fire, 0, 3);
    fxSparks_ = std::clamp(sparks, 0, 3);
    fxLights_ = std::clamp(lights, 0, 3);
    if (!items_.empty() && (fxSmoke_ == 0 || fxDust_ == 0 || fxFire_ == 0 || fxSparks_ == 0)) {
        items_.erase(std::remove_if(items_.begin(), items_.end(), [&](const Particle& q) {
            if (fxSmoke_ == 0 && q.type == PType::Smoke) return true;
            if (fxDust_ == 0 && (q.type == PType::Dust || q.type == PType::Shock)) return true;
            if (fxFire_ == 0 && (q.type == PType::Fire || q.type == PType::Flash)) return true;
            if (fxSparks_ == 0 && (q.type == PType::Spark || q.type == PType::Ember)) return true;
            return false;
        }), items_.end());
    }
    if (fxLights_ == 0 && !lights_.empty()) lights_.clear();
}

Particle& Particles::add() {
    if ((int)items_.size() < limit_) {
        items_.emplace_back();
        return items_.back();
    }
    // replace the particle closest to the end of its life
    size_t best = 0;
    float bestT = -1;
    for (size_t i = 0; i < items_.size(); i += std::max<size_t>(1, items_.size() / 64)) {
        float t = items_[i].life / items_[i].maxLife;
        if (t > bestT) { bestT = t; best = i; }
    }
    items_[best] = Particle();
    return items_[best];
}

void Particles::light(const Vec3& p, const Vec3& color, float radius, float life) {
    if (fxLights_ <= 0) return;
    if (lights_.size() >= 32) {
        auto it = std::min_element(lights_.begin(), lights_.end(),
                                   [](const DynLight& a, const DynLight& b) { return a.maxLife - a.life < b.maxLife - b.life; });
        lights_.erase(it);
    }
    lights_.push_back({p, color, radius, 0, life});
}

void Particles::explosion(const Vec3& p, float r) {
    if (teardownVfx_) {
        // 1. Brief blinding white-orange detonation core flash (additive)
        int nFlash = scaleCount(std::min(16, (int)(6 + r * 2)), fxFire_);
        for (int i = 0; i < nFlash; ++i) {
            Particle& q = add();
            Vec3 d = rng_.unitSphere();
            q.p = p + d * (r * 0.25f * rng_.f01());
            q.v = d * (r * rng_.range(2.5f, 5.5f));
            q.size = r * rng_.range(0.55f, 1.15f);
            q.grow = r * 2.2f;
            q.maxLife = rng_.range(0.14f, 0.28f);
            q.drag = 4.5f; q.gravity = -0.2f;
            q.c0 = rgba(1.0f, 0.96f, 0.80f, 1.0f);
            q.c1 = rgba(1.0f, 0.50f, 0.08f, 0.0f);
            q.type = PType::Fire; q.additive = 1;
            q.rot = rng_.range(0, 6.28f); q.spin = rng_.range(-3.0f, 3.0f);
        }
        // 2. Non-additive turbulent blackbody fire tongues (gives Teardown's crisp fiery-orange + charred-soot look!)
        int nFire = scaleCount(std::min(44, (int)(14 + r * 7)), fxFire_);
        for (int i = 0; i < nFire; ++i) {
            Particle& q = add();
            Vec3 d = rng_.unitSphere();
            d.y = std::fabs(d.y) * 0.9f + 0.25f;
            q.p = p + d * (r * 0.42f * rng_.f01());
            q.v = d * (r * rng_.range(1.6f, 4.4f)) + Vec3(0, r * rng_.range(1.4f, 3.0f), 0);
            q.size = r * rng_.range(0.45f, 0.95f);
            q.grow = r * rng_.range(0.9f, 1.6f);
            q.maxLife = rng_.range(0.55f, 1.45f);
            q.drag = 2.8f; q.gravity = -1.1f;
            q.c0 = rgba(1.0f, 0.82f, 0.45f, 1.0f);
            q.c1 = rgba(0.75f, 0.16f, 0.02f, 0.0f);
            q.type = PType::Fire; q.additive = 0;
            q.rot = rng_.range(0, 6.28f); q.spin = rng_.range(-2.2f, 2.2f);
        }
        // 3. Multi-scale towering billowing dark-charcoal & warm-gray volumetric smoke plume
        int nSmoke = scaleCount(std::min(85, (int)(26 + r * 12)), fxSmoke_);
        for (int i = 0; i < nSmoke; ++i) {
            Particle& q = add();
            Vec3 d = rng_.unitSphere();
            d.y = std::fabs(d.y) * 1.15f + 0.15f;
            int layer = (i < nSmoke / 3) ? 0 : ((i < (nSmoke * 3) / 4) ? 1 : 2);
            q.p = p + d * (r * (layer == 0 ? 0.35f : (layer == 1 ? 0.68f : 0.95f)));
            q.v = d * (r * rng_.range(0.7f, 2.5f)) + Vec3(0, r * rng_.range(layer == 2 ? 1.0f : 1.6f, 3.2f), 0);
            q.size = r * (layer == 0 ? rng_.range(0.32f, 0.58f) : (layer == 1 ? rng_.range(0.48f, 0.85f) : rng_.range(0.75f, 1.25f)));
            q.grow = r * (layer == 2 ? rng_.range(0.22f, 0.36f) : rng_.range(0.12f, 0.24f));
            q.maxLife = rng_.range(layer == 2 ? 4.5f : 6.0f, layer == 2 ? 8.5f : 12.0f);
            q.drag = layer == 2 ? 2.1f : 1.65f; q.gravity = -0.22f;
            float tone = layer == 0 ? rng_.range(0.12f, 0.22f) : (layer == 1 ? rng_.range(0.28f, 0.42f) : rng_.range(0.42f, 0.56f));
            float al = layer == 0 ? 0.62f : (layer == 1 ? 0.48f : 0.24f);
            q.c0 = rgba(tone, tone * 0.97f, tone * 0.93f, al);
            q.c1 = rgba(tone * 1.55f, tone * 1.52f, tone * 1.48f, 0.0f);
            q.type = PType::Smoke; q.additive = 0;
            q.rot = rng_.range(0, 6.28f); q.spin = rng_.range(-0.22f, 0.22f);
        }
        // 4. Rolling ground-hugging concrete/sand shockwave dust ring
        int nDust = scaleCount(std::min(48, (int)(16 + r * 7)), fxDust_);
        for (int i = 0; i < nDust; ++i) {
            float a = (6.283185f * i) / nDust + rng_.range(-0.12f, 0.12f);
            Particle& q = add();
            Vec3 rd(std::cos(a), 0.10f, std::sin(a));
            bool veil = (i % 3 == 0);
            q.p = p + rd * (r * 0.55f) + Vec3(0, r * 0.32f, 0);
            q.v = rd * (r * rng_.range(3.2f, 7.2f)) + Vec3(0, rng_.range(0.5f, 1.8f), 0);
            q.size = r * (veil ? rng_.range(0.55f, 0.90f) : rng_.range(0.30f, 0.58f));
            q.grow = r * (veil ? 0.32f : 0.20f);
            q.maxLife = rng_.range(3.2f, 6.5f);
            q.drag = 2.4f; q.gravity = 0.04f;
            q.c0 = rgba(0.56f, 0.51f, 0.44f, veil ? 0.24f : 0.48f);
            q.c1 = rgba(0.74f, 0.70f, 0.65f, 0.0f);
            q.type = PType::Dust; q.additive = 0;
            q.rot = rng_.range(0, 6.28f); q.spin = rng_.range(-0.26f, 0.26f);
        }
        // 5. Glowing hot embers & sparks
        sparks(p, Vec3(0, 1, 0), std::min(75, (int)(18 + r * 9)), 14.0f + r * 2.5f);
        if (fxLights_ > 0) {
            float lscale = fxLights_ == 1 ? 0.65f : (fxLights_ >= 3 ? 1.25f : 1.0f);
            light(p + Vec3(0, r * 0.45f, 0),
                  Vec3(1.0f, 0.56f, 0.16f) * (std::min(38.0f, 8.0f + r * 2.8f) * lscale),
                  std::min(85.0f, r * 5.2f), std::min(1.8f, 0.45f + r * 0.06f));
        }
        return;
    }
    // fireball
    int n = scaleCount((int)(14 + r * 10), fxFire_);
    for (int i = 0; i < n; ++i) {
        Particle& q = add();
        Vec3 d = rng_.unitSphere();
        q.p = p + d * (r * 0.3f * rng_.f01());
        q.v = d * (r * rng_.range(2.0f, 5.0f)) + Vec3(0, r * 1.5f, 0);
        q.size = r * rng_.range(0.5f, 0.9f);
        q.grow = r * 1.2f;
        q.maxLife = rng_.range(0.35f, 0.8f);
        q.drag = 3.5f;
        q.gravity = -0.6f;
        q.c0 = rgba(1.0f, 0.75f, 0.35f, 1.0f);
        q.c1 = rgba(0.9f, 0.25f, 0.05f, 0.0f);
        q.type = PType::Fire;
        q.additive = 1;
        q.rot = rng_.range(0, 6.28f);
        q.spin = rng_.range(-2, 2);
    }
    // thick smoke
    n = scaleCount((int)(10 + r * 8), fxSmoke_);
    for (int i = 0; i < n; ++i) {
        Particle& q = add();
        Vec3 d = rng_.unitSphere();
        d.y = std::fabs(d.y);
        q.p = p + d * (r * 0.5f);
        q.v = d * (r * rng_.range(1.0f, 3.0f)) + Vec3(0, r * 0.8f, 0);
        q.size = r * rng_.range(0.7f, 1.2f);
        q.grow = r * 0.5f;
        q.maxLife = rng_.range(4.0f, 9.0f);
        q.drag = 1.2f;
        q.gravity = -0.12f;
        float g = rng_.range(0.12f, 0.25f);
        q.c0 = rgba(g, g * 0.95f, g * 0.9f, 0.85f);
        q.c1 = rgba(g * 1.6f, g * 1.6f, g * 1.6f, 0.0f);
        q.type = PType::Smoke;
        q.rot = rng_.range(0, 6.28f);
        q.spin = rng_.range(-0.4f, 0.4f);
    }
    sparks(p, Vec3(0, 1, 0), (int)(20 + r * 12), 14.0f + r * 4.0f);
    // shockwave ring and flash
    if (fxDust_ > 0) {
        Particle& s = add();
        s.p = p;
        s.size = r * 0.5f;
        s.grow = r * 18.0f;
        s.maxLife = 0.35f;
        s.drag = 0;
        s.c0 = rgba(1, 1, 1, 0.55f);
        s.c1 = rgba(1, 1, 1, 0);
        s.type = PType::Shock;
    }
    if (fxFire_ > 0) {
        Particle& f = add();
        f.p = p;
        f.size = r * 3.0f;
        f.maxLife = 0.12f;
        f.c0 = rgba(1, 0.9f, 0.7f, 1);
        f.c1 = rgba(1, 0.6f, 0.3f, 0);
        f.type = PType::Flash;
        f.additive = 1;
    }
    light(p + Vec3(0, r * 0.5f, 0), Vec3(18, 11, 5) * (r * 0.6f), r * 9.0f, 0.45f);
}

void Particles::dust(const Vec3& p, float size, uint32_t c, int count) {
    int n = scaleCount(count, fxDust_);
    if (n <= 0) return;
    for (int i = 0; i < n; ++i) {
        Particle& q = add();
        Vec3 d = rng_.unitSphere();
        bool veil = (i % 3 == 0);
        q.p = p + d * (size * 0.3f) + Vec3(0, std::min(size * 0.25f, 0.8f), 0);
        q.v = d * rng_.range(0.5f, 2.5f) + Vec3(0, rng_.range(0.3f, 1.5f), 0);
        q.size = std::min(size * (veil ? rng_.range(0.55f, 0.95f) : rng_.range(0.35f, 0.68f)), 4.6f);
        q.grow = std::min(size * (veil ? 0.30f : 0.20f), 1.20f);
        q.maxLife = rng_.range(2.4f, 5.2f);
        q.drag = 1.85f;
        q.gravity = -0.02f;
        q.c0 = (c & 0x00FFFFFF) | ((uint32_t)((veil ? 0.22f : 0.44f) * 255) << 24);
        q.c1 = (c & 0x00FFFFFF);
        q.type = PType::Dust;
        q.rot = rng_.range(0, 6.28f);
        q.spin = rng_.range(-0.20f, 0.20f);
    }
}

void Particles::sparks(const Vec3& p, const Vec3& n, int count, float speed) {
    int cnt = scaleCount(count, fxSparks_);
    if (cnt <= 0) return;
    for (int i = 0; i < cnt; ++i) {
        Particle& q = add();
        Vec3 d = normalize(rng_.unitSphere() + n * 0.8f);
        q.p = p;
        q.v = d * (speed * rng_.range(0.3f, 1.0f));
        q.size = rng_.range(0.03f, 0.07f);
        q.maxLife = rng_.range(0.3f, 1.1f);
        q.drag = 0.6f;
        q.gravity = 1.0f;
        q.c0 = rgba(1.0f, 0.85f, 0.4f, 1);
        q.c1 = rgba(1.0f, 0.3f, 0.05f, 0);
        q.type = PType::Spark;
        q.additive = 1;
    }
}

void Particles::glass(const Vec3& p, int count) {
    int cnt = scaleCount(count, fxSparks_);
    if (cnt <= 0) return;
    for (int i = 0; i < cnt; ++i) {
        Particle& q = add();
        q.p = p + rng_.unitSphere() * 0.3f;
        q.v = rng_.unitSphere() * rng_.range(1.0f, 6.0f) + Vec3(0, 1.5f, 0);
        q.size = rng_.range(0.03f, 0.08f);
        q.maxLife = rng_.range(0.8f, 1.8f);
        q.drag = 0.2f;
        q.gravity = 1.0f;
        q.c0 = rgba(0.8f, 0.92f, 1.0f, 0.9f);
        q.c1 = rgba(0.8f, 0.92f, 1.0f, 0.0f);
        q.type = PType::Spark;
        q.additive = 1;
    }
}

void Particles::flame(const Vec3& p, const Vec3& dir, float size) {
    if (fxFire_ > 0 && (fxFire_ >= 2 || rng_.f01() < 0.45f)) {
        Particle& q = add();
        q.p = p + rng_.unitSphere() * 0.08f;
        q.v = dir * 0.4f + Vec3(0, rng_.range(1.2f, 2.4f), 0);
        q.size = size * rng_.range(0.4f, 0.7f);
        q.grow = -size * 0.4f;
        q.maxLife = rng_.range(0.4f, 0.8f);
        q.drag = 1.0f;
        q.gravity = -0.3f;
        q.c0 = rgba(1.0f, 0.7f, 0.25f, 1.0f);
        q.c1 = rgba(0.8f, 0.15f, 0.02f, 0.0f);
        q.type = PType::Fire;
        q.additive = 1;
        q.rot = rng_.range(0, 6.28f);
    }
    if (fxSmoke_ > 0 && rng_.f01() < scaleChance(0.35f, fxSmoke_)) smokePuff(p + Vec3(0, size, 0), size * 1.2f, 0.6f);
    if (fxSparks_ > 0 && rng_.f01() < scaleChance(0.2f, fxSparks_)) {
        Particle& e = add();
        e.p = p;
        e.v = Vec3(rng_.range(-0.5f, 0.5f), rng_.range(1.5f, 3.5f), rng_.range(-0.5f, 0.5f));
        e.size = 0.03f;
        e.maxLife = rng_.range(1.0f, 2.5f);
        e.drag = 0.8f;
        e.gravity = -0.1f;
        e.c0 = rgba(1, 0.6f, 0.2f, 1);
        e.c1 = rgba(1, 0.2f, 0.0f, 0);
        e.type = PType::Ember;
        e.additive = 1;
    }
    if (fxLights_ > 0 && rng_.f01() < scaleChance(0.05f, fxLights_))
        light(p + Vec3(0, 0.5f, 0), Vec3(3.0f, 1.4f, 0.4f), 6.0f, 0.3f);
}

void Particles::smokePuff(const Vec3& p, float size, float dark) {
    if (fxSmoke_ <= 0) return;
    Particle& q = add();
    q.p = p;
    q.v = Vec3(rng_.range(-0.3f, 0.3f), rng_.range(0.8f, 1.6f), rng_.range(-0.3f, 0.3f));
    q.size = size;
    q.grow = size * 0.8f;
    q.maxLife = rng_.range(3.0f, 6.0f);
    q.drag = 0.6f;
    q.gravity = -0.05f;
    float g = 0.35f * (1.0f - dark) + 0.08f;
    q.c0 = rgba(g, g, g, 0.55f);
    q.c1 = rgba(g * 1.5f, g * 1.5f, g * 1.5f, 0);
    q.type = PType::Smoke;
    q.rot = rng_.range(0, 6.28f);
    q.spin = rng_.range(-0.3f, 0.3f);
}

void Particles::splash(const Vec3& p, float size) {
    int n = (int)(12 + size * 12);
    for (int i = 0; i < n; ++i) {
        Particle& q = add();
        Vec3 d = rng_.unitSphere();
        d.y = std::fabs(d.y) * 2.5f;
        q.p = p;
        q.v = normalize(d) * rng_.range(2.0f, 7.0f) * std::sqrt(size);
        q.size = rng_.range(0.15f, 0.4f) * std::sqrt(size);
        q.grow = 0.6f;
        q.maxLife = rng_.range(0.6f, 1.4f);
        q.drag = 0.4f;
        q.gravity = 1.0f;
        q.c0 = rgba(0.85f, 0.95f, 1.0f, 0.8f);
        q.c1 = rgba(0.85f, 0.95f, 1.0f, 0.0f);
        q.type = PType::Splash;
    }
}

void Particles::waveSpray(const Vec3& p, const Vec3& flowDir, float strength) {
    float s = std::clamp(strength, 0.3f, 3.0f);
    Vec3 back = flowDir * -1.0f;
    int n = (int)(18 + 26 * s);
    for (int i = 0; i < n; ++i) {   // the sheet: thrown up the wall and back against the flow
        Particle& q = add();
        Vec3 d = rng_.unitSphere();
        d = normalize(Vec3(d.x * 0.6f + back.x * 0.5f, std::fabs(d.y) * 2.2f + 1.2f, d.z * 0.6f + back.z * 0.5f));
        q.p = p + Vec3(rng_.range(-1.0f, 1.0f), rng_.range(0.0f, 0.6f), rng_.range(-1.0f, 1.0f)) * s;
        q.v = d * rng_.range(3.0f, 9.0f) * std::sqrt(s);
        q.size = rng_.range(0.18f, 0.5f) * std::sqrt(s);
        q.grow = 0.9f;
        q.maxLife = rng_.range(0.8f, 1.8f);
        q.drag = 0.35f;
        q.gravity = 1.0f;
        q.c0 = rgba(0.92f, 0.97f, 1.0f, 0.85f);
        q.c1 = rgba(0.92f, 0.97f, 1.0f, 0.0f);
        q.type = PType::Splash;
    }
    int m = (int)(4 + 6 * s);
    for (int i = 0; i < m; ++i) {   // mist hanging over the impact
        Particle& q = add();
        q.p = p + Vec3(rng_.range(-1.5f, 1.5f), rng_.range(0.5f, 2.0f), rng_.range(-1.5f, 1.5f)) * s;
        q.v = Vec3(back.x, 0.6f, back.z) * rng_.range(0.5f, 1.5f);
        q.size = rng_.range(1.2f, 2.4f) * s;
        q.grow = 1.4f;
        q.maxLife = rng_.range(2.0f, 3.5f);
        q.drag = 1.2f;
        q.gravity = -0.02f;
        q.c0 = rgba(0.88f, 0.92f, 0.96f, 0.32f);
        q.c1 = rgba(0.88f, 0.92f, 0.96f, 0.0f);
        q.type = PType::Smoke;
        q.rot = rng_.range(0, 6.28f);
    }
}

void Particles::waterStream(const Vec3& top, const Vec3& land, float flow) {
    float f = std::clamp(flow, 0.1f, 4.0f);
    float drop = std::max(0.5f, top.y - land.y);
    int n = (int)(2 + 3 * f);
    for (int i = 0; i < n; ++i) {   // drops leaving the edge (they fall with gravity to the landing)
        Particle& q = add();
        q.p = top + Vec3(rng_.range(-0.25f, 0.25f), 0, rng_.range(-0.25f, 0.25f));
        q.v = Vec3(rng_.range(-0.3f, 0.3f), rng_.range(-0.5f, 0.0f), rng_.range(-0.3f, 0.3f));
        q.size = rng_.range(0.08f, 0.2f);
        q.grow = 0.05f;
        q.maxLife = std::sqrt(2.0f * drop / 9.81f) + 0.05f;
        q.drag = 0.05f;
        q.gravity = 1.0f;
        q.c0 = rgba(0.85f, 0.93f, 1.0f, 0.75f);
        q.c1 = rgba(0.85f, 0.93f, 1.0f, 0.5f);
        q.type = PType::Splash;
    }
    if (rng_.f01() < 0.5f + 0.15f * f) splash(land + Vec3(0, 0.05f, 0), 0.25f + 0.12f * f * std::min(1.0f, drop / 4.0f));
}

void Particles::muzzle(const Vec3& p, const Vec3& dir) {
    if (fxFire_ > 0) {
        Particle& q = add();
        q.p = p + dir * 0.1f;
        q.size = 0.35f;
        q.maxLife = 0.05f;
        q.c0 = rgba(1, 0.85f, 0.5f, 1);
        q.c1 = rgba(1, 0.5f, 0.2f, 0);
        q.type = PType::Flash;
        q.additive = 1;
        q.rot = rng_.range(0, 6.28f);
    }
    light(p, Vec3(4, 2.6f, 1.2f), 5.0f, 0.06f);
    smokePuff(p + dir * 0.3f, 0.12f, 0.2f);
}

void Particles::tracer(const Vec3& a, const Vec3& b) {
    Particle& q = add();
    Vec3 d = b - a;
    float len = length(d);
    if (len < 1e-3f) return;
    q.p = b;
    q.v = d / len * std::max(len, 12.0f) * 16.666f;
    q.size = 0.045f;
    q.maxLife = 0.045f;
    q.drag = 0;
    q.c0 = rgba(1.0f, 0.78f, 0.30f, 1.0f);
    q.c1 = rgba(1.0f, 0.50f, 0.12f, 0.0f);
    q.type = PType::Tracer;
    q.additive = 1;
}

void Particles::aircraftTracer(const Vec3& head, const Vec3& vel, float lengthM, bool cannon) {
    float sp = length(vel);
    if (sp < 1.0f) return;
    Vec3 dir = vel / sp;
    Particle& q = add();
    q.p = head;
    // Encode exact physical streak vector into q.v (buildInstances scales Tracer by 0.06f)
    q.v = dir * (std::clamp(lengthM, 6.0f, 52.0f) / 0.06f);
    q.size = cannon ? 0.135f : 0.085f;
    // Short single-frame persistence with zero double-motion ghosting (bullet updates each tick)
    q.maxLife = 0.028f;
    q.drag = 0.0f;
    q.gravity = 0.0f;
    q.c0 = cannon ? rgba(1.0f, 0.68f, 0.18f, 1.0f) : rgba(1.0f, 0.80f, 0.32f, 1.0f);
    q.c1 = cannon ? rgba(1.0f, 0.38f, 0.06f, 0.15f) : rgba(1.0f, 0.52f, 0.14f, 0.10f);
    q.type = PType::Tracer;
    q.additive = 1;
}

void Particles::vaporCone(const Vec3& pos, const Vec3& vel, const Vec3& fwd, const Vec3& right, const Vec3& up, float radius, float intensity) {
    // Mach 1.0 Prandtl-Glauert shock condensation cone using real 4K studio volumetric cloud flipbooks
    // Matches jet velocity (vel * 0.88) so the dense white shock cone hugs the fuselage cleanly!
    if (fxSmoke_ <= 0 || intensity < 0.05f) return;
    const int n = 14;
    for (int i = 0; i < n; ++i) {
        float a = ((float)i / (float)n) * 6.283185f + rng_.range(-0.14f, 0.14f);
        Vec3 radial = right * std::cos(a) + up * std::sin(a);
        float ring = rng_.range(0.55f, 1.02f);
        Particle& q = add();
        q.p = pos + radial * (radius * ring) - fwd * (ring * 2.4f + rng_.range(-0.3f, 0.5f));
        q.v = vel * 0.88f + radial * rng_.range(4.0f, 9.0f) - fwd * rng_.range(8.0f, 16.0f);
        q.size = radius * rng_.range(0.52f, 0.82f);
        q.grow = 9.0f;
        q.maxLife = rng_.range(0.065f, 0.115f);
        q.drag = 1.5f;
        q.gravity = 0.0f;
        q.type = PType::Splash;
        q.additive = 0;
        float al = std::clamp(0.90f * intensity, 0.20f, 0.96f);
        q.c0 = rgba(0.98f, 0.99f, 1.00f, al);
        q.c1 = rgba(0.93f, 0.96f, 1.00f, 0.0f);
        q.rot = rng_.range(0.0f, 6.28f);
        q.spin = rng_.range(-2.2f, 2.2f);
    }
}

void Particles::wingCloud(const Vec3& pos, const Vec3& vel, const Vec3& right, const Vec3& up, const Vec3& fwd, float halfSpan, float strength) {
    // War Thunder style over-wing & LEX high-G condensation vapor cloud (moves with the jet so it wraps the wings!)
    if (fxSmoke_ <= 0 || strength < 0.05f) return;
    const int perSide = (strength > 0.55f) ? 4 : 3;
    for (int side = -1; side <= 1; side += 2) {
        for (int i = 0; i < perSide; ++i) {
            float spanT = rng_.range(0.22f, 0.88f);
            float xOff = (float)side * (0.9f + spanT * (halfSpan - 1.1f));
            float zOff = 1.15f - spanT * 2.55f + rng_.range(-0.55f, 0.45f);
            float yOff = 0.28f + rng_.range(0.0f, 0.42f) * strength;
            Particle& q = add();
            q.p = pos + right * xOff + up * yOff + fwd * zOff;
            // Inherit 90% of jet velocity so the condensation sheet hugs & streams cleanly over the upper wing!
            q.v = vel * 0.90f - fwd * rng_.range(4.0f, 12.0f) + up * rng_.range(0.8f, 2.8f) + right * ((float)side * rng_.range(0.5f, 2.2f));
            q.size = (1.35f + 1.45f * strength) * (1.15f - 0.35f * spanT);
            q.grow = 6.5f;
            q.maxLife = rng_.range(0.065f, 0.125f);
            q.drag = 1.8f;
            q.gravity = 0.0f;
            q.type = PType::Splash;
            q.additive = 0;
            float al = std::clamp(0.86f * strength, 0.24f, 0.94f);
            q.c0 = rgba(0.97f, 0.99f, 1.00f, al);
            q.c1 = rgba(0.92f, 0.96f, 1.00f, 0.0f);
            q.rot = rng_.range(0.0f, 6.28f);
            q.spin = rng_.range(-2.5f, 2.5f);
        }
    }
}

void Particles::wingtipVapor(const Vec3& pos, const Vec3& vel, float strength) {
    // High-G / LEX volumetric condensation ribbon using real 4K studio smoke flipbooks
    if (fxSmoke_ <= 0 || strength < 0.05f) return;
    Particle& q = add();
    q.p = pos + rng_.unitSphere() * 0.06f;
    q.v = vel * 0.22f + rng_.unitSphere() * 0.5f;
    q.size = 0.46f + 0.48f * strength;
    q.grow = 1.85f;
    q.maxLife = rng_.range(0.32f, 0.55f);
    q.drag = 2.4f;
    q.gravity = 0.0f;
    q.type = PType::Splash;
    q.additive = 0;
    float al = std::clamp(0.78f * strength, 0.18f, 0.88f);
    q.c0 = rgba(0.96f, 0.98f, 1.00f, al);
    q.c1 = rgba(0.91f, 0.95f, 1.00f, 0.0f);
    q.rot = rng_.range(0.0f, 6.28f);
    q.spin = rng_.range(-1.8f, 1.8f);
}

void Particles::flareTrail(const Vec3& pos, const Vec3& vel) {
    // Incandescent countermeasure flare core (real Houdini Flame02) + volumetric white smoke + dynamic RT light!
    if (fxFire_ > 0) {
        Particle& f = add();
        f.p = pos;
        f.v = vel * 0.15f + rng_.unitSphere() * 1.2f;
        f.size = 0.95f;
        f.grow = 0.8f;
        f.maxLife = 0.08f;
        f.drag = 2.5f;
        f.gravity = 0.0f;
        f.type = PType::Fire;
        f.additive = 1;
        f.c0 = rgba(1.0f, 0.96f, 0.78f, 1.0f);
        f.c1 = rgba(1.0f, 0.58f, 0.14f, 0.0f);
        f.rot = rng_.range(0.0f, 6.28f);
    }
    if (fxSmoke_ > 0) {
        Particle& s = add();
        s.p = pos;
        s.v = vel * 0.08f + rng_.unitSphere() * 1.4f;
        s.size = 0.65f;
        s.grow = 2.2f;
        s.maxLife = rng_.range(1.2f, 2.2f);
        s.drag = 2.2f;
        s.gravity = -0.04f;
        s.type = PType::Smoke;
        s.additive = 0;
        s.c0 = rgba(0.94f, 0.93f, 0.90f, 0.68f);
        s.c1 = rgba(0.88f, 0.88f, 0.86f, 0.0f);
        s.rot = rng_.range(0.0f, 6.28f);
        s.spin = rng_.range(-1.5f, 1.5f);
    }
    light(pos, Vec3(4.8f, 3.5f, 1.6f), 28.0f, 0.07f);
}

void Particles::rocketTrail(const Vec3& p, const Vec3& v) {
    if (fxSmoke_ > 0) {
        Particle& q = add();
        q.p = p - normalize(v) * 0.3f;
        q.v = rng_.unitSphere() * 0.4f;
        q.size = 0.35f;
        q.grow = 1.2f;
        q.maxLife = rng_.range(1.5f, 3.0f);
        q.drag = 1.0f;
        q.gravity = -0.05f;
        q.c0 = rgba(0.75f, 0.75f, 0.72f, 0.7f);
        q.c1 = rgba(0.85f, 0.85f, 0.85f, 0);
        q.type = PType::Smoke;
        q.rot = rng_.range(0, 6.28f);
    }
    if (fxFire_ > 0) {
        Particle& f = add();
        f.p = p - normalize(v) * 0.35f;
        f.size = 0.3f;
        f.maxLife = 0.06f;
        f.c0 = rgba(1, 0.8f, 0.4f, 1);
        f.c1 = rgba(1, 0.4f, 0.1f, 0);
        f.type = PType::Fire;
        f.additive = 1;
    }
}

void Particles::collapseDust(const Vec3& p, float size, uint32_t c, int count) {
    int n = scaleCount(count >= 0 ? count : std::min(60, (int)(size * 1.5f) + 10), fxDust_);
    if (n <= 0) return;
    for (int i = 0; i < n; ++i) {
        Particle& q = add();
        Vec3 d = rng_.unitSphere();
        d.y = std::fabs(d.y) * 0.4f;
        q.p = p + Vec3(d.x, 0, d.z) * (size * 0.6f);
        q.v = normalize(Vec3(d.x, 0.2f, d.z)) * rng_.range(2.0f, 6.0f);
        q.size = size * 0.25f * rng_.range(0.6f, 1.2f);
        q.grow = size * 0.12f;
        q.maxLife = rng_.range(6.0f, 12.0f);
        q.drag = 0.7f;
        q.gravity = -0.02f;
        q.c0 = (c & 0x00FFFFFF) | ((uint32_t)(0.7f * 255) << 24);
        q.c1 = (c & 0x00FFFFFF);
        q.type = PType::Dust;
        q.rot = rng_.range(0, 6.28f);
        q.spin = rng_.range(-0.2f, 0.2f);
    }
}

void Particles::crater(const Vec3& p, float size) {
    dust(p, size * 0.5f, rgba(0.45f, 0.38f, 0.3f, 1), (int)(8 + size * 4));
}

void Particles::update(float dt, const Vec3& wind) {
    for (size_t i = 0; i < items_.size();) {
        Particle& q = items_[i];
        q.life += dt;
        if (q.life >= q.maxLife) {
            q = items_.back();
            items_.pop_back();
            continue;
        }
        q.v.y -= 9.81f * q.gravity * dt;
        Vec3 rel = q.v - (q.type == PType::Smoke || q.type == PType::Dust ? wind : Vec3());
        q.v = q.v - rel * std::min(1.0f, q.drag * dt);
        if (q.type != PType::Tracer) q.p = q.p + q.v * dt;
        q.size = std::max(0.01f, q.size + q.grow * dt);
        q.rot += q.spin * dt;
        ++i;
    }
    for (size_t i = 0; i < lights_.size();) {
        lights_[i].life += dt;
        if (lights_[i].life >= lights_[i].maxLife) {
            lights_[i] = lights_.back();
            lights_.pop_back();
            continue;
        }
        ++i;
    }
}

void Particles::buildInstances(const Vec3& cam, std::vector<ParticleInstance>& out, uint32_t& additiveCount) const {
    out.clear();
    out.reserve(items_.size());
    auto make = [&](const Particle& q) {
        ParticleInstance pi;
        float t = q.life / q.maxLife;
        pi.x = q.p.x; pi.y = q.p.y; pi.z = q.p.z;
        pi.size = q.size;
        Vec3 d(0, 0, 0);
        if (q.type == PType::Tracer || q.type == PType::Spark) d = q.v * (q.type == PType::Tracer ? 0.06f : 0.03f);
        pi.dx = d.x; pi.dy = d.y; pi.dz = d.z;
        pi.rot = q.rot;
        // fade in quickly for soft particles
        uint32_t c = lerpColor(q.c0, q.c1, t);
        if (!q.additive && q.maxLife >= 0.22f && t < 0.08f) {
            uint32_t a = (uint32_t)((c >> 24) * (t / 0.08f));
            c = (c & 0x00FFFFFF) | (a << 24);
        }
        pi.color = c;
        uint32_t age8 = (uint32_t)std::clamp((int)(t * 255.0f), 0, 255);
        uint32_t variant = ((uint32_t)std::abs((int)(q.maxLife * 997.0f + q.spin * 131.0f))) & 15u;
        pi.flags = (q.additive ? 1u : 0u) | (teardownVfx_ ? 2u : 0u) | ((uint32_t)q.type << 8) | (age8 << 16) | (variant << 24);
        return pi;
    };
    for (const Particle& q : items_)
        if (q.additive) out.push_back(make(q));
    additiveCount = (uint32_t)out.size();
    std::vector<std::pair<float, uint32_t>> order;
    order.reserve(items_.size());
    for (uint32_t i = 0; i < items_.size(); ++i)
        if (!items_[i].additive) order.push_back({length2(items_[i].p - cam), i});
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (auto& o : order) out.push_back(make(items_[o.second]));
}


// Literal port of ArchGame_Ultra.cpp L4267-4283: crisp BM-21 breech flame/smoke backblast (ZERO explosion lag!)
void Particles::gradBackblast(const Vec3& breech, const Vec3& muzzle, const Vec3& dir) {
    for (int i = 0; i < 4; ++i) {
        bool isFire = (i < 2);
        if (isFire && fxFire_ <= 0) continue;
        if (!isFire && fxSmoke_ <= 0) continue;
        Particle& q = add();
        q.p = breech - dir * (rng_.f01() * 0.9f);
        q.v = -dir * rng_.range(20.0f, 44.0f) + Vec3(rng_.range(-2.25f, 2.25f), rng_.range(1.2f, 4.0f), rng_.range(-2.25f, 2.25f));
        q.size = isFire ? 0.95f : rng_.range(1.5f, 2.8f);
        q.grow = 3.6f;
        q.maxLife = isFire ? 0.14f : rng_.range(0.60f, 1.05f);
        q.drag = 3.2f;
        q.gravity = isFire ? -0.4f : -0.15f;
        q.type = isFire ? PType::Fire : PType::Smoke;
        q.additive = isFire ? 1 : 0;
        q.c0 = isFire ? rgba(1.0f, 0.82f, 0.35f, 1.0f) : rgba(0.62f, 0.60f, 0.57f, 0.78f);
        q.c1 = isFire ? rgba(0.95f, 0.30f, 0.04f, 0.0f) : rgba(0.75f, 0.74f, 0.72f, 0.0f);
        q.rot = rng_.range(0, 6.28f); q.spin = rng_.range(-2.5f, 2.5f);
    }
    // Subtle front muzzle ignition puff
    if (fxSmoke_ <= 0) return;
    Particle& mf = add();
    mf.p = muzzle + dir * 0.15f;
    mf.v = dir * 8.0f + Vec3(rng_.range(-1.0f, 1.0f), 1.0f, rng_.range(-1.0f, 1.0f));
    mf.size = 0.45f; mf.grow = 2.8f; mf.maxLife = 0.28f; mf.drag = 4.0f; mf.gravity = -0.1f;
    mf.type = PType::Smoke; mf.additive = 0;
    mf.c0 = rgba(0.72f, 0.70f, 0.68f, 0.65f); mf.c1 = rgba(0.8f, 0.8f, 0.8f, 0.0f);
    mf.rot = rng_.range(0, 6.28f); mf.spin = rng_.range(-2.0f, 2.0f);
}

// Literal port of ArchGame_Ultra.cpp L6002-6010: twin-trench lateral ICBM ignition exhaust jets!
void Particles::icbmPadTrench(const Vec3& padPos) {
    for (int i = 0; i < 6; ++i) {
        float side = (i % 2 == 0) ? 1.0f : -1.0f;
        bool isFire = (i < 2);
        if (isFire && fxFire_ <= 0) continue;
        if (!isFire && fxSmoke_ <= 0) continue;
        Particle& q = add();
        q.p = padPos + Vec3(rng_.range(-1.2f, 1.2f), rng_.range(1.2f, 2.6f), side * rng_.range(2.0f, 6.0f));
        q.v = Vec3(rng_.range(-4.0f, 4.0f), rng_.range(2.5f, 8.5f), side * rng_.range(22.0f, 50.0f));
        q.size = rng_.range(3.2f, 7.4f);
        q.grow = 6.5f;
        q.maxLife = rng_.range(1.4f, 2.8f);
        q.drag = 1.6f; q.gravity = -0.2f;
        q.type = isFire ? PType::Fire : PType::Smoke;
        q.additive = isFire ? 1 : 0;
        q.c0 = isFire ? rgba(1.0f, 0.88f, 0.42f, 1.0f) : rgba(0.86f, 0.85f, 0.82f, 0.88f);
        q.c1 = isFire ? rgba(0.95f, 0.32f, 0.04f, 0.0f) : rgba(0.92f, 0.92f, 0.90f, 0.0f);
        q.rot = rng_.range(0, 6.28f); q.spin = rng_.range(-1.5f, 1.5f);
    }
}

// Literal ArchGame_Ultra.cpp in-flight rocket motor flame & smoke contrail (for BM-21 rockets & ICBM)
void Particles::rocketTrail(const Vec3& pos, const Vec3& dir, bool isIcbm, bool reentry) {
    // 1. Bright motor exhaust flame bead (or hypersonic reentry plasma)
    if (fxFire_ > 0) {
        Particle& f = add();
        f.p = pos - dir * (isIcbm ? 6.5f : 1.45f);
        f.v = -dir * (isIcbm ? 32.0f : 14.0f) + rng_.unitSphere() * (isIcbm ? 2.5f : 0.6f);
        f.size = isIcbm ? (reentry ? 4.2f : 3.2f) : 0.42f;
        f.grow = isIcbm ? 4.5f : 1.2f;
        f.maxLife = isIcbm ? 0.16f : 0.09f;
        f.drag = 3.0f; f.gravity = 0.0f;
        f.type = PType::Fire; f.additive = 1;
        f.c0 = reentry ? rgba(1.0f, 0.95f, 0.85f, 1.0f) : rgba(1.0f, 0.78f, 0.28f, 1.0f);
        f.c1 = rgba(0.95f, 0.25f, 0.03f, 0.0f);
        f.rot = rng_.range(0, 6.28f); f.spin = rng_.range(-3.0f, 3.0f);
    }
    // 2. Crisp white/gray contrail smoke puff
    if (fxSmoke_ > 0) {
        Particle& s = add();
        s.p = pos - dir * (isIcbm ? 9.5f : 1.75f);
        s.v = -dir * (isIcbm ? 10.0f : 3.0f) + rng_.unitSphere() * (isIcbm ? 2.0f : 0.5f);
        s.size = isIcbm ? 3.8f : 0.52f;
        s.grow = isIcbm ? 5.2f : 1.35f;
        s.maxLife = isIcbm ? 4.5f : 1.55f;
        s.drag = 1.4f; s.gravity = -0.05f;
        s.type = PType::Smoke; s.additive = 0;
        s.c0 = rgba(0.84f, 0.83f, 0.80f, isIcbm ? 0.80f : 0.65f);
        s.c1 = rgba(0.90f, 0.90f, 0.88f, 0.0f);
        s.rot = rng_.range(0, 6.28f); s.spin = rng_.range(-1.2f, 1.2f);
    }
}

}  // namespace ag
