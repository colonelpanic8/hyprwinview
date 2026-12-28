#ifndef HYPRWINVIEW_WORKSPACE_MODULE_HPP
#define HYPRWINVIEW_WORKSPACE_MODULE_HPP

#include <cstdint>
#include <hyprland/src/devices/IKeyboard.hpp>

void initializeWorkspaceOverview();
void shutdownWorkspaceOverview();
void closeWorkspaceOverviewImmediately();

bool handleWorkspaceKeyPress(const IKeyboard::SKeyEvent& event);
bool handleWorkspaceButtonPress(uint32_t button);
void releaseWorkspaceButton(uint32_t button, bool cancelled);

#endif
