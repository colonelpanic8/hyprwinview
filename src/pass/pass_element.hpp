#pragma once

#include <hyprland/src/render/pass/PassElement.hpp>

class HTPassElement: public IPassElement {
  public:
    explicit HTPassElement(bool scaled = false, CBox clip = {});
    // Hooks run when Hyprland replays the pass, after the overview has finished queuing it.
    static inline const Render::CRenderContext* scaled_context = nullptr;
    static inline CBox scaled_clip {};
    virtual ~HTPassElement() = default;

    virtual std::vector<UP<IPassElement>> draw(Render::CRenderContext& ctx) override;
    virtual bool needsLiveBlur(Render::CRenderContext& ctx) override;
    virtual bool needsPrecomputeBlur(Render::CRenderContext& ctx) override;

    bool undiscardable(Render::CRenderContext&) override {
        return true;
    }
    virtual bool disableSimplification(Render::CRenderContext& ctx) override;
    virtual ePassElementType type() override {
        return EK_CUSTOM;
    }

    virtual const char* passName() override {
        return scaled ? "HTBeginScaledRender" : "HTEndScaledRender";
    }

  private:
    bool scaled;
    CBox clip;
};
