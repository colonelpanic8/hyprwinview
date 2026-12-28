#pragma once

#include <hyprland/src/render/pass/PassElement.hpp>

class HTPassElement final : public IPassElement {
  public:
    explicit HTPassElement(bool scaled = false, CBox clip = {}, float alpha = 1.F);
    // Hooks run when Hyprland replays the pass, after the overview has finished queuing it.
    static inline const Render::CRenderContext* scaled_context = nullptr;
    static inline CBox                          scaled_clip{};
    static inline float                         scaled_alpha = 1.F;
    virtual ~HTPassElement()                                 = default;

    virtual std::vector<UP<IPassElement>> draw(Render::CRenderContext& ctx) override;
    virtual bool                          needsLiveBlur(Render::CRenderContext& ctx) override;
    virtual bool                          needsPrecomputeBlur(Render::CRenderContext& ctx) override;

    bool                                  undiscardable(Render::CRenderContext&) override {
        return true;
    }
    virtual bool             disableSimplification(Render::CRenderContext& ctx) override;
    virtual ePassElementType type() override {
        return EK_CUSTOM;
    }

    virtual const char* passName() override {
        return "COverviewRenderContextPassElement";
    }

  private:
    bool  scaled;
    CBox  clip;
    float alpha;
};
