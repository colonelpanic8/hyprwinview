#include "pass_element.hpp"

HTPassElement::HTPassElement(bool scaled, CBox clip) : scaled(scaled), clip(clip) {}

std::vector<UP<IPassElement>> HTPassElement::draw(Render::CRenderContext& ctx) {
    scaled_context = scaled ? &ctx : nullptr;
    scaled_clip = clip;
    return {};
}

bool HTPassElement::needsLiveBlur(Render::CRenderContext& ctx) {
    return false;
}

bool HTPassElement::needsPrecomputeBlur(Render::CRenderContext& ctx) {
    return false;
}

bool HTPassElement::disableSimplification(Render::CRenderContext& ctx) {
    return true;
}
