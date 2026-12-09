// Every one of Link's animations, found in the game's archive, playable on him where he stands
#include "AnimationBrowser.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include <imgui.h>
#include <ship/Context.h>
#include <ship/resource/ResourceManager.h>
#include <ship/resource/archive/ArchiveManager.h>

#include "Arena.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include "soh/ShipInit.hpp"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
void func_80839F90(Player* player, PlayState* play);
}

namespace FearHunger {

static const char* const ANIM_PREFIX = "gPlayerAnim_";

// Shown names, and the asset paths the game loads them by
static std::vector<std::string> sNames;
static std::vector<std::string> sPaths;
static int sSelected = -1;
static int sPlaying = -1;
static bool sStopRequested = false;
static bool sPaused = false;
static bool sLoop = true;
static float sSpeed = 1.0f;
static int sSeekFrame = -1;
static SkelAnime sSavedSkelAnime;
static char sFilter[64] = "";

static void LoadNames() {
    if (!sNames.empty()) {
        return;
    }
    auto archive = Ship::Context::GetRawInstance()->GetResourceManager()->GetArchiveManager();
    std::vector<std::string> paths = *archive->ListFiles(std::string("objects/gameplay_keep/") + ANIM_PREFIX + "*");
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());

    for (const std::string& path : paths) {
        std::string name = path.substr(path.rfind('/') + 1);
        sNames.push_back(name.substr(std::char_traits<char>::length(ANIM_PREFIX)));
        sPaths.push_back("__OTR__" + path);
    }
}

static bool CanPreview() {
    return gPlayState != nullptr && GameInteractor::IsSaveLoaded(true) && !Arena::IsActive();
}

static LinkAnimationHeader* Anim(int index) {
    return (LinkAnimationHeader*)sPaths[index].c_str();
}

static float LastFrame(int index) {
    return Animation_GetLastFrame(Anim(index));
}

// Link stands frozen while an animation plays on him, then gets his own back
static void PreviewOnLink(void* actorRef, bool* result) {
    if (sPlaying < 0 || gPlayState == nullptr) {
        return;
    }
    Player* player = GET_PLAYER(gPlayState);
    if (actorRef != &player->actor) {
        return;
    }
    if (sStopRequested || !CanPreview()) {
        player->skelAnime = sSavedSkelAnime;
        func_80839F90(player, gPlayState);
        sPlaying = -1;
        sStopRequested = false;
        return;
    }

    *result = false;
    SkelAnime& skel = player->skelAnime;
    if (skel.animation != Anim(sPlaying)) {
        LinkAnimation_Change(gPlayState, &skel, Anim(sPlaying), sSpeed, 0.0f, LastFrame(sPlaying),
                             sLoop ? ANIMMODE_LOOP : ANIMMODE_ONCE, 0.0f);
    }
    skel.mode = sLoop ? ANIMMODE_LOOP : ANIMMODE_ONCE;
    if (sSeekFrame >= 0) {
        skel.curFrame = static_cast<f32>(sSeekFrame);
        sSeekFrame = -1;
    }
    skel.playSpeed = sPaused ? 0.0f : sSpeed;
    LinkAnimation_Update(gPlayState, &skel);
}

static void Play(int index) {
    Player* player = GET_PLAYER(gPlayState);
    if (sPlaying < 0) {
        sSavedSkelAnime = player->skelAnime;
    }
    sPlaying = index;
    sPaused = false;
    sStopRequested = false;
}

void AnimationBrowserWindow::DrawElement() {
    LoadNames();
    if (sNames.empty()) {
        ImGui::TextWrapped("No animations of Link's were found in the game's archive.");
        return;
    }
    if (!CanPreview()) {
        ImGui::TextWrapped("Load a save and stand somewhere outside a fight to play animations on Link.");
    }

    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##filter", "Search, e.g. kiru, jump, wait", sFilter, sizeof(sFilter));
    std::string filter = sFilter;
    std::transform(filter.begin(), filter.end(), filter.begin(), [](unsigned char c) { return std::tolower(c); });

    float controlsHeight = ImGui::GetFrameHeightWithSpacing() * 4.0f;
    if (ImGui::BeginChild("##animations", ImVec2(0.0f, -controlsHeight), true)) {
        for (int i = 0; i < static_cast<int>(sNames.size()); i++) {
            std::string lower = sNames[i];
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
            if (!filter.empty() && lower.find(filter) == std::string::npos) {
                continue;
            }
            if (ImGui::Selectable(sNames[i].c_str(), sSelected == i, ImGuiSelectableFlags_AllowDoubleClick)) {
                sSelected = i;
                if (CanPreview()) {
                    Play(i);
                }
            }
        }
    }
    ImGui::EndChild();

    bool playing = sPlaying >= 0;
    if (playing) {
        SkelAnime& skel = GET_PLAYER(gPlayState)->skelAnime;
        int last = static_cast<int>(LastFrame(sPlaying));
        ImGui::Text("%s  -  frame %d of %d", sNames[sPlaying].c_str(), static_cast<int>(skel.curFrame), last);

        int frame = static_cast<int>(skel.curFrame);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::SliderInt("##frame", &frame, 0, last)) {
            sSeekFrame = frame;
            sPaused = true;
        }
        if (ImGui::Button(sPaused ? "Play" : "Pause")) {
            sPaused = !sPaused;
        }
        ImGui::SameLine();
        if (ImGui::Button("<")) {
            sSeekFrame = std::max(0, frame - 1);
            sPaused = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(">")) {
            sSeekFrame = std::min(last, frame + 1);
            sPaused = true;
        }
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &sLoop);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::SliderFloat("Speed", &sSpeed, 0.1f, 2.0f, "%.1fx");
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            sStopRequested = true;
        }
    } else {
        ImGui::TextDisabled("Pick an animation to play it on Link.");
    }
}

static void RegisterAnimationBrowser() {
    COND_HOOK(ShouldActorUpdate, true, PreviewOnLink);
}

static RegisterShipInitFunc initFunc(RegisterAnimationBrowser);

} // namespace FearHunger
