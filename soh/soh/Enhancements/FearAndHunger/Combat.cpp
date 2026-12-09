// Hooks the turn-based combat and limb loss into the game, for adult Link only
#include <memory>
#include <vector>

#include "Arena.h"
#include "Combat.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Notification/Notification.h"
#include "soh/ShipInit.hpp"
#include "soh/ShipUtils.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
void Player_UseItem(PlayState* play, Player* player, s32 item);
s8 Player_ItemToItemAction(s32 item);
}

namespace FearHunger {

constexpr size_t MAX_FOES = 3;

static Body sBody;
static std::unique_ptr<Battle> sBattle;
static bool sEnabled = true;
static int sCooldown = 0;
static int sStickHeld = 0;

const Battle* GetBattle() {
    return Arena::IsReady() ? sBattle.get() : nullptr;
}

const Body& GetBody() {
    return sBody;
}

static const EnemyStats* StatsFor(s16 actorId) {
    static const EnemyStats stalfos = { "Stalfos", 100, 12, 30 };
    static const EnemyStats wolfos = { "Wolfos", 70, 10, 20 };
    static const EnemyStats lizalfos = { "Lizalfos", 70, 10, 25 };
    static const EnemyStats moblin = { "Moblin", 90, 12, 20 };
    static const EnemyStats redead = { "ReDead", 90, 14, 10 };
    static const EnemyStats knuckle = { "Iron Knuckle", 160, 24, 50 };
    static const EnemyStats baba = { "Deku Baba", 40, 8, 10 };
    static const EnemyStats skulltula = { "Skulltula", 50, 8, 10 };
    static const EnemyStats tektite = { "Tektite", 40, 8, 10 };
    static const EnemyStats keese = { "Keese", 20, 4, 0 };

    switch (actorId) {
        case ACTOR_EN_TEST:
            return &stalfos;
        case ACTOR_EN_WF:
            return &wolfos;
        case ACTOR_EN_ZF:
            return &lizalfos;
        case ACTOR_EN_MB:
            return &moblin;
        case ACTOR_EN_RD:
            return &redead;
        case ACTOR_EN_IK:
            return &knuckle;
        case ACTOR_EN_DEKUBABA:
            return &baba;
        case ACTOR_EN_ST:
            return &skulltula;
        case ACTOR_EN_TITE:
            return &tektite;
        case ACTOR_EN_FIREFLY:
            return &keese;
        default:
            return nullptr;
    }
}

static void PlaySound(Sound sound) {
    switch (sound) {
        case Sound::CURSOR:
            Sfx_PlaySfxCentered(NA_SE_SY_CURSOR);
            break;
        case Sound::CONFIRM:
            Sfx_PlaySfxCentered(NA_SE_SY_DECIDE);
            break;
        case Sound::CANCEL:
            Sfx_PlaySfxCentered(NA_SE_SY_CANCEL);
            break;
        case Sound::DENIED:
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
            break;
        case Sound::SWING:
            Sfx_PlaySfxCentered(NA_SE_IT_SWORD_SWING);
            break;
        case Sound::HIT:
            Sfx_PlaySfxCentered(NA_SE_IT_SWORD_STRIKE);
            break;
        case Sound::PARRY:
            Sfx_PlaySfxCentered(NA_SE_IT_SHIELD_REFLECT_SW);
            break;
        case Sound::HURT:
            Sfx_PlaySfxCentered(NA_SE_PL_BODY_HIT);
            break;
        case Sound::TELL:
            Sfx_PlaySfxCentered(NA_SE_SY_ATTENTION_ON);
            break;
        case Sound::NONE:
            break;
    }
}

static void Notify(const char* message) {
    Notification::Emit({ .message = message, .remainingTime = 4.0f });
}

static void EndBattle(int cooldown) {
    sBattle.reset();
    sCooldown = cooldown;
}

static bool CanStartBattle(Player* player) {
    const u32 busy = PLAYER_STATE1_DEAD | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_IN_WATER |
                     PLAYER_STATE1_CLIMBING_LADDER | PLAYER_STATE1_HANGING_OFF_LEDGE | PLAYER_STATE1_JUMPING |
                     PLAYER_STATE1_FREEFALL;

    return sEnabled && sCooldown == 0 && gSaveContext.health > 0 && GameInteractor::IsPlayerInControl() &&
           !GameInteractor::IsGameplayPaused() && gPlayState->transitionTrigger == TRANS_TRIGGER_OFF &&
           !(player->stateFlags1 & busy) && (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND);
}

static int StickDirection(const ::Input* pad) {
    return pad->rel.stick_y > 40 ? 1 : (pad->rel.stick_y < -40 ? -1 : 0);
}

static bool CanFight(Player* player, Actor* actor, float distance, float height) {
    // The Iron Knuckle that is Nabooru has a story fight of her own
    if (actor->id == ACTOR_EN_IK && (actor->params & 0xFF) == 0) {
        return false;
    }
    return StatsFor(actor->id) != nullptr && actor->init == nullptr && actor->update != nullptr &&
           actor->draw != nullptr && actor->colChkInfo.health > 0 &&
           Actor_WorldDistXZToActor(&player->actor, actor) <= distance &&
           ABS(actor->world.pos.y - player->actor.world.pos.y) <= height;
}

static std::vector<Actor*> EnemiesNear(Player* player) {
    std::vector<Actor*> nearby;

    for (int category : { ACTORCAT_ENEMY, ACTORCAT_BOSS }) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[category].head; actor != nullptr; actor = actor->next) {
            nearby.push_back(actor);
        }
    }
    return nearby;
}

