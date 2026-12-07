// Destruction core: carving (explosions, bullets, impacts, tools), incremental
// structural integrity, detachment into Jolt rigid bodies, body fracture and
// splitting, debris fragments, fire spread, body budgets (sleep + bake back into
// static voxels), and FX events for particles / audio / camera shake.
#pragma once

#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/FlatSet.h"
#include "core/Jobs.h"
#include "core/Settings.h"
#include "destruction/BodyBuild.h"
#include "destruction/Debris.h"
#include "destruction/StructuralGraph.h"
#include "destruction/Vox3dBridge.h"
#include "physics/Physics.h"

#include <Jolt/Physics/Constraints/Constraint.h>
#include "voxel/TerrainSystem.h"
#include "voxel/VoxelWorld.h"

namespace ag {

enum class FxType : uint8_t {
    Explosion,     // size = radius
    Break,         // voxels broke: count, material
    GlassShatter,  // count
    Impact,        // body hit something: size = energy^(1/3)
    BulletHit,     // material
    Collapse,      // big piece detached: size = mass^(1/3), count = voxels
    FireStart,
    Flame,         // a burning voxel emitting fire this tick
    Burnout,
    Splash,        // body/debris entering water: size
    Dust,          // generic dust puff: size
    Crater,        // terrain crater: size
    Creak,         // pre-failure structural creak: size = urgency, energy = mass involved (kg)
    Groan          // a storey / whole block about to give way: size = urgency, energy = mass (kg)
};

struct FxEvent {
    FxType type;
    Vec3 pos;
    Vec3 dir;
    float size = 1;
    uint8_t material = 0;
    uint8_t palette = 0;
    int count = 1;
    float energy = 0;    // J released (Collapse: m g h of the piece; Impact / Break: fracture energy)
    float mass = 0;      // kg involved (Collapse, Impact)
};

struct VoxelBody {
    uint32_t id = 0;
    JPH::BodyID body;
    VoxelGrid grid;
    MassInfo mass;
    MeshData mesh;
    std::vector<BoxCollider> boxes;   // collider boxes (grid-local metres), for the debug view
    uint32_t meshVersion = 1;
    Vec3 pos;            // world position of the grid origin (corner)
    Quat rot;
    Vec3 prevPos;        // previous physics step (render interpolation)
    Quat prevRot;
    Vec3 vel;
    float age = 0, sleepTime = 0, lastImpact = -10;
    bool rebuildPending = false, dirtyAgain = false, inWater = false, active = true;
    uint8_t tag = 0;     // 0 world piece, 1 prop/car, 2 projectile-like
    BodyFractureGraph fracture;
    // A toppling block turns about the edge of its remaining supports (a plastic hinge in the
    // crushed columns) until it has leaned far enough for the hinge to tear, then falls free.
    JPH::Ref<JPH::Constraint> hinge;
    float hingeReleaseDeg = 0.0f;
    float hingeTime = 0.0f;
    float hingeStall = 0.0f;
    float slowTime = 0.0f;       // seconds spent going nowhere (rubble settling)
    Vec3 lastVel;                // last frame's velocity (squeeze-out guard)
    float calmTime = 0.0f;       // seconds since it last moved faster than a slow creep
    float wetTime = -100.0f;     // when the water sim last acted on it
    float jamT = 0.0f, jamPath = 0.0f;   // a 1.5 s window: how far it went, and from where
    Vec3 jamFrom, jamLast;
    bool jammed = false;         // last window: it shook about and got nowhere (squeezed in a heap)
    bool damped = false;         // settling: heavy damping until it moves for real again
    Vec3 restPos;                // where it was when that began (and its attitude)
    Quat restRot;
    uint64_t crushFrame = 0;     // energy-budget crushing: the frame and the energy spent in it
    double crushSpentJ = 0.0;     // seconds it has stopped turning (come to rest on something else)
    float maxTiltDeg = 0.0f;     // largest tilt from its spawn attitude (tests, rumble)
    Quat spawnRot;
    Mat4 model() const { return Mat4::translation(pos) * Mat4::rotation(rot) * Mat4::scale(Vec3(grid.vs)); }
    Mat4 modelInterpolated(float a) const {
        return Mat4::translation(lerp(prevPos, pos, a)) * Mat4::rotation(slerp(prevRot, rot, a)) * Mat4::scale(Vec3(grid.vs));
    }
    Vec3 toLocalVoxel(const Vec3& world) const { return rot.conj().rotate(world - pos) / grid.vs; }
    Vec3 toWorld(const Vec3& localMetres) const { return pos + rot.rotate(localMetres); }
};

struct DestructionStats {
    int bodies = 0, activeBodies = 0, debris = 0, burning = 0;
    int pendingDetachJobs = 0, pendingBodyJobs = 0, seedsQueued = 0;
    uint64_t voxelsRemoved = 0, piecesSpawned = 0, bodiesBaked = 0, searches = 0;
    int lastSearchVisited = 0;
    uint64_t endAnchor = 0, endJoined = 0, endUnloaded = 0, endFloating = 0, endDeferred = 0, endCapped = 0;
    int largestSearch = 0;
    int hingesMade = 0, hingesReleased = 0, pancakeTransfers = 0;
    int crushFronts = 0, crushStoreys = 0, crushArrests = 0;
    int squeezeClamps = 0;
    int sweepsDone = 0;   // post-collapse integrity sweeps completed
    double pancakeMomentumIn = 0, pancakeMomentumOut = 0;   // kg m/s, summed over pancake transfers
    float searchMsThisFrame = 0;
    float phaseMaxMs[8] = {};   // contacts, detach, bodyjobs, waits, structure, bodies, fire, debris
    double crushEnergyBudgetJ = 0.0;
    double crushEnergySpentJ = 0.0;
    uint64_t crushVoxelsRemoved = 0;
    double crushVolumeM3 = 0.0;
    uint64_t fuelExplosions = 0;
};

class Destruction {
public:
    // The flood / tsunami simulation applies buoyancy and drag to bodies inside this rectangle
    // (world x0, z0, x1, z1); the simple sea model here only acts outside it.
    // Deterministic run: wall-clock budgets off (the voxel budgets stay), for bit-exact comparisons.
    void setDeterministic(bool on) { deterministic_ = on; }
    void setHydroDomain(float x0, float z0, float x1, float z1) { hydro_[0] = x0; hydro_[1] = z0; hydro_[2] = x1; hydro_[3] = z1; hydroSet_ = true; }
    Destruction(VoxelWorld& world, TerrainSystem& terrain, Physics& physics, JobPool& jobs, const Settings& settings);
    ~Destruction();

