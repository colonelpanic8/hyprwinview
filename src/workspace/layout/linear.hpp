#pragma once

#include "../types.hpp"
#include "layout_base.hpp"
#include "linear_metrics.hpp"

class HTLayoutLinear final : public HTLayoutBase {
  private:
    PHLANIMVAR<float> scroll_offset;
    PHLANIMVAR<float> view_offset;
    PHLANIMVAR<float> blur_strength;
    PHLANIMVAR<float> dim_opacity;
    HTLinearMetrics   metrics;
    CBox              strip_box(PHLMONITOR monitor, float progress) const;

  public:
    HTLayoutLinear(VIEWID view_id);

    std::string layout_name() override;

    CBox        calculate_ws_box(int x, int y, HTViewStage stage) override;

    void        close_open_lerp(float perc) override;
    void        on_show(CallbackFun on_complete) override;
    void        on_hide(CallbackFun on_complete) override;
    void        on_move(WORKSPACEID old_id, WORKSPACEID new_id, CallbackFun on_complete) override;

    bool        on_mouse_axis(double delta) override;

    bool        should_manage_mouse() override;
    float       drag_window_scale() override;
    void        init_position() override;
    void        build_overview_layout(HTViewStage stage) override;
    void        render(Render::CRenderContext& ctx) override;
};
