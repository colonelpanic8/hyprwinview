#include "pass_element.hpp"

HTPassElement::HTPassElement(bool scaled, CBox clip, float alpha) :
    scaled(scaled), clip(clip), alpha(alpha) {}

std::vector<UP<IPassElement>> HTPassElement::draw(Render::CRenderContext& ctx) {
    scaled_context = scaled ? &ctx : nullptr;
    scaled_clip    = clip;
    scaled_alpha   = alpha;
    return {};
}

bool HTPassElement::needsLiveBlur(Render::CRenderContext&) {
    return false;
}

bool HTPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
    return false;
}

bool HTPassElement::disableSimplification(Render::CRenderContext&) {
    return true;
}
