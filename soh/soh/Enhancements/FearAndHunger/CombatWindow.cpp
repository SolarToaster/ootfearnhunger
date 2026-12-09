#include <cmath>
#include <string>

#include <fast/Fast3dGui.h>
#include <imgui.h>
#include <ship/Context.h>

#include "Combat.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
#include "textures/icon_item_static/icon_item_static.h"
extern PlayState* gPlayState;
}

namespace FearHunger {

static const ImVec4 sRed = ImVec4(1.0f, 0.35f, 0.3f, 1.0f);
static const ImVec4 sGold = ImVec4(1.0f, 0.85f, 0.3f, 1.0f);
static const ImVec4 sGrey = ImVec4(0.55f, 0.55f, 0.6f, 1.0f);
static const ImVec4 sWhite = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);

// The Select Item page without its title row, laid out as on the pause screen: three columns, four rows
static const char* sPageTiles[3][4] = {
    { gPauseSelectItem01Tex, gPauseSelectItem02Tex, gPauseSelectItem03Tex, gPauseSelectItem04Tex },
    { gPauseSelectItem11Tex, gPauseSelectItem12Tex, gPauseSelectItem13Tex, gPauseSelectItem14Tex },
    { gPauseSelectItem21Tex, gPauseSelectItem22Tex, gPauseSelectItem23Tex, gPauseSelectItem24Tex },
};
static const char* sCursorCorners[4] = { gPauseMenuCursorTopLeftTex, gPauseMenuCursorTopRightTex,
                                         gPauseMenuCursorBottomLeftTex, gPauseMenuCursorBottomRightTex };

static std::shared_ptr<Fast::Fast3dGui> Gui() {
    return std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
}

static void LoadTextures() {
    static bool loaded = false;
    if (loaded) {
        return;
    }
    loaded = true;

    auto gui = Gui();
    for (int column = 0; column < 3; column++) {
        for (int row = 0; row < 4; row++) {
            gui->LoadGuiTexture(sPageTiles[column][row], sPageTiles[column][row], "", ImVec4(1, 1, 1, 1));
        }
    }
    for (const char* corner : sCursorCorners) {
        gui->LoadGuiTexture(corner, corner, "", ImVec4(1, 1, 1, 1));
    }
    gui->LoadGuiTexture(gABtnSymbolTex, gABtnSymbolTex, "", ImVec4(1, 1, 1, 1));
    gui->LoadGuiTexture(gBBtnSymbolTex, gBBtnSymbolTex, "", ImVec4(1, 1, 1, 1));
}

// The page is tinted like the pause screen's item page: dark blue at the edges, lighter in the middle
static void DrawPageBackground(ImDrawList* draw, ImVec2 min, ImVec2 max) {
    auto gui = Gui();
    float tileW = (max.x - min.x) / 3.0f;
    float tileH = (max.y - min.y) / 4.0f;

    draw->AddRectFilled(min, max, IM_COL32(5, 20, 35, 200), 6.0f);
    for (int row = 0; row < 4; row++) {
        float middle = 1.0f - fabsf((row + 0.5f) - 2.0f) / 2.0f;
        ImU32 tint =
            IM_COL32(10 + (int)(60 * middle) + 60, 50 + (int)(50 * middle) + 60, 80 + (int)(50 * middle) + 60, 235);
        for (int column = 0; column < 3; column++) {
            ImVec2 p0 = ImVec2(min.x + tileW * column, min.y + tileH * row);
            ImVec2 p1 = ImVec2(p0.x + tileW, p0.y + tileH);
            draw->AddImage(gui->GetTextureByName(sPageTiles[column][row]), p0, p1, ImVec2(0, 0), ImVec2(1, 1), tint);
        }
    }
}

// The pause screen's four-cornered cursor around the chosen line
static void DrawCursor(ImVec2 min, ImVec2 max, float scale) {
    auto gui = Gui();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float size = 12.0f * scale;
    float pulse = 0.5f + 0.5f * sinf((float)ImGui::GetTime() * 6.0f);
    ImU32 tint = IM_COL32(255, 255, (int)(150 + 105 * pulse), 255);

    min = ImVec2(min.x - 6.0f * scale, min.y - 3.0f * scale);
    max = ImVec2(max.x + 6.0f * scale, max.y + 3.0f * scale);
    ImVec2 corners[4] = { min, ImVec2(max.x - size, min.y), ImVec2(min.x, max.y - size),
                          ImVec2(max.x - size, max.y - size) };
    for (int i = 0; i < 4; i++) {
        draw->AddImage(gui->GetTextureByName(sCursorCorners[i]), corners[i],
                       ImVec2(corners[i].x + size, corners[i].y + size), ImVec2(0, 0), ImVec2(1, 1), tint);
    }
}

static void ButtonIcon(const char* texture, ImU32 color, float scale) {
    float size = ImGui::GetTextLineHeight();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddImage(Gui()->GetTextureByName(texture), pos, ImVec2(pos.x + size, pos.y + size),
                                         ImVec2(0, 0), ImVec2(1, 1), color);
    ImGui::Dummy(ImVec2(size, size));
    ImGui::SameLine(0.0f, 4.0f * scale);
}

static void Hint(const char* texture, ImU32 color, const char* text, float scale) {
    ButtonIcon(texture, color, scale);
    ImGui::TextColored(sWhite, "%s", text);
    ImGui::SameLine(0.0f, 14.0f * scale);
}

static const ImU32 sAColor = IM_COL32(90, 90, 255, 255);
static const ImU32 sBColor = IM_COL32(40, 200, 60, 255);

