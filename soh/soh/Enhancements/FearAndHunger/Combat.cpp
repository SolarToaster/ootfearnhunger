// Hooks the turn-based combat and limb loss into the game, for adult Link only
#include <algorithm>
#include <memory>
#include <vector>

#include "Arena.h"
#include "Enemies.h"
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
#include "src/overlays/actors/ovl_En_Okuta/z_en_okuta.h"
extern PlayState* gPlayState;
void Player_UseItem(PlayState* play, Player* player, s32 item);
s8 Player_ItemToItemAction(s32 item);
}

namespace FearHunger {

constexpr size_t MAX_FOES = 4;

static Body sBody;
static Loadout sLoadout;
static std::unique_ptr<Battle> sBattle;
static bool sEnabled = true;
static int sCooldown = 0;
static int sStickHeld = 0;
static int sHitDelay = 0;

const Battle* GetBattle() {
    return Arena::IsReady() ? sBattle.get() : nullptr;
}

const Body& GetBody() {
    return sBody;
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
        case Sound::OPEN:
            Sfx_PlaySfxCentered(NA_SE_SY_WIN_OPEN);
            break;
        case Sound::ARROW:
            Sfx_PlaySfxCentered(NA_SE_IT_ARROW_SHOT);
            break;
        case Sound::EXPLODE:
            Sfx_PlaySfxCentered(NA_SE_IT_BOMB_IGNIT);
            break;
        case Sound::BREAK:
            Sfx_PlaySfxCentered(NA_SE_IT_WOODSTICK_BROKEN);
            break;
        case Sound::FLASH:
            Sfx_PlaySfxCentered(NA_SE_IT_DEKU);
            break;
        case Sound::THROW:
            Sfx_PlaySfxCentered(NA_SE_IT_BOOMERANG_THROW);
            break;
        case Sound::CHAIN:
            Sfx_PlaySfxCentered(NA_SE_IT_HOOKSHOT_CHAIN);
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

// A hit can start a fight in mid-air, as with a jump attack; it is then fought on the ground below
static bool CanStartBattle(Player* player, bool fromHit) {
    u32 busy = PLAYER_STATE1_DEAD | PLAYER_STATE1_ON_HORSE | PLAYER_STATE1_IN_WATER | PLAYER_STATE1_CLIMBING_LADDER |
               PLAYER_STATE1_HANGING_OFF_LEDGE;
    if (!fromHit) {
        busy |= PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL;
    }

    return sEnabled && sBattle == nullptr && !Arena::IsActive() && sCooldown == 0 && LINK_IS_ADULT &&
           gSaveContext.health > 0 && GameInteractor::IsPlayerInControl() && !GameInteractor::IsGameplayPaused() &&
           gPlayState->transitionTrigger == TRANS_TRIGGER_OFF && !(player->stateFlags1 & busy) &&
           (fromHit || (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND));
}

static int StickDirection(const ::Input* pad) {
    return pad->rel.stick_y > 40 ? 1 : (pad->rel.stick_y < -40 ? -1 : 0);
}

static bool CanFight(Player* player, Actor* actor, float distance, float height) {
    return FindEnemy(actor) != nullptr && actor->init == nullptr && actor->update != nullptr &&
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

static bool Owns(s32 item) {
    return INV_CONTENT(item) == item;
}

// Everything in Link's inventory that is any use in a fight, the equipped sword first
static Loadout BuildLoadout() {
    Loadout loadout;
    std::vector<std::pair<s32, Weapon>> swords;

    if (CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_KOKIRI)) {
        swords.push_back({ ITEM_SWORD_KOKIRI, { "Kokiri Sword", 15 } });
    }
    if (CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER)) {
        swords.push_back({ ITEM_SWORD_MASTER, { "Master Sword", 22 } });
    }
    if (CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BIGGORON) && gSaveContext.swordHealth > 0) {
        swords.push_back({ ITEM_SWORD_BGS, gSaveContext.bgsFlag ? Weapon{ "Biggoron Sword", 32, 0, false, true }
                                                                : Weapon{ "Giant's Knife", 28, 0, false, true } });
    }
    std::stable_partition(swords.begin(), swords.end(), [](const auto& sword) { return sword.first == B_BTN_ITEM; });
    for (const auto& sword : swords) {
        loadout.weapons.push_back(sword.second);
    }

