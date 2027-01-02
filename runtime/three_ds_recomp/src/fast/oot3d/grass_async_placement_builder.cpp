#include "fast/oot3d/grass_async_placement_builder.h"
#include "fast/oot3d/grass_overlay_mask.h"
#include "fast/oot3d/grass_persistent_placement_cache.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <utility>

namespace Fast::Oot3d {
namespace {

constexpr uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;

template <typename Value> void HashValue(uint64_t& hash, const Value& value) noexcept {
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    for (size_t index = 0U; index < sizeof(Value); ++index) {
        hash = (hash ^ bytes[index]) * kFnvPrime;
    }
}

} // namespace

uint64_t GrassPlacementSourceVersion(const GrassAsyncPlacementRequest& request) noexcept {
    uint64_t hash = kFnvOffset;
    HashValue(hash, request.PlacementKey.GeometryId);
    HashValue(hash, request.PlacementKey.ContentVersion);
    HashValue(hash, request.PlacementKey.TextureHash);
    HashValue(hash, request.PlacementKey.RuleId);
    HashValue(hash, request.SourceContentVersion);
    HashValue(hash, GrassPlacementRuleVersion(request.Rule, request.Generation));
    HashValue(hash, std::bit_cast<uint32_t>(request.ClusterSize));
    for (const float value : request.ModelToWorld) {
        HashValue(hash, std::bit_cast<uint32_t>(value));
    }
    HashValue(hash, request.TransformBakedIntoVertices);
    HashValue(hash, std::bit_cast<uint32_t>(request.NormalOffset));
    HashValue(hash, std::bit_cast<uint32_t>(request.HeightScale));
    if (request.MidrangeCellExtent != 0.0F)
        HashValue(hash, std::bit_cast<uint32_t>(request.MidrangeCellExtent));
    if (request.MidrangeAdaptive) {
        HashValue(hash, request.MidrangeAdaptive);
        HashValue(hash, request.MidrangeAdaptiveCapacity);
    }
    HashValue(hash, request.MaterialWrapS);
    HashValue(hash, request.MaterialWrapT);
    HashValue(hash, request.ColorSource.ContentVersion());
    HashValue(hash, request.LazyMaskTexture);
    HashValue(hash, request.LazyColorTexture);
    if (request.Overlays)
        HashValue(hash, request.Overlays->PlacementVersion);
    return hash == 0U ? 1U : hash;
}

namespace {
uint64_t TransformVersion(const GrassAsyncPlacementRequest& request, bool shadowGrid) noexcept {
    uint64_t hash = GrassPlacementSourceVersion(request);
    if (shadowGrid) HashValue(hash, shadowGrid);
    HashValue(hash, request.Budget);
    HashValue(hash, request.PlacementView.Enabled);
    if (request.PlacementView.Enabled) {
        for (float v : request.PlacementView.WorldToClip) HashValue(hash, std::bit_cast<uint32_t>(v));
        for (float v : request.PlacementView.Eye) HashValue(hash, std::bit_cast<uint32_t>(v));
        HashValue(hash, std::bit_cast<uint32_t>(request.PlacementView.DrawDistance));
        HashValue(hash, std::bit_cast<uint32_t>(request.PlacementView.FullDensityDistance));
        HashValue(hash, std::bit_cast<uint32_t>(request.PlacementView.FarDensity));
        HashValue(hash, std::bit_cast<uint32_t>(request.PlacementView.GuardDistance));
    }
    return hash == 0U ? 1U : hash;
}

struct BuildKey {
    GrassPlacementKey Placement;
    uint64_t WorldIdentity = 0U;
    uint64_t Transform = 0U;

