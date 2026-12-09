// Throwaway spike: hold L and press D-Left as adult Link to remove or restore his left arm
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
void Player_UseItem(PlayState* play, Player* player, s32 item);
s8 Player_ItemToItemAction(s32 item);
}

static bool sLeftArmLost = false;

static bool IsLeftArmLost() {
    return sLeftArmLost && LINK_IS_ADULT;
}

static void UpdateLeftArm() {
    if (gPlayState == nullptr || !LINK_IS_ADULT) {
        return;
    }

    Player* player = GET_PLAYER(gPlayState);
    Input* input = &gPlayState->state.input[0];

    if (CHECK_BTN_ALL(input->cur.button, BTN_L) && CHECK_BTN_ALL(input->press.button, BTN_DLEFT)) {
        sLeftArmLost = !sLeftArmLost;
        Sfx_PlaySfxCentered(NA_SE_SY_DECIDE);
    }

    if (sLeftArmLost && Player_GetMeleeWeaponHeld(player) != 0 && !(player->stateFlags1 & PLAYER_STATE1_IN_CUTSCENE)) {
        Player_UseItem(gPlayState, player, ITEM_NONE);
    }
}

static void HideLeftArm(va_list originalArgs) {
    va_list args;
    va_copy(args, originalArgs);
    s32 limbIndex = va_arg(args, s32);
    Gfx** dList = va_arg(args, Gfx**);
    Player* player = (Player*)va_arg(args, void*);
    PlayState* play = va_arg(args, PlayState*);
    va_end(args);

    if (!IsLeftArmLost() || player != GET_PLAYER(play)) {
        return;
    }

    if (limbIndex == PLAYER_LIMB_L_FOREARM || limbIndex == PLAYER_LIMB_L_HAND) {
        *dList = nullptr;
    }
}

static void RegisterLeftArmTest() {
    COND_HOOK(OnPlayerUpdate, true, UpdateLeftArm);
    COND_HOOK(OnLoadGame, true, [](int32_t) { sLeftArmLost = false; });

    COND_VB_SHOULD(VB_PLAYER_OVERRIDE_LIMB_DRAW, true, { HideLeftArm(args); });
    COND_VB_SHOULD(VB_PLAYER_OVERRIDE_LIMB_DRAW_PAUSE, true, { HideLeftArm(args); });

    COND_VB_SHOULD(VB_CHANGE_HELD_ITEM_AND_USE_ITEM, true, {
        int32_t item = va_arg(args, int32_t);

        bool isOcarina = item == ITEM_OCARINA_FAIRY || item == ITEM_OCARINA_TIME;

        if (IsLeftArmLost() && (isOcarina || Player_ActionToMeleeWeapon(Player_ItemToItemAction(item)) != 0)) {
            *should = false;
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterLeftArmTest);
