#include "oot3d_n64_ui_renderer.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace {

[[noreturn]] void Fail(std::string_view message) {
    std::cerr << "oot3d_n64_ui_renderer_tests: " << message << '\n';
    std::exit(1);
}

void Require(bool condition, std::string_view message) {
    if (!condition) {
        Fail(message);
    }
}

class RecordingBackend final : public Oot3d::Renderer::UiRenderBackend {
  public:
    bool PrepareUiOverlay(const Oot3d::Renderer::UiOverlayViewport& value,
                          std::string*) override {
        viewport = value;
        return true;
    }
    bool IsUiFramebufferYInverted() const noexcept override { return inverted; }
    uint32_t CreateUiTexture(std::span<const uint8_t>, uint16_t, uint16_t,
                             std::string*) override {
        live.insert(++created);
        events.push_back({'C', created});
        return created;
    }
    void DeleteUiTexture(uint32_t id) noexcept override {
        live.erase(id);
        events.push_back({'X', id});
    }
    bool DrawUiTriangles(std::span<const Oot3d::Renderer::UiOverlayVertex> vertices,
                         uint32_t textureId, std::string* error) override {
        Require(textureId == 0U || live.contains(textureId),
                "a submission used a deleted UI texture");
        drawnTextures.push_back(textureId);
        streams.emplace_back(vertices.begin(), vertices.end());
        events.push_back({'D', textureId});
        if (streams.size() == failDrawAt) {
            if (error != nullptr) *error = "backend draw failed";
            return false;
        }
        return true;
    }
    struct Event { char kind; uint32_t texture; };
    uint32_t created = 0;
    bool inverted = false;
    std::size_t failDrawAt = 0U;
    Oot3d::Renderer::UiOverlayViewport viewport;
    std::unordered_set<uint32_t> live;
    std::vector<Event> events;
    std::vector<uint32_t> drawnTextures;
    std::vector<std::vector<Oot3d::Renderer::UiOverlayVertex>> streams;
};

class CountingProvider final : public oot3d::ui::UiTextureProvider {
  public:
    bool Resolve(const oot3d::ui::UiTextureIdentity& identity,
                 oot3d::ui::UiTexturePixels& pixels,
                 std::string* error) const override {
        ++calls;
        if (identity.semantic_name == "oot3d/native/broken") {
            if (error != nullptr) *error = "broken payload";
            return false;
        }
        pixels.width = 2;
        pixels.height = 1;
        pixels.rgba8.assign(8, 0xFF);
        return true;
    }
    mutable int calls = 0;
};

oot3d::ui::UiPrimitive TexturedPrimitive(std::string_view name) {
    oot3d::ui::UiPrimitive primitive;
    primitive.texture.semantic_name = std::string(name);
    primitive.destination = {0.0F, 0.0F, 8.0F, 8.0F};
    return primitive;
}

// Prepared rendering reads the provider only while preparing, once per key,
// and renders exactly what the reading Render renders.
void TestPreparedTextures() {
    using namespace oot3d::ui;
    const std::vector<UiPrimitive> primitives = {
        TexturedPrimitive("oot3d/native/a"), TexturedPrimitive("oot3d/native/b"),
        TexturedPrimitive("oot3d/native/a"),
        TexturedPrimitive("oot3d/native/broken")};
    CountingProvider readingProvider;
    RecordingBackend readingBackend;
    std::string readingError;
    {
        N64UiFast3dRenderer renderer(readingBackend, &readingProvider);
        Require(!renderer.Render(primitives, 400, 240,
                                 N64UiCanvasMode::NativeTopScreen400x240,
                                 &readingError),
                "a broken UI texture was not reported");
    }
    CountingProvider provider;
    RecordingBackend backend;
    N64UiFast3dRenderer renderer(backend, &provider);
    auto prepared = renderer.PrepareTextures(primitives);
    Require(prepared.size() == 3U && provider.calls == 3,
            "UI texture preparation did not resolve each key once");
    std::string error;
    Require(!renderer.Render(primitives, 400, 240,
                             N64UiCanvasMode::NativeTopScreen400x240,
                             std::move(prepared), &error),
            "a prepared broken UI texture was not reported");
    Require(provider.calls == 3,
            "prepared UI rendering read the texture provider");
    Require(backend.drawnTextures == readingBackend.drawnTextures &&
                backend.created == readingBackend.created &&
                error == readingError && error == "broken payload",
            "prepared UI rendering differs from reading rendering");
    Require(renderer.PrepareTextures(primitives).empty() && provider.calls == 3,
            "UI texture preparation repeated a prepared key");
    const auto stats = renderer.Stats();
    Require(stats.native_texture_resolves == 3U &&
                stats.native_texture_failures == 1U &&
                stats.texture_uploads == 2U,
            "prepared UI texture statistics changed");
    renderer.Release();
    Require(renderer.PrepareTextures(primitives).size() == 3U &&
                provider.calls == 6,
            "Release kept prepared UI texture keys");
}