    bool operator==(const BuildKey&) const = default;
};

struct BuildKeyHash {
    size_t operator()(const BuildKey& key) const noexcept {
        size_t hash = GrassPlacementKeyHash{}(key.Placement);
        hash ^= static_cast<size_t>(key.WorldIdentity) + 0x9e3779b9U + (hash << 6U) + (hash >> 2U);
        hash ^= static_cast<size_t>(key.Transform) + 0x9e3779b9U + (hash << 6U) + (hash >> 2U);
        return hash;
    }
};

bool Valid(const GrassAsyncPlacementRequest& request) {
    return request.PlacementKey.GeometryId != 0U && request.PlacementKey.ContentVersion != 0U &&
           request.SourceContentVersion != 0U && request.WorldIdentity != 0U && request.Vertices != nullptr &&
           !request.Vertices->empty() && request.Indices != nullptr && request.Indices->size() >= 3U &&
           ((request.Mask != nullptr && !request.Mask->Samples.empty()) || request.LazyMaskTexture != 0) &&
           request.Budget != 0U;
}

std::shared_ptr<const GrassWorldPlacement> Build(const GrassAsyncPlacementRequest& input) {
    auto request = input;
    if (request.LazyMaskTexture)
        request.Mask =
            GrassTextureSourceCache::Instance().AcquireMaskShared(request.LazyMaskTexture, request.Rule.Channel);
    if (request.LazyColorTexture)
        request.ColorSource = GrassTextureSourceCache::Instance().AcquireColorSource(request.LazyColorTexture);
    if (!request.Mask)
        throw std::runtime_error("grass source mask unavailable");
    request.Overlays = ResolveGrassOverlayTextures(request.Overlays);
    GrassSourceSurface surface;
    surface.GeometryId = request.PlacementKey.GeometryId;
    surface.ContentVersion = request.SourceContentVersion;
    surface.InstanceId = request.InstanceId;
    surface.TextureHash = request.TextureHash;
    surface.MapperSlot = request.MapperSlot;
    surface.MaterialWrapS = request.MaterialWrapS;
    surface.MaterialWrapT = request.MaterialWrapT;
    surface.ModelToWorld = request.ModelToWorld;
    surface.TransformBakedIntoVertices = request.TransformBakedIntoVertices;
    surface.Vertices = *request.Vertices;
    surface.Indices = *request.Indices;
    surface.PlacementView = request.PlacementView;
    surface.Overlays = request.Overlays;

    const bool diagnose = std::getenv("OOT3D_GRASS_DIAGNOSTICS") != nullptr;
    const auto started = diagnose ? std::chrono::steady_clock::now()
                                 : std::chrono::steady_clock::time_point{};
    auto anchors =
        GrassSurfaceExtractor::Extract(surface, request.Rule, request.Generation, *request.Mask, request.Budget);
    const auto extracted = diagnose ? std::chrono::steady_clock::now() : started;
    const auto bytesHash = [](const auto& values) {
        uint64_t hash = kFnvOffset;
        for (const auto& value : values) HashValue(hash, value);
        return hash;
    };
    const uint64_t anchorHash = diagnose ? bytesHash(anchors) : 0U;
    auto local = BuildGrassPlacementSet(std::move(anchors), request.ClusterSize);
    const auto clustered = diagnose ? std::chrono::steady_clock::now() : started;

    GrassWorldPlacementRequest world;
    world.ColorSource = request.ColorSource;
    world.ColorWrapS = ResolveGrassTextureWrap(request.Rule.Wrap, request.MaterialWrapS);
    world.ColorWrapT = ResolveGrassTextureWrap(request.Rule.Wrap, request.MaterialWrapT);
    world.Identity = request.WorldIdentity;
    world.ContentVersion = input.PlacementKey.ContentVersion ^ TransformVersion(input, input.ShadowGrid);
    if (world.ContentVersion == 0U) world.ContentVersion = 1U;
    world.FrameId = request.FrameId;
    world.Anchors = local.Anchors;
    world.Clusters = local.Clusters;
    world.ShadowGrid = request.ShadowGrid;
    world.SourceVertices = surface.Vertices;
    if (request.Colors) world.SourceColors = *request.Colors;
    world.ModelToWorld = request.ModelToWorld;
    world.TransformBakedIntoVertices = request.TransformBakedIntoVertices;
    world.NormalOffset = request.NormalOffset;
    world.HeightScale = request.HeightScale;
    world.MidrangeCellExtent = request.MidrangeCellExtent;
    world.MidrangeAdaptive = request.MidrangeAdaptive;
    world.MidrangeAdaptiveCapacity = request.MidrangeAdaptiveCapacity;
    world.MidrangeMask = request.Mask.get();
    world.MidrangeMaskRule = &request.Rule;
    auto result = std::make_shared<GrassWorldPlacement>(BuildGrassWorldPlacement(world));
    result->ContentVersion = world.ContentVersion;
    if (!request.TransformBakedIntoVertices)
        result->ModelToWorld = request.ModelToWorld;
    if (diagnose) {
        const auto elapsed = [](auto begin, auto end) {
            return std::chrono::duration<double, std::milli>(end - begin).count();
        };
        std::fprintf(stderr,
            "[grass-build] source=%llx anchors=%zu clusters=%zu extract_ms=%.3f cluster_ms=%.3f world_ms=%.3f "
            "anchor_hash=%016llx world_hash=%016llx\n",
            static_cast<unsigned long long>(request.WorldIdentity), local.Anchors.size(), local.Clusters.size(),
            elapsed(started, extracted), elapsed(extracted, clustered),
            elapsed(clustered, std::chrono::steady_clock::now()), static_cast<unsigned long long>(anchorHash),
            static_cast<unsigned long long>(bytesHash(result->Anchors)));
    }
    return result;
}

} // namespace

void GrassAsyncPlacementResult::WaitUntilReady() {
    if (State != GrassAsyncPlacementState::Pending || !Completion.valid()) return;
    try {
        const auto complete = Completion.get();
        Placement = complete.Placement;
        BuildMilliseconds = complete.BuildMilliseconds;
        State = Placement ? GrassAsyncPlacementState::Ready : GrassAsyncPlacementState::Failed;
    } catch (const std::future_error&) {
        State = GrassAsyncPlacementState::Failed;
    }
    Completion = {};
}

uint64_t GrassGroundProfile(const GrassGenerationSettings& generation, uint32_t budget, float clusterSize,
                            float heightScale) noexcept {
    uint64_t hash = kFnvOffset;
    HashValue(hash, GrassPlacementRuleVersion(GrassPlacementRule{}, generation));
    HashValue(hash, budget);
    HashValue(hash, std::bit_cast<uint32_t>(clusterSize));
    HashValue(hash, std::bit_cast<uint32_t>(heightScale));
    return hash;
}

namespace {
// A placement of the same ground made for another request becomes
// `request`'s; false when its anchors do not fit the request's vertices.
bool AdoptPlacement(GrassWorldPlacement& placement, const GrassAsyncPlacementRequest& request) {
    const size_t vertices = request.Vertices->size();
    if (std::any_of(placement.Anchors.begin(), placement.Anchors.end(), [&](const auto& anchor) {
            const auto& ref = anchor.SurfaceReference;
            return (ref[0] & 65535U) >= vertices || (ref[0] >> 16) >= vertices || (ref[1] & 65535U) >= vertices;
        }))
        return false;
    placement.Identity = request.WorldIdentity;
    placement.ContentVersion = request.PlacementKey.ContentVersion ^ TransformVersion(request, request.ShadowGrid);
    if (!placement.ContentVersion)
        placement.ContentVersion = 1;
    placement.LastUsedFrame = request.FrameId;
    return true;
}

// The grounds each scene drew, for PreloadScene: one line per ground, `<scene>
// <profile> <content> <settings>` in hex (the last two name its file).
struct SceneGround {
    uint32_t Scene = 0U;
    uint64_t Profile = 0U;
    GrassPlacementDiskKey Key;
    bool operator==(const SceneGround&) const = default;
};
constexpr const char* kSceneGroundsName = "scene_grounds";
constexpr size_t kSceneGroundsLimit = 4096U;

std::vector<SceneGround> ReadSceneGrounds(const std::filesystem::path& directory) {
    std::vector<SceneGround> grounds;
    std::FILE* file = std::fopen((directory / kSceneGroundsName).string().c_str(), "r");
    if (file == nullptr)
        return grounds;
    char line[96];
    while (grounds.size() < kSceneGroundsLimit && std::fgets(line, sizeof(line), file) != nullptr) {
        unsigned scene = 0U;
        unsigned long long profile = 0U, content = 0U, settings = 0U;
        if (std::sscanf(line, "%x %llx %llx %llx", &scene, &profile, &content, &settings) == 4)
            grounds.push_back({scene, profile, {content, settings}});
    }
    std::fclose(file);
    return grounds;
}

void AppendSceneGround(const std::filesystem::path& directory, const SceneGround& ground) {
    std::error_code ignored;
    std::filesystem::create_directories(directory, ignored);
    std::FILE* file = std::fopen((directory / kSceneGroundsName).string().c_str(), "a");
    if (file == nullptr)
        return;
    std::fprintf(file, "%02x %016llx %016llx %016llx\n", ground.Scene,
                 static_cast<unsigned long long>(ground.Profile), static_cast<unsigned long long>(ground.Key.Content),
                 static_cast<unsigned long long>(ground.Key.Settings));
    std::fclose(file);
}
} // namespace

struct GrassAsyncPlacementBuilder::Impl {
    enum class EntryState : uint8_t {
        Pending,
        Ready,
        Failed,
    };

