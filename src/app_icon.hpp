#ifndef HYPRWINVIEW_APP_ICON_HPP
#define HYPRWINVIEW_APP_ICON_HPP

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/render/Texture.hpp>

#include <cstdint>
#include <string>

int                  appIconPixelSize(double monitorScale);
SP<Render::ITexture> appIconTextureForWindow(const PHLWINDOW& window, int sizePx);
// Empty until the desktop entry lookup finishes, when it finds nothing, or when names are disabled.
const std::string& appNameForWindow(const PHLWINDOW& window);
// Changes whenever an appNameForWindow() result may have.
uint64_t appNameGeneration();
void     initializeAppIconCache();
void     uploadReadyAppIcons();
// Re-resolves every icon so newly installed desktop entries and icon files are found.
void invalidateAppIconCache();
void clearAppIconCache();

#endif
