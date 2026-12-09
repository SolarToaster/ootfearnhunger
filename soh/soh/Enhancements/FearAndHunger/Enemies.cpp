#include <vector>

#include "Enemies.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"

extern "C" {
#include "z64.h"
#include "src/overlays/actors/ovl_En_Test/z_en_test.h"
#include "src/overlays/actors/ovl_En_Wf/z_en_wf.h"
#include "src/overlays/actors/ovl_En_Zf/z_en_zf.h"
#include "src/overlays/actors/ovl_En_Mb/z_en_mb.h"
#include "src/overlays/actors/ovl_En_Rd/z_en_rd.h"
#include "src/overlays/actors/ovl_En_Ik/z_en_ik.h"
#include "src/overlays/actors/ovl_En_Dekubaba/z_en_dekubaba.h"
#include "src/overlays/actors/ovl_En_Tite/z_en_tite.h"
#include "src/overlays/actors/ovl_En_Firefly/z_en_firefly.h"
#include "src/overlays/actors/ovl_En_Okuta/z_en_okuta.h"
#include "objects/object_sk2/object_sk2.h"
#include "objects/object_wf/object_wf.h"
#include "objects/object_zf/object_zf.h"
#include "objects/object_mb/object_mb.h"
#include "objects/object_rd/object_rd.h"
#include "objects/object_ik/object_ik.h"
#include "objects/object_dekubaba/object_dekubaba.h"
#include "objects/object_tite/object_tite.h"
#include "objects/object_firefly/object_firefly.h"
#include "objects/object_okuta/object_okuta.h"
}