// Shared semantics do not make relocated sources/surfaces interchangeable;
// each frame also reads its current primitive visibility, not scratch from
// the preceding preparation or another subsystem's empty preparation.
void TestPreparedTextureRelocation() {
    using namespace oot3d::ui;
    std::vector<UiPrimitive> primitives(5U, TexturedPrimitive("oot3d/native/atlas"));
    for (auto& primitive : primitives) {
        primitive.texture.guest_resource_address = 0x08100000U;
        primitive.texture.guest_surface_address = 0x20100000U;
    }
    primitives[2].texture.guest_surface_address += 0x1000U;
    primitives[3].texture.guest_resource_address += 0x1000U;
    primitives[4].texture.guest_surface_address += 0x2000U;
    primitives[4].visible = false;
    CountingProvider provider;
    RecordingBackend backend;
    N64UiFast3dRenderer renderer(backend, &provider);
    const auto frame = [&] {
        std::string error;
        Require(renderer.Render(primitives, 400U, 240U,
                                N64UiCanvasMode::NativeTopScreen400x240,
                                renderer.PrepareTextures(primitives), &error),
                "relocated texture rendering failed");
    };
    frame();
    Require(backend.drawnTextures == std::vector<uint32_t>({1U, 2U, 3U}),
            "distinct native sources/surfaces drew an earlier texture");
    const auto stableStreamCount = backend.streams.size();
    backend.drawnTextures.clear();
    backend.streams.clear();
    Require(renderer.PrepareTextures({}).empty(), "empty preparation produced textures");
    frame();
    Require(backend.drawnTextures == std::vector<uint32_t>({1U, 2U, 3U}) &&
                backend.streams.size() == stableStreamCount && backend.created == 3U,
            "unchanged native identities did not keep their resident textures");
    primitives[1].texture.guest_surface_address += 0x3000U;
    primitives[4].visible = true;
    backend.drawnTextures.clear();
    frame();
    Require(backend.drawnTextures == std::vector<uint32_t>({1U, 4U, 2U, 3U, 5U}),
            "relocated or newly visible primitives reused stale preparation");
    renderer.Release();
    backend.drawnTextures.clear();
    frame();
    Require(backend.drawnTextures == std::vector<uint32_t>({6U, 7U, 8U, 9U, 10U}),
            "released native textures were not prepared again");
}

class SizingBackend final : public Oot3d::Renderer::UiRenderBackend {
  public:
    bool PrepareUiOverlay(const Oot3d::Renderer::UiOverlayViewport&,
                          std::string*) override {
        return true;
    }
    bool IsUiFramebufferYInverted() const noexcept override { return false; }
    uint32_t CreateUiTexture(std::span<const uint8_t>, uint16_t width, uint16_t,
                             std::string*) override {
        widths.push_back(width);
        return static_cast<uint32_t>(widths.size());
    }
    void DeleteUiTexture(uint32_t id) noexcept override { deleted.push_back(id); }
    bool DrawUiTriangles(std::span<const Oot3d::Renderer::UiOverlayVertex> vertices,
                         uint32_t textureId, std::string*) override {
        Require(std::find(deleted.begin(), deleted.end(), textureId) == deleted.end(),
                "a draw used a deleted UI texture");
        // Record the consumer's quads, not the old one-call-per-quad layout.
        Require(vertices.size() % 6U == 0U, "an incomplete quad was submitted");
        for (std::size_t index = 0; index < vertices.size(); index += 6U) {
            drawn.push_back(textureId);
        }
        return true;
    }
    std::vector<uint16_t> widths;
    std::vector<uint32_t> deleted, drawn;
};

// A replacement still decoding: native pixels stand in (provisional) and are
// polled again; the final pixels, of another size, replace them. A new
// provider revision (a texture pack turned off) resolves everything again.
class PackProvider final : public oot3d::ui::UiTextureProvider {
  public:
    bool Resolve(const oot3d::ui::UiTextureIdentity&, oot3d::ui::UiTexturePixels& pixels,
                 std::string*) const override {
        ++calls;
        const uint16_t extent = ready ? 6U : 2U;
        pixels.width = extent;
        pixels.height = extent;
        pixels.rgba8.assign(std::size_t(extent) * extent * 4U, 0xFF);
        pixels.provisional = !ready;
        pixels.native_stand_in = !ready && nativeStandIn;
        return true;
    }
    std::uint64_t Revision() const noexcept override { return revision; }
    bool ready = false;
    bool nativeStandIn = false;
    std::uint64_t revision = 1U;
    mutable int calls = 0;
};

void TestProvisionalTextures() {
    using namespace oot3d::ui;
    const std::vector<UiPrimitive> primitives = {
        TexturedPrimitive("oot3d/native/a"), TexturedPrimitive("oot3d/native/a")};
    PackProvider provider;
    SizingBackend backend;
    N64UiFast3dRenderer renderer(backend, &provider);
    const auto frame = [&] {
        std::string error;
        Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                                renderer.PrepareTextures(primitives), &error),
                "provisional UI rendering failed");
    };
    frame();
    Require(provider.calls == 1 && backend.widths == std::vector<uint16_t>{2U},
            "a provisional texture was not drawn once, or was resolved per primitive");
    // Polled every few frames, not every frame; never uploaded again while
    // still provisional.
    for (int index = 0; index < 7; ++index) frame();
    Require(provider.calls == 1 && backend.widths.size() == 1U,
            "a provisional texture was polled every frame or uploaded again");
    provider.ready = true;
    for (int index = 0; index < 8; ++index) frame();
    Require(provider.calls == 2 && backend.widths == std::vector<uint16_t>({2U, 6U}) &&
                backend.deleted == std::vector<uint32_t>{1U} && backend.drawn.back() == 2U,
            "the final texture of another size did not replace the provisional one");
    for (int index = 0; index < 16; ++index) frame();
    Require(provider.calls == 2, "a final texture was resolved again");
    provider.revision = 2U;
    frame();
    Require(provider.calls == 3 && backend.widths.size() == 3U &&
                backend.deleted == std::vector<uint32_t>({1U, 2U}),
            "a new provider revision did not resolve and replace the texture");
}