    if (Owns(ITEM_STICK) && AMMO(ITEM_STICK) > 0) {
        loadout.weapons.push_back({ "Deku Stick", 12, 12, true });
        loadout.sticks = AMMO(ITEM_STICK);
    }
    loadout.bow = Owns(ITEM_BOW);
    loadout.arrows = loadout.bow ? AMMO(ITEM_BOW) : 0;
    loadout.bombs = Owns(ITEM_BOMB) ? AMMO(ITEM_BOMB) : 0;
    loadout.bombchus = Owns(ITEM_BOMBCHU) ? AMMO(ITEM_BOMBCHU) : 0;
    loadout.nuts = Owns(ITEM_NUT) ? AMMO(ITEM_NUT) : 0;
    loadout.boomerang = Owns(ITEM_BOOMERANG);
    loadout.hookshot = INV_CONTENT(ITEM_HOOKSHOT) == ITEM_HOOKSHOT || INV_CONTENT(ITEM_HOOKSHOT) == ITEM_LONGSHOT;
    loadout.magic = gSaveContext.magicLevel > 0 ? gSaveContext.magic : 0;
    loadout.magicMax = gSaveContext.magicLevel > 0 ? gSaveContext.magicCapacity : 0;
    loadout.fireArrows = loadout.bow && Owns(ITEM_ARROW_FIRE);
    loadout.iceArrows = loadout.bow && Owns(ITEM_ARROW_ICE);
    loadout.lightArrows = loadout.bow && Owns(ITEM_ARROW_LIGHT);
    loadout.dinsFire = Owns(ITEM_DINS_FIRE);
    loadout.nayrusLove = Owns(ITEM_NAYRUS_LOVE);
    loadout.faroresWind = Owns(ITEM_FARORES_WIND);

    for (int slot = SLOT_BOTTLE_1; slot <= SLOT_BOTTLE_4; slot++) {
        switch (gSaveContext.inventory.items[slot]) {
            case ITEM_POTION_RED:
                loadout.bottles.push_back({ Drink::RED_POTION, slot });
                break;
            case ITEM_POTION_GREEN:
                loadout.bottles.push_back({ Drink::GREEN_POTION, slot });
                break;
            case ITEM_POTION_BLUE:
                loadout.bottles.push_back({ Drink::BLUE_POTION, slot });
                break;
            case ITEM_MILK_BOTTLE:
                loadout.bottles.push_back({ Drink::MILK, slot });
                break;
            case ITEM_MILK_HALF:
                loadout.bottles.push_back({ Drink::HALF_MILK, slot });
                break;
            case ITEM_FAIRY:
                loadout.bottles.push_back({ Drink::FAIRY, slot });
                break;
        }
    }
    return loadout;
}

// Arrows, sticks, bombs and nuts used in the fight come out of the inventory
static void SpendAmmo(const Loadout& before) {
    Inventory_ChangeAmmo(ITEM_BOW, sLoadout.arrows - before.arrows);
    Inventory_ChangeAmmo(ITEM_STICK, sLoadout.sticks - before.sticks);
    Inventory_ChangeAmmo(ITEM_BOMB, sLoadout.bombs - before.bombs);
    Inventory_ChangeAmmo(ITEM_BOMBCHU, sLoadout.bombchus - before.bombchus);
    Inventory_ChangeAmmo(ITEM_NUT, sLoadout.nuts - before.nuts);

    if (sLoadout.magic != before.magic) {
        gSaveContext.magic = sLoadout.magic;
    }
    for (const Bottle& bottle : sLoadout.bottles) {
        u8 item = ITEM_BOTTLE;
        if (!bottle.empty) {
            item = bottle.drink == Drink::HALF_MILK ? ITEM_MILK_HALF : gSaveContext.inventory.items[bottle.slot];
        }
        if (gSaveContext.inventory.items[bottle.slot] != item) {
            gSaveContext.inventory.items[bottle.slot] = item;
            // The C buttons show bottles too
            for (int button = 1; button < 8; button++) {
                if (gSaveContext.equips.cButtonSlots[button - 1] == bottle.slot) {
                    gSaveContext.equips.buttonItems[button] = item;
                }
            }
        }
    }
}

static void StartBattle(Player* player, std::vector<Actor*> foes, Opening opening) {
    for (Actor* actor : EnemiesNear(player)) {
        if (foes.size() < MAX_FOES && std::find(foes.begin(), foes.end(), actor) == foes.end() &&
            (actor->flags & ACTOR_FLAG_ATTENTION_ENABLED) && CanFight(player, actor, 400.0f, 150.0f)) {
            foes.push_back(actor);
        }
    }

    std::vector<EnemyStats> stats;
    Music music = Music::NORMAL;
    for (Actor* actor : foes) {
        const EnemyDef* def = FindEnemy(actor);
        stats.push_back(def->stats);
        if (def->music == Music::BOSS) {
            music = Music::BOSS;
        }
    }

    sLoadout = BuildLoadout();
    sBattle = std::make_unique<Battle>(
        sBody, sLoadout, stats, [](int n) { return static_cast<int>(ShipUtils::RandomDouble() * n) % n; }, opening);
    // Still holding forward from running must not move the cursor
    sStickHeld = StickDirection(&gPlayState->state.input[0]);
    player->linearVelocity = 0.0f;
    player->actor.speedXZ = 0.0f;
    Arena::Begin(foes, music);
}