// One enemy close by starts the fight, and others in sight of it join
static void LookForEnemy(Player* player) {
    std::vector<Actor*> nearby = EnemiesNear(player);
    std::vector<Actor*> foes;

    for (Actor* actor : nearby) {
        if (CanFight(player, actor, 200.0f, 120.0f)) {
            foes.push_back(actor);
            break;
        }
    }
    if (foes.empty()) {
        return;
    }
    for (Actor* actor : nearby) {
        if (foes.size() < MAX_FOES && actor != foes[0] && (actor->flags & ACTOR_FLAG_ATTENTION_ENABLED) &&
            CanFight(player, actor, 400.0f, 150.0f)) {
            foes.push_back(actor);
        }
    }

    std::vector<EnemyStats> stats;
    for (Actor* actor : foes) {
        stats.push_back(*StatsFor(actor->id));
    }

    sBattle = std::make_unique<Battle>(sBody, stats,
                                       [](int n) { return static_cast<int>(ShipUtils::RandomDouble() * n) % n; });
    // Still holding forward from running must not move the cursor
    sStickHeld = StickDirection(&gPlayState->state.input[0]);
    player->linearVelocity = 0.0f;
    player->actor.speedXZ = 0.0f;
    Arena::Begin(foes);
    PlaySound(Sound::TELL);
}

static Input ReadInput(const ::Input* pad) {
    int stick = StickDirection(pad);
    bool stickMoved = stick != sStickHeld;
    sStickHeld = stick;

    FearHunger::Input input;
    input.up = CHECK_BTN_ALL(pad->press.button, BTN_DUP) || (stickMoved && stick > 0);
    input.down = CHECK_BTN_ALL(pad->press.button, BTN_DDOWN) || (stickMoved && stick < 0);
    input.a = CHECK_BTN_ALL(pad->press.button, BTN_A);
    input.b = CHECK_BTN_ALL(pad->press.button, BTN_B);
    return input;
}

static void RunBattle(Player* player) {
    std::vector<int> before;
    for (const Foe& foe : sBattle->Foes()) {
        before.push_back(foe.hp);
    }

    StepResult result = sBattle->Step(ReadInput(&gPlayState->state.input[0]));
    PlaySound(result.sound);

    for (int i = 0; i < static_cast<int>(before.size()); i++) {
        const Foe& foe = sBattle->Foes()[i];
        if (foe.hp < before[i]) {
            Arena::FlashFoe(i);
            if (!foe.Alive()) {
                Arena::KillFoe(i);
            }
        }
    }

    Phase phase = sBattle->GetPhase();
    Arena::SetAttacker(phase == Phase::DEFEND || phase == Phase::DEFEND_RESULT ? sBattle->Attacker() : -1);
    Arena::HighlightFoe(sBattle->SelectedFoe());

    if (result.damage > 0) {
        Health_ChangeBy(gPlayState, -result.damage);
        Player_PlaySfx(&player->actor, NA_SE_VO_LI_DAMAGE_S);

        if (gSaveContext.health <= 0) {
            sBody = Body();
            Arena::Reset(true);
            EndBattle(60);
            return;
        }
    }

    if (phase == Phase::WON) {
        Notify("Victory");
        player->invincibilityTimer = -20;
        Arena::Leave();
        EndBattle(20);
    } else if (phase == Phase::FLED) {
        Notify("Run!");
        player->invincibilityTimer = -100;
        Arena::Leave();
        EndBattle(100);
    }
}