// test.7: the TopScreen item icons drew the game's art for ~0.5 s, then the
// pack's. A first sight whose replacement is decoding, with only the game's
// pixels to show, is not drawn until the replacement comes (polled at every
// call), for kUiHoldPolls calls at most; an earlier revision's texture of
// the key keeps drawing meanwhile.
void TestHeldFirstDraws() {
    using namespace oot3d::ui;
    const std::vector<UiPrimitive> primitives = {
        TexturedPrimitive("oot3d/native/a"), TexturedPrimitive("oot3d/native/a")};
    {
        PackProvider provider;
        provider.nativeStandIn = true;
        SizingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        const auto frame = [&] {
            std::string error;
            Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                                    renderer.PrepareTextures(primitives), &error),
                    "held UI rendering failed: " + error);
        };
        frame();
        frame();
        frame();
        Require(backend.widths.empty() && backend.drawn.empty() && renderer.Stats().held_draws == 6U,
                "a texture whose replacement was decoding drew the old art");
        Require(provider.calls == 3, "a held texture was not polled at every call");
        provider.ready = true;
        frame();
        Require(provider.calls == 4 && backend.widths == std::vector<uint16_t>{6U} &&
                    backend.drawn == std::vector<uint32_t>({1U, 1U}),
                "the replacement did not draw as soon as it was ready");
        frame();
        Require(provider.calls == 4, "a final texture was resolved again");

        // Turned off and on again (a new revision): the resident texture
        // keeps drawing while the replacement decodes again, polled every
        // few calls (test.13: polled at every call, the game thread lost
        // 25-50 ms per frame).
        provider.ready = false;
        provider.revision = 2U;
        frame();
        Require(provider.calls == 5 && backend.widths.size() == 1U && backend.deleted.empty() &&
                    backend.drawn.back() == 1U,
                "a held revision dropped the texture that was drawing");
        for (std::uint32_t call = 1U; call < kUiProvisionalPollInterval; ++call) frame();
        Require(provider.calls == 5 && backend.drawn.back() == 1U && renderer.Stats().held_draws == 6U,
                "a texture that draws was polled at every call while its replacement decoded");
        provider.ready = true;
        frame();
        Require(provider.calls == 6 && backend.widths == std::vector<uint16_t>({6U, 6U}) &&
                    backend.deleted == std::vector<uint32_t>{1U} && backend.drawn.back() == 2U,
                "the replacement of a new revision did not replace the resident texture");
    }
    {
        // A replacement that never comes: the game's pixels after the hold.
        PackProvider provider;
        provider.nativeStandIn = true;
        SizingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        for (std::uint32_t call = 0; call < kUiHoldPolls; ++call) {
            std::string error;
            Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                                    renderer.PrepareTextures(primitives), &error),
                    "held UI rendering failed");
        }
        Require(backend.widths == std::vector<uint16_t>{2U} && backend.drawn.size() == 2U &&
                    renderer.Stats().holds_expired == 1U && provider.calls == int(kUiHoldPolls),
                "an expired hold did not draw the game's pixels");
        // Then polled every few calls as any provisional texture.
        for (int index = 0; index < 8; ++index) (void)renderer.PrepareTextures(primitives);
        Require(provider.calls == int(kUiHoldPolls) + 1, "an expired hold was still polled at every call");
    }
}

// test.13: each HD texture change (on, off, another size, the index ready)
// resolved every HUD texture again in one call and polled those still
// decoding at every call: 25-50 ms more game thread per frame for ~10 frames
// (hitches.txt:1629-1680). A new revision resolves the textures that draw at
// most kUiResolvesPerPrepare per call, each drawing its earlier texture until
// then.
void TestRevisionResolvesAreSpread() {
    using namespace oot3d::ui;
    std::vector<UiPrimitive> primitives;
    for (int index = 0; index < 20; ++index) {
        primitives.push_back(TexturedPrimitive("oot3d/native/t" + std::to_string(index)));
    }
    PackProvider provider;
    provider.nativeStandIn = true;
    provider.ready = true;
    SizingBackend backend;
    N64UiFast3dRenderer renderer(backend, &provider);
    int mostResolves = 0;
    const auto frame = [&] {
        const int calls = provider.calls;
        const size_t drawn = backend.drawn.size();
        std::string error;
        Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                                renderer.PrepareTextures(primitives), &error),
                "spread UI rendering failed: " + error);
        Require(backend.drawn.size() - drawn == primitives.size(), "a texture that draws was not drawn");
        mostResolves = std::max(mostResolves, provider.calls - calls);
    };
    frame();
    Require(provider.calls == 20 && backend.widths.size() == 20U, "first sights were not resolved at once");
    mostResolves = 0;

    // HD textures on (a new revision, the replacements decoding): the
    // textures keep drawing, resolved six per call, then polled.
    provider.revision = 2U;
    provider.ready = false;
    for (int call = 0; call < 4; ++call) frame();
    Require(provider.calls == 40 && renderer.Stats().deferred_resolves == 14U + 8U + 2U,
            "a new revision was not resolved six per call");
    for (int call = 0; call < 24; ++call) frame();
    Require(backend.widths.size() == 20U && backend.deleted.empty() && renderer.Stats().held_draws == 0U,
            "a texture that draws was held or replaced by the game's pixels");
    provider.ready = true;
    for (int call = 0; call < 16; ++call) frame();
    Require(backend.widths.size() == 40U && backend.deleted.size() == 20U,
            "the replacements did not all come");
    Require(mostResolves <= int(kUiResolvesPerPrepare), "a call resolved more than its budget");

    // HD textures off (another revision, final pixels at once): replaced six
    // per call, each drawing its pack image until then.
    provider.revision = 3U;
    mostResolves = 0;
    const int before = provider.calls;
    for (int call = 0; call < 4; ++call) frame();
    Require(provider.calls - before == 20 && backend.widths.size() == 60U && mostResolves == 6,
            "turning the pack off did not resolve every texture within four calls");
}