// A boss fight starts as soon as its intro is over
static void LookForBoss(Player* player) {
    for (Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_BOSS].head; actor != nullptr; actor = actor->next) {
        const EnemyDef* def = FindEnemy(actor);
        if (def != nullptr && def->introOver != nullptr && def->introOver(actor) &&
            CanFight(player, actor, 100000.0f, 100000.0f)) {
            StartBattle(player, { actor }, Opening::BY_SPEED);
            return;
        }
    }
}

static Actor* NearestOctorok(Actor* near) {
    Actor* nearest = nullptr;
    float best = 1500.0f;

    for (Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_ENEMY].head; actor != nullptr; actor = actor->next) {
        float distance = Actor_WorldDistXZToActor(near, actor);
        if (actor->id == ACTOR_EN_OKUTA && actor->params == 0 && distance < best) {
            nearest = actor;
            best = distance;
        }
    }
    return nearest;
}

// The enemy behind a hit: the actor itself, the Octorok behind a seed, or whatever spawned a projectile
static Actor* FoeBehind(Actor* actor) {
    if (actor == nullptr) {
        return nullptr;
    }
    if (FindEnemy(actor) != nullptr) {
        return actor;
    }
    if (actor->id == ACTOR_EN_OKUTA && actor->params == 0x10) {
        return NearestOctorok(actor);
    }
    return actor->parent != nullptr && FindEnemy(actor->parent) != nullptr ? actor->parent : nullptr;
}

static Actor* NearestFoe(Player* player, float range) {
    Actor* nearest = nullptr;
    for (Actor* actor : EnemiesNear(player)) {
        float distance = Actor_WorldDistXZToActor(&player->actor, actor);
        if (CanFight(player, actor, range, 150.0f) && distance < range) {
            nearest = actor;
            range = distance;
        }
    }
    return nearest;
}

// Fights start only on contact. The side that lands a hit first takes the first turn, and the hit
// itself does no damage
static void WatchForHits(void* actorRef, bool* result) {
    Actor* actor = static_cast<Actor*>(actorRef);
    Player* player = GET_PLAYER(gPlayState);

    if (actor == &player->actor) {
        Actor* foe = nullptr;
        Opening opening = Opening::LINK_FIRST;
        // Link's sword landing counts before bumping into the enemy it hit
        for (ColliderQuad& quad : player->meleeWeaponQuads) {
            if (foe == nullptr && (quad.base.atFlags & AT_HIT) && !(quad.base.atFlags & AT_BOUNCED)) {
                foe = FoeBehind(quad.base.at);
            }
        }
        if (foe == nullptr) {
            opening = Opening::ENEMIES_FIRST;
        }
        if (foe == nullptr && (player->cylinder.base.acFlags & AC_HIT)) {
            foe = FoeBehind(player->cylinder.base.ac);
        }
        if (foe == nullptr && player->knockbackType != PLAYER_KNOCKBACK_NONE) {
            foe = NearestFoe(player, 200.0f);
        }
        if (foe == nullptr && (player->cylinder.base.ocFlags1 & OC1_HIT)) {
            foe = FoeBehind(player->cylinder.base.oc);
            opening = Opening::BY_SPEED;
        }
        if (foe == nullptr || !CanFight(player, foe, 2000.0f, 400.0f) || !CanStartBattle(player, true)) {
            return;
        }
        if (opening == Opening::ENEMIES_FIRST) {
            player->cylinder.base.acFlags &= ~AC_HIT;
            player->actor.colChkInfo.damage = 0;
            player->knockbackType = PLAYER_KNOCKBACK_NONE;
            player->knockbackDamage = 0;
        }
        StartBattle(player, { foe }, opening);
        return;
    }

    bool struck = actor->colChkInfo.damage > 0 || actor->colChkInfo.damageEffect != 0;
    if (struck && FindEnemy(actor) != nullptr && CanFight(player, actor, 2000.0f, 400.0f) &&
        CanStartBattle(player, true)) {
        actor->colChkInfo.damage = 0;
        actor->colChkInfo.damageEffect = 0;
        StartBattle(player, { actor }, Opening::LINK_FIRST);
        // It doesn't get to react to the hit
        *result = false;
    }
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
    input.holdUp = CHECK_BTN_ALL(pad->cur.button, BTN_DUP) || pad->rel.stick_y > 40;
    input.holdLeft = CHECK_BTN_ALL(pad->cur.button, BTN_DLEFT) || pad->rel.stick_x < -40;
    input.holdRight = CHECK_BTN_ALL(pad->cur.button, BTN_DRIGHT) || pad->rel.stick_x > 40;
    return input;
}