    // power ~1 for C4 / rockets; >= 3 also removes foundations (heavy bombs).
    void explode(const Vec3& center, float radius, float power = 1.0f);
    // Bullet / fragment hit at a world point; energy in joules.
    void bulletHit(const Vec3& point, const Vec3& dir, float energy);
    // Generic damage sphere (hammer, impacts); returns voxels removed.
    int carve(const Vec3& center, float radius, float power, bool spawnDebris = true);
    void ignite(const Vec3& point, float radius);
    // Applies a radial impulse to every dynamic body in range.
    void blastBodies(const Vec3& center, float radius, float power);

    // Creates a dynamic body from a voxel grid (cars, props, thrown objects).
    uint32_t spawnBody(const VoxelGrid& grid, const Vec3& originWorld, const Quat& rot, const Vec3& vel,
                       const Vec3& angVel, uint8_t tag);
    // Damages a dynamic body: removes voxels within radius (m) of a world point and re-splits.
    int damageBody(uint32_t id, const Vec3& worldPoint, float radius, float power);
    void scorchBody(uint32_t id, const Vec3& worldPoint, float radius);

    void update(float dt);
    // Called for every impact strong enough to matter (game: props, player knockback, sounds).
    std::function<void(const ContactEvent&, float energy)> impactHook;