// A texture pack as the HUD sees it: an image is queued when asked for
// (ahead, or on its first Resolve) once the pack's index is ready, and is
// ready when the worker has decoded it (Decode). Until then the game's own
// pixels stand in (held at a first sight). The index becoming ready is a new
// revision.
class AsyncPackProvider final : public oot3d::ui::UiTextureProvider {
  public:
    bool Resolve(const oot3d::ui::UiTextureIdentity& identity, oot3d::ui::UiTexturePixels& pixels,
                 std::string*) const override {
        ++resolves;
        const bool isReady = ready.count(identity.semantic_name) != 0U;
        if (!isReady) {
            ++notReadyResolves;
            if (indexReady) queued.insert(identity.semantic_name);
        }
        const uint16_t extent = isReady ? 6U : 2U;
        pixels.width = extent;
        pixels.height = extent;
        pixels.rgba8.assign(std::size_t(extent) * extent * 4U, 0xFF);
        pixels.provisional = !isReady;
        pixels.native_stand_in = !isReady;
        return true;
    }
    std::uint64_t Revision() const noexcept override { return indexReady ? 2U : 1U; }
    void RequestAhead(const oot3d::ui::UiTextureIdentity& identity) const override {
        ++aheadCalls;
        if (indexReady && ready.count(identity.semantic_name) == 0U) queued.insert(identity.semantic_name);
    }
    // The pack worker decodes what is queued.
    void Decode() {
        ready.insert(queued.begin(), queued.end());
        queued.clear();
    }
    bool indexReady = false;
    mutable std::unordered_set<std::string> queued, ready;
    mutable int resolves = 0, notReadyResolves = 0, aheadCalls = 0;
};

// test.8: on the first start (empty HUD list) two HUD images were first seen
// in play and held up to 263 ms. The HUD's textures are asked for ahead from
// the title screen on (again once the pack's index is ready), so the HUD's
// first frame draws the pack's art; an item equipped for the first time is
// another region of the item atlas, already drawn.
void TestRequestAhead() {
    using namespace oot3d::ui;
    std::vector<UiTextureIdentity> hud(3U);
    hud[0].semantic_name = "oot3d/native/pause_shared/pause_top_page";
    hud[1].semantic_name = "oot3d/native/pause_shared/item_icons";
    hud[2].semantic_name = "oot3d/native/pause_shared/number_glyphs";
    std::vector<UiPrimitive> firstFrame;
    for (const auto& identity : hud) {
        firstFrame.push_back(TexturedPrimitive(identity.semantic_name));
        firstFrame.back().uv = {0.0F, 0.0F, 0.0625F, 0.0625F};
    }
    const auto frame = [](N64UiFast3dRenderer& renderer, const std::vector<UiPrimitive>& primitives) {
        std::string error;
        Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                                renderer.PrepareTextures(primitives), &error),
                "ahead UI rendering failed: " + error);
    };
    {
        AsyncPackProvider provider;
        SizingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        // Title screen, the pack still indexing: one request per call.
        Require(!renderer.RequestAhead(hud) && !renderer.RequestAhead(hud) && renderer.RequestAhead(hud) &&
                    provider.aheadCalls == 3 && renderer.Stats().ahead_requests == 3U,
                "the HUD textures were not asked for ahead one per call");
        Require(renderer.RequestAhead(hud) && provider.aheadCalls == 3,
                "a texture was asked for ahead twice at one revision");
        Require(provider.queued.empty() && provider.resolves == 0, "asking ahead resolved pixels");
        // The index is ready (a new revision): asked again, now queued.
        provider.indexReady = true;
        for (int call = 0; call < 3; ++call) (void)renderer.RequestAhead(hud);
        Require(provider.aheadCalls == 6 && provider.queued.size() == 3U,
                "a new revision did not ask for the HUD textures again");
        // Decoded during the title screen; the HUD's first frame.
        provider.Decode();
        frame(renderer, firstFrame);
        Require(provider.notReadyResolves == 0 && renderer.Stats().held_draws == 0U &&
                    backend.widths == std::vector<uint16_t>({6U, 6U, 6U}) && backend.drawn.size() == 3U,
                "the HUD's first frame did not draw the pack's art");
        // An item equipped for the first time: another region of the atlas.
        std::vector<UiPrimitive> equipped = firstFrame;
        equipped[1].uv = {0.5F, 0.25F, 0.0625F, 0.0625F};
        const int resolves = provider.resolves;
        frame(renderer, equipped);
        Require(provider.resolves == resolves && backend.widths.size() == 3U && backend.drawn.size() == 6U &&
                    renderer.Stats().held_draws == 0U,
                "a first equip changed the HUD's item texture");
        // Drawn already: not asked for ahead again.
        Require(renderer.RequestAhead(hud) && provider.aheadCalls == 6, "a drawn texture was asked for ahead");
    }
    {
        // Without asking ahead (test.8): the first frame holds the HUD.
        AsyncPackProvider provider;
        provider.indexReady = true;
        SizingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        frame(renderer, firstFrame);
        Require(renderer.Stats().held_draws == 3U && backend.widths.empty(),
                "the reference HUD without ahead requests was not held");
    }
}