// Hold L and press a D-pad direction
static void TestControls(const ::Input* pad) {
    if (!CHECK_BTN_ALL(pad->cur.button, BTN_L)) {
        return;
    }

    if (CHECK_BTN_ALL(pad->press.button, BTN_DUP)) {
        sEnabled = !sEnabled;
        Notify(sEnabled ? "Turn-based combat ON" : "Turn-based combat OFF");
    } else if (CHECK_BTN_ALL(pad->press.button, BTN_DDOWN)) {
        GameInteractor::RawAction::SpawnEnemyWithOffset(ACTOR_EN_TEST, 2);
        sCooldown = 60;
    } else if (CHECK_BTN_ALL(pad->press.button, BTN_DLEFT)) {
        sBody.hp[ARM_LEFT] = sBody.Has(ARM_LEFT) ? 0 : LIMB_MAX_HP;
        Sfx_PlaySfxCentered(NA_SE_SY_DECIDE);
    } else if (CHECK_BTN_ALL(pad->press.button, BTN_DRIGHT)) {
        sBody = Body();
        gSaveContext.health = gSaveContext.healthCapacity;
        Notify("Limbs and hearts restored");
    }
}

static void OnFrame() {
    if (!GameInteractor::IsSaveLoaded(true) || gPlayState->pauseCtx.state != 0 ||
        gPlayState->pauseCtx.debugState != 0 || !LINK_IS_ADULT) {
        return;
    }

    Player* player = GET_PLAYER(gPlayState);

    if (Arena::IsActive()) {
        Arena::Update();
        if (sBattle != nullptr && Arena::IsReady()) {
            RunBattle(player);
        }
        return;
    }

    TestControls(&gPlayState->state.input[0]);

    if (sCooldown > 0) {
        sCooldown--;
    } else if (CanStartBattle(player)) {
        LookForEnemy(player);
    }
}

static bool IsItemBlocked(s32 itemAction) {
    if (!LINK_IS_ADULT) {
        return false;
    }
    if (Player_ActionToMeleeWeapon(itemAction) != 0) {
        return !sBody.Has(ARM_LEFT);
    }

    bool needsBothArms = (itemAction >= PLAYER_IA_BOW && itemAction <= PLAYER_IA_LONGSHOT) ||
                         itemAction == PLAYER_IA_OCARINA_FAIRY || itemAction == PLAYER_IA_OCARINA_OF_TIME;
    return needsBothArms && sBody.ArmCount() < 2;
}

static void PutAwayBlockedItem() {
    Player* player = GET_PLAYER(gPlayState);

    if (!(player->stateFlags1 & PLAYER_STATE1_IN_CUTSCENE) && IsItemBlocked(player->heldItemAction)) {
        Player_UseItem(gPlayState, player, ITEM_NONE);
    }
}

static int LimbForModelPart(s32 limbIndex) {
    switch (limbIndex) {
        case PLAYER_LIMB_L_FOREARM:
        case PLAYER_LIMB_L_HAND:
            return ARM_LEFT;
        case PLAYER_LIMB_R_FOREARM:
        case PLAYER_LIMB_R_HAND:
            return ARM_RIGHT;
        case PLAYER_LIMB_L_SHIN:
        case PLAYER_LIMB_L_FOOT:
            return LEG_LEFT;
        case PLAYER_LIMB_R_SHIN:
        case PLAYER_LIMB_R_FOOT:
            return LEG_RIGHT;
        default:
            return NO_LIMB;
    }
}

static void HideLostLimbs(va_list originalArgs) {
    va_list args;
    va_copy(args, originalArgs);
    s32 limbIndex = va_arg(args, s32);
    Gfx** dList = va_arg(args, Gfx**);
    Player* player = (Player*)va_arg(args, void*);
    PlayState* play = va_arg(args, PlayState*);
    va_end(args);

    int limb = LimbForModelPart(limbIndex);

    if (LINK_IS_ADULT && player == GET_PLAYER(play) && limb != NO_LIMB && !sBody.Has(limb)) {
        *dList = nullptr;
    }
}

static void RegisterCombat() {
    COND_HOOK(OnGameFrameUpdate, true, OnFrame);
    COND_HOOK(OnPlayerUpdate, true, PutAwayBlockedItem);
    COND_HOOK(OnSceneInit, true, [](int16_t) {
        Arena::Reset(false);
        EndBattle(40);
    });
    COND_HOOK(OnLoadGame, true, [](int32_t) {
        Arena::Reset(false);
        EndBattle(40);
        sBody = Body();
    });

    COND_VB_SHOULD(VB_PLAYER_OVERRIDE_LIMB_DRAW, true, { HideLostLimbs(args); });
    COND_VB_SHOULD(VB_PLAYER_OVERRIDE_LIMB_DRAW_PAUSE, true, { HideLostLimbs(args); });

    COND_VB_SHOULD(VB_CHANGE_HELD_ITEM_AND_USE_ITEM, true, {
        int32_t item = va_arg(args, int32_t);

        if (IsItemBlocked(Player_ItemToItemAction(item))) {
            *should = false;
            Sfx_PlaySfxCentered(NA_SE_SY_ERROR);
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterCombat);

} // namespace FearHunger
