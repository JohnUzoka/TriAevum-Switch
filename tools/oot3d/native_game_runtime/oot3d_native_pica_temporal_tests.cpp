#include "oot3d_native_pica_composition.h"
#include "oot3d_native_pica_visual_frame.h"
#include "oot3d_native_a32_memory.h"
#include "oot3d_typed_gameplay_bridge.h"
#include "recomp/a32_runtime.h"
#include "fast/renderer3ds/pica_surface_lighting.h"
#include <cmath>
#include <cstring>
#include <array>
#include <iostream>
#include <stdexcept>

using namespace Oot3dNativeGame;
static void Require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
static void TestDiscreteNativeLightSelectors() {
    using namespace Fast::Renderer3ds;
    // The actual CMB contract and a relocated recovered layout: no slot
    // numbers or comparison-reference lanes may be inferred by the sampler.
    for (const uint8_t first : {uint8_t{80}, uint8_t{50}}) {
        auto program = std::make_shared<Oot3dPicaTemporalVertexProgram>();
        auto& surface = program->Hooks.Surface;
        surface.ViewNormalTemporary = 14;
        surface.LightingBooleanUniform = 9;
        surface.DiffuseUniform = 8;
        surface.AmbientUniform = 9;
        surface.TintBooleanUniform = 5;
        surface.TintInputRegister = 2;
        surface.TintScale = {90, 2};
        surface.LightEnabledValue = first == 80 ? PicaVertexUniformComponent{93, 1}
                                               : PicaVertexUniformComponent{70, 2};
        surface.LightDirectionUniforms = {first, uint8_t(first + 3), uint8_t(first + 6)};
        Require(surface.Available(), "native lighting contract unavailable");
        for (const auto masks : {std::array<uint32_t, 2>{1, 3}, {3, 1}, {1, 2}, {1, 1}})
        for (const int inactivePayload : {0, 1, 2}) {
            Oot3dPicaVulkanDrawPlan before;
            before.VertexShader.StateKey = 17;
            before.VertexShader.TemporalProgram = program;
            auto& uniforms = before.VertexShader.Uniforms;
            uniforms.BooleanMask = 1U << surface.LightingBooleanUniform;
            uniforms.Floats[8] = uniforms.Floats[9] = {1, 1, 1, 1};
            uniforms.Floats[93] = {0, 1, 2, 3};
            const auto reference = surface.LightEnabledValue;
            uniforms.Floats[reference.Uniform][reference.Component] = 1;
            for (size_t slot = 0; slot < 3; ++slot) {
                const auto direction = surface.LightDirectionUniforms[slot];
                uniforms.Floats[direction] = {0, -1, 0, masks[0] & (1U << slot) ? 1.0F : 0.0F};
                uniforms.Floats[direction + 1] = {.2F, .2F, .2F, .2F};
                uniforms.Floats[direction + 2] = {.4F, .4F, .4F, .4F};
            }
            auto after = before;
            // Last case changes the comparison reference itself while the
            // sole source remains enabled. Keeping only .w still loses it.
            const float enabledAfter = masks[0] == masks[1] ? 2.0F : 1.0F;
            after.VertexShader.Uniforms.Floats[reference.Uniform][reference.Component] = enabledAfter;
            for (size_t slot = 0; slot < 3; ++slot) {
                const auto direction = surface.LightDirectionUniforms[slot];
                after.VertexShader.Uniforms.Floats[direction] = {
                    .5F, -.5F, 0, masks[1] & (1U << slot) ? enabledAfter : 0.0F};
                after.VertexShader.Uniforms.Floats[direction + 1][3] = .6F;
            }
            for (auto* plan : {&before, &after}) {
                const uint32_t mask = masks[plan == &before ? 0 : 1];
                for (size_t slot = 0; slot < 3; ++slot) {
                    if ((mask & (1U << slot)) || inactivePayload == 0) continue;
                    const auto direction = surface.LightDirectionUniforms[slot];
                    plan->VertexShader.Uniforms.Floats[direction] = inactivePayload == 1
                        ? std::array<float, 4>{0, 0, 0, 0} : std::array<float, 4>{-11, 23, -37, 0};
                    plan->VertexShader.Uniforms.Floats[direction + 1] =
                        plan->VertexShader.Uniforms.Floats[direction + 2] = inactivePayload == 1
                            ? std::array<float, 4>{} : std::array<float, 4>{.9F, .7F, .6F, .8F};
                }
            }
            // Off->on, on->off, roster swap: both native endpoints remain
            // lit. In the old roster midpoint both equality flags were .5;
            // no source/ambient was admitted, hence a black native response.
            const auto check = [&](const Oot3dPicaVertexUniformState& sampled, float alpha) {
                const auto native = ReadPicaNativeSurfaceLighting(program->Hooks, sampled.BooleanMask,
                    {reinterpret_cast<const uint8_t*>(sampled.Floats.data()), sizeof(sampled.Floats)});
                const uint32_t expectedMask = masks[alpha == 0 ? 0 : 1];
                Require(native.has_value() && native->DirectSlotMask == expectedMask,
                        "interpolated equality selector lost or duplicated native light");
                uint32_t active = 0;
                for (size_t slot = 0; slot < 3; ++slot) active += (expectedMask >> slot) & 1U;
                for (size_t channel = 0; channel < 3; ++channel)
                    Require(std::abs(native->ResolvedAmbient[channel] - .4F * active) < 1e-6F,
                            "native light handoff flashed black ambient");
                Require(native->ResolvedAmbient[3] == 0.0F, "native ambient padding became a color channel");
                for (size_t row = 0; row < sampled.Floats.size(); ++row) {
                    for (size_t component = 0; component < 4; ++component) {
                        const bool selector = (component == 3 && (row == surface.LightDirectionUniforms[0] ||
                            row == surface.LightDirectionUniforms[1] || row == surface.LightDirectionUniforms[2])) ||
                            (row == reference.Uniform && component == reference.Component);
                        bool heldPayload = false;
                        for (size_t slot = 0; slot < 3; ++slot) {
                            const size_t direction = surface.LightDirectionUniforms[slot];
                            if (row >= direction && row - direction < 3 && !(masks[0] & masks[1] & (1U << slot)))
                                heldPayload = alpha > 0 && alpha < 1;
                        }
                        const float a = before.VertexShader.Uniforms.Floats[row][component];
                        const float b = after.VertexShader.Uniforms.Floats[row][component];
                        const float expected = selector || heldPayload ? (alpha == 0 ? a : b)
                            : row < 89 || row == 90 || row == 91 ? a + (b - a) * alpha : b;
                        Require(std::abs(sampled.Floats[row][component] - expected) < 1e-6F,
                                "selector policy changed unrelated continuous components");
                    }
                }
                if (alpha == 0 || alpha == 1) {
                    const auto& endpoint = (alpha == 0 ? before : after).VertexShader.Uniforms.Floats;
                    Require(std::memcmp(sampled.Floats.data(), endpoint.data(), sizeof(endpoint)) == 0,
                            "native selector endpoint changed bits");
                }
            };
            for (const float alpha : {0.0F, 1.0F / 3, .5F, 2.0F / 3, 1.0F}) {
                Oot3dPicaVulkanDrawPlan draw;
                Require(InterpolateOot3dPicaVisualDraw(before, after, alpha, draw), "native light draw sample failed");
                check(draw.VertexShader.Uniforms, alpha);
                Oot3dPicaVisualFrame previous, current;
                previous.Sequence = 1; current.Sequence = 2;
                previous.Draws = {before}; current.Draws = {after};
                Oot3dPicaVisualFrameSample full;
                Require(SampleOot3dPicaVisualFrame(previous, current, alpha, full) && full.MatchedDraws == 1,
                        "native light full-frame sample failed");
                check(full.Draws[0].VertexShader.Uniforms, alpha);
                Oot3dPicaPreparedVisualTransition transition;
                Oot3dPicaVisualFrameViewSample view;
                Require(transition.Prepare(previous, current) && transition.Sample(previous, current, alpha, view),
                        "native light prepared sample failed");
                check(view.Draws[0].VertexUniforms ? *view.Draws[0].VertexUniforms
                    : view.Draws[0].BasePlan->VertexShader.Uniforms, alpha);
            }
            // Missing, unavailable or mismatched recovered contracts must
            // retain legacy scalar sampling, rather than guess .w semantics.
            for (int admission = 0; admission < 3; ++admission) {
                auto unknownBefore = before, unknownAfter = after;
                if (admission == 0) unknownBefore.VertexShader.TemporalProgram.reset();
                else {
                    auto other = std::make_shared<Oot3dPicaTemporalVertexProgram>(*program);
                    if (admission == 1) other->Hooks.Surface = {};
                    else other->Hooks.Surface.LightDirectionUniforms[0]++;
                    unknownBefore.VertexShader.TemporalProgram = std::move(other);
                }
                Oot3dPicaVulkanDrawPlan unknown;
                Require(InterpolateOot3dPicaVisualDraw(unknownBefore, unknownAfter, .5F, unknown),
                        "metadata admission changed draw compatibility");
                const auto direction = surface.LightDirectionUniforms[0];
                const float a = before.VertexShader.Uniforms.Floats[direction][3];
                const float b = after.VertexShader.Uniforms.Floats[direction][3];
                Require(unknown.VertexShader.Uniforms.Floats[direction][3] == a + (b - a) * .5F,
                        "native selector policy changed an unproven producer");
            }
        }
    }
}