// english.8: the SariaUI HUD's first frame after a file load resolved and
// uploaded every HUD texture at once (ui prepare 58 ms, ui render 40 ms).
// Prepared ahead one per call and uploaded at once, that frame neither reads
// the provider nor creates a texture for them; a payload still being made
// is polled, then given up; a failed one is left to its first draw.
void TestPrepareAhead() {
    using namespace oot3d::ui;
    std::vector<UiTextureIdentity> hud(3U);
    hud[0].semantic_name = "oot3d/native/pause_shared/pause_top_page";
    hud[1].semantic_name = "oot3d/native/pause_shared/item_icons";
    hud[2].semantic_name = "oot3d/native/pause_shared/number_glyphs";
    std::vector<UiPrimitive> firstFrame;
    for (const auto& identity : hud) firstFrame.push_back(TexturedPrimitive(identity.semantic_name));
    {
        PackProvider provider;
        provider.ready = true;
        SizingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        bool complete = true;
        for (int call = 0; call < 3; ++call) {
            auto prepared = renderer.PrepareAhead(hud, &complete);
            Require(prepared.size() == 1U && !complete && provider.calls == call + 1,
                    "HUD textures were not prepared ahead one per call");
            renderer.Upload(std::move(prepared));
            Require(backend.widths.size() == std::size_t(call) + 1U, "a texture prepared ahead was not uploaded");
        }
        Require(renderer.PrepareAhead(hud, &complete).empty() && complete && provider.calls == 3 &&
                    renderer.Stats().ahead_prepared == 3U,
                "preparing ahead did not complete");
        std::string error;
        Require(renderer.Render(firstFrame, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                                renderer.PrepareTextures(firstFrame), &error),
                "the HUD's first frame failed: " + error);
        Require(provider.calls == 3 && backend.widths.size() == 3U &&
                    backend.drawn == std::vector<uint32_t>({1U, 2U, 3U}),
                "the HUD's first frame resolved or uploaded a texture prepared ahead");
        // A new revision: prepared ahead again, each replacing its texture.
        provider.revision = 2U;
        for (int call = 0; call < 3; ++call) renderer.Upload(renderer.PrepareAhead(hud, &complete));
        Require(provider.calls == 6 && backend.widths.size() == 6U && backend.deleted.size() == 3U,
                "a new revision was not prepared ahead again");
    }
    {
        // A pack image still decoding: polled, uploaded once final.
        PackProvider provider;
        SizingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        const std::vector<UiTextureIdentity> one(hud.begin(), hud.begin() + 1);
        bool complete = true;
        Require(renderer.PrepareAhead(one, &complete).empty() && !complete && provider.calls == 1,
                "a provisional texture was handed ahead");
        for (std::uint32_t call = 1U; call < kUiProvisionalPollInterval; ++call)
            Require(renderer.PrepareAhead(one, &complete).empty() && !complete, "a provisional texture was handed");
        Require(provider.calls == 1, "a provisional texture was polled at every call");
        provider.ready = true;
        auto prepared = renderer.PrepareAhead(one, &complete);
        Require(prepared.size() == 1U && provider.calls == 2 && prepared[0].pixels.width == 6U,
                "a final texture was not handed once ready");
        // Never ready: given up after kUiHoldPolls polls, then its first draw.
        provider.ready = false;
        provider.revision = 2U;
        for (std::uint32_t call = 0U; call < kUiHoldPolls * kUiProvisionalPollInterval; ++call)
            Require(renderer.PrepareAhead(one, &complete).empty(), "a provisional texture was handed");
        Require(complete && provider.calls == 2 + int(kUiHoldPolls), "a provisional texture was never given up");
    }
    {
        // A broken texture: left to its first draw, which reports it.
        CountingProvider provider;
        RecordingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        std::vector<UiTextureIdentity> broken(1U);
        broken[0].semantic_name = "oot3d/native/broken";
        bool complete = false;
        Require(renderer.PrepareAhead(broken, &complete).empty() && !complete, "a failed texture was handed ahead");
        Require(renderer.PrepareAhead(broken, &complete).empty() && complete && provider.calls == 1,
                "a failed texture was resolved ahead again");
        std::string error;
        const std::vector<UiPrimitive> primitives = {TexturedPrimitive("oot3d/native/broken")};
        Require(!renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                                 renderer.PrepareTextures(primitives), &error) &&
                    error == "broken payload",
                "a failed texture prepared ahead hid its first draw's error");
    }
}

// Sample submitted triangles with source-alpha blending, off the shared diagonal.
std::array<float, 4> OverlapPixel(const RecordingBackend& backend) {
    using Oot3d::Renderer::UiOverlayVertex;
    const float x = -0.99F, y = 0.975F;
    const auto edge = [](const UiOverlayVertex& a, const UiOverlayVertex& b, float px, float py) {
        return (b.X - a.X) * (py - a.Y) - (b.Y - a.Y) * (px - a.X);
    };
    std::array<float, 4> pixel{};
    for (const auto& stream : backend.streams) {
        for (std::size_t index = 0; index < stream.size(); index += 3U) {
            const auto& a = stream[index];
            const auto& b = stream[index + 1U];
            const auto& c = stream[index + 2U];
            const float area = edge(a, b, c.X, c.Y);
            if (edge(a, b, x, y) / area <= 0.0F || edge(b, c, x, y) / area <= 0.0F ||
                edge(c, a, x, y) / area <= 0.0F) continue;
            pixel[0] = a.Red * a.Alpha + pixel[0] * (1.0F - a.Alpha);
            pixel[1] = a.Green * a.Alpha + pixel[1] * (1.0F - a.Alpha);
            pixel[2] = a.Blue * a.Alpha + pixel[2] * (1.0F - a.Alpha);
            pixel[3] = a.Alpha + pixel[3] * (1.0F - a.Alpha);
        }
    }
    return pixel;
}

