#pragma once

#include <ship/window/gui/GuiWindow.h>

namespace FearHunger {

// Lists every one of Link's animations and plays the chosen one on him in game, with frame controls
class AnimationBrowserWindow final : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override{};
    void DrawElement() override;
    void UpdateElement() override{};
};

} // namespace FearHunger
