#include <imgui.h>

#include "Combat.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
extern PlayState* gPlayState;
}

namespace FearHunger {

static const ImVec4 sRed = ImVec4(1.0f, 0.3f, 0.3f, 1.0f);
static const ImVec4 sGold = ImVec4(1.0f, 0.8f, 0.2f, 1.0f);
static const ImVec4 sGrey = ImVec4(0.5f, 0.5f, 0.5f, 1.0f);

static void DrawLimbs(const Body& body) {
    static const char* names[] = { "L.Arm", "R.Arm", "L.Leg", "R.Leg" };

    for (int i = 0; i < LIMB_COUNT; i++) {
        if (i > 0) {
            ImGui::SameLine();
        }
        if (body.Has(i)) {
            ImGui::TextColored(body.hp[i] < 50 ? sGold : ImVec4(1, 1, 1, 1), "%s %d", names[i], body.hp[i]);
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

    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), IM_COL32(60, 60, 60, 255));
    zone(dodgeWindow, IM_COL32(40, 100, 190, 255));
    zone(parryWindow, IM_COL32(210, 160, 30, 255));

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
        ImGui::Text("%s%s  HP %d%s%s", i == battle.SelectedFoe() ? "> " : "", foe.name.c_str(), foe.hp,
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
    ImGui::Separator();

    Phase phase = battle.GetPhase();

    if (phase == Phase::MENU || phase == Phase::SKILL_MENU || phase == Phase::ENEMY_SELECT || phase == Phase::TARGET) {
        for (int i = 0; i < (int)battle.Foes().size(); i++) {
            if (battle.Foes()[i].Alive()) {
                DrawIntent(battle, i);
            }
        }

        std::vector<Option> options = battle.Options();
        for (int i = 0; i < (int)options.size(); i++) {
            ImGui::TextColored(options[i].enabled ? ImVec4(1, 1, 1, 1) : sGrey, "%s %s",
                               i == battle.Cursor() ? ">" : " ", options[i].label.c_str());
        }
        ImGui::TextColored(sGrey, "Up/Down choose   A confirm   B back");
    } else if (phase == Phase::DEFEND) {
        DrawIntent(battle, battle.Attacker());
        DrawTimingBar(battle, body.LegCount() == 2 ? battle.DodgeWindow() : 0,
                      body.Has(ARM_RIGHT) ? battle.ParryWindow() : 0, scale);
        ImGui::Text("%s%s", body.LegCount() == 2 ? "A dodge (blue)   " : "",
                    body.Has(ARM_RIGHT) ? "B parry (gold)" : "");
    } else if (phase == Phase::SKILL_TIMING) {
        ImGui::Text("Press A in the gold zone!");
        DrawTimingBar(battle, 0, battle.SkillWindow(), scale);
    } else {
        ImGui::Text("%s", battle.Message().c_str());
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

    ImGuiViewport* viewport = ImGui::GetMainViewport();
    float scale = viewport->Size.y / 720.0f;
    ImVec2 anchor = ImVec2(viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.97f);

    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::Begin("FearHungerCombat", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::SetWindowFontScale(1.4f * scale);

    if (battle != nullptr) {
        DrawBattle(*battle, scale);
    } else {
        DrawLimbs(body);
    }

    ImGui::End();
}

} // namespace FearHunger