void TestTranslucentPainterOrder() {
    using namespace oot3d::ui;
    std::vector<UiPrimitive> primitives(3U, TexturedPrimitive(""));
    primitives[0].layer = 2U;
    primitives[0].color = {1.0F, 0.0F, 0.0F, 0.5F};
    primitives[1].layer = 1U;
    primitives[1].color = {0.0F, 1.0F, 0.0F, 0.5F};
    primitives[2].layer = 2U;
    primitives[2].color = {0.0F, 0.0F, 1.0F, 0.5F};
    RecordingBackend backend;
    N64UiFast3dRenderer renderer(backend);
    Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240),
            "translucent UI batching failed");
    Require(backend.streams.size() == 1U && backend.streams[0].size() == 18U &&
                OverlapPixel(backend) == std::array<float, 4>{0.25F, 0.125F, 0.5F, 0.875F},
            "batching changed stable layers, painter order or vertex tint/alpha");
    Require(renderer.Stats().draw_calls == 1U && renderer.Stats().primitives_drawn == 3U &&
                renderer.Stats().solid_draws == 3U && renderer.Stats().triangles == 6U,
            "solid batching changed primitive or submission statistics");
}

void TestTextureAndMissingBoundaries() {
    using namespace oot3d::ui;
    const std::vector<UiPrimitive> primitives = {
        TexturedPrimitive("oot3d/native/a"), TexturedPrimitive("oot3d/native/a"),
        TexturedPrimitive("oot3d/native/b"), TexturedPrimitive("oot3d/native/a"),
        TexturedPrimitive("oot3d/native/a")};
    CountingProvider provider;
    RecordingBackend backend;
    N64UiFast3dRenderer renderer(backend, &provider);
    Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240),
            "alternating UI textures failed");
    Require(backend.drawnTextures == std::vector<uint32_t>{1U, 2U, 1U} &&
                backend.streams[0].size() == 12U && backend.streams[1].size() == 6U &&
                backend.streams[2].size() == 12U,
            "A/B/A texture order was reordered or consecutive quads were lost");
    Require(backend.events[1].kind == 'D' && backend.events[1].texture == 1U &&
                backend.events[2].kind == 'C' && backend.events[2].texture == 2U,
            "a new texture lookup ran before the old texture was submitted");
    Require(provider.calls == 2 && renderer.Stats().texture_cache_hits == 3U,
            "batching fabricated texture resolves or cache hits");
    const std::vector<UiPrimitive> broken = {
        primitives[0], TexturedPrimitive("oot3d/native/broken"), primitives[0]};
    std::string error;
    Require(!renderer.Render(broken, 400, 240, N64UiCanvasMode::NativeTopScreen400x240, &error) &&
                error == "broken payload" && backend.streams.size() == 5U &&
                backend.streams[3].size() == 6U && backend.streams[4].size() == 6U,
            "a failed texture did not separate batches or propagate its error");
    PreparedUiTextures prepared(1U);
    prepared[0].key = "oot3d/native/held";
    prepared[0].held = true;
    const std::vector<UiPrimitive> held = {
        primitives[0], TexturedPrimitive("oot3d/native/held"), primitives[0]};
    Require(renderer.Render(held, 400, 240, N64UiCanvasMode::NativeTopScreen400x240,
                            std::move(prepared)) && renderer.Stats().held_draws == 1U &&
                backend.streams.size() == 7U && backend.streams[5].size() == 6U &&
                backend.streams[6].size() == 6U,
            "a held texture did not separate batches or was drawn");
    std::vector<UiPrimitive> relocated(2U, primitives[0]);
    relocated[0].texture.guest_surface_address = 0x20100000U;
    relocated[1].texture.guest_surface_address = 0x20101000U;
    Require(renderer.Render(relocated, 400, 240, N64UiCanvasMode::NativeTopScreen400x240) &&
                backend.created == 4U && backend.drawnTextures[7] == 3U &&
                backend.drawnTextures[8] == 4U,
            "different guest surfaces were batched as one texture");
}