namespace FearHunger {

static std::vector<EnemyDef> sEnemies;

void RegisterEnemy(const EnemyDef& def) {
    for (EnemyDef& existing : sEnemies) {
        if (existing.actorId == def.actorId && existing.params == def.params) {
            existing = def;
            return;
        }
    }
    sEnemies.push_back(def);
}

const EnemyDef* FindEnemy(Actor* actor) {
    const EnemyDef* found = nullptr;

    for (const EnemyDef& def : sEnemies) {
        if (def.actorId != actor->id) {
            continue;
        }
        if (def.params == actor->params) {
            found = &def;
            break;
        }
        if (def.params == ANY_PARAMS && found == nullptr) {
            found = &def;
        }
    }
    if (found != nullptr && found->canFight != nullptr && !found->canFight(actor)) {
        return nullptr;
    }
    return found;
}

SkelAnime* SkelAnimeOf(Actor* actor, const EnemyDef& def) {
    return reinterpret_cast<SkelAnime*>(reinterpret_cast<char*>(actor) + def.skelAnimeOffset);
}

static void RegisterVanillaEnemies() {
    EnemyDef def;

    def = {
        ACTOR_EN_TEST, ANY_PARAMS, { "Stalfos", 100, 12, 30, false, 9 }, Music::NORMAL, offsetof(EnTest, skelAnime)
    };
    def.aimHeight = 45.0f;
    def.idleAnim = gStalfosMiddleGuardAnim;
    def.attackAnim = gStalfosDownSlashAnim;
    def.hitFrame = 8.0f;
    def.scale = 0.015f;
    def.hurtAnim = gStalfosFlinchFromHitFrontAnim;
    def.deathAnim = gStalfosFallOverBackwardsAnim;
    def.attackVoice = NA_SE_EN_STAL_SAKEBI;
    def.attackSound = NA_SE_IT_SWORD_SWING_HARD;
    def.hurtVoice = NA_SE_EN_STAL_DAMAGE;
    def.deathVoice = NA_SE_EN_STAL_DEAD;
    def.tauntVoice = NA_SE_EN_STAL_WARAU;
    def.head = { { STALFOS_LIMB_HEAD, STALFOS_LIMB_JAW, STALFOS_LIMB_NECK_UPPER, STALFOS_LIMB_NECK_LOWER } };
    def.weapon = { { STALFOS_LIMB_UPPERARM_R, STALFOS_LIMB_FOREARM_R, STALFOS_LIMB_HAND_R, STALFOS_LIMB_SWORD,
                     STALFOS_LIMB_SHOULDER_ARMOR_R } };
    def.legs = { { STALFOS_LIMB_THIGH_L, STALFOS_LIMB_LOWERLEG_L, STALFOS_LIMB_ANKLE_L, STALFOS_LIMB_FOOT_L,
                   STALFOS_LIMB_THIGH_R, STALFOS_LIMB_LOWERLEG_R, STALFOS_LIMB_ANKLE_R, STALFOS_LIMB_FOOT_R } };
    RegisterEnemy(def);

    def = { ACTOR_EN_WF, ANY_PARAMS, { "Wolfos", 70, 10, 20, false, 14 }, Music::NORMAL, offsetof(EnWf, skelAnime) };
    def.aimHeight = 25.0f;
    def.idleAnim = gWolfosWaitingAnim;
    def.attackAnim = gWolfosSlashingAnim;
    def.hitFrame = 10.0f;
    def.hurtAnim = gWolfosDamagedAnim;
    def.deathAnim = gWolfosRearingUpFallingOverAnim;
    def.attackVoice = NA_SE_EN_WOLFOS_ATTACK;
    def.hurtVoice = NA_SE_EN_WOLFOS_DAMAGE;
    def.deathVoice = NA_SE_EN_WOLFOS_DEAD;
    def.tauntVoice = NA_SE_EN_WOLFOS_CRY;
    def.head = { { WOLFOS_LIMB_HEAD, WOLFOS_LIMB_EYES } };
    def.weapon = { { WOLFOS_LIMB_FRONT_RIGHT_UPPER_LEG, WOLFOS_LIMB_FRONT_RIGHT_LOWER_LEG, WOLFOS_LIMB_FRONT_RIGHT_CLAW,
                     WOLFOS_LIMB_FRONT_LEFT_UPPER_LEG, WOLFOS_LIMB_FRONT_LEFT_LOWER_LEG,
                     WOLFOS_LIMB_FRONT_LEFT_CLAW } };
    def.legs = { { WOLFOS_LIMB_BACK_LEFT_THIGH, WOLFOS_LIMB_BACK_LEFT_SHIN, WOLFOS_LIMB_BACK_LEFT_PASTERN,
                   WOLFOS_LIMB_BACK_LEFT_PAW, WOLFOS_LIMB_BACK_RIGHT_THIGH, WOLFOS_LIMB_BACK_RIGHT_SHIN,
                   WOLFOS_LIMB_BACK_RIGHT_PASTERN, WOLFOS_LIMB_BACK_RIGHT_PAW } };
    RegisterEnemy(def);

    def = { ACTOR_EN_ZF, ANY_PARAMS, { "Lizalfos", 70, 10, 25, false, 12 }, Music::NORMAL, offsetof(EnZf, skelAnime) };
    def.idleAnim = gZfCryingAnim;
    def.attackAnim = gZfSlashAnim;
    def.hitFrame = 10.0f;
    def.hurtAnim = gZfKnockedBackAnim;
    def.deathAnim = gZfDyingAnim;
    def.attackVoice = NA_SE_EN_RIZA_ATTACK;
    def.attackSound = NA_SE_IT_SWORD_SWING_HARD;
    def.hurtVoice = NA_SE_EN_RIZA_DAMAGE;
    def.deathVoice = NA_SE_EN_RIZA_DEAD;
    def.tauntVoice = NA_SE_EN_RIZA_CRY;
    def.head = { { ENZF_LIMB_HEAD, ENZF_LIMB_JAW, ENZF_LIMB_NECK } };
    def.weapon = { { ENZF_LIMB_RIGHT_UPPER_ARM, ENZF_LIMB_RIGHT_FOREARM, ENZF_LIMB_SWORD } };
    def.legs = { { ENZF_LIMB_RIGHT_THIGH, ENZF_LIMB_RIGHT_SHIN, ENZF_LIMB_RIGHT_FOOT, ENZF_LIMB_LEFT_THIGH,
                   ENZF_LIMB_LEFT_SHIN, ENZF_LIMB_LEFT_FOOT } };
    RegisterEnemy(def);
    def.params = ENZF_TYPE_DINOLFOS;
    def.stats = { "Dinolfos", 110, 16, 30, false, 11 };
    RegisterEnemy(def);
    def.stats = { "Lizalfos", 110, 12, 30, false, 12 };
    def.music = Music::BOSS;
    def.params = ENZF_TYPE_LIZALFOS_MINIBOSS_A;
    RegisterEnemy(def);
    def.params = ENZF_TYPE_LIZALFOS_MINIBOSS_B;
    RegisterEnemy(def);

    def = { ACTOR_EN_MB, ANY_PARAMS, { "Moblin", 90, 12, 20, true, 7 }, Music::NORMAL, offsetof(EnMb, skelAnime) };
    def.aimHeight = 80.0f;
    def.idleAnim = gEnMbSpearStandStillAnim;
    def.attackAnim = gEnMbSpearChargeAnim;
    def.hurtAnim = gEnMbSpearDamagedFromFrontAnim;
    def.attackVoice = NA_SE_EN_MORIBLIN_ATTACK;
    def.attackSound = NA_SE_EN_MORIBLIN_SPEAR_AT;
    def.hurtVoice = NA_SE_EN_MORIBLIN_VOICE;
    def.deathVoice = NA_SE_EN_MORIBLIN_DEAD;
    def.tauntVoice = NA_SE_EN_MORIBLIN_VOICE;
    // Moblin limbs: 7 head, 9 to 13 left arm and weapon, 20 to 28 legs
    def.head = { { 7, 8 } };
    def.weapon = { { 9, 10, 11, 12, 13 } };
    def.legs = { { 20, 21, 22, 23, 24, 25, 26, 27, 28 } };
    RegisterEnemy(def);
    def.params = 0;
    def.stats = { "Club Moblin", 140, 20, 40, true, 6, Counter::DODGE_ONLY };
    def.idleAnim = gEnMbClubStandStillClubDownAnim;
    def.attackAnim = gEnMbClubStrikeDownAnim;
    def.hitFrame = 6.0f;
    def.hurtAnim = gEnMbClubDamagedKneelAnim;
    def.deathAnim = gEnMbClubFallOnItsBackAnim;
    def.attackSound = NA_SE_EN_MONBLIN_HAM_DOWN;
    def.music = Music::BOSS;
    RegisterEnemy(def);

    def = { ACTOR_EN_RD,
            ANY_PARAMS,
            { "ReDead", 90, 14, 10, false, 5, Counter::DODGE_ONLY },
            Music::NORMAL,
            offsetof(EnRd, skelAnime) };
    def.aimHeight = 50.0f;
    def.idleAnim = gGibdoRedeadIdleAnim;
    def.attackAnim = gGibdoRedeadGrabStartAnim;
    def.hurtAnim = gGibdoRedeadDamageAnim;
    def.deathAnim = gGibdoRedeadDeathAnim;
    def.attackVoice = NA_SE_EN_REDEAD_ATTACK;
    def.hurtVoice = NA_SE_EN_REDEAD_DAMAGE;
    def.deathVoice = NA_SE_EN_REDEAD_DEAD;
    def.head = { {}, { gRedeadHeadDL, gGibdoHeadDL } };
    def.weapon = { {},
                   { gRedeadRightUpperArmDL, gRedeadRightForearmDL, gRedeadRightHandDL, gGibdoRightUpperArmDL,
                     gGibdoRightForearmDL, gGibdoRightHandDL } };
    def.legs = { {},
                 { gRedeadLeftThighDL, gRedeadLeftShinDL, gRedeadLeftFootDL, gRedeadRightThighDL, gRedeadRightShinDL,
                   gRedeadRightFootDL, gGibdoLeftThighDL, gGibdoLeftShinDL, gGibdoLeftFootDL, gGibdoRightThighDL,
                   gGibdoRightShinDL, gGibdoRightFootDL } };
    RegisterEnemy(def);

    def = { ACTOR_EN_IK,
            ANY_PARAMS,
            { "Iron Knuckle", 160, 24, 50, true, 4, Counter::DODGE_ONLY },
            Music::BOSS,
            offsetof(EnIk, skelAnime) };
    def.aimHeight = 65.0f;
    def.idleAnim = object_ik_Anim_00DD50;
    def.idleSpeed = 0.0f;
    def.attackAnim = gIronKnuckleVerticalAttackAnim;
    def.hitFrame = 20.0f;
    def.hurtAnim = gIronKnuckleFrontHitAnim;
    def.deathAnim = gIronKnuckleDeathAnim;
    def.attackSound = NA_SE_EN_IRONNACK_SWING_AXE;
    def.hurtVoice = NA_SE_EN_IRONNACK_DAMAGE;
    def.deathVoice = NA_SE_EN_IRONNACK_DEAD;
    def.armored = true;
    def.head = {
        {}, { gIronKnuckleHelmetDL, gIronKnuckleGerudoHeadDL, gIronKnuckleHelmetMarkingDL, gIronKnuckleNabooruHelmetDL }
    };
    def.weapon = { {}, { gIronKnuckleAxeDL } };
    // Nabooru has a story fight of her own
    def.canFight = [](Actor* actor) { return (actor->params & 0xFF) != 0; };
    RegisterEnemy(def);

    def = { ACTOR_EN_DEKUBABA,
            ANY_PARAMS,
            { "Deku Baba", 40, 8, 10, false, 10 },
            Music::NORMAL,
            offsetof(EnDekubaba, skelAnime) };
    def.aimHeight = 5.0f;
    def.idleAnim = gDekuBabaFastChompAnim;
    def.attackAnim = gDekuBabaPauseChompAnim;
    def.attackVoice = NA_SE_EN_DEKU_JR_ATTACK;
    def.hurtVoice = NA_SE_EN_DEKU_DAMAGE;
    def.deathVoice = NA_SE_EN_DEKU_JR_DEAD;
    def.tauntVoice = NA_SE_EN_DEKU_JR_MOUTH;
    def.head = { {}, { gDekuBabaUpperJawDL, gDekuBabaLowerJawDL } };
    def.weapon = def.head;
    RegisterEnemy(def);

    def = {
        ACTOR_EN_TITE, ANY_PARAMS, { "Tektite", 40, 8, 10, false, 12 }, Music::NORMAL, offsetof(EnTite, skelAnime)
    };
    def.aimHeight = 20.0f;
    def.idleAnim = object_tite_Anim_0012E4;
    def.attackAnim = object_tite_Anim_00083C;
    def.attackVoice = NA_SE_EN_STAL_JUMP;
    def.hurtVoice = NA_SE_EN_TEKU_DAMAGE;
    def.deathVoice = NA_SE_EN_TEKU_DEAD;
    RegisterEnemy(def);

    def = {
        ACTOR_EN_FIREFLY, ANY_PARAMS, { "Keese", 20, 4, 0, false, 15 }, Music::NORMAL, offsetof(EnFirefly, skelAnime)
    };
    def.aimHeight = 10.0f;
    def.idleAnim = gKeeseFlyAnim;
    def.attackAnim = gKeeseFlyAnim;
    def.attackVoice = NA_SE_EN_FFLY_ATTACK;
    def.deathVoice = NA_SE_EN_FFLY_DEAD;
    def.tauntVoice = NA_SE_EN_FFLY_FLY;
    def.height = 45.0f;
    RegisterEnemy(def);

    def = { ACTOR_EN_OKUTA, 0, { "Octorok", 40, 8, 0, false, 8 }, Music::NORMAL, offsetof(EnOkuta, skelAnime) };
    def.aimHeight = 20.0f;
    def.idleAnim = gOctorokFloatAnim;
    def.attackAnim = gOctorokShootAnim;
    def.hitFrame = 6.0f;
    def.hurtAnim = gOctorokHitAnim;
    def.deathAnim = gOctorokDieAnim;
    def.attackSound = NA_SE_EN_NUTS_THROW;
    def.deathVoice = NA_SE_EN_OCTAROCK_DEAD1;
    RegisterEnemy(def);
}

static RegisterShipInitFunc initFunc(RegisterVanillaEnemies);

} // namespace FearHunger