static void DrawLimbs(const Body& body) {
    static const char* names[] = { "L.Arm", "R.Arm", "L.Leg", "R.Leg" };

    for (int i = 0; i < LIMB_COUNT; i++) {
        if (i > 0) {
            ImGui::SameLine(0.0f, 16.0f);
        }
        if (body.Has(i)) {
            ImGui::TextColored(body.hp[i] < 50 ? sGold : sWhite, "%s %d", names[i], body.hp[i]);
        } else {
            ImGui::TextColored(sRed, "%s LOST", names[i]);
        }
    }
}

// The zones start one frame early so that pressing as the marker enters them counts
static void DrawTimingBar(const Battle& battle, int dodgeWindow, int parryWindow, float scale) {
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 size = ImVec2(360.0f * scale, 22.0f * scale);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float impact = (float)battle.Impact();

    auto zone = [&](int window, ImU32 color) {
        if (window > 0) {
            float start = pos.x + size.x * (impact - window) / impact;
            draw->AddRectFilled(ImVec2(start, pos.y), ImVec2(pos.x + size.x, pos.y + size.y), color);
        }
    };

    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(20, 30, 45, 255), 3.0f);
    zone(dodgeWindow, IM_COL32(40, 100, 190, 255));
    zone(parryWindow, IM_COL32(210, 160, 30, 255));
    draw->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(200, 210, 230, 255), 3.0f);

    float marker = pos.x + size.x * battle.Timer() / impact;
    draw->AddRectFilled(ImVec2(marker - 2.0f * scale, pos.y), ImVec2(marker + 2.0f * scale, pos.y + size.y),
                        battle.HasPressed() ? IM_COL32(120, 120, 120, 255) : IM_COL32(255, 255, 255, 255));
    ImGui::Dummy(size);
}

static void DrawFoes(const Battle& battle) {
    const std::vector<Foe>& foes = battle.Foes();

    for (int i = 0; i < (int)foes.size(); i++) {
        const Foe& foe = foes[i];
        if (!foe.Alive()) {
            ImGui::TextColored(sGrey, "%s  dead", foe.name.c_str());
            continue;
        }
        ImGui::TextColored(i == battle.SelectedFoe() ? sGold : sWhite, "%s  HP %d%s%s", foe.name.c_str(), foe.hp,
                           foe.WeaponBroken() ? "  [weapon arm gone]" : "", foe.LegsBroken() ? "  [crippled]" : "");
    }
}

static void DrawIntent(const Battle& battle, int foe) {
    ImGui::TextColored(battle.Foes()[foe].severing ? sRed : sGold, "%s", battle.Intent(foe).c_str());
}

static void DrawBattle(const Battle& battle, float scale) {
    const Body& body = GetBody();

    DrawFoes(battle);
    DrawLimbs(body);
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));

    Phase phase = battle.GetPhase();

    if (phase == Phase::MENU || phase == Phase::ATTACK_MENU || phase == Phase::SKILL_MENU ||
        phase == Phase::TOOL_MENU || phase == Phase::ENEMY_SELECT || phase == Phase::TARGET) {
        for (int i = 0; i < (int)battle.Foes().size(); i++) {
            if (battle.Foes()[i].Alive()) {
                DrawIntent(battle, i);
            }
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));

        std::vector<Option> options = battle.Options();
        for (int i = 0; i < (int)options.size(); i++) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 14.0f * scale);
            ImGui::TextColored(options[i].enabled ? sWhite : sGrey, "%s", options[i].label.c_str());
            if (i == battle.Cursor()) {
                DrawCursor(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), scale);
            }
        }
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        Hint(gABtnSymbolTex, sAColor, "Select", scale);
        if (phase != Phase::MENU) {
            Hint(gBBtnSymbolTex, sBColor, "Back", scale);
        }
        ImGui::NewLine();
    } else if (phase == Phase::DEFEND) {
        DrawIntent(battle, battle.Attacker());
        DrawTimingBar(battle, body.LegCount() == 2 ? battle.DodgeWindow() : 0,
                      body.Has(ARM_RIGHT) ? battle.ParryWindow() : 0, scale);
        if (body.LegCount() == 2) {
            Hint(gABtnSymbolTex, sAColor, "Dodge (blue)", scale);
        }
        if (body.Has(ARM_RIGHT)) {
            Hint(gBBtnSymbolTex, sBColor, "Parry (gold)", scale);
        }
        ImGui::NewLine();
    } else if (phase == Phase::SKILL_TIMING) {
        DrawTimingBar(battle, 0, battle.SkillWindow(), scale);
        Hint(gABtnSymbolTex, sAColor, "in the gold zone!", scale);
        ImGui::NewLine();
    } else {
        ImGui::TextColored(sWhite, "%s", battle.Message().c_str());
    }
}

void CombatWindow::Draw() {
    if (gPlayState == nullptr || gSaveContext.gameMode != GAMEMODE_NORMAL || gPlayState->pauseCtx.state != 0 ||
        !LINK_IS_ADULT) {
        return;
    }

    const Battle* battle = GetBattle();
    const Body& body = GetBody();
    bool hurt = false;

    for (int i = 0; i < LIMB_COUNT; i++) {
        hurt |= body.hp[i] < LIMB_MAX_HP;
    }
    if (battle == nullptr && !hurt) {
        return;
    }

    LoadTextures();

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    float scale = viewport->Size.y / 720.0f;
    ImVec2 anchor = ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.97f);

    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * scale, 16.0f * scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("FearHungerCombat", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBackground);
    ImGui::SetWindowFontScale(1.4f * scale);

    ImVec2 min = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();
    DrawPageBackground(ImGui::GetWindowDrawList(), min, ImVec2(min.x + size.x, min.y + size.y));

    if (battle != nullptr) {
        DrawBattle(*battle, scale);
    } else {
        DrawLimbs(body);
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace FearHunger
