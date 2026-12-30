#ifndef HYPRWINVIEW_OVERVIEW_HPP
#define HYPRWINVIEW_OVERVIEW_HPP

#define WLR_USE_UNSTABLE

#include "overview/animation.hpp"
#include "overview/command.hpp"
#include "overview/keys.hpp"
#include "overview/scroll.hpp"

#include <chrono>
#include <cstdint>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <xkbcommon/xkbcommon.h>

class CEventLoopTimer;
class IKeyboardEventHandler;
namespace Render {
    class CRenderContext;
}

class CWindowOverview {
  public:
    explicit CWindowOverview(const PHLMONITOR& monitor, SWindowOverviewOptions options = {});
    ~CWindowOverview();

    bool          shouldFinishClose(std::chrono::steady_clock::time_point now) const;
    static void   finishClose();
    void          render(Render::CRenderContext& ctx, std::chrono::steady_clock::time_point now);
    void          drawBackground(Render::CRenderContext& ctx);
    void          drawForeground(Render::CRenderContext& ctx);
    void          damage();
    void          close(bool focusSelection = false, bool bringSelection = false,
                        bool replaceInitialSelection = false);
    void          selectHoveredWindow();
    void          selectAt(const Vector2D& globalPos);
    void          toggleFilterMode();
    bool          isAnimating() const;
    bool          backgroundBlurEnabled() const;
    bool          occludesScene() const;
    bool          isClosing() const;

    PHLMONITORREF pMonitor;

  private:
    struct SWindowPreview {
        PHLWINDOW   window;
        CBox        tileLogical;
        CBox        filterStartLogical;
        std::string searchableText;
    };

    struct SFramePreview {
        PHLWINDOW window;
        CBox      tilePx;
        double    visible      = 1.0;
        double    windowAlpha  = 1.0;
        bool      selected     = false;
        double    labelWidthPx = 0.0;
    };

    void                collectWindows();
    void                refreshWindowTitles();
    void                applyWindowOrdering(std::vector<SWindowPreview>& windowPreviews);
    void                rebuildVisiblePreviews(bool animate, bool snapMouseToSelection = true);
    void                updateWorkspaceGrid();
    void                updateLayout();
    int                 hoveredIndex() const;
    void                focusWindow(const PHLWINDOW& window, bool bring, bool replaceInitial);
    void                moveSelection(int dx, int dy);
    void                stepSelection(int delta);
    void                runSelected(bool bring, bool replaceInitial = false);
    void                runDefaultSelected();
    bool                handleKeyPress(const IKeyboard::SKeyEvent& event);
    void                handleKeyRelease(std::uint32_t keycode);
    void                captureClientKeys();
    bool                deleteFilterCharacter();
    bool                runRepeatableAction(Winview::EKeyAction action);
    void                startKeyRepeat(const IKeyboard& keyboard, std::uint32_t keycode,
                                       Winview::EKeyAction action);
    void                stopKeyRepeat();
    void                setFilterQuery(std::string query, bool animate = true);
    double              animationVisibleAmount() const;
    double              tileAnimationVisibleAmount(size_t index) const;
    double              tileAnimationDelayMs(size_t index) const;
    double              maxTileAnimationDelayMs() const;
    std::pair<int, int> visualCellForPreviewIndex(int index) const;
    int                 previewIndexForVisualCell(int row, int col) const;
    int                 workspacePanelIndexForWorkspace(const PHLWORKSPACE& workspace) const;
    SWorkspaceZoomFrame prepareWorkspaceZoomFrame() const;
    CBox                workspacePanelBoxForPreview(const SWindowPreview&      preview,
                                                    const SWorkspaceZoomFrame& frame) const;
    CBox   animatedTileLogicalBox(size_t index, const SWorkspaceZoomFrame& zoomFrame) const;
    double animatedTileTextureAlpha(size_t index, double progress) const;
    CBox   filterTransitionTileLogicalBox(const SWindowPreview& preview) const;
    double filterTransitionVisibleAmount() const;
    bool   animationComplete(std::chrono::steady_clock::time_point now) const;

    std::optional<Winview::SKeyBindings>  keyBindings;
    uint64_t                              keyBindingsGeneration = 0;
    std::vector<SWindowPreview>           allPreviews;
    std::vector<SWindowPreview>           previews;
    std::vector<SWindowPreview>           exitingPreviews;
    std::vector<SFramePreview>            framePreviews;
    SWindowOverviewOptions                options;
    PHLWINDOW                             initialFocusedWindow;
    PHLWORKSPACE                          initialFocusedWorkspace;
    Vector2D                              lastMousePosLocal;
    std::string                           filterQuery;
    int                                   selectedIndex      = -1;
    int                                   gridCols           = 1;
    int                                   workspaceGridCols  = 1;
    int                                   workspaceGridRows  = 1;
    int                                   workspaceGridCount = 1;
    bool                                  closing            = false;
    bool                                  filterMode         = false;
    bool                                  filterAnimating    = false;
    bool                                  cursorOverrideSet  = false;
    bool                                  windowsDirty       = false;
    bool                                  titlesDirty        = false;
    uint64_t                              appNamesSeen       = 0;
    std::chrono::steady_clock::time_point animationStartedAt;
    std::chrono::steady_clock::time_point filterAnimationStartedAt;
    std::chrono::steady_clock::time_point frameNow;

    struct SKeyRepeat {
        std::uint32_t             keycode = 0;
        Winview::EKeyAction       action  = Winview::EKeyAction::PASS;
        std::chrono::milliseconds interval{};
    };
    std::optional<SKeyRepeat> keyRepeat;
    Winview::CScrollStepper   scrollStepper;
    // While alive, keys that neither the overview nor a Hyprland bind used are kept from clients.
    // The seat still withholds the release of a key it gave to this after it is gone.
    SP<IKeyboardEventHandler>        clientKeyBlocker;
    SP<CEventLoopTimer>              keyRepeatTimer;
    CHyprSignalListener              mouseAxisHook;
    CHyprSignalListener              mouseMoveHook;
    CHyprSignalListener              touchMoveHook;
    CHyprSignalListener              touchDownHook;
    std::vector<CHyprSignalListener> windowChangeHooks;

    friend void handleOverviewKey(const IKeyboard::SKeyEvent& event, Event::SCallbackInfo& info);
};

inline std::unique_ptr<CWindowOverview> g_pWindowOverview;

bool                                    windowOverviewActive();
void                                    closeWindowOverviewImmediately();

// Plugin-lifetime input routing; consumed releases are still swallowed after the overview closes.
SP<IKeyboard> keyboardForKeyEvent(const IKeyboard::SKeyEvent& event);
void          handleOverviewKey(const IKeyboard::SKeyEvent& event, Event::SCallbackInfo& info);
void          handleOverviewButton(const IPointer::SButtonEvent& event, Event::SCallbackInfo& info);
void          resetOverviewInput();

#endif