    VoxelBody* bodyFromUserData(uint64_t ud);
    VoxelBody* body(uint32_t id);
    const std::unordered_map<uint32_t, std::unique_ptr<VoxelBody>>& bodies() const { return bodies_; }
    void takeRemovedBodies(std::vector<uint32_t>& out) { out.swap(removedBodies_); removedBodies_.clear(); }
    std::vector<FxEvent>& fx() { return fx_; }
    DebrisSystem& debris() { return debris_; }
    StructuralManager& structural() { return *structural_; }
    const StructuralManager& structural() const { return *structural_; }
    const MaterialTables& materials() const { return mt_; }
    const DestructionStats& stats() const { return stats_; }
    int sweepsPending() const { return (int)sweeps_.size(); }
    // The water sim's buoyancy and currents act on this body: it floats or is carried, it is not a
    // piece of rubble settling (the heap-sleep logic leaves it alone).
    void markWet(uint64_t userData) { if (VoxelBody* b = bodyFromUserData(userData)) b->wetTime = time_; }
    const Vox3dStats& vox3dStats() const { return vox3d_->stats(); }
    bool isBurning(int x, int y, int z) const { return burning_.count(packVoxel(x, y, z)) != 0; }
    const std::unordered_map<uint64_t, float>& burning() const { return burning_; }
    bool idle() const;   // no searches, jobs or seeds pending (tests)
    // Removes every dynamic piece, debris fragment and fire inside a world box (main-menu showcase
    // clean-up after its staged demolition). Returns the number of bodies removed.
    int clearArea(const Vec3& mn, const Vec3& mx);
    // Chunks whose colliders bodies are waiting for (mesh these first).
    void waitingChunks(std::unordered_set<uint64_t>& out) const {
        out.clear();
        for (const auto& w : waits_)
            for (const auto& c : w.chunks) out.insert(c.first);
        for (uint64_t k : crushPriorityChunks_) out.insert(k);
    }
    void flush(int maxFrames = 600);  // runs update(0) until idle (tests / loading)
    void takeCrushPriorityChunks(std::vector<uint64_t>& out, int maxCount = 6) {
        out.clear();
        for (auto it = crushPriorityChunks_.begin(); it != crushPriorityChunks_.end() && (int)out.size() < maxCount;) {
            out.push_back(*it);
            it = crushPriorityChunks_.erase(it);
        }
    }

private:
    float hydro_[4] = {0, 0, 0, 0};
    bool hydroSet_ = false;
    struct Removed { int x, y, z; uint8_t pal; };
    void removeVoxels(std::vector<Removed>& rem, const Vec3& blastCenter, float blastRadius, float debrisSpeed, bool spawnDebris);
    int carveInternal(const Vec3& c, float radius, float power, float glassRadius, float debrisSpeed, bool spawnDebris);
    void onWorldCarved(const Vec3& mn, const Vec3& mx);
    void endSearch(uint8_t result);
    void pushBucket(uint64_t key, int y);
    bool popBucket(uint64_t& key);
    float bakeAfterSeconds() const;
    int minBodyVoxels() const;
    void addSeedsAround(int x, int y, int z);
    void processStructure();
    bool runSearchStep(int& budget);
    void finishFloating();
    // Absorption runs time-sliced after the main search found a floating piece.
    bool absorbStep(int& budget);
    void absorbBegin();
    int searchPhase_ = 0;
    int sMin_[3] = {0, 0, 0}, sMax_[3] = {0, 0, 0};   // bounds of the active search               // 0 searching, 1 absorbing weak boundary
    size_t absorbIdx_ = 0, absorbWork_ = 0;
    bool absorbAttached_ = false, absorbInComp_ = false;
    FlatMap<uint8_t> absorbSeen_{64};
    std::vector<uint64_t> absorbComp_, absorbStack_;
    std::vector<uint8_t> absorbVals_;
    void resetBatch();
    bool isAnchor(int x, int y, int z, uint8_t pal) const;
    void integrateDetach();
    void integrateBodyJobs();
    void processContacts();
    void updateBodies(float dt);
    void updateFire(float dt);
    void detachRegionFromStructural(const StructuralFailRequest& req);
    void applyImpactFracture(VoxelBody& b, const Vec3& worldPt, float radius, float power, float impulseNs);
    // Phase 7 Fix Pass: energy-budget crushing of static voxels with momentum conservation.
    int energyBudgetCrush(VoxelBody& mover, const Vec3& contactPt, const Vec3& intoStatic, float approachSpeed,
                          bool resting, int& frameVoxelBudget, double frameDeadline);
    void scheduleBodyRebuild(VoxelBody& b);
    uint32_t createBody(BuiltPiece& piece, const Vec3& originWorld, const Quat& rot, const Vec3& vel, const Vec3& angVel, uint8_t tag,
                        bool kinematic = false);
    void destroyBody(uint32_t id);
    void releaseHinge(VoxelBody& b);
    uint64_t crushFrame_ = 0;
    float blastTime_ = -100.0f;
    bool restsOnStatic(const VoxelBody& b) const;
    bool tryPancake(VoxelBody& mover, const Vec3& point, float approachSpeed, bool& crushedThrough);
    // Progressive crush-down: a building-scale mass that has punched into the storeys of a building
    // below it. Storey by storey: if what it brings (its kinetic energy as it reaches the floor) is
    // more than the storey can absorb (its slabs punching, its columns' plastic hinges), the storey
    // gives way ahead of it (to rubble and dust) and the two go on together (momentum conserved);
    // otherwise the collapse is arrested there.
    struct CrushFront {
        uint32_t building = 0;
        float yFront = 0;                      // top of the floor slab the mass is coming down onto
        float x0 = 0, x1 = 0, z0 = 0, z1 = 0;  // its footprint
        float timeout = 0;
        float vIn = 0;                         // speed of the mass as it comes onto the floor (m/s, down)
    };
    std::vector<CrushFront> fronts_;
    void startCrushFrontAtDrop(const StructuralFailRequest& req);
    // After a building-scale collapse, once the dust has settled, the integrity search is run over
    // every exposed voxel of the site (time-sliced): whatever the chain of cuts, crushes and bakes left
    // hanging in the air - a scrap of floor, a window frame - is found and comes down.
    struct Sweep { int x0, y0, z0, x1, y1, z1; int cy, cz; float delay; float deferred = 0; };
    std::vector<Sweep> sweeps_;
    void scheduleSweep(int x0, int y0, int z0, int x1, int y1, int z1, float delay);
    void runSweeps(float dt);
    void startCrushFront(uint32_t building, const VoxelBody& mover, float yFront);
    void updateCrushFronts(float dt);
    void bakeBody(VoxelBody& b);
    struct BakeCell { int x, y, z; uint8_t v; };
    bool deterministic_ = false;
    // a wall-clock budget (keeps a slow CPU's frame rate); unbounded in a deterministic run
    double budgetDeadline(double ms) const;
    bool bakeHeld(const std::vector<BakeCell>& cells, const std::unordered_set<uint64_t>& cellKeys) const;
    void bodyToDebris(VoxelBody& b, int maxFragments);
    void spawnDebrisFromVoxel(const Vec3& centre, uint8_t pal, const Vec3& vel, float size);
    BuildParams buildParams() const;

