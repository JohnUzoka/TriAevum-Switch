#include "fast/oot3d/graphics_capabilities.h"

#include "fast/oot3d/ui_i18n.h"

namespace Fast::Oot3d {
using Fast::Oot3d::UiI18n::Tr;

void GraphicsCapabilities::Set(GraphicsCapability capability, bool available,
                               std::string reason) {
    mStates[capability] = { available, std::move(reason) };
}

bool GraphicsCapabilities::Has(GraphicsCapability capability) const {
    return Get(capability).Available;
}

const GraphicsCapabilityState&
GraphicsCapabilities::Get(GraphicsCapability capability) const {
    const auto found = mStates.find(capability);
    if (found != mStates.end()) return found->second;
    // Built on first use, after the UI language is loaded at start-up.
    static const GraphicsCapabilityState unavailable{ false, Tr("capability not reported") };
    return unavailable;
}

} // namespace Fast::Oot3d