void TestBatchViewportAndUvs() {
    using namespace oot3d::ui;
    struct Case { N64UiCanvasMode mode; float width, height; uint32_t y, viewportHeight; };
    const std::array cases = {
        Case{N64UiCanvasMode::NativeTopScreen400x240, 400.0F, 240.0F, 60U, 480U},
        Case{N64UiCanvasMode::Widescreen16x9, 1280.0F / 3.0F, 240.0F, 75U, 450U},
        Case{N64UiCanvasMode::Widescreen16x9FullHeight, 1280.0F / 3.0F, 320.0F, 0U, 600U}};
    for (const auto& test : cases) {
        for (bool inverted : {false, true}) {
            RecordingBackend backend;
            backend.inverted = inverted;
            CountingProvider provider;
            N64UiFast3dRenderer renderer(backend, &provider);
            renderer.SetViewportOriginX(123U);
            std::vector<UiPrimitive> primitives(2U, TexturedPrimitive("oot3d/native/a"));
            for (auto& primitive : primitives) {
                primitive.destination = {test.width / 4.0F, test.height / 4.0F,
                                         test.width / 4.0F, test.height / 4.0F};
                primitive.uv = {0.25F, 0.125F, 0.5F, 0.25F};
                primitive.color = {0.25F, 0.5F, 0.75F, 0.5F};
            }
            primitives[1].uv_quarter_turn = true;
            Require(renderer.Render(primitives, 800, 600, test.mode), "batched UV rendering failed");
            Require(backend.viewport.X == 123U && backend.viewport.Y == test.y &&
                        backend.viewport.Width == 800U && backend.viewport.Height == test.viewportHeight,
                    "batching changed the fitted viewport or split-screen origin");
            Require(backend.streams.size() == 1U && backend.streams[0].size() == 12U,
                    "normal and quarter-turn quads did not share the same texture batch");
            const std::array<float, 6> xs = {-0.5F, -0.5F, 0.0F, -0.5F, 0.0F, 0.0F};
            const std::array<float, 6> ys = {0.5F, 0.0F, 0.0F, 0.5F, 0.0F, 0.5F};
            const std::array<float, 6> us = {0.25F, 0.25F, 0.75F, 0.25F, 0.75F, 0.75F};
            const std::array<float, 6> vs = {0.125F, 0.375F, 0.375F, 0.125F, 0.375F, 0.125F};
            const std::array<float, 6> rotatedUs = {0.25F, 0.75F, 0.75F, 0.25F, 0.75F, 0.25F};
            const std::array<float, 6> rotatedVs = {0.375F, 0.375F, 0.125F, 0.375F, 0.125F, 0.125F};
            for (std::size_t quad = 0; quad < 2U; ++quad) {
                for (std::size_t index = 0; index < 6U; ++index) {
                    const auto& vertex = backend.streams[0][quad * 6U + index];
                    Require(vertex.X == xs[index] && vertex.Y == (inverted ? -ys[index] : ys[index]) &&
                                vertex.U == (quad ? rotatedUs[index] : us[index]) &&
                                vertex.V == (quad ? rotatedVs[index] : vs[index]) &&
                                vertex.Red == 0.25F && vertex.Green == 0.5F &&
                                vertex.Blue == 0.75F && vertex.Alpha == 0.5F,
                            "batched geometry, UV crop/quarter-turn or tint changed");
                }
            }
        }
    }
}

void TestOutlinedGlyphAndBoundedBatches() {
    using namespace oot3d::ui;
    for (std::size_t count : {9U, 257U}) {
        std::vector<UiPrimitive> primitives(count, TexturedPrimitive("oot3d/native/glyphs"));
        for (std::size_t index = 0; index < count; ++index) {
            primitives[index].destination.x = float(index % 16U) * 8.0F;
            primitives[index].uv = {float(index % 16U) / 16.0F, 0.25F, 1.0F / 16.0F, 0.125F};
            primitives[index].color = {index + 1U == count ? 1.0F : 0.0F, 0.25F, 0.5F,
                                       float(index % 4U + 1U) / 4.0F};
            if (count == 9U) {
                const std::array<float, 9> dx = {-1, 0, 1, -1, 1, -1, 0, 1, 0};
                const std::array<float, 9> dy = {-1, -1, -1, 0, 0, 1, 1, 1, 0};
                primitives[index].destination.x = 32.0F + dx[index];
                primitives[index].destination.y = 32.0F + dy[index];
                primitives[index].uv.x = 0.0F;
                primitives[index].color = index == 8U ? UiColor{1, 1, 1, 1}
                                                      : UiColor{0, 0, 0, 0.75F};
            }
        }
        CountingProvider provider;
        RecordingBackend backend;
        N64UiFast3dRenderer renderer(backend, &provider);
        Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240),
                "large glyph batching failed");
        Require(backend.streams.size() == (count + 15U) / 16U,
                "the nine-quad glyph did not use one submission, or the batch bound changed");
        std::size_t quad = 0U;
        for (const auto& stream : backend.streams) {
            Require(!stream.empty() && stream.size() <= 96U && stream.size() % 6U == 0U,
                    "a UI batch exceeded fixed scratch or contained a partial quad");
            for (std::size_t index = 0; index < stream.size(); index += 6U, ++quad) {
                const auto& primitive = primitives[quad];
                for (std::size_t corner = 0; corner < 6U; ++corner) {
                    const auto& vertex = stream[index + corner];
                    const bool right = corner == 2U || corner == 4U || corner == 5U;
                    const bool bottom = corner == 1U || corner == 2U || corner == 4U;
                    const float x = primitive.destination.x + (right ? 8.0F : 0.0F);
                    const float y = primitive.destination.y + (bottom ? 8.0F : 0.0F);
                    Require(vertex.X == x / 400.0F * 2.0F - 1.0F &&
                                vertex.Y == 1.0F - y / 240.0F * 2.0F &&
                                vertex.U == primitive.uv.x + (right ? primitive.uv.width : 0.0F) &&
                                vertex.V == 0.25F + (bottom ? 0.125F : 0.0F) &&
                                vertex.Red == primitive.color.red && vertex.Green == primitive.color.green &&
                                vertex.Blue == primitive.color.blue && vertex.Alpha == primitive.color.alpha,
                            "bounded glyph batching lost, duplicated or changed a vertex");
                }
            }
        }
        Require(quad == count && renderer.Stats().primitives_drawn == count &&
                    renderer.Stats().textured_draws == count && renderer.Stats().triangles == count * 2U &&
                    renderer.Stats().draw_calls == backend.streams.size(),
                "bounded batches changed primitive/triangle counts or fabricated submissions");
    }
}