    struct Entry {
        EntryState State = EntryState::Pending;
        uint64_t Generation = 0U;
        uint64_t LastUsedFrame = 0U;
        std::shared_ptr<const GrassWorldPlacement> Placement;
        double BuildMilliseconds = 0.0;
        std::shared_future<GrassPlacementCompletion> Completion;
        // A built placement reaches the disk only after it stayed in use for
        // the settle delay, so the intermediate states of an F1 edit (one per
        // slider step) are never written.
        std::optional<GrassPlacementDiskKey> PendingDiskKey;
        GrassPlacementDiskMatch PendingDiskMatch;
        std::filesystem::path PendingDiskDirectory;
        std::chrono::steady_clock::time_point ReadyTime;
        // The ground it is, wherever the game loaded it, and the transform it
        // was made with (FindResident).
        std::optional<GrassPlacementDiskKey> Ground;
        std::array<float, 16> MadeWith{};
        std::optional<uint32_t> Scene; // the last scene that listed it (ListGround)
    };

    struct Job {
        BuildKey Key;
        uint64_t Generation = 0U;
        GrassAsyncPlacementRequest Request;
        std::filesystem::path Directory;
        bool DiskReuse = false; // config/grass_placement_reuse (GrassPlacementDiskMatch)
        std::optional<SceneGround> Listed; // a ground for its scene's list: no build, no completion
        std::shared_ptr<std::promise<GrassPlacementCompletion>> Completion;
        // A store job: no build, no completion.
        std::shared_ptr<const GrassWorldPlacement> Store;
        GrassPlacementDiskKey StoreKey;
        GrassPlacementDiskMatch StoreMatch;
    };

    Impl(size_t capacity, size_t workerCount, size_t byteCapacity)
        : Capacity(std::max<size_t>(capacity, 1U)), ByteCapacity(byteCapacity) {
        workerCount = std::max<size_t>(workerCount, 1U);
        Workers.reserve(workerCount);
        for (size_t index = 0U; index < workerCount; ++index) {
            Workers.emplace_back([this] { WorkerMain(); });
        }
    }

