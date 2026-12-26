#pragma once

#include "panel_layout.h"
#include "tray_menu.h"

#include <windows.h>

#include <functional>
#include <memory>
#include <string>

namespace switch2::emulation
{

// A small window next to the taskbar. It closes when the user clicks somewhere else. It cannot be
// read by a screen reader, so the icon's menu offers the same, except for names.
class TrayPanel
{
  public:
    // `run` does what the user picked. It may call this panel.
    TrayPanel(HINSTANCE program, std::function<void(const TrayCommand&)> run);
    ~TrayPanel();
    TrayPanel(const TrayPanel&) = delete;
    TrayPanel& operator=(const TrayPanel&) = delete;
    TrayPanel(TrayPanel&&) = delete;
    TrayPanel& operator=(TrayPanel&&) = delete;

    // Opens near `icon`, a place on the screen.
    void Open(POINT icon, PanelContent content);
    void Close();
    [[nodiscard]] bool IsOpen() const;
    // A click on the icon first closes the panel, because it is a click somewhere else. That click
    // should not open it again.
    [[nodiscard]] bool HasJustClosed() const;
    void Update(PanelContent content);
    // What is in the text box, or empty if there is none.
    [[nodiscard]] std::string EnteredText() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace switch2::emulation