    VoxelWorld& world_;
    TerrainSystem& terrain_;
    Physics& phys_;
    JobPool& jobs_;
    const Settings& settings_;
    MaterialTables mt_;
    std::unique_ptr<StructuralManager> structural_;
    std::unique_ptr<Vox3dBridge> vox3d_;
    DebrisSystem debris_;
    std::vector<FxEvent> fx_;
    Rng rng_{0xC0FFEE};
    Rng debrisRng_{0xDEB215};

    // bodies
    std::unordered_map<uint32_t, std::unique_ptr<VoxelBody>> bodies_;
    std::vector<uint32_t> removedBodies_;
    uint32_t nextBodyId_ = 1;

    // structural integrity
    std::vector<uint64_t> seeds_;            // queued seed voxels
    FlatMap<uint32_t> visited_;              // shared by all searches of the batch: (searchId+1) | run << 28
    std::vector<uint8_t> outcome_;           // per search id: 0 running, 1 supported, 2 floating, 3 deferred
    bool batchActive_ = false;
    bool searchActive_ = false;
    uint32_t searchId_ = 0;
    std::vector<std::vector<uint64_t>> buckets_;   // y bucket queue
    int bucketMin_ = 0, bucketMax_ = 0, bucketCount_ = 0;
    uint64_t activeSeed_ = 0;
    std::vector<uint64_t> searchList_;       // voxels visited by the active search
    std::vector<uint8_t> searchVals_;        // their palette values
    std::vector<uint64_t> searchBoundary_;   // solid neighbours excluded by the weak-material rule
    Vec3 batchMin_, batchMax_;               // world-voxel bounds touched by the batch
    // Floating pieces being built on workers: their voxels stay in the world until the
    // body is ready. Searches touching these boxes are deferred until then.
    struct PendingBox { int x0, y0, z0, x1, y1, z1; uint32_t job; };
    std::vector<PendingBox> pendingBoxes_;
    uint32_t nextDetachJob_ = 1;
    bool inPendingBox(int x, int y, int z) const {
        for (const PendingBox& b : pendingBoxes_)
            if (x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1 && z >= b.z0 && z <= b.z1) return true;
        return false;
    }
    std::vector<uint64_t> deferredSeeds_;