void TestReplacementBatchLifetime() {
    using namespace oot3d::ui;
    const std::vector<UiPrimitive> primitives(9U, TexturedPrimitive("oot3d/native/a"));
    PackProvider provider;
    RecordingBackend backend;
    N64UiFast3dRenderer renderer(backend, &provider);
    Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240) &&
                backend.streams.size() == 9U,
            "provisional quads remained queued across later texture lookups");
    provider.ready = true;
    for (std::uint32_t poll = 1; poll < kUiProvisionalPollInterval; ++poll)
        Require(renderer.PrepareTextures(primitives).empty(), "a provisional texture was polled too soon");
    Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240) &&
                backend.streams.size() == 10U && backend.streams.back().size() == 54U &&
                backend.drawnTextures.back() == 2U && !backend.live.contains(1U),
            "final pixels did not replace provisional pixels before the finalized batch");
    ++provider.revision;
    Require(renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240) &&
                backend.streams.size() == 11U && backend.drawnTextures.back() == 3U &&
                backend.live.size() == 1U && !backend.live.contains(2U),
            "a provider revision drew a superseded resident texture");
}

void TestBatchDrawErrors() {
    using namespace oot3d::ui;
    const std::vector<UiPrimitive> primitives = {
        TexturedPrimitive("oot3d/native/a"), TexturedPrimitive("oot3d/native/b"),
        TexturedPrimitive("oot3d/native/a")};
    for (std::size_t failure : {1U, 2U, 3U}) {
        CountingProvider provider;
        RecordingBackend backend;
        backend.failDrawAt = failure;
        N64UiFast3dRenderer renderer(backend, &provider);
        std::string error;
        Require(!renderer.Render(primitives, 400, 240, N64UiCanvasMode::NativeTopScreen400x240, &error) &&
                    error == "backend draw failed" && backend.streams.size() == failure &&
                    renderer.Stats().draw_calls == failure &&
                    renderer.Stats().primitives_drawn == failure - 1U,
                "a boundary/final batch draw failure was suppressed or rendering continued");
        Require(failure != 1U || backend.created == 1U,
                "a failing boundary flush still entered the next texture lookup");
    }
}

} // namespace

int main() {
    using namespace oot3d::ui;
    TestTranslucentPainterOrder();
    TestTextureAndMissingBoundaries();
    TestBatchViewportAndUvs();
    TestOutlinedGlyphAndBoundedBatches();
    TestReplacementBatchLifetime();
    TestBatchDrawErrors();
    TestProvisionalTextures();
    TestHeldFirstDraws();
    TestRevisionResolvesAreSpread();
    TestRequestAhead();
    TestPrepareAhead();
    Require(N64UiSolidShaderId0() != 0U &&
                N64UiTexturedShaderId0() != 0U &&
                N64UiSolidShaderId0() != N64UiTexturedShaderId0(),
            "solid and textured shader contracts are not distinct");
    Require(N64UiShaderId1() == 1U,
            "N64 UI alpha shader option changed");
    Require(ResolveN64UiTexturePath("n64/file_select/highlight") ==
                "__OTR__textures/title_static/gFileSelBigButtonHighlightTex",
            "file-select texture semantic did not resolve to the N64 asset");
    Require(ResolveN64UiTexturePath("n64/name_entry/backspace") ==
                "__OTR__textures/title_static/gFileSelBackspaceButtonTex" &&
                ResolveN64UiTexturePath(
                    "n64/name_entry/highlight/character") ==
                    "__OTR__textures/title_static/gFileSelCharHighlightTex",
            "name-entry texture semantics did not resolve to N64 assets");
    Require(ResolveN64UiTexturePath("n64/name_entry/confirm/prompt") ==
                "__OTR__textures/title_static/gFileSelAreYouSureENGTex" &&
                ResolveN64UiTexturePath("n64/name_entry/confirm/yes") ==
                    "__OTR__textures/title_static/gFileSelYesButtonENGTex" &&
                ResolveN64UiTexturePath("n64/name_entry/confirm/quit") ==
                    "__OTR__textures/title_static/gFileSelQuitButtonENGTex",
            "name-entry confirmation did not resolve to N64 assets");
    Require(ResolveN64UiTexturePath("n64/file_select/missing").empty(),
            "unknown UI texture semantic unexpectedly resolved");
    UiTextureIdentity nativeIdentity;
    nativeIdentity.semantic_name =
        "oot3d/native/pause_shared/pause_top_page";
    nativeIdentity.guest_resource_address = 0x08123456U;
    nativeIdentity.guest_surface_address = 0x20100000U;
    Require(BuildUiTextureCacheKey(nativeIdentity) ==
                "oot3d/native/pause_shared/pause_top_page@08123456:20100000",
            "native texture cache identity omitted a guest address");
    UiTextureIdentity relocatedIdentity = nativeIdentity;
    relocatedIdentity.guest_surface_address += 0x1000U;
    Require(BuildUiTextureCacheKey(relocatedIdentity) !=
                BuildUiTextureCacheKey(nativeIdentity),
            "relocated native texture reused a stale cache identity");
    UiTextureIdentity archiveIdentity;
    archiveIdentity.semantic_name = "n64/file_select/highlight";
    Require(BuildUiTextureCacheKey(archiveIdentity) ==
                archiveIdentity.semantic_name,
            "archive texture cache identity unexpectedly changed");
    TestPreparedTextures();
    TestPreparedTextureRelocation();
    std::cout << "oot3d_n64_ui_renderer_tests: ok\n";
    return 0;
}
