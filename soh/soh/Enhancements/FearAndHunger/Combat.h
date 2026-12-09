#pragma once

#include <ship/window/gui/GuiWindow.h>
#include "CombatLogic.h"

namespace FearHunger {

const Battle* GetBattle();
const Body& GetBody();

class CombatWindow final : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override{};
    void DrawElement() override{};
    void Draw() override;
    void UpdateElement() override{};
};

} // namespace FearHunger