    struct DetachResult {
        uint32_t job = 0;
        int ox, oy, oz;
        std::vector<std::pair<uint64_t, uint32_t>> chunkVersions;   // chunks of the piece at submission
        std::vector<uint64_t> boundary;
        std::vector<uint64_t> keys;
        std::vector<uint8_t> vals;
        std::vector<BuiltPiece> pieces;
        bool topple = false;
        Vec3 toppleDir;
        bool hasPivot = false;
        Vec3 pivot;
        Vec3 initVel;
    };
    SafeQueue<std::unique_ptr<DetachResult>> detachDone_;
    struct BodyJobResult {
        uint32_t bodyId;
        std::vector<BuiltPiece> pieces;
    };
    SafeQueue<std::unique_ptr<BodyJobResult>> bodyDone_;
    std::shared_ptr<std::atomic<int>> detachInFlight_, bodyInFlight_;
    std::shared_ptr<std::atomic<bool>> alive_;

    // Bodies wait (kinematic) until the static colliders of the chunks they were cut
    // from have been rebuilt, so they never spawn inside stale collision geometry.
    struct ColliderWait {
        uint32_t bodyId;
        std::vector<std::pair<uint64_t, uint32_t>> chunks;   // chunk key, required version
        float timeLeft;
        bool removeWhenReady;                                  // baked body: destroy when ready
        Vec3 vel, angVel;                                      // initial velocity when released
        bool hinge = false;                                    // released turning about a hinge line
        Vec3 hingePivot, hingeAxis;
    };
    std::vector<ColliderWait> waits_;
    std::unordered_set<uint64_t> crushPriorityChunks_;
    void processWaits(float dt);
    // mn/mx: inclusive world-voxel bounds of the voxels involved
    void addWait(uint32_t bodyId, int mnx, int mny, int mnz, int mxx, int mxy, int mxz, bool removeWhenReady);

    // fire
    std::unordered_map<uint64_t, float> burning_;
    struct PendingFuelBlast { Vec3 pos; float radius = 8.5f; float power = 2.6f; float delay = 0.45f; };
    std::vector<PendingFuelBlast> pendingFuelBlasts_;
    std::unordered_map<uint64_t, float> fuelBlastCells_;
    bool isFuelVoxel(uint8_t pal) const;
    bool isPipeSteelVoxel(uint8_t pal) const;
    void queueFuelBlast(const Vec3& pos, float radius, float power, float delay);
    float fireTick_ = 0;

    std::vector<ContactEvent> contacts_;
    float time_ = 0;
    DestructionStats stats_;
};

}  // namespace ag