    ~Impl() {
        {
            std::scoped_lock lock(Mutex);
            Stopping = true;
            Jobs.clear();
        }
        WorkReady.notify_all();
        for (auto& worker : Workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }

    // config/grass_placement_reuse: the same ground made or loaded before
    // under another address and still in memory (a room entered again), by the
    // rules of a stored one (GrassPlacementDiskMatch). Nullptr: none.
    std::pair<const BuildKey, Entry>* FindResident(const GrassPlacementDiskKey& ground,
                                                   const GrassPlacementDiskMatch& match) {
        for (auto& item : Entries) {
            const auto& entry = item.second;
            if (entry.State != EntryState::Ready || !entry.Placement || entry.Ground != ground)
                continue;
            const auto offset = GrassPlacementTransformDifference(entry.MadeWith, match.ModelToWorld);
            if (offset.Rotation <= kGrassPlacementReuseRotation && offset.Translation <= kGrassPlacementReuseTranslation)
                return &item;
        }
        return nullptr;
    }

    // A ready ground in memory: this one, or any.
    bool HasGround(const std::optional<GrassPlacementDiskKey>& ground = {}) const {
        return std::any_of(Entries.begin(), Entries.end(), [&](const auto& item) {
            return item.second.State == EntryState::Ready && item.second.Ground && (!ground || item.second.Ground == ground);
        });
    }

    // A ground drawn in a scene joins its list (PreloadScene), when it is
    // used and not when it is made: one asked for before the game named the
    // scene is listed too. True when a job was queued.
    bool ListGround(Entry& entry, const GrassAsyncPlacementRequest& request) {
        if (!Scene || !entry.Ground || entry.Scene == Scene)
            return false;
        entry.Scene = Scene;
        Job job;
        job.Directory = Directory;
        job.Listed = SceneGround{*Scene,
                                 GrassGroundProfile(request.Generation, request.Budget, request.ClusterSize,
                                                    request.HeightScale),
                                 *entry.Ground};
        Jobs.push_back(std::move(job));
        return true;
    }

    bool Quiet() const { return Jobs.empty() && RunningJobs == 0U && !Preload; }

    // One ground of the scene's list, from the SD card to memory; called with
    // `lock` held and no requested placement waiting.
    void PreloadNext(std::unique_lock<std::mutex>& lock) {
        std::optional<GrassPlacementDiskKey> ground;
        while (!ground && Preload->Bytes <= ByteCapacity / 2U && Preload->Next < SceneGrounds.size()) {
            const auto& listed = SceneGrounds[Preload->Next++];
            if (listed.Scene == Scene && listed.Profile == Preload->Profile && !HasGround(listed.Key))
                ground = listed.Key;
        }
        if (ground) {
            const uint64_t serial = PreloadSerial, frame = Preload->Frame;
            const GrassPersistentPlacementCache disk(Directory, DiskByteLimit, DiskEntryLimit);
            ++RunningJobs;
            lock.unlock();
            GrassPlacementDiskMatch match;
            match.Reuse = match.AnyTransform = true;
            const auto placement = disk.Load(*ground, match);
            lock.lock();
            --RunningJobs;
            if (placement && placement->ModelToWorld && PreloadSerial == serial && !HasGround(ground)) {
                Entry entry;
                entry.State = EntryState::Ready;
                entry.Generation = Generation;
                entry.LastUsedFrame = frame;
                entry.Placement = placement;
                entry.Ground = ground;
                entry.MadeWith = *placement->ModelToWorld;
                if (Preload)
                    Preload->Bytes += EntryBytes(entry);
                const BuildKey key{{ground->Content, ground->Settings, 0U, 0U}, 0U, 0U}; // no request has world 0
                Entries.insert_or_assign(key, std::move(entry));
                ++Statistics.Preloads;
                EvictIfNeeded(key, frame);
                RefreshCounts();
            }
        } else {
            Preload.reset(); // every ground is loaded, or another worker's
        }
        if (Quiet())
            Idle.notify_all();
    }

    void WorkerMain() {
        for (;;) {
            Job job;
            {
                std::unique_lock lock(Mutex);
                WorkReady.wait(lock, [this] {
                    return Stopping || !Jobs.empty() || (Preload && !(SceneGroundsReading && !SceneGroundsRead));
                });
                if (Stopping && Jobs.empty()) {
                    return;
                }
                // Before the scene's first job: one already listed is not listed again.
                if (Scene && !SceneGroundsReading) {
                    SceneGroundsReading = true;
                    const auto directory = Directory;
                    lock.unlock();
                    const auto listed = ReadSceneGrounds(directory);
                    lock.lock();
                    for (const auto& ground : listed)
                        if (std::find(SceneGrounds.begin(), SceneGrounds.end(), ground) == SceneGrounds.end())
                            SceneGrounds.push_back(ground);
                    SceneGroundsRead = true;
                    if (!Preload && Quiet())
                        Idle.notify_all();
                    continue;
                }
                if (Jobs.empty()) {
                    PreloadNext(lock);
                    continue;
                }
                job = std::move(Jobs.front());
                Jobs.pop_front();
                ++RunningJobs;
            }
            if (job.Listed) {
                bool added = false;
                {
                    std::scoped_lock lock(Mutex);
                    added = SceneGrounds.size() < kSceneGroundsLimit &&
                            std::find(SceneGrounds.begin(), SceneGrounds.end(), *job.Listed) == SceneGrounds.end();
                    if (added)
                        SceneGrounds.push_back(*job.Listed);
                }
                if (added)
                    AppendSceneGround(job.Directory, *job.Listed);
                std::scoped_lock lock(Mutex);
                --RunningJobs;
                if (Quiet())
                    Idle.notify_all();
                continue;
            }
            if (job.Store) {
                bool written = false;
                try {
                    written = GrassPersistentPlacementCache(job.Directory, DiskByteLimit, DiskEntryLimit)
                                  .Store(job.StoreKey, *job.Store, job.StoreMatch);
                } catch (...) {}
                std::scoped_lock lock(Mutex);
                --RunningJobs;
                Statistics.DiskWrites += written;
                if (Quiet())
                    Idle.notify_all();
                continue;
            }

            std::shared_ptr<const GrassWorldPlacement> placement;
            bool failed = false;
            bool diskHit = false, memoryHit = false, unsaved = false;
            const bool diskEnabled = !job.Directory.empty() && !job.Request.PlacementView.Enabled;
            GrassPlacementDiskKey diskKey;
            GrassPlacementDiskMatch diskMatch;
            GrassPlacementDiskResult disk;
            const auto begin = std::chrono::steady_clock::now();
            try {
                if (diskEnabled) {
                    diskKey = GrassPlacementPersistentKey(job.Request);
                    diskMatch = GrassPlacementDiskMatchFor(job.Request, job.DiskReuse);
                    std::shared_ptr<const GrassWorldPlacement> resident;
                    if (job.DiskReuse) {
                        std::scoped_lock lock(Mutex);
                        if (const auto* found = FindResident(diskKey, diskMatch)) {
                            resident = found->second.Placement;
                            unsaved = found->second.PendingDiskKey.has_value();
                        }
                    }
                    memoryHit = resident != nullptr;
                    auto cached = memoryHit
                                      ? std::make_shared<GrassWorldPlacement>(*resident)
                                      : GrassPersistentPlacementCache(job.Directory, DiskByteLimit, DiskEntryLimit)
                                            .Load(diskKey, diskMatch, &disk);
                    if (cached && !AdoptPlacement(*cached, job.Request)) {
                        cached.reset();
                        memoryHit = false;
                        disk.Outcome = GrassPlacementDiskOutcome::Damaged;
                    }
                    if (cached) {
                        placement = std::move(cached);
                        diskHit = !memoryHit;
                    }
                }
                if (!placement)
                    placement = Build(job.Request);
            } catch (...) { failed = true; }
            const double elapsed =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();

            {
                std::scoped_lock lock(Mutex);
                --RunningJobs;
                job.Completion->set_value(job.Generation == Generation
                    ? GrassPlacementCompletion{placement, elapsed} : GrassPlacementCompletion{});
                const auto found = Entries.find(job.Key);
                if (job.Generation == Generation && found != Entries.end() &&
                    found->second.Generation == job.Generation && found->second.State == EntryState::Pending) {
                    found->second.State = failed ? EntryState::Failed : EntryState::Ready;
                    if (diskEnabled && placement) {
                        found->second.Ground = diskKey;
                        found->second.MadeWith = placement->ModelToWorld.value_or(job.Request.ModelToWorld);
                    }
                    if (diskEnabled && !diskHit && placement && (!memoryHit || unsaved)) {
                        found->second.PendingDiskKey = diskKey;
                        found->second.PendingDiskMatch = diskMatch;
                        found->second.PendingDiskMatch.ModelToWorld = found->second.MadeWith;
                        found->second.PendingDiskDirectory = job.Directory;
                        found->second.ReadyTime = std::chrono::steady_clock::now();
                    }
                    found->second.Placement = std::move(placement);
                    found->second.BuildMilliseconds = elapsed;
                    Statistics.MemoryReuses += memoryHit;
                    Statistics.Builds += !diskHit && !memoryHit;
                    Statistics.DiskHits += diskHit;
                    if (diskEnabled && !diskHit && !memoryHit)
                        CountDiskMiss(disk);
                    if (diskHit && (disk.Offset.Rotation != 0.0F || disk.Offset.Translation != 0.0F)) {
                        ++Statistics.DiskReusedTransform;
                        Statistics.DiskReusedRotation = std::max(Statistics.DiskReusedRotation, disk.Offset.Rotation);
                        Statistics.DiskReusedTranslation =
                            std::max(Statistics.DiskReusedTranslation, disk.Offset.Translation);
                    }
                    Statistics.DiskReusedGeometry += diskHit && disk.OtherGeometry;
                    Statistics.BuildMilliseconds += memoryHit ? 0.0 : elapsed;
                    if (diskHit) {
                        Statistics.DiskLoadMilliseconds += elapsed;
                    } else if (!failed && !memoryHit) {
                        Statistics.BuildMaxMilliseconds = std::max(Statistics.BuildMaxMilliseconds, elapsed);
                    }
                    if (failed) {
                        ++Statistics.Failures;
                    }
                    EvictIfNeeded(job.Key, found->second.LastUsedFrame);
                    RefreshCounts();
                }
                if (Quiet()) {
                    Idle.notify_all();
                }
            }
            Settled.notify_all(); // WaitForPending
        }
    }

    void CountDiskMiss(const GrassPlacementDiskResult& disk) {
        switch (disk.Outcome) {
            case GrassPlacementDiskOutcome::Loaded:
            case GrassPlacementDiskOutcome::Missing: ++Statistics.DiskMisses; break;
            case GrassPlacementDiskOutcome::Damaged: ++Statistics.DiskRejects; break;
            case GrassPlacementDiskOutcome::OtherGeometry: ++Statistics.DiskOtherGeometry; break;
            case GrassPlacementDiskOutcome::OtherTransform: {
                const bool first = Statistics.DiskOtherTransform++ == 0U;
                if (first || disk.Offset.Rotation < Statistics.DiskOtherTransformRotation)
                    Statistics.DiskOtherTransformRotation = disk.Offset.Rotation;
                if (first || disk.Offset.Translation < Statistics.DiskOtherTransformTranslation)
                    Statistics.DiskOtherTransformTranslation = disk.Offset.Translation;
                break;
            }
        }
    }

    static size_t EntryBytes(const Entry& entry) {
        if (!entry.Placement) return 0;
        const auto& p=*entry.Placement;
        return p.Anchors.capacity()*sizeof(GrassWorldAnchor)+p.CullingAnchors.capacity()*sizeof(GrassWorldCullingAnchor)+
            p.Clusters.capacity()*sizeof(GrassWorldCluster)+p.VisibilityNodes.capacity()*sizeof(GrassClusterVisibilityNode)+
            p.VisibilityClusterOrder.capacity()*sizeof(uint32_t)+
            p.ShadowPoints.capacity()*sizeof(GrassShadowGridPoint)+
            p.ShadowReferences.capacity()*sizeof(GrassShadowGridReference)+
            p.ShadowSurfaces.capacity()*sizeof(GrassShadowSurface)+
            (p.Midrange.Members.capacity()+p.Midrange.GroupForRoot.capacity()+p.Midrange.GroupOrder.capacity())*sizeof(uint32_t)+
            p.Midrange.Groups.capacity()*sizeof(GrassMidrangeCluster)+
            p.Midrange.Nodes.capacity()*sizeof(GrassMidrangeClusters::Node);
    }

    void EvictIfNeeded(const BuildKey& protectedKey, uint64_t protectedFrame) {
        size_t resident=0;
        for (const auto& [key,entry] : Entries) resident+=EntryBytes(entry);
        while (Entries.size() > Capacity || resident > ByteCapacity) {
            auto oldest = Entries.end();
            for (auto entry = Entries.begin(); entry != Entries.end(); ++entry) {
                if (entry->first == protectedKey || entry->second.State == EntryState::Pending) {
                    continue;
                }
                // Never evict an entry used on the same frame as the completing
                // placement (prevents same-frame LRU thrash loops in dense scenes).
                if (protectedFrame != 0U && entry->second.LastUsedFrame >= protectedFrame) {
                    continue;
                }
                if (oldest == Entries.end() || entry->second.LastUsedFrame < oldest->second.LastUsedFrame) {
                    oldest = entry;
                }
            }
            if (oldest == Entries.end()) {
                break;
            }
            resident-=EntryBytes(oldest->second);
            Entries.erase(oldest);
        }
        Statistics.ResidentBytes=resident;
    }

    // Queues the write of a ready placement still in use after the settle
    // delay; true when a worker must be woken.
    bool QueueSettledStore(Entry& entry) {
        if (!entry.PendingDiskKey || !entry.Placement ||
            std::chrono::steady_clock::now() - entry.ReadyTime < DiskSettleDelay)
            return false;
        Job job;
        job.Directory = std::move(entry.PendingDiskDirectory);
        job.Store = entry.Placement;
        job.StoreKey = *entry.PendingDiskKey;
        job.StoreMatch = entry.PendingDiskMatch;
        entry.PendingDiskKey.reset();
        Jobs.push_back(std::move(job));
        return true;
    }

    void RefreshCounts() {
        Statistics.Entries = Entries.size();
        Statistics.Pending = static_cast<size_t>(std::count_if(Entries.begin(), Entries.end(), [](const auto& entry) {
            return entry.second.State == EntryState::Pending;
        }));
    }

    std::filesystem::path Directory;
    uint64_t DiskByteLimit = 1024ULL * 1024 * 1024;
    size_t DiskEntryLimit = 128U;
    size_t Capacity = 1U;
    size_t ByteCapacity = 0U;
    mutable std::mutex Mutex;
    std::condition_variable WorkReady;
    std::condition_variable Idle;
    std::condition_variable Settled; // a placement job finished
    bool DiskReuse = false;
    std::deque<Job> Jobs;
    // PreloadScene: the scene played, the grounds of every scene (read once,
    // by one worker), and what is left of the scene's list. The serial tells
    // a ground being read that its scene or settings are gone.
    struct PreloadRequest {
        uint64_t Profile = 0U, Frame = 0U;
        size_t Next = 0U, Bytes = 0U;
    };
    std::optional<uint32_t> Scene;
    std::vector<SceneGround> SceneGrounds;
    bool SceneGroundsReading = false, SceneGroundsRead = false;
    std::optional<PreloadRequest> Preload;
    uint64_t PreloadSerial = 0U;
    std::vector<std::thread> Workers;
    std::unordered_map<BuildKey, Entry, BuildKeyHash> Entries;
    GrassAsyncPlacementStats Statistics;
    uint64_t Generation = 1U;
    size_t RunningJobs = 0U;
    bool Stopping = false;
    std::chrono::steady_clock::duration DiskSettleDelay = std::chrono::seconds(2);
};

GrassAsyncPlacementBuilder::GrassAsyncPlacementBuilder(size_t capacity, size_t workerCount, size_t byteCapacity)
    : mImpl(std::make_unique<Impl>(capacity, workerCount, byteCapacity)) {
}

GrassAsyncPlacementBuilder::~GrassAsyncPlacementBuilder() = default;

GrassAsyncPlacementResult GrassAsyncPlacementBuilder::ResolveOrQueue(GrassAsyncPlacementRequest request) {
    if (!Valid(request)) {
        return {};
    }
    const BuildKey key{
        request.PlacementKey,
        request.WorldIdentity,
        TransformVersion(request, request.ShadowGrid),
    };

    std::shared_future<GrassPlacementCompletion> completion;
    bool workQueued = false;
    const auto ready = [&](Impl::Entry& entry) {
        entry.LastUsedFrame = request.FrameId;
        ++mImpl->Statistics.Hits;
        workQueued = mImpl->QueueSettledStore(entry);
        workQueued = mImpl->ListGround(entry, request) || workQueued;
        return GrassAsyncPlacementResult{
            GrassAsyncPlacementState::Ready,
            entry.Placement,
            false,
            entry.BuildMilliseconds,
        };
    };
    {
        std::scoped_lock lock(mImpl->Mutex);
        // A placement built with the shadow grid carries every field of one
        // without it: a scene without directional shadows reuses it.
        if (!request.ShadowGrid && !mImpl->Entries.contains(key)) {
            const BuildKey shadowed{key.Placement, key.WorldIdentity, TransformVersion(request, true)};
            if (const auto found = mImpl->Entries.find(shadowed);
                found != mImpl->Entries.end() && found->second.State == Impl::EntryState::Ready) {
                auto result = ready(found->second);
                if (workQueued)
                    mImpl->WorkReady.notify_one();
                return result;
            }
        }
        if (const auto found = mImpl->Entries.find(key); found != mImpl->Entries.end()) {
            found->second.LastUsedFrame = request.FrameId;
            switch (found->second.State) {
                case Impl::EntryState::Ready: {
                    auto result = ready(found->second);
                    if (workQueued)
                        mImpl->WorkReady.notify_one();
                    return result;
                }
                case Impl::EntryState::Pending:
                    ++mImpl->Statistics.PendingHits;
                    return {
                        GrassAsyncPlacementState::Pending,
                        nullptr, false, 0.0, found->second.Completion,
                    };
                case Impl::EntryState::Failed:
                    return {
                        GrassAsyncPlacementState::Failed,
                    };
            }
        }

        // The same ground still in memory, or there ahead of time
        // (PreloadScene): ready for this very frame, no worker in between.
        if (mImpl->DiskReuse && !mImpl->Directory.empty() && !request.PlacementView.Enabled && mImpl->HasGround()) {
            const auto ground = GrassPlacementPersistentKey(request);
            if (auto* resident = mImpl->FindResident(ground, GrassPlacementDiskMatchFor(request, true))) {
                auto placement = std::make_shared<GrassWorldPlacement>(*resident->second.Placement);
                if (AdoptPlacement(*placement, request)) {
                    Impl::Entry adopted = resident->second;
                    adopted.Placement = std::move(placement);
                    resident->second.PendingDiskKey.reset(); // written once, by the new entry
                    if (resident->first.WorldIdentity == 0U || resident->second.LastUsedFrame + 2U < request.FrameId)
                        mImpl->Entries.erase(BuildKey(resident->first)); // preloaded, or no longer drawn: replaced
                    auto& entry = mImpl->Entries.emplace(key, std::move(adopted)).first->second;
                    entry.LastUsedFrame = request.FrameId;
                    ++mImpl->Statistics.MemoryReuses;
                    mImpl->EvictIfNeeded(key, request.FrameId);
                    mImpl->RefreshCounts();
                    auto result = ready(entry);
                    if (workQueued)
                        mImpl->WorkReady.notify_one();
                    return result;
                }
            }
        }

        ++mImpl->Statistics.Misses;
        static const bool diagnose = std::getenv("OOT3D_GRASS_DIAGNOSTICS") != nullptr;
        if (diagnose)
            std::fprintf(stderr,
                "[grass-miss] world=%llx geometry=%llx placement_version=%llx source_version=%llx transform=%llx "
                "budget=%u color=%llx frame=%llu\n",
                static_cast<unsigned long long>(request.WorldIdentity),
                static_cast<unsigned long long>(request.PlacementKey.GeometryId),
                static_cast<unsigned long long>(request.PlacementKey.ContentVersion),
                static_cast<unsigned long long>(request.SourceContentVersion),
                static_cast<unsigned long long>(key.Transform), request.Budget,
                static_cast<unsigned long long>(request.ColorSource.ContentVersion()),
                static_cast<unsigned long long>(request.FrameId));
        auto promise = std::make_shared<std::promise<GrassPlacementCompletion>>();
        completion = promise->get_future().share();
        mImpl->Entries.emplace(key, Impl::Entry{
                                        Impl::EntryState::Pending,
                                        mImpl->Generation,
                                        request.FrameId,
                                        nullptr, 0.0, completion,
                                    });
        Impl::Job job;
        job.Key = key;
        job.Generation = mImpl->Generation;
        job.Request = std::move(request);
        job.Directory = mImpl->Directory;
        job.DiskReuse = mImpl->DiskReuse;
        job.Completion = std::move(promise);
        mImpl->Jobs.push_back(std::move(job));
        mImpl->RefreshCounts();
    }
    mImpl->WorkReady.notify_one();
    return {
        GrassAsyncPlacementState::Pending,
        nullptr,
        true,
        0.0, completion,
    };
}

GrassAsyncPlacementStats GrassAsyncPlacementBuilder::Stats() const {
    std::scoped_lock lock(mImpl->Mutex);
    auto stats = mImpl->Statistics;
    stats.Entries = mImpl->Entries.size();
    stats.Pending =
        static_cast<size_t>(std::count_if(mImpl->Entries.begin(), mImpl->Entries.end(), [](const auto& entry) {
            return entry.second.State == Impl::EntryState::Pending;
        }));
    return stats;
}

void GrassAsyncPlacementBuilder::SetByteCapacity(size_t byteCapacity) {
    std::scoped_lock lock(mImpl->Mutex);
    mImpl->ByteCapacity = std::max<size_t>(byteCapacity, 1U);
}

void GrassAsyncPlacementBuilder::SetDiskSettleDelay(std::chrono::steady_clock::duration delay) {
    std::scoped_lock lock(mImpl->Mutex);
    mImpl->DiskSettleDelay = delay;
}

void GrassAsyncPlacementBuilder::SetCacheDirectory(std::filesystem::path directory, uint64_t byteLimit,
                                                   size_t entryLimit) {
    std::scoped_lock lock(mImpl->Mutex);
    mImpl->Directory = std::move(directory);
    mImpl->DiskByteLimit = byteLimit;
    mImpl->DiskEntryLimit = entryLimit;
}

void GrassAsyncPlacementBuilder::SetDiskReuse(bool reuse) {
    std::scoped_lock lock(mImpl->Mutex);
    mImpl->DiskReuse = reuse;
}

void GrassAsyncPlacementBuilder::Clear() {
    std::scoped_lock lock(mImpl->Mutex);
    ++mImpl->Generation;
    if (mImpl->Generation == 0U) {
        ++mImpl->Generation;
    }
    mImpl->Jobs.clear();
    mImpl->Entries.clear();
    mImpl->Preload.reset();
    ++mImpl->PreloadSerial;
    mImpl->Statistics = {};
    mImpl->Settled.notify_all();
    mImpl->RefreshCounts();
}

void GrassAsyncPlacementBuilder::DropPending() {
    std::scoped_lock lock(mImpl->Mutex);
    std::erase_if(mImpl->Jobs, [](const Impl::Job& job) { return job.Store == nullptr && !job.Listed; });
    std::erase_if(mImpl->Entries, [](const auto& entry) { return entry.second.State == Impl::EntryState::Pending; });
    mImpl->Preload.reset();
    ++mImpl->PreloadSerial;
    mImpl->Settled.notify_all();
    if (mImpl->Quiet())
        mImpl->Idle.notify_all();
    mImpl->RefreshCounts();
}

void GrassAsyncPlacementBuilder::PreloadScene(std::optional<uint32_t> scene, uint64_t profile, uint64_t frameId) {
    {
        std::scoped_lock lock(mImpl->Mutex);
        const bool listed = scene && mImpl->DiskReuse && !mImpl->Directory.empty();
        mImpl->Scene = listed ? scene : std::nullopt;
        mImpl->Preload.reset();
        ++mImpl->PreloadSerial;
        if (!listed)
            return;
        mImpl->Preload = Impl::PreloadRequest{profile, frameId};
    }
    mImpl->WorkReady.notify_one();
}

void GrassAsyncPlacementBuilder::WaitForIdle() {
    std::unique_lock lock(mImpl->Mutex);
    mImpl->Idle.wait(lock, [this] { return mImpl->Quiet(); });
}

bool GrassAsyncPlacementBuilder::WaitForPending(std::chrono::microseconds timeout) {
    std::unique_lock lock(mImpl->Mutex);
    return mImpl->Settled.wait_for(lock, timeout, [this] {
        return std::none_of(mImpl->Entries.begin(), mImpl->Entries.end(), [](const auto& entry) {
            return entry.second.State == Impl::EntryState::Pending;
        });
    });
}

} // namespace Fast::Oot3d
