// The battle screen: party on the left, enemies on the right, commands bottom left,
// the timing minigame and dialogue in the middle, and the battle log bottom right.
// Each panel uses an image from a mod if one exists at its path, and a plain style otherwise.
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

#include <fast/Fast3dGui.h>
#include <imgui.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>

#include "Combat.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "variables.h"
#include "textures/icon_item_static/icon_item_static.h"
#include "textures/parameter_static/parameter_static.h"
extern PlayState* gPlayState;
}

namespace FearHunger {

static const ImVec4 sRed = ImVec4(1.0f, 0.3f, 0.25f, 1.0f);
static const ImVec4 sGreen = ImVec4(0.3f, 1.0f, 0.4f, 1.0f);
static const ImVec4 sGold = ImVec4(1.0f, 0.85f, 0.3f, 1.0f);
static const ImVec4 sBlue = ImVec4(0.35f, 0.6f, 1.0f, 1.0f);
static const ImVec4 sGrey = ImVec4(0.55f, 0.55f, 0.6f, 1.0f);
static const ImVec4 sWhite = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
static const ImU32 sAColor = IM_COL32(90, 90, 255, 255);
static const ImU32 sBColor = IM_COL32(40, 200, 60, 255);

// Paths a mod can fill with its own panel art
static const char* sCommandArt = "textures/fearhunger/battle_commands";
static const char* sMinigameArt = "textures/fearhunger/battle_minigame";
static const char* sDialogueArt = "textures/fearhunger/battle_dialogue";
static const char* sLogArt = "textures/fearhunger/battle_log";

static const char* sPageTiles[3][4] = {
    { gPauseSelectItem01Tex, gPauseSelectItem02Tex, gPauseSelectItem03Tex, gPauseSelectItem04Tex },
    { gPauseSelectItem11Tex, gPauseSelectItem12Tex, gPauseSelectItem13Tex, gPauseSelectItem14Tex },
    { gPauseSelectItem21Tex, gPauseSelectItem22Tex, gPauseSelectItem23Tex, gPauseSelectItem24Tex },
};
static const char* sHearts[5] = { gHeartEmptyTex, gHeartQuarterTex, gHeartHalfTex, gHeartThreeQuarterTex,
                                  gHeartFullTex };
static const char* sCursorCorners[4] = { gPauseMenuCursorTopLeftTex, gPauseMenuCursorTopRightTex,
                                         gPauseMenuCursorBottomLeftTex, gPauseMenuCursorBottomRightTex };

static float sScale = 1.0f;
static ImVec2 sOrigin;

static std::shared_ptr<Fast::Fast3dGui> Gui() {
    return std::dynamic_pointer_cast<Fast::Fast3dGui>(Ship::Context::GetRawInstance()->GetWindow()->GetGui());
}

static bool HasArt(const char* path) {
    static std::unordered_map<std::string, bool> known;
    auto found = known.find(path);
    if (found != known.end()) {
        return found->second;
    }
    bool exists = Ship::Context::GetRawInstance()->GetResourceManager()->GetArchiveManager()->HasFile(path);
    if (exists) {
        Gui()->LoadGuiTexture(path, path, "", ImVec4(1, 1, 1, 1));
    }
    known[path] = exists;
    return exists;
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
    for (const char* heart : sHearts) {
        gui->LoadGuiTexture(heart, heart, "", ImVec4(1, 1, 1, 1));
    }
    gui->LoadGuiTexture(gMagicMeterEndTex, gMagicMeterEndTex, "", ImVec4(1, 1, 1, 1));
    gui->LoadGuiTexture(gMagicMeterMidTex, gMagicMeterMidTex, "", ImVec4(1, 1, 1, 1));
    gui->LoadGuiTexture(gABtnSymbolTex, gABtnSymbolTex, "", ImVec4(1, 1, 1, 1));
    gui->LoadGuiTexture(gBBtnSymbolTex, gBBtnSymbolTex, "", ImVec4(1, 1, 1, 1));
}

// Positions on a 1920 by 1080 screen, scaled to the real one
static ImVec2 At(float x, float y) {
    return ImVec2(sOrigin.x + x * sScale, sOrigin.y + y * sScale);
}

static void PageBackground(ImDrawList* draw, ImVec2 min, ImVec2 max) {
    auto gui = Gui();
    float tileW = (max.x - min.x) / 3.0f;
    float tileH = (max.y - min.y) / 4.0f;

    draw->AddRectFilled(min, max, IM_COL32(5, 20, 35, 210), 6.0f * sScale);
    for (int row = 0; row < 4; row++) {
        float middle = 1.0f - fabsf((row + 0.5f) - 2.0f) / 2.0f;
        ImU32 tint = IM_COL32(70 + (int)(60 * middle), 110 + (int)(50 * middle), 140 + (int)(50 * middle), 235);
        for (int column = 0; column < 3; column++) {
            ImVec2 p0 = ImVec2(min.x + tileW * column, min.y + tileH * row);
            draw->AddImage(gui->GetTextureByName(sPageTiles[column][row]), p0, ImVec2(p0.x + tileW, p0.y + tileH),
                           ImVec2(0, 0), ImVec2(1, 1), tint);
        }
    }
}

// A panel's art from a mod, or the given fallback
static void Panel(ImDrawList* draw, const char* art, ImVec2 min, ImVec2 max, ImU32 fill, bool page) {
    if (HasArt(art)) {
        draw->AddImage(Gui()->GetTextureByName(art), min, max);
    } else if (page) {
        PageBackground(draw, min, max);
    } else {
        draw->AddRectFilled(min, max, fill, 6.0f * sScale);
        draw->AddRect(min, max, IM_COL32(200, 210, 230, 120), 6.0f * sScale, 0, 2.0f * sScale);
    }
}

static void DrawCursor(ImDrawList* draw, ImVec2 min, ImVec2 max) {
    auto gui = Gui();
    float size = 14.0f * sScale;
    float pulse = 0.5f + 0.5f * sinf((float)ImGui::GetTime() * 6.0f);
    ImU32 tint = IM_COL32(255, 255, (int)(150 + 105 * pulse), 255);

    min = ImVec2(min.x - 8.0f * sScale, min.y - 4.0f * sScale);
    max = ImVec2(max.x + 8.0f * sScale, max.y + 4.0f * sScale);
    ImVec2 corners[4] = { min, ImVec2(max.x - size, min.y), ImVec2(min.x, max.y - size),
                          ImVec2(max.x - size, max.y - size) };
    for (int i = 0; i < 4; i++) {
        draw->AddImage(gui->GetTextureByName(sCursorCorners[i]), corners[i],
                       ImVec2(corners[i].x + size, corners[i].y + size), ImVec2(0, 0), ImVec2(1, 1), tint);
    }
}

static void TextAt(ImVec2 pos, const ImVec4& color, const std::string& text) {
    ImGui::SetCursorScreenPos(pos);
    ImGui::TextColored(color, "%s", text.c_str());
}

static void WrappedTextAt(ImVec2 pos, float width, const ImVec4& color, const std::string& text) {
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ImGui::TextColored(color, "%s", text.c_str());
    ImGui::PopTextWrapPos();
}

static void ButtonHint(const char* texture, ImU32 color, const char* text) {
    float size = ImGui::GetTextLineHeight();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddImage(Gui()->GetTextureByName(texture), pos, ImVec2(pos.x + size, pos.y + size),
                                         ImVec2(0, 0), ImVec2(1, 1), color);
    ImGui::Dummy(ImVec2(size, size));
    ImGui::SameLine(0.0f, 6.0f * sScale);
    ImGui::TextColored(sWhite, "%s", text);
    ImGui::SameLine(0.0f, 20.0f * sScale);
}

// The game's own hearts, ten to a row, and magic meter
static void DrawHearts(ImDrawList* draw, ImVec2 pos) {
    auto gui = Gui();
    float size = 26.0f * sScale;
    int count = gSaveContext.healthCapacity / 16;

    for (int i = 0; i < count; i++) {
        int quarters = std::clamp((gSaveContext.health - i * 16) / 4, 0, 4);
        ImVec2 p0 = ImVec2(pos.x + (i % 10) * (size + 2.0f * sScale), pos.y + (i / 10) * (size + 2.0f * sScale));
        draw->AddImage(gui->GetTextureByName(sHearts[quarters]), p0, ImVec2(p0.x + size, p0.y + size), ImVec2(0, 0),
                       ImVec2(1, 1), quarters == 0 ? IM_COL32(50, 40, 60, 255) : IM_COL32(255, 70, 50, 255));
    }
}

static void DrawMagic(ImDrawList* draw, ImVec2 pos) {
    if (gSaveContext.magicLevel <= 0 || gSaveContext.magicCapacity <= 0) {
        return;
    }
    auto gui = Gui();
    float unit = 2.0f * sScale;
    float height = 16.0f * unit;
    float end = 8.0f * unit;
    float middle = gSaveContext.magicCapacity * unit;
    ImU32 frame = IM_COL32(255, 255, 255, 255);
    ImTextureID endTex = gui->GetTextureByName(gMagicMeterEndTex);

    draw->AddImage(endTex, pos, ImVec2(pos.x + end, pos.y + height), ImVec2(0, 0), ImVec2(1, 1), frame);
    draw->AddImage(gui->GetTextureByName(gMagicMeterMidTex), ImVec2(pos.x + end, pos.y),
                   ImVec2(pos.x + end + middle, pos.y + height), ImVec2(0, 0), ImVec2(1, 1), frame);
    draw->AddImage(endTex, ImVec2(pos.x + end + middle, pos.y), ImVec2(pos.x + end * 2 + middle, pos.y + height),
                   ImVec2(1, 0), ImVec2(0, 1), frame);
    draw->AddRectFilled(ImVec2(pos.x + end, pos.y + 3 * unit),
                        ImVec2(pos.x + end + gSaveContext.magic * unit, pos.y + height - 3 * unit),
                        IM_COL32(0, 200, 0, 255));
}

static void DrawParty(const Body& body) {
    static const char* names[] = { "L.Arm", "R.Arm", "L.Leg", "R.Leg" };

    TextAt(At(24, 220), sGreen, "Link");
    DrawHearts(ImGui::GetWindowDrawList(), At(24, 262));
    DrawMagic(ImGui::GetWindowDrawList(), At(24, 330));
    for (int i = 0; i < LIMB_COUNT; i++) {
        ImVec2 pos = At(44.0f + (i % 2) * 190.0f, 380.0f + (i / 2) * 40.0f);
        if (body.Has(i)) {
            const ImVec4& color =
                body.hp[i] <= LEG_CRIPPLED_HP ? sRed : (body.hp[i] <= LEG_INJURED_HP ? sGold : sWhite);
            TextAt(pos, color, std::string(names[i]) + " " + std::to_string(body.hp[i]));
        } else {
            TextAt(pos, sRed, std::string(names[i]) + " LOST");
        }
    }
    TextAt(At(44, 460), body.Speed() < BASE_SPEED ? sGold : sWhite, "Speed " + std::to_string(body.Speed()));
}

static void DrawFoes(const Battle& battle) {
    const std::vector<Foe>& foes = battle.Foes();

    for (int i = 0; i < (int)foes.size(); i++) {
        const Foe& foe = foes[i];
        std::string text =
            foe.name + "  HP " + std::to_string(std::max(foe.hp, 0)) + "/" + std::to_string(foe.stats.hp);
        if (foe.WeaponBroken()) {
            text += "  [disarmed]";
        }
        if (foe.LegsBroken()) {
            text += "  [crippled]";
        }
        ImVec4 color = !foe.Alive() ? sGrey : (i == battle.SelectedFoe() ? sGold : sRed);
        ImVec2 size = ImGui::CalcTextSize(text.c_str());
        TextAt(ImVec2(At(1905, 0).x - size.x, At(0, 40 + i * 120.0f).y), color, text);
    }
}

static const char* MenuTitle(Phase phase) {
    switch (phase) {
        case Phase::ATTACK_MENU:
            return "Attack";
        case Phase::ARROW_MENU:
            return "Bow";
        case Phase::SKILL_MENU:
            return "Skills";
        case Phase::MAGIC_MENU:
            return "Magic";
        case Phase::ITEM_MENU:
            return "Items";
        case Phase::TOOL_MENU:
            return "Tools";
        case Phase::ENEMY_SELECT:
            return "Which enemy?";
        case Phase::TARGET:
            return "Aim at";
        default:
            return nullptr;
    }
}

static bool IsMenu(Phase phase) {
    return phase == Phase::MENU || MenuTitle(phase) != nullptr;
}

static void DrawCommands(ImDrawList* draw, const Battle& battle) {
    Panel(draw, sCommandArt, At(15, 708), At(567, 1063), IM_COL32(0, 60, 255, 230), true);

    Phase phase = battle.GetPhase();
    if (!IsMenu(phase)) {
        return;
    }

    float y = 760;
    const char* title = MenuTitle(phase);
    if (title != nullptr) {
        TextAt(At(69, y), sGold, title);
        y += 44;
    }

    std::vector<Option> options = battle.Options();
    // Long lists scroll to keep the cursor in view
    int visible = title != nullptr ? 4 : 5;
    int first = std::max(0, std::min(battle.Cursor() - visible + 1, (int)options.size() - visible));
    for (int i = first; i < (int)options.size() && i < first + visible; i++) {
        ImGui::SetCursorScreenPos(At(80, y));
        ImGui::TextColored(options[i].enabled ? sWhite : sGrey, "%s", options[i].label.c_str());
        if (i == battle.Cursor()) {
            DrawCursor(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
        }
        y += 41;
    }

    ImGui::SetCursorScreenPos(At(69, 1000));
    ButtonHint(gABtnSymbolTex, sAColor, "Select");
    if (phase != Phase::MENU) {
        ButtonHint(gBBtnSymbolTex, sBColor, "Back");
    }
}

// The zones start one frame early so that pressing as the marker enters them counts
static void DrawTimingBar(const Battle& battle, int window) {
    ImVec2 pos = At(700, 760);
    ImVec2 end = At(1390, 800);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    float width = end.x - pos.x;
    float impact = (float)battle.Impact();

    auto zone = [&](int window, ImU32 color) {
        if (window > 0) {
            float start = pos.x + width * (impact - window) / impact;
            draw->AddRectFilled(ImVec2(start, pos.y), end, color);
        }
    };

    draw->AddRectFilled(pos, end, IM_COL32(20, 30, 45, 255), 3.0f);
    zone(window, IM_COL32(210, 160, 30, 255));
    draw->AddRect(pos, end, IM_COL32(200, 210, 230, 255), 3.0f);

    float marker = pos.x + width * battle.Timer() / impact;
    draw->AddRectFilled(ImVec2(marker - 3.0f * sScale, pos.y), ImVec2(marker + 3.0f * sScale, end.y),
                        battle.HasPressed() ? IM_COL32(120, 120, 120, 255) : IM_COL32(255, 255, 255, 255));
}

static const char* SwingName(Swing swing) {
    switch (swing) {
        case Swing::RIGHT:
            return "RIGHT +";
        case Swing::LEFT:
            return "LEFT +";
        case Swing::STAB:
            return "UP +";
        default:
            return "";
    }
}

static void DrawFlurry(ImDrawList* draw, const Battle& battle) {
    TextAt(At(670, 610), sGold, "FLURRY   " + std::to_string(battle.FlurryHits()) + " hits");

    ImGui::SetWindowFontScale(3.0f * sScale);
    ImGui::SetCursorScreenPos(At(860, 700));
    const char* direction = SwingName(battle.FlurrySwing());
    if (direction[0] != '\0') {
        ImGui::TextColored(sWhite, "%s", direction);
        ImGui::SameLine(0.0f, 16.0f * sScale);
    }
    ButtonHint(gBBtnSymbolTex, sBColor, "");
    ImGui::SetWindowFontScale(1.5f * sScale);

    // Time left for this swing
    ImVec2 pos = At(700, 820);
    ImVec2 end = At(1390, 840);
    float left = std::clamp(static_cast<float>(battle.FlurryTimeLeft()) / 24.0f, 0.0f, 1.0f);
    draw->AddRectFilled(pos, end, IM_COL32(20, 30, 45, 255), 3.0f);
    draw->AddRectFilled(pos, ImVec2(pos.x + (end.x - pos.x) * left, end.y), IM_COL32(210, 160, 30, 255), 3.0f);
}

// The ball flies between Link on the left and the enemy on the right
static void DrawRally(ImDrawList* draw, const Battle& battle) {
    const Foe& foe = battle.Foes()[battle.Attacker()];
    TextAt(At(670, 610), sGold,
           "Return it!   " + std::to_string(battle.RallyReturns()) + " / " + std::to_string(battle.RallyNeeded()));

    ImVec2 left = At(720, 760);
    ImVec2 right = At(1370, 760);
    draw->AddLine(left, right, IM_COL32(80, 90, 110, 255), 2.0f * sScale);
    TextAt(At(690, 790), sGreen, "Link");
    TextAt(At(1300, 790), sRed, foe.name);

    int timer = battle.Timer();
    float travel = static_cast<float>(battle.RallyTravel());
    // Out to the enemy while the timer is below zero, then back
    float t = timer < 0 ? 1.0f - static_cast<float>(-timer) / travel : static_cast<float>(timer) / travel;
    t = std::clamp(t, 0.0f, 1.0f);
    float x = right.x + (left.x - right.x) * (timer < 0 ? 1.0f - t : t);
    draw->AddCircleFilled(ImVec2(x, left.y), 16.0f * sScale, IM_COL32(170, 230, 255, 255));
    draw->AddCircle(ImVec2(x, left.y), 22.0f * sScale, IM_COL32(90, 160, 255, 180), 0, 3.0f * sScale);

    ImGui::SetCursorScreenPos(At(860, 850));
    if (battle.RallyButtonB()) {
        ButtonHint(gBBtnSymbolTex, sBColor, "as it reaches you");
    } else {
        ButtonHint(gABtnSymbolTex, sAColor, "as it reaches you");
    }
}

static void DrawMinigame(ImDrawList* draw, const Battle& battle) {
    Phase phase = battle.GetPhase();
    if (phase != Phase::SKILL_TIMING && phase != Phase::FLURRY && phase != Phase::RALLY) {
        return;
    }

    Panel(draw, sMinigameArt, At(644, 587), At(1446, 906), IM_COL32(60, 15, 20, 220), false);

    if (phase == Phase::FLURRY) {
        DrawFlurry(draw, battle);
    } else if (phase == Phase::RALLY) {
        DrawRally(draw, battle);
    } else {
        TextAt(At(670, 610), sGold, "Skill");
        DrawTimingBar(battle, battle.SkillWindow());
        ImGui::SetCursorScreenPos(At(700, 840));
        ButtonHint(gABtnSymbolTex, sAColor, "in the gold zone!");
    }
}

static void DrawDialogue(ImDrawList* draw, const Battle& battle) {
    Panel(draw, sDialogueArt, At(646, 920), At(1451, 1065), IM_COL32(0, 0, 0, 230), false);

    Phase phase = battle.GetPhase();
    float width = 760 * sScale;

    if (IsMenu(phase)) {
        // What every enemy is about to do
        ImGui::SetWindowFontScale(1.1f * sScale);
        float y = 930;
        for (int i = 0; i < (int)battle.Foes().size(); i++) {
            const Foe& foe = battle.Foes()[i];
            if (foe.Alive()) {
                TextAt(At(666, y), foe.severing ? sRed : sGold, battle.Intent(i));
                y += 31;
            }
        }
        ImGui::SetWindowFontScale(1.5f * sScale);
    } else if (phase == Phase::DEFEND) {
        int attacker = battle.Attacker();
        WrappedTextAt(At(666, 940), width, battle.Foes()[attacker].severing ? sRed : sGold, battle.Intent(attacker));
        ImGui::SetWindowFontScale(1.1f * sScale);
        ImGui::SetCursorScreenPos(At(666, 990));
        ImGui::TextColored(sWhite, "R  block, tap just before it lands to counter");
        ImGui::SameLine(0.0f, 20.0f * sScale);
        ButtonHint(gABtnSymbolTex, sAColor, "+ direction  dodge");
        // What the glint on its weapon means
        ImGui::SetCursorScreenPos(At(666, 1028));
        ImGui::TextColored(sWhite, "White: block or dodge");
        ImGui::SameLine(0.0f, 20.0f * sScale);
        ImGui::TextColored(sGold, "Gold: follows you, block it");
        ImGui::SameLine(0.0f, 20.0f * sScale);
        ImGui::TextColored(sBlue, "Blue: breaks guards, dodge it");
        ImGui::SetWindowFontScale(1.5f * sScale);
    } else {
        WrappedTextAt(At(666, 940), width, sWhite, battle.Message());
    }
}

static void DrawLog(ImDrawList* draw, const Battle& battle) {
    Panel(draw, sLogArt, At(1545, 905), At(1920, 1080), IM_COL32(60, 60, 60, 220), false);

    ImGui::SetWindowFontScale(1.0f * sScale);
    const std::vector<std::string>& log = battle.Log();
    float y = 915;
    for (int i = std::max(0, (int)log.size() - 4); i < (int)log.size(); i++) {
        WrappedTextAt(At(1555, y), 355 * sScale, i == (int)log.size() - 1 ? sWhite : sGrey, log[i]);
        y = (ImGui::GetCursorScreenPos().y - sOrigin.y) / sScale + 2;
    }
    ImGui::SetWindowFontScale(1.5f * sScale);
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
    // Fit the 16:9 layout inside the window
    sScale = std::min(viewport->Size.x / 1920.0f, viewport->Size.y / 1080.0f);
    sOrigin = ImVec2(viewport->Pos.x + (viewport->Size.x - 1920.0f * sScale) * 0.5f,
                     viewport->Pos.y + (viewport->Size.y - 1080.0f * sScale) * 0.5f);

    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::Begin("FearHungerCombat", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::SetWindowFontScale(1.5f * sScale);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    if (battle != nullptr) {
        DrawParty(body);
        DrawFoes(*battle);
        DrawCommands(draw, *battle);
        DrawMinigame(draw, *battle);
        DrawDialogue(draw, *battle);
        DrawLog(draw, *battle);
    } else {
        // Outside a fight, only Link's damaged limbs show
        DrawParty(body);
    }

    ImGui::End();
}

} // namespace FearHunger