int main() {
    TestDiscreteNativeLightSelectors();
    NativeA32Memory memory;
    std::string error;
    Require(memory.MapRegion({"cursor",0x0054C000U,0x1000U,true,false,{}}, &error), "map cursor");
    Require(memory.MapRegion({"models",0x10000000U,0x1000U,true,false,{}}, &error), "map models");
    Require(memory.Write32(0x10000010U,16) && memory.Write16(0x10000100U,7), "seed model/actor");
    Oot3dNativePicaCompositionTracker tracker;
    oot3d::recomp::a32::GuestState state{};
    const auto capture = [&](uint32_t renderer, uint32_t destination, uint32_t pass = 0) {
        state.r[1] = 0x10000100U;
        tracker.ObserveBlockEntry(kOot3dActorDrawEntry,state,memory);
        state.r[0] = renderer; state.r[1] = pass;
        state.r[14] = pass == 0 ? 0x002FADDCU : 0x002FADF4U;
        tracker.ObserveBlockEntry(kOot3dCmbRendererSubmitDrawHandleEntry,state,memory);
        Require(memory.Write32(0x0054CC4CU,destination), "cursor write");
        state.r[0] = 0x10000000U;
        tracker.ObserveBlockEntry(kOot3dMeshCommandPacketSubmitEntry,state,memory);
        tracker.ObserveBlockEntry(state.r[14],state,memory);
        tracker.ObserveBlockEntry(kOot3dActorDrawCallbackReturn,state,memory);
        std::vector<Oot3dPicaCommandListCompositionSpan> spans;
        Require(tracker.TakeCommandListCompositionSpans(destination,16,spans,&error) && spans.size()==1,
                "missing native evidence span");
        Oot3dNativePicaFrontend frontend;
        frontend.SetCommandListCompositionDomain(Oot3dPicaCompositionDomain::Scene);
        Require(frontend.SetNextCommandListCompositionSpans(destination,16,spans,&error), "span publication");
        Oot3dGspCommandPacket command{}; command.Control=1;
        command.Parameters[0]=destination; command.Parameters[1]=16;
        const std::array<uint32_t,4> words{1,0x000F022E,1,0x000F022E};
        Require(frontend.SubmitGspCommand(command,words,&error), "frontend draw");
        const auto draws=frontend.PendingDrawPackets();
        Require(draws.size()==2, "packet draw count");
        const auto first=draws[0].Composition.TemporalIdentity;
        const auto second=draws[1].Composition.TemporalIdentity;
        Require(first.Available() && first.Owner==((uint64_t{7}<<32U)|0x10000100U) &&
                first.Instance==renderer && first.Part==0x10000000U, "native instance address evidence");
        Require(second.Slot==first.Slot+8 && draws[0].Composition.TemporalPacketBeginAddress==0,
                "source-relative draw slot / transient cursor");
        return first;
    };
    const auto first=capture(0x10000200U,0x14001000U);
    Require(capture(0x10000200U,0x14002000U)==first, "destination ping-pong changed identity");
    Require(capture(0x10000300U,0x14003000U)!=first, "shared mesh merged model instances");
    Require(capture(0x10000200U,0x14004000U,1)!=first, "native passes merged");
    state.r[0]=0x10000900U;
    tracker.ObserveBlockEntry(0x002D644CU,state,memory);
    Require(capture(0x10000200U,0x14004800U)==first, "unrelated actor destroy changed surviving identity");
    state.r[0]=0x10000100U;
    tracker.ObserveBlockEntry(0x002D644CU,state,memory);
    Require(capture(0x10000200U,0x14005000U).Lifetime!=first.Lifetime, "destroy/recycle retained lifetime");
    tracker.Reset();
    Require(capture(0x10000200U,0x14006000U).Lifetime!=first.Lifetime, "tracker reset retained lifetime");

    // Known instance correspondence also governs interpolation before renderer
    // history sees a sample. Same geometry and program, changing model uniforms.
    Oot3dPicaVisualFrame previous, current;
    previous.Sequence=1; current.Sequence=2;
    Oot3dPicaVulkanDrawPlan a,b;
    a.Composition.TemporalIdentity=first;
    b=a; b.Composition.TemporalIdentity.Instance++;
    a.VertexShader.Uniforms.Floats[10][0]=10;
    b.VertexShader.Uniforms.Floats[10][0]=100;
    previous.Draws={a,b};
    a.VertexShader.Uniforms.Floats[10][0]=20;
    b.VertexShader.Uniforms.Floats[10][0]=120;
    current.Draws={b,a};
    Oot3dPicaVisualFrameSample sampled;
    Require(SampleOot3dPicaVisualFrame(previous,current,.5F,sampled), "sample");
    Require(sampled.MatchedDraws==2 && sampled.Draws[0].VertexShader.Uniforms.Floats[10][0]==110 &&
            sampled.Draws[1].VertexShader.Uniforms.Floats[10][0]==15, "reordered instances blended across owners");
    Require(sampled.Draws[0].Composition.TemporalIdentity==b.Composition.TemporalIdentity, "sample lost ID");
    current.Draws={b};
    Require(SampleOot3dPicaVisualFrame(previous,current,.5F,sampled) && sampled.MatchedDraws==1 &&
            sampled.Draws[0].VertexShader.Uniforms.Floats[10][0]==110, "culling changed correspondence");
    current.Draws={b,b};
    Require(SampleOot3dPicaVisualFrame(previous,current,.5F,sampled) && sampled.MatchedDraws==0,
            "ambiguous instance fell through to ordinal interpolation");
    current.Draws={b}; previous.Draws={b,b};
    Require(SampleOot3dPicaVisualFrame(previous,current,.5F,sampled) && sampled.MatchedDraws==0,
            "ambiguous prior instance fell through to ordinal interpolation");
    previous.Draws={a}; current.Draws={a};
    current.Draws[0].Composition.TemporalIdentity.Lifetime++;
    Require(SampleOot3dPicaVisualFrame(previous,current,.5F,sampled) && sampled.MatchedDraws==0,
            "recycled lifetime was interpolated");
    std::cout << "native temporal evidence, packet slots, lifetime and visual correspondence passed\n";
}
