#include "oot3d_n64_ui_renderer.h"

#include "oot3d/renderer/ui_presentation_layout.h"
#include "fast/backends/gl_frame_profiler.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

namespace oot3d::ui {
namespace {

constexpr float kWidescreenCanvasWidth = 1280.0F / 3.0F;
constexpr float kNativeTopScreenCanvasWidth = 400.0F;
constexpr float kCanvasHeight = 240.0F;

constexpr std::array<std::pair<std::string_view, std::string_view>, 18>
    kTexturePaths = {{
        {"n64/file_select/title/select_file",
         "__OTR__textures/title_static/gFileSelPleaseSelectAFileENGTex"},
        {"n64/file_select/file_1",
         "__OTR__textures/title_static/gFileSelFile1ButtonENGTex"},
        {"n64/file_select/file_2",
         "__OTR__textures/title_static/gFileSelFile2ButtonENGTex"},
        {"n64/file_select/file_3",
         "__OTR__textures/title_static/gFileSelFile3ButtonENGTex"},
        {"n64/file_select/name_box",
         "__OTR__textures/title_static/gFileSelNameBoxTex"},
        {"n64/file_select/copy",
         "__OTR__textures/title_static/gFileSelCopyButtonENGTex"},
        {"n64/file_select/erase",
         "__OTR__textures/title_static/gFileSelEraseButtonENGTex"},
        {"n64/file_select/options",
         "__OTR__textures/title_static/gFileSelOptionsButtonENGTex"},
        {"n64/file_select/highlight",
         "__OTR__textures/title_static/gFileSelBigButtonHighlightTex"},
        {"n64/name_entry/title/name",
         "__OTR__textures/title_static/gFileSelNameENGTex"},
        {"n64/name_entry/backspace",
         "__OTR__textures/title_static/gFileSelBackspaceButtonTex"},
        {"n64/name_entry/end",
         "__OTR__textures/title_static/gFileSelENDButtonENGTex"},
        {"n64/name_entry/highlight/character",
         "__OTR__textures/title_static/gFileSelCharHighlightTex"},
        {"n64/name_entry/highlight/medium",
         "__OTR__textures/title_static/gFileSelMediumButtonHighlightTex"},
        {"n64/name_entry/highlight/small",
         "__OTR__textures/title_static/gFileSelSmallButtonHighlightTex"},
        {"n64/name_entry/confirm/prompt",
         "__OTR__textures/title_static/gFileSelAreYouSureENGTex"},
        {"n64/name_entry/confirm/yes",
         "__OTR__textures/title_static/gFileSelYesButtonENGTex"},
        {"n64/name_entry/confirm/quit",
         "__OTR__textures/title_static/gFileSelQuitButtonENGTex"},
    }};

std::uint64_t PackShaderInput(std::uint32_t value, std::uint32_t cycle,
                              std::uint32_t component,
                              std::uint32_t term) noexcept {
    return static_cast<std::uint64_t>(value)
           << (cycle * 32U + component * 16U + term * 4U);
}

float ClipX(float x, float canvasWidth) noexcept {
    return (x / canvasWidth) * 2.0F - 1.0F;
}

float ClipY(float y, float canvasHeight, bool invertY) noexcept {
    const float clip = 1.0F - (y / canvasHeight) * 2.0F;
    return invertY ? -clip : clip;
}

Oot3d::Renderer::UiOverlayVertex MakeVertex(
                  float x, float y, float u, float v, const UiColor& color,
                  float canvasWidth, float canvasHeight, bool invertY) {
    return {
        ClipX(x, canvasWidth),
        ClipY(y, canvasHeight, invertY),
        u,
        v,
        color.red,
        color.green,
        color.blue,
        color.alpha,
    };
}

void WriteQuad(std::span<Oot3d::Renderer::UiOverlayVertex, 6> vertices,
               const UiPrimitive& primitive, float canvasWidth,
               float canvasHeight, bool invertY) {
    const float left = primitive.destination.x;
    const float top = primitive.destination.y;
    const float right = left + primitive.destination.width;
    const float bottom = top + primitive.destination.height;
    const float u0 = primitive.uv.x;
    const float v0 = primitive.uv.y;
    const float u1 = u0 + primitive.uv.width;
    const float v1 = v0 + primitive.uv.height;
    // Texture coordinates of the top-left, bottom-left, bottom-right and
    // top-right corners.
    struct Uv { float u, v; };
    const std::array<Uv, 4> corners =
        primitive.uv_quarter_turn
            ? std::array<Uv, 4>{{{u0, v1}, {u1, v1}, {u1, v0}, {u0, v0}}}
            : std::array<Uv, 4>{{{u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}}};
    const auto vertex = [&](float x, float y, const Uv& uv) {
        return MakeVertex(x, y, uv.u, uv.v, primitive.color, canvasWidth,
                          canvasHeight, invertY);
    };
    vertices[0] = vertex(left, top, corners[0]);
    vertices[1] = vertex(left, bottom, corners[1]);
    vertices[2] = vertex(right, bottom, corners[2]);
    vertices[3] = vertices[0];
    vertices[4] = vertices[2];
    vertices[5] = vertex(right, top, corners[3]);
}

void AssignUiTextureCacheKey(std::string& key, const UiTextureIdentity& identity) {
    key.assign(identity.semantic_name);
    if (identity.guest_resource_address != 0U ||
        identity.guest_surface_address != 0U) {
        std::array<char, 32> suffix{};
        std::snprintf(suffix.data(), suffix.size(), "@%08X:%08X",
                      identity.guest_resource_address,
                      identity.guest_surface_address);
        key.append(suffix.data());
    }
}

} // namespace

std::uint64_t N64UiSolidShaderId0() noexcept {
    constexpr std::uint32_t kShaderInput1 = 1U;
    return PackShaderInput(kShaderInput1, 0U, 0U, 3U) |
           PackShaderInput(kShaderInput1, 0U, 1U, 3U);
}

std::uint64_t N64UiTexturedShaderId0() noexcept {
    constexpr std::uint32_t kShaderZero = 0U;
    constexpr std::uint32_t kShaderInput1 = 1U;
    constexpr std::uint32_t kShaderTexel0 = 8U;
    return PackShaderInput(kShaderTexel0, 0U, 0U, 0U) |
           PackShaderInput(kShaderZero, 0U, 0U, 1U) |
           PackShaderInput(kShaderInput1, 0U, 0U, 2U) |
           PackShaderInput(kShaderZero, 0U, 0U, 3U) |
           PackShaderInput(kShaderTexel0, 0U, 1U, 0U) |
           PackShaderInput(kShaderZero, 0U, 1U, 1U) |
           PackShaderInput(kShaderInput1, 0U, 1U, 2U) |
           PackShaderInput(kShaderZero, 0U, 1U, 3U);
}

std::uint64_t N64UiShaderId1() noexcept {
    return 1U;
}

std::string_view ResolveN64UiTexturePath(
    std::string_view semanticName) noexcept {
    const auto found = std::find_if(
        kTexturePaths.begin(), kTexturePaths.end(),
        [semanticName](const auto& entry) { return entry.first == semanticName; });
    return found != kTexturePaths.end() ? found->second : std::string_view{};
}

std::string BuildUiTextureCacheKey(const UiTextureIdentity& identity) {
    std::string key;
    AssignUiTextureCacheKey(key, identity);
    return key;
}

N64UiFast3dRenderer::N64UiFast3dRenderer(
    Oot3d::Renderer::UiRenderBackend& renderingApi,
    const UiTextureProvider* textureProvider) noexcept
    : rendering_api_(renderingApi), texture_provider_(textureProvider) {}

N64UiFast3dRenderer::~N64UiFast3dRenderer() {
    Release();
}

void N64UiFast3dRenderer::Release() noexcept {
    for (const auto& [name, texture] : textures_) {
        (void)name;
        if (texture.renderer_id != 0U) {
            rendering_api_.DeleteUiTexture(texture.renderer_id);
        }
    }
    textures_.clear();
    failed_textures_.clear();
    prepared_keys_.clear();
    provisional_polled_.clear();
    drawable_keys_.clear();
    hold_polls_.clear();
    ahead_keys_.clear();
    ahead_polls_.clear();
    held_keys_.clear();
    staged_textures_.clear();
}

void N64UiFast3dRenderer::SetTextureProvider(
    const UiTextureProvider* textureProvider) noexcept {
    if (texture_provider_ == textureProvider) {
        return;
    }
    Release();
    texture_provider_ = textureProvider;
}

const N64UiFast3dRenderer::ResidentTexture*
N64UiFast3dRenderer::ResolveTexture(const UiTextureIdentity& identity,
                                    std::string* error, bool* held) {
    // The key in a kept string: a resident texture (every frame's case)
    // allocates nothing.
    AssignUiTextureCacheKey(key_scratch_, identity);
    const auto resident = textures_.find(key_scratch_);
    if (resident != textures_.end()) {
        ++stats_.texture_cache_hits;
        return &resident->second;
    }
    const std::string semanticKey = key_scratch_;
    if (failed_textures_.contains(semanticKey)) {
        return nullptr;
    }

    if (!staged_textures_.contains(semanticKey)) {
        if (held_keys_.contains(semanticKey)) {
            *held = true;
            return nullptr;
        }
        ++stats_.missing_texture_resources;
        if (error != nullptr) {
            *error = "UI texture was not prepared before rendering";
        }
        failed_textures_.insert(semanticKey);
        return nullptr;
    }
    return UploadStaged(semanticKey, error);
}

const N64UiFast3dRenderer::ResidentTexture*
N64UiFast3dRenderer::UploadStaged(const std::string& semanticKey,
                                  std::string* error) {
    const auto staged = staged_textures_.find(semanticKey);
    PreparedUiTexture prepared = std::move(staged->second);
    staged_textures_.erase(staged);
    if (prepared.status == PreparedUiTexture::Status::MissingProvider) {
        ++stats_.missing_texture_resources;
        if (error != nullptr) {
            *error = "UI texture provider is unavailable";
        }
        failed_textures_.insert(semanticKey);
        return nullptr;
    }
    const bool nativeTexture = prepared.native;
    if (nativeTexture) {
        ++stats_.native_texture_resolves;
    }
    if (prepared.status != PreparedUiTexture::Status::Resolved) {
        if (nativeTexture) {
            ++stats_.native_texture_failures;
        }
        ++stats_.unsupported_texture_resources;
        if (error != nullptr) {
            if (!prepared.error.empty()) {
                *error = std::move(prepared.error);
            } else if (error->empty()) {
                *error = "UI texture payload is invalid";
            }
        }
        failed_textures_.insert(semanticKey);
        return nullptr;
    }
    const UiTexturePixels& pixels = prepared.pixels;

    ResidentTexture uploaded;
    uploaded.renderer_id = rendering_api_.CreateUiTexture(
        pixels.Data(), pixels.width, pixels.height, error);
    if (uploaded.renderer_id == 0U) {
        ++stats_.unsupported_texture_resources;
        failed_textures_.insert(semanticKey);
        return nullptr;
    }
    uploaded.width = pixels.width;
    uploaded.height = pixels.height;
    uploaded.provisional = pixels.provisional;
    ++stats_.texture_uploads;
    return &textures_.emplace(semanticKey, uploaded).first->second;
}

namespace {

bool DrawsPrimitive(const UiPrimitive& primitive) {
    return primitive.visible && primitive.color.alpha > 0.0F &&
           primitive.destination.width > 0.0F &&
           primitive.destination.height > 0.0F;
}

} // namespace

void N64UiFast3dRenderer::Stage(PreparedUiTextures prepared) {
    for (auto& texture : prepared) {
        std::string key = texture.key;
        if (texture.held) {
            // Nothing to draw yet; a texture already resident for the key
            // (resolved at an earlier provider revision) keeps drawing.
            if (!textures_.contains(key)) {
                held_keys_.insert(std::move(key));
            }
            continue;
        }
        held_keys_.erase(key);
        // A payload prepared again (final pixels for a provisional one, or a
        // new provider revision) supersedes the texture uploaded before; the
        // backend frees it once no frame in flight reads it.
        if (const auto resident = textures_.find(key);
            resident != textures_.end()) {
            if (resident->second.renderer_id != 0U) {
                rendering_api_.DeleteUiTexture(resident->second.renderer_id);
            }
            textures_.erase(resident);
        }
        failed_textures_.erase(key);
        staged_textures_.insert_or_assign(std::move(key), std::move(texture));
    }
}

bool N64UiFast3dRenderer::RequestAhead(
    std::span<const UiTextureIdentity> identities) {
    if (texture_provider_ == nullptr) {
        return true;
    }
    const std::uint64_t revision = texture_provider_->Revision();
    if (revision != ahead_revision_) {
        ahead_revision_ = revision;
        ahead_keys_.clear();
    }
    // A key prepared at this revision was resolved already (its first sight).
    const bool preparedCurrent = prepared_revision_ == revision;
    bool requested = false;
    for (const UiTextureIdentity& identity : identities) {
        if (identity.semantic_name.empty()) {
            continue;
        }
        std::string key = BuildUiTextureCacheKey(identity);
        if (ahead_keys_.contains(key) ||
            (preparedCurrent && prepared_keys_.contains(key))) {
            continue;
        }
        if (requested) {
            return false;
        }
        texture_provider_->RequestAhead(identity);
        ++stats_.ahead_requests;
        ahead_keys_.insert(std::move(key));
        requested = true;
    }
    return true;
}

void N64UiFast3dRenderer::Upload(PreparedUiTextures prepared) {
    std::vector<std::string> keys;
    keys.reserve(prepared.size());
    for (const auto& texture : prepared) {
        if (!texture.held) keys.push_back(texture.key);
    }
    Stage(std::move(prepared));
    for (const auto& key : keys) {
        if (staged_textures_.contains(key)) (void)UploadStaged(key, nullptr);
    }
}

void N64UiFast3dRenderer::SyncPreparedRevision() {
    if (texture_provider_ == nullptr ||
        texture_provider_->Revision() == prepared_revision_) {
        return;
    }
    // Every key is resolved again; a key that has drawn keeps its texture
    // until then (drawable_keys_ stays).
    prepared_revision_ = texture_provider_->Revision();
    prepared_keys_.clear();
    provisional_polled_.clear();
    hold_polls_.clear();
    ahead_polls_.clear();
}

PreparedUiTextures N64UiFast3dRenderer::PrepareAhead(
    std::span<const UiTextureIdentity> identities, bool* complete) {
    PreparedUiTextures prepared;
    *complete = true;
    if (texture_provider_ == nullptr) {
        return prepared;
    }
    SyncPreparedRevision();
    ++ahead_calls_;
    bool resolvedOne = false;
    for (const UiTextureIdentity& identity : identities) {
        if (identity.semantic_name.empty()) {
            continue;
        }
        std::string key = BuildUiTextureCacheKey(identity);
        if (prepared_keys_.contains(key)) {
            continue;
        }
        auto poll = ahead_polls_.find(key);
        if (poll != ahead_polls_.end() && poll->second.polls >= kUiHoldPolls) {
            // Given up: left to its first draw.
            continue;
        }
        *complete = false;
        if (resolvedOne || (poll != ahead_polls_.end() &&
                            ahead_calls_ - poll->second.call < kUiProvisionalPollInterval)) {
            continue;
        }
        resolvedOne = true;
        PreparedUiTexture texture;
        auto& pixels = texture.pixels;
        const bool resolved =
            texture_provider_->Resolve(identity, pixels, nullptr) &&
            pixels.width != 0U && pixels.height != 0U &&
            pixels.Data().size() ==
                static_cast<std::size_t>(pixels.width) * pixels.height * 4U;
        if (!resolved || pixels.provisional) {
            if (poll == ahead_polls_.end()) {
                poll = ahead_polls_.emplace(std::move(key), AheadPoll{}).first;
            }
            poll->second.call = ahead_calls_;
            poll->second.polls = resolved ? poll->second.polls + 1U : kUiHoldPolls;
            continue;
        }
        if (poll != ahead_polls_.end()) {
            ahead_polls_.erase(poll);
        }
        prepared_keys_.insert(key);
        drawable_keys_.insert(key);
        texture.key = std::move(key);
        texture.native = identity.semantic_name.starts_with("oot3d/");
        texture.status = PreparedUiTexture::Status::Resolved;
        ++stats_.ahead_prepared;
        prepared.push_back(std::move(texture));
    }
    return prepared;
}

PreparedUiTextures N64UiFast3dRenderer::PrepareTextures(
    std::span<const UiPrimitive> primitives) {
    PreparedUiTextures prepared;
    SyncPreparedRevision();
    ++prepare_calls_;
    // Resolves of this call beyond first sights: each reads the game's
    // texture and identifies it in the pack (test.13: a pack change resolved
    // every HUD texture again at once, and polled the ones still decoding at
    // every call, 25-50 ms of the game thread per frame for ~10 frames).
    // First sights and held ones count but are never deferred. A count and a
    // time budget (test.14: a resolve that decoded cost 2-6 ms on a desktop
    // core, more on the console, and the TopScreen HUD prepares twice per frame).
    std::uint32_t budget = kUiResolvesPerPrepare;
    const auto start = std::chrono::steady_clock::now();
    const auto take = [&budget, start] {
        if (budget == 0U || std::chrono::steady_clock::now() - start >= kUiResolveTimeBudget) return false;
        --budget;
        return true;
    };
    std::unordered_set<std::string> seen;
    const UiTextureIdentity* previousIdentity = nullptr;
    for (const UiPrimitive& primitive : primitives) {
        if (!DrawsPrimitive(primitive) ||
            primitive.texture.semantic_name.empty()) {
            continue;
        }
        // Atlas quads (including outlined glyphs) commonly share an identity
        // consecutively. Do not format or look up its key again for each quad.
        const auto& identity = primitive.texture;
        if (previousIdentity != nullptr &&
            identity.guest_resource_address == previousIdentity->guest_resource_address &&
            identity.guest_surface_address == previousIdentity->guest_surface_address &&
            identity.semantic_name == previousIdentity->semantic_name) {
            continue;
        }
        previousIdentity = &identity;
        auto& key = prepare_key_scratch_;
        AssignUiTextureCacheKey(key, primitive.texture);
        const bool first = !prepared_keys_.contains(key);
        const auto hold = hold_polls_.find(key);
        const bool holding = hold != hold_polls_.end() && hold->second < kUiHoldPolls;
        const auto provisional = provisional_polled_.find(key);
        // Resident final payloads need no per-call deduplication. Leave the
        // temporary set empty in that steady-state path, and keep its keys
        // only for textures eligible to resolve (including deferred ones).
        if (!first && !holding &&
            (provisional == provisional_polled_.end() ||
             prepare_calls_ - provisional->second < kUiProvisionalPollInterval)) {
            continue;
        }
        if (!seen.insert(key).second) {
            continue;
        }
        const bool drawable = drawable_keys_.contains(key);
        if (first && drawable) {
            // A new revision of a texture that draws: it keeps drawing until
            // a later call has budget for it.
            if (!take()) {
                ++stats_.deferred_resolves;
                continue;
            }
        } else if (first || holding) {
            // Not drawn otherwise.
            (void)take();
        } else if (!take()) {
            // This provisional poll is eligible, but a later call has budget.
            continue;
        }
        prepared_keys_.insert(key);
        PreparedUiTexture texture;
        texture.key = key;
        texture.native = primitive.texture.semantic_name.starts_with("oot3d/");
        if (texture_provider_ == nullptr) {
            texture.status = PreparedUiTexture::Status::MissingProvider;
        } else {
            auto& pixels = texture.pixels;
            const bool resolved =
                texture_provider_->Resolve(primitive.texture, pixels,
                                           &texture.error) &&
                pixels.width != 0U && pixels.height != 0U &&
                pixels.Data().size() ==
                    static_cast<std::size_t>(pixels.width) * pixels.height * 4U;
            texture.status = resolved ? PreparedUiTexture::Status::Resolved
                                      : PreparedUiTexture::Status::Invalid;
            if (resolved && pixels.provisional) {
                provisional_polled_.insert_or_assign(texture.key, prepare_calls_);
                if (pixels.native_stand_in && drawable) {
                    // Only the game's own pixels while the replacement
                    // decodes: what draws (the replacement of an earlier
                    // revision, or those pixels) keeps drawing.
                    continue;
                }
                if (first && pixels.native_stand_in) {
                    // First sight of a texture whose replacement is decoding:
                    // held rather than drawn with the old art.
                    hold_polls_.insert_or_assign(texture.key, 1U);
                    texture.held = true;
                    pixels = {};
                } else if (holding) {
                    if (++hold->second < kUiHoldPolls) {
                        continue;
                    }
                    // The hold ran out: the game's own pixels from now on.
                    ++stats_.holds_expired;
                } else if (!first) {
                    // The provisional pixels handed earlier are still current.
                    continue;
                }
            } else {
                provisional_polled_.erase(texture.key);
                hold_polls_.erase(texture.key);
            }
            if (resolved && !texture.held) {
                drawable_keys_.insert(texture.key);
            }
        }
        prepared.push_back(std::move(texture));
    }
    return prepared;
}

bool N64UiFast3dRenderer::Render(std::span<const UiPrimitive> primitives,
                                std::uint32_t framebufferWidth,
                                std::uint32_t framebufferHeight,
                                N64UiCanvasMode canvasMode,
                                std::string* error) {
    return Render(primitives, framebufferWidth, framebufferHeight, canvasMode,
                  PrepareTextures(primitives), error);
}

bool N64UiFast3dRenderer::Render(std::span<const UiPrimitive> primitives,
                                std::uint32_t framebufferWidth,
                                std::uint32_t framebufferHeight,
                                N64UiCanvasMode canvasMode,
                                PreparedUiTextures prepared,
                                std::string* error) {
    Fast::GlPerf::Scope perfStage(Fast::GlPerf::Stage::Ui);
    Stage(std::move(prepared));
    ++stats_.frames;
    stats_.primitives_received += primitives.size();
    if (primitives.empty()) {
        return true;
    }
    ++stats_.frames_with_primitives;

    auto& ordered = ordered_scratch_;
    ordered.clear();
    ordered.reserve(primitives.size());
    for (const UiPrimitive& primitive : primitives) {
        ordered.push_back(&primitive);
    }
    // Stable by layer. An insertion sort: a frame has a few dozen
    // primitives, mostly in order already, and std::stable_sort takes a
    // temporary buffer from the heap on every call.
    for (std::size_t index = 1; index < ordered.size(); ++index) {
        const UiPrimitive* primitive = ordered[index];
        std::size_t position = index;
        while (position > 0 && primitive->layer < ordered[position - 1]->layer) {
            ordered[position] = ordered[position - 1];
            --position;
        }
        ordered[position] = primitive;
    }

    const std::uint32_t width = std::max<std::uint32_t>(1U, framebufferWidth);
    const std::uint32_t height =
        std::max<std::uint32_t>(1U, framebufferHeight);
    const float canvasWidth =
        canvasMode == N64UiCanvasMode::NativeTopScreen400x240
            ? kNativeTopScreenCanvasWidth
            : kWidescreenCanvasWidth;
    // Widescreen16x9FullHeight: the 16:9 canvas's width over the whole
    // framebuffer, as many rows as its shape gives.
    const float canvasHeight =
        canvasMode == N64UiCanvasMode::Widescreen16x9FullHeight
            ? canvasWidth * static_cast<float>(height) / static_cast<float>(width)
            : kCanvasHeight;
    const auto viewport = Oot3d::Renderer::FitUiPresentationViewport(
        width, height, canvasWidth, canvasHeight);
    if (!rendering_api_.PrepareUiOverlay(
            {viewport.X + viewport_origin_x_, viewport.Y, viewport.Width, viewport.Height},
            error)) {
        return false;
    }
    const bool invertY = rendering_api_.IsUiFramebufferYInverted();
    // The backend's raster state depends only on texture/solid, not layer:
    // keep the stable painter order above, even across layer boundaries.
    // Write directly into bounded scratch, without a temporary quad/copy.
    constexpr std::size_t kBatchQuads = 16U;
    std::array<Oot3d::Renderer::UiOverlayVertex, kBatchQuads * 6U> vertices;
    std::size_t vertexCount = 0U;
    std::uint32_t batchTextureId = 0U;
    const UiTextureIdentity* batchIdentity = nullptr;
    std::uint64_t batchRevision = 0U;
    const auto flush = [&] {
        if (vertexCount == 0U) return true;
        ++stats_.draw_calls;
        if (!rendering_api_.DrawUiTriangles(
                std::span(vertices.data(), vertexCount), batchTextureId, error)) {
            return false;
        }
        const std::size_t quads = vertexCount / 6U;
        stats_.primitives_drawn += quads;
        stats_.triangles += quads * 2U;
        if (batchIdentity != nullptr) {
            stats_.textured_draws += quads;
        } else {
            stats_.solid_draws += quads;
        }
        vertexCount = 0U;
        return true;
    };

    bool success = true;
    for (const UiPrimitive* primitive : ordered) {
        if (!DrawsPrimitive(*primitive)) {
            continue;
        }
        const bool textured = !primitive->texture.semantic_name.empty();
        std::uint32_t textureId = 0U;
        bool provisional = false;
        const std::uint64_t revision =
            textured && texture_provider_ != nullptr ? texture_provider_->Revision() : 0U;
        // A lookup of another identity/revision may upload or invalidate a
        // resident texture. Submit the old ID before entering that lookup.
        const bool sameIdentity =
            textured && batchIdentity != nullptr &&
            primitive->texture.semantic_name == batchIdentity->semantic_name &&
            primitive->texture.guest_resource_address == batchIdentity->guest_resource_address &&
            primitive->texture.guest_surface_address == batchIdentity->guest_surface_address;
        if (vertexCount != 0U &&
            ((textured != (batchIdentity != nullptr)) ||
             (textured && (!sameIdentity || revision != batchRevision)))) {
            if (!flush()) return false;
        }
        if (textured) {
            bool held = false;
            const ResidentTexture* texture = ResolveTexture(
                primitive->texture, error, &held);
            if (held) {
                ++stats_.held_draws;
                if (!flush()) return false;
                continue;
            }
            if (texture == nullptr) {
                if (!flush()) return false;
                success = false;
                continue;
            }
            textureId = texture->renderer_id;
            provisional = texture->provisional;
        }
        if (vertexCount != 0U && textureId != batchTextureId && !flush()) {
            return false;
        }
        batchTextureId = textureId;
        batchIdentity = textured ? &primitive->texture : nullptr;
        batchRevision = revision;
        WriteQuad(std::span<Oot3d::Renderer::UiOverlayVertex, 6>(
                      vertices.data() + vertexCount, 6U),
                  *primitive, canvasWidth, canvasHeight, invertY);
        vertexCount += 6U;
        // Provisional pixels must never remain queued through a later
        // resolve that could replace them with their final payload.
        if ((provisional || vertexCount == vertices.size()) && !flush()) {
            return false;
        }
    }
    if (!flush()) return false;
    return success;
}

const N64UiRendererStats& N64UiFast3dRenderer::Stats() const noexcept {
    return stats_;
}

} // namespace oot3d::ui