// How long after the move starts the blow lands
static int HitDelay(Event event) {
    switch (event) {
        case Event::SWORD:
        case Event::PUNCH:
        case Event::SHIELD_STRIKE:
        case Event::KICK:
        case Event::HEADBUTT:
        case Event::BOOMERANG:
            return 10;
        case Event::BOW:
            return 8;
        case Event::FLURRY_RIGHT:
        case Event::FLURRY_OVERHEAD:
        case Event::FLURRY_LEFT:
        case Event::FLURRY_STAB:
            return 4;
        case Event::BOMB:
        case Event::BOMBCHU:
        case Event::DINS_FIRE:
            return 16;
        default:
            return 0;
    }
}

static void RunBattle(Player* player) {
    std::vector<int> before;
    for (const Foe& foe : sBattle->Foes()) {
        before.push_back(foe.hp);
    }

    Loadout ammoBefore = sLoadout;
    FearHunger::Input input = ReadInput(&gPlayState->state.input[0]);
    // How the enemy's real swing met Link in the arena
    Defense defense = Arena::TakeDefense();
    if (sBattle->GetPhase() == Phase::DEFEND) {
        input.defense = defense;
    }
    StepResult result = sBattle->Step(input);
    // The arena plays swings and hits as they happen on screen
    bool animated =
        HitDelay(result.event) > 0 || result.event == Event::JUMP_SLASH || result.event == Event::SHIELD_BASH;
    if (!(animated && (result.sound == Sound::SWING || result.sound == Sound::HIT))) {
        PlaySound(result.sound);
    }
    if (result.sound == Sound::OPEN) {
        Arena::NewTurn();
    }
    SpendAmmo(ammoBefore);
    bool explosive = false;
    if (result.event != Event::NONE) {
        // Each swing of a Flurry comes faster
        float speed = 1.0f + 0.15f * static_cast<float>(std::min(sBattle->FlurryHits(), 10));
        Arena::OnEvent(result.event, result.foe, speed);
        sHitDelay = HitDelay(result.event);
        explosive = result.event == Event::BOMB || result.event == Event::BOMBCHU || result.event == Event::DINS_FIRE;
    }

    for (int i = 0; i < static_cast<int>(before.size()); i++) {
        const Foe& foe = sBattle->Foes()[i];
        if (foe.hp < before[i]) {
            Arena::HitFoe(i, !foe.Alive(), sHitDelay, explosive);
        }
    }

    Phase phase = sBattle->GetPhase();
    if (phase == Phase::DEFEND) {
        Arena::UpdateDefend(sBattle->Attacker(), sBattle->Timer(), sBattle->Glint(), sBattle->Impact(),
                            sBattle->AttackCounter());
    } else {
        Arena::UpdateDefend(-1, 0, 0, 0, Counter::EITHER);
    }
    Arena::SetGuarding(sBattle->IsGuarding());
    if (phase == Phase::MENU) {
        Arena::ReleasePull();
    }
    Arena::SetReticles(sBattle->SelectedFoe(), phase == Phase::DEFEND || phase == Phase::RALLY ? 0 : -1);
    if (phase == Phase::TARGET) {
        Arena::SetGlow(sBattle->SelectedFoe(), sBattle->Cursor());
    } else {
        Arena::SetGlow(sBattle->SelectedFoe(), -1);
    }

    if (result.heal > 0) {
        Health_ChangeBy(gPlayState, result.heal);
    }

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
        // Let the last death play out first
        if (!Arena::Settled()) {
            return;
        }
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
    }
    if (CanStartBattle(player, false)) {
        LookForBoss(player);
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
    COND_HOOK(ShouldActorUpdate, true, WatchForHits);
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

    // Hurt legs slow Link down
    COND_VB_SHOULD(VB_PLAYER_MODIFY_RUN_SPEED, true, {
        va_arg(args, Player*);
        f32* speedTarget = va_arg(args, f32*);
        if (LINK_IS_ADULT) {
            *speedTarget *= sBody.MoveFactor();
        }
    });

    COND_VB_SHOULD(VB_PLAY_LOW_HEALTH_ALARM, true, {
        static f32 volume = 0.35f;
        *should = false;
        Audio_PlaySfxGeneral(NA_SE_SY_HITPOINT_ALARM, &gSfxDefaultPos, 4, &gSfxDefaultFreqAndVolScale, &volume,
                             &gSfxDefaultReverb);
    });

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
