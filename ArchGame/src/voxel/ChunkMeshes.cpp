#include "voxel/ChunkMeshes.h"

#include <algorithm>
#include <cstring>

namespace ag {

MeshMaterialLut makeMaterialLut(const world::World& w) {
    MeshMaterialLut l;
    l.kind[0] = 0;
    for (int i = 1; i < 256; ++i) l.kind[i] = (w.palette[i].flags & world::PAL_TRANSLUCENT) ? 2 : 1;
    return l;
}

ChunkMeshes::ChunkMeshes(VoxelWorld& world, JobPool& jobs, ColliderFn fn)
    : world_(world), jobs_(jobs), colliderFn_(std::move(fn)) {
    lut_ = makeMaterialLut(world.data());
    alive_ = std::make_shared<std::atomic<bool>>(true);
    inFlightAtomic_ = std::make_shared<std::atomic<int>>(0);
}

ChunkMeshes::~ChunkMeshes() {
    *alive_ = false;
    jobs_.waitIdle();
}

void ChunkMeshes::onChunkRemoved(uint64_t key) {
    latestSeq_.erase(key);
    removed_.push_back(key);
}

void ChunkMeshes::update(const Vec3& focus, int maxSchedule) {
    world_.takeDirty(scratchDirty_);
    for (uint64_t k : scratchDirty_) queue_.push_back(k);
    if (queue_.empty()) return;
    std::sort(queue_.begin(), queue_.end());
    queue_.erase(std::unique(queue_.begin(), queue_.end()), queue_.end());
    // nearest first
    const float fx = focus.x / (CH * VS), fy = focus.y / (CH * VS), fz = focus.z / (CH * VS);
    auto dist = [&](uint64_t k) {
        int x, y, z;
        unpackVoxel(k, x, y, z);
        float dx = x + 0.5f - fx, dy = y + 0.5f - fy, dz = z + 0.5f - fz;
        float d = dx * dx + dy * dy * 0.5f + dz * dz;
        return priority.count(k) ? d - 1e9f : d;
    };
    std::sort(queue_.begin(), queue_.end(), [&](uint64_t a, uint64_t b) { return dist(a) < dist(b); });
    int maxInFlight = std::max(48, jobs_.threadCount() * 24);
    int scheduled = 0;
    size_t i = 0;
    for (; i < queue_.size() && scheduled < maxSchedule && inFlightAtomic_->load() < maxInFlight; ++i) {
        schedule(queue_[i]);
        ++scheduled;
    }
    queue_.erase(queue_.begin(), queue_.begin() + (long)i);
}

void ChunkMeshes::schedule(uint64_t key) {
    int cx, cy, cz;
    unpackVoxel(key, cx, cy, cz);
    VoxelChunk* c = world_.chunk(cx, cy, cz);
    uint32_t seq = seqCounter_++;
    latestSeq_[key] = seq;
    if (!c || c->solid == 0) {
        auto r = std::make_unique<ChunkMeshResult>();
        r->key = key; r->cx = cx; r->cy = cy; r->cz = cz; r->seq = seq; r->empty = true;
        r->version = c ? c->version : 0;
        done_.push(std::move(r));
        return;
    }
    // padded copy: interior from the chunk, border from neighbours
    constexpr int P = CH + 2;
    auto grid = std::make_shared<std::vector<uint8_t>>((size_t)P * P * P, 0);
    uint8_t* g = grid->data();
    for (int y = 0; y < CH; ++y)
        for (int z = 0; z < CH; ++z)
            std::memcpy(&g[paddedIndex(0, y, z, CH, CH)], &c->v[CH * (z + CH * y)], CH);
    const int bx = cx * CH, by = cy * CH, bz = cz * CH;
    for (int y = -1; y <= CH; ++y)
        for (int z = -1; z <= CH; ++z)
            for (int x = -1; x <= CH; ++x) {
                bool border = x < 0 || y < 0 || z < 0 || x == CH || y == CH || z == CH;
                if (!border) { x = CH - 1; continue; }   // skip interior span quickly
                g[paddedIndex(x, y, z, CH, CH)] = world_.get(bx + x, by + y, bz + z);
            }
    inFlightAtomic_->fetch_add(1);
    auto alive = alive_;
    auto counter = inFlightAtomic_;
    MeshMaterialLut lut = lut_;
    ColliderFn fn = colliderFn_;
    SafeQueue<std::unique_ptr<ChunkMeshResult>>* q = &done_;
    uint32_t version = c->version;
    jobs_.submit([alive, counter, grid, lut, fn, q, key, cx, cy, cz, seq, version] {
        if (*alive) {
            auto r = std::make_unique<ChunkMeshResult>();
            r->key = key; r->cx = cx; r->cy = cy; r->cz = cz; r->seq = seq; r->version = version;
            greedyMesh(grid->data(), CH, CH, CH, lut, r->render, false);
            greedyMesh(grid->data(), CH, CH, CH, lut, r->collision, true);
            r->empty = r->render.idx.empty();
            if (fn && !r->collision.idx.empty()) r->collider = fn(r->collision, cx, cy, cz);
            if (*alive) q->push(std::move(r));
        }
        counter->fetch_sub(1);
    });
}

bool ChunkMeshes::rebuildSync(uint64_t key, ChunkMeshResult& out) {
    int cx, cy, cz;
    unpackVoxel(key, cx, cy, cz);
    VoxelChunk* c = world_.chunk(cx, cy, cz);
    uint32_t seq = seqCounter_++;
    latestSeq_[key] = seq;
    out = ChunkMeshResult();
    out.key = key; out.cx = cx; out.cy = cy; out.cz = cz; out.seq = seq;
    out.version = c ? c->version : 0;
    if (!c || c->solid == 0) {
        out.empty = true;
        return true;
    }
    constexpr int P = CH + 2;
    std::vector<uint8_t> grid((size_t)P * P * P, 0);
    uint8_t* g = grid.data();
    for (int y = 0; y < CH; ++y)
        for (int z = 0; z < CH; ++z)
            std::memcpy(&g[paddedIndex(0, y, z, CH, CH)], &c->v[CH * (z + CH * y)], CH);
    const int bx = cx * CH, by = cy * CH, bz = cz * CH;
    for (int y = -1; y <= CH; ++y)
        for (int z = -1; z <= CH; ++z)
            for (int x = -1; x <= CH; ++x) {
                bool border = x < 0 || y < 0 || z < 0 || x == CH || y == CH || z == CH;
                if (!border) { x = CH - 1; continue; }
                g[paddedIndex(x, y, z, CH, CH)] = world_.get(bx + x, by + y, bz + z);
            }
    greedyMesh(g, CH, CH, CH, lut_, out.render, false);
    greedyMesh(g, CH, CH, CH, lut_, out.collision, true);
    out.empty = out.render.idx.empty();
    if (colliderFn_ && !out.collision.idx.empty()) out.collider = colliderFn_(out.collision, cx, cy, cz);
    return true;
}

void ChunkMeshes::takeResults(std::vector<ChunkMeshResult>& out, int maxResults) {
    out.clear();
    std::unique_ptr<ChunkMeshResult> r;
    int n = 0;
    while (n < maxResults && done_.pop(r)) {
        auto it = latestSeq_.find(r->key);
        if (it == latestSeq_.end() || it->second != r->seq) continue;   // stale or chunk removed
        out.push_back(std::move(*r));
        ++n;
    }
    rebuildsLastFrame_ = n;
}

}  // namespace ag
