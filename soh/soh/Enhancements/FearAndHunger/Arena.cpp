// The fight takes place on the ground where Link stood, closed in by darkness, with everything else frozen
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "Arena.h"
#include "BattleMusic.h"
#include "Combat.h"
#include "Graveyard.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Enhancements/game-interactor/GameInteractor_Hooks.h"
#include "soh/ShipInit.hpp"
#include "soh/frame_interpolation.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "soh/framebuffer_effects.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "src/overlays/actors/ovl_En_Wf/z_en_wf.h"
#include "src/overlays/actors/ovl_En_Zf/z_en_zf.h"
#include "src/overlays/actors/ovl_En_Rd/z_en_rd.h"
#include "src/overlays/actors/ovl_En_Ik/z_en_ik.h"
#include "src/overlays/actors/ovl_En_Dekubaba/z_en_dekubaba.h"
#include "src/overlays/actors/ovl_En_Okuta/z_en_okuta.h"
extern PlayState* gPlayState;
int16_t OTRGetRectDimensionFromLeftEdge(float v);
int16_t OTRGetRectDimensionFromRightEdge(float v);
void EnDekubaba_DecideLunge(EnDekubaba* baba, PlayState* play);
void func_80838940(Player* player, LinkAnimationHeader* anim, f32 yVelocity, PlayState* play, u16 sfxId);
void func_80839F90(Player* player, PlayState* play);
void func_8008A994(InterfaceContext* interfaceCtx);
}

namespace FearHunger::Arena {

enum class Stage { NONE, ZOOM, ARRIVE, FIGHT, FADE_OUT, FADE_IN };

constexpr int ZOOM_FRAMES = 12;
constexpr int ARRIVE_FRAMES = 7;
constexpr int FADE_FRAMES = 6;
constexpr float FOE_DISTANCE = 140.0f;
constexpr float MELEE_DISTANCE = 60.0f;
constexpr int LUNGE_FRAMES = 22;
// How far Link can wander from his spot while defending
constexpr float LIVE_RADIUS = 160.0f;
// An R press this close before the shield is struck deflects and counters
constexpr int COUNTER_FRAMES = 6;
constexpr int GLINT_FRAMES = 4;
constexpr int STRIKE_SPHERES = 4;
// 0 to 1000; lower brings the darkness closer
constexpr s16 FOG_NEAR = 975;

struct Fighter {
    Actor* actor = nullptr;
    const EnemyDef* def = nullptr;
    bool alive = true;
    Vec3f slot = {};
    float step = 0.0f;
    float stepTarget = 0.0f;
    bool attacking = false;
    int hitTimer = -1;
    bool dies = false;
    bool explodes = false;
    bool dying = false;
    int dyingTimer = 0;
    bool reacting = false;
    // The weapon catching the light as the swing commits
    bool glinting = false;
    Color_RGB8 flash = {};

    // Put back if the actor survives
    PosRot home;
    PosRot world;
    Vec3s shapeRot;
    Vec3f scale;
    u32 flags;
    f32 floorHeight;
    CollisionPoly* floorPoly;
    SkelAnime* skelAnime = nullptr;
    SkelAnime savedSkelAnime;
    u8 zfAlpha;
    bool zfSheathed;
    EnDekubabaActionFunc babaAction;
    s16 babaStem[3];
    CollisionPoly* babaFloor;
    Vec3f okutaHeadScale;
};

static Stage sStage = Stage::NONE;
static int sTimer = 0;
static std::vector<Fighter> sFighters;
static std::vector<std::pair<Actor*, ActorFunc>> sHidden;
static bool sInArena = false;

static Vec3f sLinkPos;
static s16 sYaw;
static s16 sCamId = SUBCAM_NONE;
static u8 sPrevSunMoonDisabled;
static SkelAnime sLinkSkelAnime;
static s32 sLinkModelGroup;
static u8 sLinkModelAnimType;
static s32 sStanceModelGroup;

static bool sGuarding = false;
static bool sLinkActing = false;
static int sLungeFoe = -1;
static int sLungeTimer = 0;
static float sLungeStep = 0.0f;
static int sGlowFoe = -1;
static int sPulledTo = -1;
static s32 sActingModelGroup = -1;

// Real-time defence
static bool sLive = false;
static bool sWentLive = false;
static bool sLiveEnding = false;
static int sLiveAttacker = -1;
static int sLiveFrame = 0;
static int sLiveEndTimer = 0;
static int sRPressFrame = -100;
static int sDefendTimer = 0;
static int sGlint = 0;
static int sImpact = 0;
static bool sStrikeArmed = false;
static bool sStrikeLanded = false;
static Vec3f sStrikePoint = {};
static Defense sDefense = Defense::NONE;
static std::vector<Vec3f> sStrikePoints;
// Where Link stands from his spot, easing back after a defence
static Vec3f sLinkOffset = {};
static s16 sLinkYaw = 0;
static Vec3f sCamEye = {};
static Vec3f sCamAt = {};
static bool sCamPlaced = false;

static ColliderJntSph sStrike;
static ColliderJntSphElement sStrikeElements[STRIKE_SPHERES];
static ColliderJntSphElementInit sStrikeElementInit[STRIKE_SPHERES] = {
    { { ELEMTYPE_UNK0,
        { 0xFFCFFFFF, 0x00, 0x10 },
        { 0x00000000, 0x00, 0x00 },
        TOUCH_ON | TOUCH_SFX_NORMAL,
        BUMP_NONE,
        OCELEM_NONE },
      { 0, { { 0, 0, 0 }, 15 }, 100 } },
    { { ELEMTYPE_UNK0,
        { 0xFFCFFFFF, 0x00, 0x10 },
        { 0x00000000, 0x00, 0x00 },
        TOUCH_ON | TOUCH_SFX_NORMAL,
        BUMP_NONE,
        OCELEM_NONE },
      { 0, { { 0, 0, 0 }, 15 }, 100 } },
    { { ELEMTYPE_UNK0,
        { 0xFFCFFFFF, 0x00, 0x10 },
        { 0x00000000, 0x00, 0x00 },
        TOUCH_ON | TOUCH_SFX_NORMAL,
        BUMP_NONE,
        OCELEM_NONE },
      { 0, { { 0, 0, 0 }, 15 }, 100 } },
    { { ELEMTYPE_UNK0,
        { 0xFFCFFFFF, 0x00, 0x10 },
        { 0x00000000, 0x00, 0x00 },
        TOUCH_ON | TOUCH_SFX_NORMAL,
        BUMP_NONE,
        OCELEM_NONE },
      { 0, { { 0, 0, 0 }, 15 }, 100 } },
};
static ColliderJntSphInit sStrikeInit = {
    { COLTYPE_NONE, AT_ON | AT_TYPE_ENEMY, AC_NONE, OC1_NONE, OC2_NONE, COLSHAPE_JNTSPH },
    STRIKE_SPHERES,
    sStrikeElementInit,
};
static bool sStrikeReady = false;

static bool InPart(const PartLimbs& part, int limb, Gfx* dList);
static int sFlashTimer = 0;
static Color_RGB8 sFlashColor = { 255, 255, 255 };
static int sGlowPart = -1;

struct Reticle {
    int target = -1;
    float radius = 500.0f;
    u8 spin = 0;
};
static Reticle sFoeReticle;
static Reticle sPartyReticle;

static void UpdateReticle(Reticle& reticle);

// A point on the arena floor, measured from Link towards the enemies and to the right of the screen
static Vec3f ArenaPoint(float forward, float right, float up) {
    Vec3f point;
    point.x = sLinkPos.x + Math_SinS(sYaw) * forward + Math_SinS(sYaw - 0x4000) * right;
    point.y = sLinkPos.y + up;
    point.z = sLinkPos.z + Math_CosS(sYaw) * forward + Math_CosS(sYaw - 0x4000) * right;
    return point;
}

static float GroundBelow(Vec3f point) {
    CollisionPoly* poly;
    s32 bgId;
    point.y += 80.0f;
    float ground = BgCheck_EntityRaycastFloor3(&gPlayState->colCtx, &poly, &bgId, &point);
    return (ground == BGCHECK_Y_MIN || fabsf(ground - sLinkPos.y) > 100.0f) ? sLinkPos.y : ground;
}

static void PlayFoeSound(const Fighter& fighter, u16 sfx) {
    if (sfx != 0) {
        Audio_PlayActorSound2(fighter.actor, sfx);
    }
}

static void PlayIdle(Fighter& fighter, float morph) {
    AnimationHeader* idle = (AnimationHeader*)fighter.def->idleAnim;
    if (idle != nullptr) {
        Animation_Change(fighter.skelAnime, idle, fighter.def->idleSpeed, 0.0f, Animation_GetLastFrame(idle),
                         ANIMMODE_LOOP, morph);
    }
}

// Whatever it takes to make a dormant or hidden enemy stand up
static void PoseFoe(Fighter& fighter) {
    Actor* actor = fighter.actor;

    if (fighter.def->scale > 0.0f) {
        Actor_SetScale(actor, fighter.def->scale);
    } else if (actor->scale.x == 0.0f || actor->scale.y == 0.0f) {
        Actor_SetScale(actor, std::max({ actor->scale.x, actor->scale.y, actor->scale.z }));
    }

    switch (actor->id) {
        case ACTOR_EN_ZF: {
            EnZf* zf = (EnZf*)actor;
            fighter.zfAlpha = zf->alpha;
            fighter.zfSheathed = zf->swordSheathed;
            zf->alpha = actor->shape.shadowAlpha = 255;
            zf->swordSheathed = false;
            break;
        }
        case ACTOR_EN_DEKUBABA: {
            EnDekubaba* baba = (EnDekubaba*)actor;
            fighter.babaAction = baba->actionFunc;
            fighter.babaFloor = baba->boundFloor;
            std::copy(baba->stemSectionAngle, baba->stemSectionAngle + 3, fighter.babaStem);
            // Fully grown out of the ground
            baba->actionFunc = EnDekubaba_DecideLunge;
            baba->boundFloor = GET_PLAYER(gPlayState)->actor.floorPoly;
            baba->stemSectionAngle[0] = -0xAAA;
            baba->stemSectionAngle[1] = -0x31C7;
            baba->stemSectionAngle[2] = -0x5555;
            Actor_SetScale(actor, baba->size * 0.01f);
            break;
        }
        case ACTOR_EN_OKUTA: {
            EnOkuta* okuta = (EnOkuta*)actor;
            fighter.okutaHeadScale = okuta->headScale;
            okuta->headScale = { 1.0f, 1.0f, 1.0f };
            break;
        }
    }
    PlayIdle(fighter, 0.0f);
}

// Where Link is: wherever he has moved to while defending, otherwise his spot
static Vec3f LinkTarget() {
    if (sLive) {
        return GET_PLAYER(gPlayState)->actor.world.pos;
    }
    Vec3f pos = sLinkPos;
    pos.x += sLinkOffset.x;
    pos.z += sLinkOffset.z;
    return pos;
}

static bool IsLiveAttacker(const Fighter& fighter) {
    return sLive && sLiveAttacker >= 0 && sLiveAttacker < (int)sFighters.size() &&
           &sFighters[sLiveAttacker] == &fighter;
}

// Biters and divers come right up to Link; weapons strike from further out
static float StrikeDistance(const Fighter& fighter) {
    return fighter.def->weapon.Empty() ? 25.0f : MELEE_DISTANCE;
}

static Vec3f FoePosition(const Fighter& fighter) {
    Vec3f pos = fighter.slot;
    Vec3f target = IsLiveAttacker(fighter) ? sStrikePoint : LinkTarget();
    float reach = IsLiveAttacker(fighter) ? StrikeDistance(fighter) : MELEE_DISTANCE;
    float distance = Math_Vec3f_DistXZ(&pos, &target);
    float closeIn = distance > reach ? fighter.step * (distance - reach) / distance : 0.0f;

    pos.x += (target.x - pos.x) * closeIn;
    pos.z += (target.z - pos.z) * closeIn;
    return pos;
}

static void PlaceFoe(Fighter& fighter) {
    Actor* actor = fighter.actor;
    Vec3f pos = FoePosition(fighter);
    Vec3f link = IsLiveAttacker(fighter) ? sStrikePoint : LinkTarget();
    s16 yaw = Math_Vec3f_DistXZ(&pos, &link) > 1.0f ? Math_Vec3f_Yaw(&pos, &link) : actor->shape.rot.y;

    actor->shape.rot.x = actor->shape.rot.z = 0;
    actor->shape.rot.y = actor->world.rot.y = yaw;
    actor->floorHeight = pos.y;
    actor->floorPoly = GET_PLAYER(gPlayState)->actor.floorPoly;

    if (actor->id == ACTOR_EN_DEKUBABA) {
        // The head hangs forward of the root
        float size = ((EnDekubaba*)actor)->size;
        actor->home.pos = pos;
        actor->home.rot.y = yaw;
        actor->shape.rot.x = 0x1800;
        pos.x += Math_SinS(yaw) * 17.0f * size;
        pos.z += Math_CosS(yaw) * 17.0f * size;
        pos.y += 40.0f * size;
    } else {
        actor->home.pos = pos;
        pos.y += fighter.def->height;
    }
    actor->world.pos = actor->prevPos = actor->focus.pos = pos;
}

static LinkAnimationHeader* LinkAnim(const char* name) {
    return (LinkAnimationHeader*)name;
}

static LinkAnimationHeader* StanceAnim() {
    Player* player = GET_PLAYER(gPlayState);
    if (sGuarding && GetBody().Has(ARM_RIGHT)) {
        return LinkAnim(gPlayerAnim_link_anchor_waitR_defense_wait);
    }
    if (player->modelAnimType == PLAYER_ANIMTYPE_1 || player->modelAnimType == PLAYER_ANIMTYPE_2) {
        return LinkAnim(gPlayerAnim_link_anchor_waitR);
    }
    if (player->modelAnimType == PLAYER_ANIMTYPE_3) {
        return LinkAnim(gPlayerAnim_link_fighter_waitR_long);
    }
    return LinkAnim(gPlayerAnim_link_normal_waitR_free);
}

static void PlayStance(float morph) {
    Player* player = GET_PLAYER(gPlayState);
    LinkAnimationHeader* stance = StanceAnim();
    LinkAnimation_Change(gPlayState, &player->skelAnime, stance, 1.0f, 0.0f, Animation_GetLastFrame(stance),
                         ANIMMODE_LOOP, morph);
    sLinkActing = false;
}

static void PlayLinkOnce(const char* name, s32 modelGroup = -1, float speed = 1.0f) {
    sActingModelGroup = modelGroup;
    Player* player = GET_PLAYER(gPlayState);
    LinkAnimationHeader* anim = LinkAnim(name);
    LinkAnimation_Change(gPlayState, &player->skelAnime, anim, speed, 0.0f, Animation_GetLastFrame(anim), ANIMMODE_ONCE,
                         -3.0f);
    sLinkActing = true;
}

static void PoseLink() {
    Player* player = GET_PLAYER(gPlayState);
    s32 modelGroup = PLAYER_MODELGROUP_DEFAULT;

    sLinkSkelAnime = player->skelAnime;
    sLinkModelGroup = player->modelGroup;
    sLinkModelAnimType = player->modelAnimType;

    if (B_BTN_ITEM == ITEM_SWORD_BGS && GetBody().Has(ARM_LEFT)) {
        modelGroup = PLAYER_MODELGROUP_BGS;
    } else if (B_BTN_ITEM == ITEM_SWORD_BGS || B_BTN_ITEM == ITEM_SWORD_MASTER || B_BTN_ITEM == ITEM_SWORD_KOKIRI) {
        modelGroup = PLAYER_MODELGROUP_SWORD_AND_SHIELD;
    }

    player->stateFlags1 &= ~PLAYER_STATE1_SHIELDING;
    sStanceModelGroup = modelGroup;
    Player_SetModelGroup(player, modelGroup);
    sGuarding = false;
    PlayStance(0.0f);

    player->linearVelocity = player->actor.speedXZ = 0.0f;
    player->actor.shape.rot.x = player->actor.shape.rot.z = 0;
    player->actor.shape.rot.y = player->actor.world.rot.y = player->yaw = sYaw;
    player->headLimbRot = {};
    player->upperLimbRot = {};
    player->invincibilityTimer = 0;
}

static void PlaceLink() {
    Player* player = GET_PLAYER(gPlayState);
    Vec3f pos = LinkTarget();
    s16 yaw = sYaw;

    Math_SmoothStepToF(&sLinkOffset.x, 0.0f, 0.3f, 20.0f, 0.5f);
    Math_SmoothStepToF(&sLinkOffset.z, 0.0f, 0.3f, 20.0f, 0.5f);
    if (sFoeReticle.target >= 0 && sFoeReticle.target < (int)sFighters.size() && sFighters[sFoeReticle.target].alive) {
        Vec3f foe = FoePosition(sFighters[sFoeReticle.target]);
        yaw = Math_Vec3f_Yaw(&pos, &foe);
    }

    if (sPulledTo >= 0 && sPulledTo < (int)sFighters.size()) {
        sLungeFoe = sPulledTo;
        sLungeStep = 1.0f;
        sLungeTimer = 0;
    }
    if (sLungeFoe >= 0 && sLungeFoe < (int)sFighters.size()) {
        Vec3f foe = FoePosition(sFighters[sLungeFoe]);
        float distance = Math_Vec3f_DistXZ(&sLinkPos, &foe);
        float reach = distance > MELEE_DISTANCE ? sLungeStep * (distance - MELEE_DISTANCE) / distance : 0.0f;
        pos.x += (foe.x - pos.x) * reach;
        pos.z += (foe.z - pos.z) * reach;
        yaw = Math_Vec3f_Yaw(&sLinkPos, &foe);
        sLinkYaw = yaw;
    } else {
        Math_SmoothStepToS(&sLinkYaw, yaw, 3, 0x1000, 0x80);
    }

    player->actor.world.pos = player->actor.prevPos = pos;
    player->actor.shape.rot.y = player->actor.world.rot.y = player->yaw = sLinkYaw;
}

static bool IsFighter(Actor* actor) {
    return std::any_of(sFighters.begin(), sFighters.end(), [actor](const Fighter& f) { return f.actor == actor; });
}

template <typename Function> static void ForEachActor(Function function) {
    for (int category = 0; category < ACTORCAT_MAX; category++) {
        for (Actor* actor = gPlayState->actorCtx.actorLists[category].head; actor != nullptr; actor = actor->next) {
            function(actor);
        }
    }
}

static void EnterArena() {
    Player* player = GET_PLAYER(gPlayState);
    int count = static_cast<int>(sFighters.size());

    sLinkPos = player->actor.world.pos;
    // A fight started by a jump attack is fought on the ground below
    if (player->actor.floorHeight > BGCHECK_Y_MIN && sLinkPos.y - player->actor.floorHeight < 300.0f) {
        sLinkPos.y = player->actor.floorHeight;
    }
    sYaw = sLinkYaw = Math_Vec3f_Yaw(&sLinkPos, &sFighters[0].actor->world.pos);
    sLinkOffset = {};
    sCamPlaced = false;
    sWentLive = false;
    sInArena = true;
    sLungeFoe = -1;
    sLungeStep = 0.0f;

    for (int i = 0; i < count; i++) {
        Fighter& fighter = sFighters[i];
        Actor* actor = fighter.actor;

        fighter.home = actor->home;
        fighter.world = actor->world;
        fighter.shapeRot = actor->shape.rot;
        fighter.scale = actor->scale;
        fighter.flags = actor->flags;
        fighter.floorHeight = actor->floorHeight;
        fighter.floorPoly = actor->floorPoly;
        fighter.skelAnime = SkelAnimeOf(actor, *fighter.def);
        fighter.savedSkelAnime = *fighter.skelAnime;
        fighter.slot = ArenaPoint(FOE_DISTANCE, (i - (count - 1) * 0.5f) * 75.0f, 0.0f);
        fighter.slot.y = GroundBelow(fighter.slot);

        actor->flags |= ACTOR_FLAG_UPDATE_CULLING_DISABLED | ACTOR_FLAG_DRAW_CULLING_DISABLED;
        PoseFoe(fighter);
        PlaceFoe(fighter);
    }
    PoseLink();

    // Floors such as bridges and platforms are actors too, so those stay
    ForEachActor([player](Actor* actor) {
        if (actor != &player->actor && actor->category != ACTORCAT_BG && !IsFighter(actor) && actor->draw != nullptr) {
            sHidden.push_back({ actor, actor->draw });
            actor->draw = nullptr;
        }
    });

    sPrevSunMoonDisabled = gPlayState->envCtx.sunMoonDisabled;
    gPlayState->envCtx.sunMoonDisabled = true;

    sCamId = Play_CreateSubCamera(gPlayState);
    if (sCamId != SUBCAM_NONE) {
        Play_ChangeCameraStatus(gPlayState, CAM_ID_MAIN, CAM_STAT_WAIT);
        Play_ChangeCameraStatus(gPlayState, sCamId, CAM_STAT_ACTIVE);
    }
    Sfx_PlaySfxCentered(NA_SE_IT_SWORD_PICKOUT);
}

static void LeaveArena() {
    if (!sInArena) {
        return;
    }
    sInArena = false;

    // Only touch actors that still exist
    ForEachActor([](Actor* actor) {
        for (auto& [hidden, draw] : sHidden) {
            if (actor == hidden && actor->update != nullptr) {
                actor->draw = draw;
            }
        }
        for (Fighter& fighter : sFighters) {
            if (actor != fighter.actor || !fighter.alive || actor->update == nullptr) {
                continue;
            }
            actor->home = fighter.home;
            actor->world = fighter.world;
            actor->prevPos = fighter.world.pos;
            actor->shape.rot = fighter.shapeRot;
            actor->scale = fighter.scale;
            actor->flags = fighter.flags;
            actor->floorHeight = fighter.floorHeight;
            actor->floorPoly = fighter.floorPoly;
            *fighter.skelAnime = fighter.savedSkelAnime;

            if (actor->id == ACTOR_EN_ZF) {
                EnZf* zf = (EnZf*)actor;
                zf->alpha = actor->shape.shadowAlpha = fighter.zfAlpha;
                zf->swordSheathed = fighter.zfSheathed;
            } else if (actor->id == ACTOR_EN_DEKUBABA) {
                EnDekubaba* baba = (EnDekubaba*)actor;
                baba->actionFunc = fighter.babaAction;
                baba->boundFloor = fighter.babaFloor;
                std::copy(fighter.babaStem, fighter.babaStem + 3, baba->stemSectionAngle);
            } else if (actor->id == ACTOR_EN_OKUTA) {
                ((EnOkuta*)actor)->headScale = fighter.okutaHeadScale;
            }
        }
    });
    sHidden.clear();

    Player* player = GET_PLAYER(gPlayState);
    player->skelAnime = sLinkSkelAnime;
    Player_SetModelGroup(player, sLinkModelGroup);
    player->modelAnimType = sLinkModelAnimType;
    player->actor.world.pos = player->actor.prevPos = sLinkPos;
    player->actor.shape.rot.y = player->actor.world.rot.y = player->yaw = sYaw;
    // Defending ran his own actions; start him standing again
    if (sWentLive) {
        player->stateFlags1 &= ~PLAYER_STATE1_HOSTILE_LOCK_ON;
        func_80839F90(player, gPlayState);
    }

    gPlayState->envCtx.sunMoonDisabled = sPrevSunMoonDisabled;
    Interface_ChangeHudVisibilityMode(HUD_VISIBILITY_ALL);

    if (sCamId != SUBCAM_NONE) {
        Play_ChangeCameraStatus(gPlayState, CAM_ID_MAIN, CAM_STAT_ACTIVE);
        Play_ClearCamera(gPlayState, sCamId);
        sCamId = SUBCAM_NONE;
    }
}

static void UpdateCamera() {
    if (sCamId == SUBCAM_NONE) {
        return;
    }

    // Closes in on the fighters as they arrive
    float away = 1.0f;
    if (sStage == Stage::ARRIVE) {
        float left = 1.0f - static_cast<float>(sTimer) / ARRIVE_FRAMES;
        away += left * left * 0.4f;
    }

    // Two or three foes need a little more room
    away += (sFighters.size() - 1) * 0.12f;

    Vec3f at = ArenaPoint(75.0f, -5.0f, 20.0f);
    Vec3f eye = ArenaPoint(75.0f - 215.0f * away, -5.0f + 95.0f * away, 20.0f + 80.0f * away);

    if (sLive) {
        // Over Link's shoulder, looking at the attacker
        Vec3f link = GET_PLAYER(gPlayState)->actor.world.pos;
        Vec3f foe = sFighters[sLiveAttacker].actor->world.pos;
        s16 yaw = Math_Vec3f_Yaw(&link, &foe);
        float forwardX = Math_SinS(yaw);
        float forwardZ = Math_CosS(yaw);
        eye = { link.x - forwardX * 120.0f + forwardZ * 45.0f, link.y + 75.0f,
                link.z - forwardZ * 120.0f - forwardX * 45.0f };
        at = { link.x + (foe.x - link.x) * 0.7f, link.y + 40.0f, link.z + (foe.z - link.z) * 0.7f };
    }

    if (!sCamPlaced || sStage == Stage::ARRIVE) {
        sCamEye = eye;
        sCamAt = at;
        sCamPlaced = true;
    } else {
        for (auto [now, goal] : { std::pair{ &sCamEye, &eye }, std::pair{ &sCamAt, &at } }) {
            now->x += (goal->x - now->x) * 0.2f;
            now->y += (goal->y - now->y) * 0.2f;
            now->z += (goal->z - now->z) * 0.2f;
        }
    }
    Play_CameraSetAtEye(gPlayState, sCamId, &sCamAt, &sCamEye);
    Play_CameraSetFov(gPlayState, sCamId, 60.0f);
}

static void StartLive(int attacker) {
    Player* player = GET_PLAYER(gPlayState);
    Actor* actor = sFighters[attacker].actor;

    sLive = sWentLive = true;
    sLiveEnding = false;
    sLiveAttacker = attacker;
    sLiveEndTimer = 0;
    sStrikeLanded = false;
    sDefense = Defense::NONE;
    sRPressFrame = -100;
    sStrikePoint = player->actor.world.pos;
    sActingModelGroup = -1;
    sLinkActing = false;

    player->focusActor = player->autoLockOnActor = actor;
    player->stateFlags1 |= PLAYER_STATE1_HOSTILE_LOCK_ON;
    player->invincibilityTimer = 0;
    player->linearVelocity = player->actor.speedXZ = 0.0f;
    // Into his fighting stance, locked on
    func_80839F90(player, gPlayState);

    if (!sStrikeReady) {
        Collider_InitJntSph(gPlayState, &sStrike);
        Collider_SetJntSph(gPlayState, &sStrike, actor, &sStrikeInit, sStrikeElements);
        sStrikeReady = true;
    }
    sStrike.base.actor = actor;
}

static void StopLive() {
    if (!sLive) {
        return;
    }
    Player* player = GET_PLAYER(gPlayState);
    sLive = false;
    sStrikeArmed = false;

    Player_ReleaseLockOn(player);
    player->autoLockOnActor = nullptr;
    player->stateFlags1 &= ~PLAYER_STATE1_HOSTILE_LOCK_ON;
    player->stateFlags1 &= ~PLAYER_STATE1_SHIELDING;
    player->linearVelocity = player->actor.speedXZ = 0.0f;
    player->actor.velocity = {};
    sLinkOffset = { player->actor.world.pos.x - sLinkPos.x, 0.0f, player->actor.world.pos.z - sLinkPos.z };
    sLinkYaw = player->actor.shape.rot.y;
    PlayStance(-6.0f);
}

static void ForwardJump(Player* player) {
    func_80838940(player, LinkAnim(gPlayerAnim_link_fighter_front_jump), 6.0f, gPlayState, NA_SE_VO_LI_AUTO_JUMP);
    player->yaw = player->actor.shape.rot.y;
    player->linearVelocity = 7.0f;
}

// Runs before Link's own update while defending: reads how the last swing met him, then takes his inputs
static void BeforeLiveLink(Player* player) {
    sLiveFrame++;
    Actor* attacker = sFighters[sLiveAttacker].actor;

    if (!sStrikeLanded) {
        if ((player->shieldQuad.base.acFlags & AC_BOUNCED) && player->shieldQuad.base.ac == attacker) {
            sDefense = sLiveFrame - sRPressFrame <= COUNTER_FRAMES ? Defense::COUNTERED : Defense::BLOCKED;
            sStrikeLanded = true;
        } else if ((player->cylinder.base.acFlags & AC_HIT) && player->cylinder.base.ac == attacker) {
            // He still flinches; the battle takes the damage
            player->actor.colChkInfo.damage = 0;
            sDefense = Defense::HIT;
            sStrikeLanded = true;
        }
    }

    ::Input* input = &gPlayState->state.input[0];
    u16 blocked = BTN_B | BTN_Z | BTN_CUP | BTN_CDOWN | BTN_CLEFT | BTN_CRIGHT;
    if (!GetBody().Has(ARM_RIGHT)) {
        blocked |= BTN_R;
    }
    if (CHECK_BTN_ALL(input->press.button, BTN_R)) {
        sRPressFrame = sLiveFrame;
    }
    // A forward or on its own jumps forward instead of rolling or jump-attacking
    if (CHECK_BTN_ALL(input->press.button, BTN_A)) {
        s8 x = input->rel.stick_x;
        s8 y = input->rel.stick_y;
        bool forward = (std::abs(x) < 30 && y > -30) || y > std::abs(x);
        if (forward) {
            blocked |= BTN_A;
            if ((player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
                !(player->stateFlags1 & (PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL))) {
                ForwardJump(player);
            }
        }
    }
    input->cur.button &= ~blocked;
    input->press.button &= ~blocked;

    player->focusActor = player->autoLockOnActor = attacker;

    // Kept near his spot in the arena
    Vec3f& pos = player->actor.world.pos;
    float distance = Math_Vec3f_DistXZ(&pos, &sLinkPos);
    if (distance > LIVE_RADIUS) {
        pos.x = sLinkPos.x + (pos.x - sLinkPos.x) * LIVE_RADIUS / distance;
        pos.z = sLinkPos.z + (pos.z - sLinkPos.z) * LIVE_RADIUS / distance;
    }
}

// The attacker's swing as the game's own collision: spheres along its weapon, or its jaws or body
static void SubmitStrike(Fighter& fighter) {
    std::vector<Vec3f> points = sStrikePoints;
    if (points.empty()) {
        Vec3f center = fighter.actor->world.pos;
        center.y += fighter.def->aimHeight;
        points.push_back(center);
    }
    // Past the last joint of a weapon is its tip
    if (points.size() >= 2 && !fighter.def->weapon.Empty()) {
        Vec3f last = points.back();
        Vec3f before = points[points.size() - 2];
        points.push_back({ last.x * 2.0f - before.x, last.y * 2.0f - before.y, last.z * 2.0f - before.z });
    }
    float radius = fighter.def->weapon.Empty() ? 28.0f : 16.0f;

    for (int i = 0; i < STRIKE_SPHERES; i++) {
        const Vec3f& point = points[std::max(0, static_cast<int>(points.size()) - STRIKE_SPHERES + i)];
        Sphere16& sphere = sStrikeElements[i].dim.worldSphere;
        sphere.center = { static_cast<s16>(point.x), static_cast<s16>(point.y), static_cast<s16>(point.z) };
        sphere.radius = static_cast<s16>(radius);
    }
    sStrike.base.actor = fighter.actor;
    CollisionCheck_SetAT(gPlayState, &gPlayState->colChkCtx, &sStrike.base);
}

// The joints of the part the attacker strikes with, as last drawn
static void CaptureStrikePoint(int limb, Gfx* dList, Vec3s* jointTable) {
    if (!sLive || sLiveAttacker < 0 || sLiveAttacker >= (int)sFighters.size()) {
        return;
    }
    const Fighter& fighter = sFighters[sLiveAttacker];
    if (fighter.skelAnime->jointTable != jointTable) {
        return;
    }
    const PartLimbs& part = fighter.def->weapon.Empty() ? fighter.def->head : fighter.def->weapon;
    if (!part.Empty() && InPart(part, limb, dList)) {
        Vec3f zero = {};
        Vec3f point;
        Matrix_MultVec3f(&zero, &point);
        sStrikePoints.push_back(point);
    }
}

Defense TakeDefense() {
    Defense defense = sDefense;
    sDefense = Defense::NONE;
    return defense;
}

void Begin(const std::vector<Actor*>& foes, Music music) {
    sFighters.clear();
    for (Actor* actor : foes) {
        Fighter fighter;
        fighter.actor = actor;
        fighter.def = FindEnemy(actor);
        sFighters.push_back(fighter);
    }
    sStage = Stage::ZOOM;
    sTimer = 0;
    Interface_ChangeHudVisibilityMode(HUD_VISIBILITY_NOTHING);
    Sfx_PlaySfxCentered(NA_SE_SY_LOCK_ON);
    BattleMusic::Start(music);
}

static void UpdateLunge() {
    if (sLungeFoe < 0) {
        return;
    }
    sLungeTimer++;
    Math_SmoothStepToF(&sLungeStep, sLungeTimer < LUNGE_FRAMES / 2 ? 1.0f : 0.0f, 0.5f, 0.2f, 0.01f);
    if (sLungeTimer >= LUNGE_FRAMES && sLungeStep <= 0.0f) {
        sLungeFoe = -1;
    }
}

static void StartDying(Fighter& fighter) {
    if (fighter.dying) {
        return;
    }
    fighter.dying = true;
    fighter.dyingTimer = 0;
    fighter.attacking = fighter.reacting = false;
    PlayFoeSound(fighter, fighter.def->deathVoice);
    AnimationHeader* death = (AnimationHeader*)fighter.def->deathAnim;
    if (death != nullptr) {
        Animation_Change(fighter.skelAnime, death, 1.0f, 0.0f, Animation_GetLastFrame(death), ANIMMODE_ONCE, -2.0f);
    }
}

// The body goes up in smoke, as enemies do when they die
static void FinishDying(Fighter& fighter) {
    Vec3f zero = { 0.0f, 0.0f, 0.0f };
    Vec3f accel = { 0.0f, 0.3f, 0.0f };
    Vec3f pos = fighter.actor->world.pos;
    pos.y += 15.0f;
    EffectSsDeadDb_Spawn(gPlayState, &pos, &zero, &accel, 120, 0, 255, 255, 255, 255, 0, 0, 255, 1, 9, true);
    SoundSource_PlaySfxAtFixedWorldPos(gPlayState, &pos, 20, NA_SE_EN_EXTINCT);
    Graveyard::Bury(fighter.actor, fighter.home.pos.x, fighter.home.pos.y, fighter.home.pos.z);
    fighter.alive = false;
    fighter.dying = false;
    Actor_Kill(fighter.actor);
}

static void UpdateHits() {
    for (Fighter& fighter : sFighters) {
        if (fighter.hitTimer < 0 || !fighter.alive) {
            continue;
        }
        if (fighter.hitTimer-- > 0) {
            continue;
        }
        Actor_SetColorFilter(fighter.actor, 0x4000, 255, 0, 8);
        if (!fighter.explodes) {
            Audio_PlayActorSound2(fighter.actor,
                                  fighter.def->armored ? NA_SE_IT_SWORD_STRIKE_HARD : NA_SE_IT_SWORD_STRIKE);
        }
        if (fighter.explodes) {
            Vec3f zero = { 0.0f, 0.0f, 0.0f };
            Vec3f pos = fighter.actor->world.pos;
            pos.y += 20.0f;
            EffectSsBomb2_SpawnLayered(gPlayState, &pos, &zero, &zero, 100, 19);
            SoundSource_PlaySfxAtFixedWorldPos(gPlayState, &pos, 40, NA_SE_IT_BOMB_EXPLOSION);
            fighter.explodes = false;
        }
        if (fighter.dies) {
            StartDying(fighter);
        } else {
            PlayFoeSound(fighter, fighter.def->hurtVoice);
            AnimationHeader* hurt = (AnimationHeader*)fighter.def->hurtAnim;
            if (hurt != nullptr && !fighter.attacking) {
                Animation_Change(fighter.skelAnime, hurt, 1.0f, 0.0f, Animation_GetLastFrame(hurt), ANIMMODE_ONCE,
                                 -2.0f);
                fighter.reacting = true;
            }
        }
    }
}

// A foe whose death has not played out yet when the fight ends
static void FlushHits() {
    for (Fighter& fighter : sFighters) {
        if (fighter.alive && fighter.dies) {
            FinishDying(fighter);
        }
    }
}

void Update() {
    if (sStage == Stage::NONE) {
        return;
    }
    sTimer++;

    if (sStage == Stage::ZOOM && sTimer >= ZOOM_FRAMES) {
        EnterArena();
        sStage = Stage::ARRIVE;
        sTimer = 0;
    } else if (sStage == Stage::ARRIVE && sTimer >= ARRIVE_FRAMES) {
        sStage = Stage::FIGHT;
        sTimer = 0;
    } else if (sStage == Stage::FADE_OUT && sTimer >= FADE_FRAMES) {
        LeaveArena();
        sStage = Stage::FADE_IN;
        sTimer = 0;
    } else if (sStage == Stage::FADE_IN && sTimer >= FADE_FRAMES) {
        sStage = Stage::NONE;
    }

    if (!sInArena) {
        return;
    }

    // Changing equipment on the pause screen must not put the sword away
    Player_SetModelGroup(GET_PLAYER(gPlayState), sActingModelGroup >= 0 ? sActingModelGroup : sStanceModelGroup);
    if (sFlashTimer > 0) {
        sFlashTimer--;
    }

    UpdateHits();
    UpdateLunge();
    for (Fighter& fighter : sFighters) {
        if (fighter.alive) {
            Math_SmoothStepToF(&fighter.step, fighter.stepTarget, 0.4f, 0.12f, 0.01f);
            PlaceFoe(fighter);
        }
    }
    if (sLive && sLiveEnding) {
        // Lets a dodge or a stagger finish before taking hold of Link again
        Player* player = GET_PLAYER(gPlayState);
        bool settled =
            (player->actor.bgCheckFlags & BGCHECKFLAG_GROUND) &&
            !(player->stateFlags1 & (PLAYER_STATE1_JUMPING | PLAYER_STATE1_FREEFALL | PLAYER_STATE1_DAMAGED));
        if (settled || ++sLiveEndTimer > 45) {
            StopLive();
        }
    }
    if (!sLive) {
        PlaceLink();
    }
    UpdateCamera();
    UpdateReticle(sFoeReticle);
    UpdateReticle(sPartyReticle);
}

bool IsActive() {
    return sStage != Stage::NONE;
}

bool IsReady() {
    return sStage == Stage::FIGHT;
}

void Leave() {
    FlushHits();
    sGlowFoe = -1;
    sPulledTo = -1;
    sFoeReticle = sPartyReticle = Reticle();
    StopLive();
    sStage = Stage::FADE_OUT;
    sTimer = 0;
    BattleMusic::Stop();
}

void Reset(bool restore) {
    if (restore) {
        FlushHits();
        LeaveArena();
        BattleMusic::Stop();
    } else {
        sInArena = false;
        sCamId = SUBCAM_NONE;
        sHidden.clear();
        BattleMusic::Forget();
    }
    sFighters.clear();
    sGlowFoe = -1;
    sPulledTo = -1;
    sActingModelGroup = -1;
    Interface_ChangeHudVisibilityMode(HUD_VISIBILITY_ALL);
    sStage = Stage::NONE;
}

static void Flash(u8 r, u8 g, u8 b) {
    sFlashColor = { r, g, b };
    sFlashTimer = 12;
}

// Link holds his sword in his left hand, so the game's "right" slash animation swings to his left
static const char* FlurryAnim(Event event) {
    bool twoHanded = sStanceModelGroup == PLAYER_MODELGROUP_BGS;
    switch (event) {
        case Event::FLURRY_RIGHT:
            return twoHanded ? gPlayerAnim_link_fighter_LLside_kiru : gPlayerAnim_link_fighter_Lside_kiru;
        case Event::FLURRY_LEFT:
            return twoHanded ? gPlayerAnim_link_fighter_LRside_kiru : gPlayerAnim_link_fighter_Rside_kiru;
        case Event::FLURRY_STAB:
            return twoHanded ? gPlayerAnim_link_fighter_Lpierce_kiru : gPlayerAnim_link_fighter_pierce_kiru;
        default:
            return twoHanded ? gPlayerAnim_link_fighter_Lnormal_kiru : gPlayerAnim_link_fighter_normal_kiru;
    }
}

void OnEvent(Event event, int foe, float speed) {
    if (!sInArena) {
        return;
    }
    // While defending, Link's own moves already show these
    if (sLive && (event == Event::BLOCKED || event == Event::DODGE || event == Event::HURT)) {
        return;
    }
    if (event == Event::PARRY) {
        StopLive();
    }

    switch (event) {
        case Event::SWORD:
        case Event::PUNCH:
            PlayLinkOnce(gPlayerAnim_link_fighter_normal_kiru);
            break;
        case Event::FLURRY_RIGHT:
        case Event::FLURRY_OVERHEAD:
        case Event::FLURRY_LEFT:
        case Event::FLURRY_STAB:
            PlayLinkOnce(FlurryAnim(event), -1, speed);
            break;
        case Event::RALLY_RETURN:
            PlayLinkOnce(gPlayerAnim_link_fighter_Lside_kiru, -1, 1.5f);
            Flash(200, 220, 255);
            break;
        case Event::GROUNDED:
            Flash(255, 255, 255);
            break;
        case Event::BOW:
            PlayLinkOnce(gPlayerAnim_link_bow_bow_shoot_next, PLAYER_MODELGROUP_BOW_SLINGSHOT);
            break;
        case Event::BOMB:
        case Event::BOMBCHU:
            PlayLinkOnce(gPlayerAnim_link_normal_throw, PLAYER_MODELGROUP_EXPLOSIVES);
            break;
        case Event::NUT:
            PlayLinkOnce(gPlayerAnim_link_normal_throw, PLAYER_MODELGROUP_DEFAULT);
            Flash(255, 255, 255);
            break;
        case Event::DINS_FIRE:
            PlayLinkOnce(gPlayerAnim_link_magic_honoo1, PLAYER_MODELGROUP_DEFAULT);
            Flash(255, 120, 40);
            break;
        case Event::NAYRUS_LOVE:
            PlayLinkOnce(gPlayerAnim_link_magic_tamashii1, PLAYER_MODELGROUP_DEFAULT);
            Flash(120, 160, 255);
            break;
        case Event::FARORES_WIND:
            PlayLinkOnce(gPlayerAnim_link_magic_kaze1, PLAYER_MODELGROUP_DEFAULT);
            Flash(80, 255, 120);
            break;
        case Event::DRINK:
            PlayLinkOnce(gPlayerAnim_link_bottle_drink_demo_start, PLAYER_MODELGROUP_BOTTLE);
            break;
        case Event::BOOMERANG:
            PlayLinkOnce(gPlayerAnim_link_boom_throwR, PLAYER_MODELGROUP_BOOMERANG);
            break;
        case Event::HOOKSHOT:
            PlayLinkOnce(gPlayerAnim_link_hook_shot_ready, PLAYER_MODELGROUP_HOOKSHOT);
            break;
        case Event::PULLED:
            PlayLinkOnce(gPlayerAnim_link_hook_fly_start, PLAYER_MODELGROUP_HOOKSHOT);
            sPulledTo = foe;
            break;
        case Event::SHIELD_STRIKE:
        case Event::SHIELD_BASH:
            PlayLinkOnce(gPlayerAnim_link_normal_defense_kiru);
            break;
        case Event::KICK:
            PlayLinkOnce(gPlayerAnim_link_normal_box_kick);
            break;
        case Event::HEADBUTT:
            PlayLinkOnce(gPlayerAnim_link_fighter_front_jump);
            break;
        case Event::JUMP_SLASH:
            PlayLinkOnce(gPlayerAnim_link_fighter_jump_kiru);
            break;
        case Event::GUARD:
            sGuarding = true;
            PlayLinkOnce(gPlayerAnim_link_anchor_waitR2defense);
            break;
        case Event::PARRY:
            // The counter: straight back at it
            PlayLinkOnce(gPlayerAnim_link_fighter_normal_kiru, -1, 1.4f);
            break;
        case Event::BLOCKED:
            PlayLinkOnce(gPlayerAnim_link_anchor_defense_hit);
            break;
        case Event::DODGE:
            PlayLinkOnce(gPlayerAnim_link_fighter_backturn_jump);
            break;
        case Event::HURT:
            PlayLinkOnce(gPlayerAnim_link_normal_front_hit);
            break;
        default:
            return;
    }

    Player* player = GET_PLAYER(gPlayState);
    bool flurry = event >= Event::FLURRY_RIGHT && event <= Event::FLURRY_STAB;
    if (event == Event::SWORD || event == Event::JUMP_SLASH || event == Event::SHIELD_STRIKE ||
        event == Event::SHIELD_BASH || event == Event::RALLY_RETURN || event == Event::PARRY || flurry) {
        Audio_PlayActorSound2(&player->actor, NA_SE_IT_SWORD_SWING);
    }
    if (event == Event::SWORD || event == Event::PUNCH || event == Event::KICK || event == Event::HEADBUTT ||
        event == Event::JUMP_SLASH || event == Event::SHIELD_BASH || event == Event::RALLY_RETURN || flurry) {
        Player_PlaySfx(&player->actor, event == Event::JUMP_SLASH ? NA_SE_VO_LI_SWORD_L : NA_SE_VO_LI_SWORD_N);
    }

    bool lunges = event == Event::SWORD || event == Event::PUNCH || event == Event::SHIELD_STRIKE ||
                  event == Event::SHIELD_BASH || event == Event::KICK || event == Event::HEADBUTT ||
                  event == Event::JUMP_SLASH || event == Event::PARRY || flurry;
    if (lunges && foe >= 0) {
        sLungeFoe = foe;
        sLungeTimer = 0;
    }
}

static Color_RGB8 CounterColor(Counter counter) {
    switch (counter) {
        case Counter::PARRY_ONLY:
            return { 255, 210, 40 };
        case Counter::DODGE_ONLY:
            return { 60, 140, 255 };
        default:
            return { 255, 255, 255 };
    }
}

void UpdateDefend(int attacker, int timer, int glint, int impact, Counter counter) {
    bool attacking = attacker >= 0 && attacker < (int)sFighters.size() && sInArena && sStage == Stage::FIGHT &&
                     sFighters[attacker].alive;
    if (attacking) {
        if (!sLive || sLiveAttacker != attacker || timer <= 1) {
            StartLive(attacker);
        }
        Player* player = GET_PLAYER(gPlayState);
        sLiveEnding = false;
        sDefendTimer = timer;
        sGlint = glint;
        sImpact = impact;
        // A gold swing keeps tracking Link; the others commit to where he was when they glint
        if (timer < glint || counter == Counter::PARRY_ONLY) {
            sStrikePoint = player->actor.world.pos;
        }
        sStrikeArmed = !sStrikeLanded && timer >= glint && timer <= impact + 4;
    } else if (sLive) {
        sLiveEnding = true;
        sStrikeArmed = false;
    }

    for (int i = 0; i < static_cast<int>(sFighters.size()); i++) {
        Fighter& fighter = sFighters[i];
        fighter.stepTarget = i == attacker ? 1.0f : 0.0f;
        fighter.glinting = i == attacker && timer >= glint && timer < glint + GLINT_FRAMES;
        fighter.flash = CounterColor(counter);

        AnimationHeader* attack = (AnimationHeader*)fighter.def->attackAnim;
        if (i != attacker || fighter.attacking || attack == nullptr || !sInArena || !fighter.alive) {
            continue;
        }

        // Start the swing so that the blow lands on the impact frame
        float lastFrame = Animation_GetLastFrame(attack);
        float hitFrame = fighter.def->hitFrame < 0.0f ? lastFrame : fighter.def->hitFrame;
        float impactFrame = static_cast<float>(impact);
        float speed = hitFrame > impactFrame ? hitFrame / impactFrame : 1.0f;
        if (timer >= impact - static_cast<int>(hitFrame / speed)) {
            Animation_Change(fighter.skelAnime, attack, speed, 0.0f, lastFrame, ANIMMODE_ONCE, -3.0f);
            fighter.attacking = true;
            fighter.reacting = false;
            PlayFoeSound(fighter, fighter.def->attackVoice);
        }
    }
    if (attacker >= 0 && attacker < (int)sFighters.size() && timer == impact) {
        PlayFoeSound(sFighters[attacker], sFighters[attacker].def->attackSound);
    }
}

void SetGuarding(bool guarding) {
    if (sGuarding != guarding) {
        sGuarding = guarding;
        if (sInArena && !sLinkActing && !sLive) {
            PlayStance(-4.0f);
        }
    }
}

void SetGlow(int foe, int part) {
    sGlowFoe = foe;
    sGlowPart = part;
}

void SetReticles(int foe, int partyMember) {
    for (Reticle* reticle : { &sFoeReticle, &sPartyReticle }) {
        int target = reticle == &sFoeReticle ? foe : partyMember;
        if (reticle->target != target) {
            // A new target: the triangles fly in from the edges again, as when Z-targeting
            reticle->target = target;
            reticle->radius = 500.0f;
            reticle->spin = 0;
        }
    }
}

// Same steps as the game's own lock-on: close in, then spin slowly once locked
static void UpdateReticle(Reticle& reticle) {
    if (reticle.target < 0) {
        return;
    }
    if (reticle.spin == 0) {
        float step = std::clamp((500.0f - reticle.radius) * 3.0f, 30.0f, 100.0f);
        if (Math_StepToF(&reticle.radius, 80.0f, step)) {
            reticle.spin = 1;
        }
    } else {
        reticle.spin = (reticle.spin + 3) | 0x80;
        reticle.radius = 120.0f;
    }
}

static Actor* ReticleActor(const Reticle& reticle, bool party) {
    if (reticle.target < 0 || sStage != Stage::FIGHT) {
        return nullptr;
    }
    if (party) {
        // Only Link for now; party members will go here
        return reticle.target == 0 ? &GET_PLAYER(gPlayState)->actor : nullptr;
    }
    if (reticle.target >= (int)sFighters.size() || !sFighters[reticle.target].alive) {
        return nullptr;
    }
    return sFighters[reticle.target].actor;
}

// The point the reticle closes in on, and how far above it the arrow floats
static Vec3f ReticleCenter(const Reticle& reticle, bool party) {
    if (party) {
        return GET_PLAYER(gPlayState)->actor.focus.pos;
    }
    const Fighter& fighter = sFighters[reticle.target];
    Vec3f center = fighter.actor->world.pos;
    center.y += fighter.def->aimHeight;
    return center;
}

// Limb display lists are asset paths; compare the names after the last slash
static bool SameAsset(Gfx* dList, const char* name) {
    const char* path = reinterpret_cast<const char*>(dList);
    if (dList == nullptr || strncmp(path, "__OTR__", 7) != 0) {
        return false;
    }
    const char* a = strrchr(path, '/');
    const char* b = strrchr(name, '/');
    return strcmp(a != nullptr ? a + 1 : path, b != nullptr ? b + 1 : name) == 0;
}

static bool InPart(const PartLimbs& part, int limb, Gfx* dList) {
    if (std::find(part.limbs.begin(), part.limbs.end(), limb) != part.limbs.end()) {
        return true;
    }
    return std::any_of(part.displayLists.begin(), part.displayLists.end(),
                       [dList](const char* name) { return SameAsset(dList, name); });
}

static bool ShouldGlow(const EnemyDef& def, int limb, Gfx* dList) {
    const PartLimbs* parts[] = { &def.head, &def.weapon, &def.legs };

    if (sGlowPart < 0) {
        return true;
    }
    if (sGlowPart == static_cast<int>(Part::BODY)) {
        return std::none_of(std::begin(parts), std::end(parts),
                            [&](const PartLimbs* part) { return InPart(*part, limb, dList); });
    }
    const PartLimbs& part = *parts[sGlowPart - 1];
    return part.Empty() || InPart(part, limb, dList);
}

static bool DrawTinted(Gfx** disp, Gfx* dList, Color_RGB8 color, int strength) {
    Gfx* gfx = *disp;
    gDPSetGrayscaleColor(gfx++, color.r, color.g, color.b, strength);
    gSPGrayscale(gfx++, true);
    gSPDisplayList(gfx++, dList);
    gSPGrayscale(gfx++, false);
    *disp = gfx;
    return true;
}

// Draws the limb lit up when it belongs to the part being aimed at, or the whole of a swing held before the blow
static bool DrawGlowingLimb(Gfx** disp, Gfx* dList, int limb, Vec3s* jointTable) {
    if (!sInArena) {
        return false;
    }
    for (const Fighter& fighter : sFighters) {
        if (fighter.glinting && fighter.alive && fighter.skelAnime->jointTable == jointTable) {
            const PartLimbs& part = fighter.def->weapon.Empty() ? fighter.def->head : fighter.def->weapon;
            if (part.Empty() || InPart(part, limb, dList)) {
                return DrawTinted(disp, dList, fighter.flash, 255);
            }
        }
    }
    if (sGlowFoe < 0 || sGlowFoe >= (int)sFighters.size()) {
        return false;
    }
    const Fighter& fighter = sFighters[sGlowFoe];
    if (!fighter.alive || fighter.skelAnime->jointTable != jointTable || !ShouldGlow(*fighter.def, limb, dList)) {
        return false;
    }

    int pulse = 150 + (int)(80.0f * sinf(gPlayState->gameplayFrames * 0.25f));
    return DrawTinted(disp, dList, { 255, 225, 120 }, pulse);
}

static bool OtherMinibossLizalfos(Actor* actor) {
    for (Actor* other = gPlayState->actorCtx.actorLists[ACTORCAT_ENEMY].head; other != nullptr; other = other->next) {
        if (other != actor && other->id == ACTOR_EN_ZF && other->params >= ENZF_TYPE_LIZALFOS_MINIBOSS_A &&
            other->update != nullptr) {
            return true;
        }
    }
    return false;
}

// Enemies that open doors or end a miniboss fight when they die still need to
static void SetDeathFlags(Actor* actor) {
    s32 flag = -1;

    switch (actor->id) {
        case ACTOR_EN_WF:
            flag = ((EnWf*)actor)->switchFlag;
            if (flag == 0xFF) {
                flag = -1;
            }
            break;
        case ACTOR_EN_ZF:
            // Only the second of the pair opens the doors
            if (actor->params >= ENZF_TYPE_LIZALFOS_MINIBOSS_A && !OtherMinibossLizalfos(actor)) {
                flag = ((EnZf*)actor)->clearFlag;
            }
            break;
        case ACTOR_EN_RD:
            flag = ((EnRd*)actor)->rdFlags & 0x7F;
            break;
        case ACTOR_EN_IK:
            flag = ((EnIk*)actor)->switchFlags;
            if (flag == 0xFF) {
                flag = -1;
            }
            break;
    }

    if (flag >= 0) {
        Flags_SetSwitch(gPlayState, flag);
    }
}

bool Settled() {
    return std::none_of(sFighters.begin(), sFighters.end(), [](const Fighter& fighter) {
        return fighter.alive && (fighter.dies || fighter.hitTimer >= 0);
    });
}

void NewTurn() {
    std::vector<Fighter*> living;
    for (Fighter& fighter : sFighters) {
        if (fighter.alive && !fighter.dies && fighter.def->tauntVoice != 0) {
            living.push_back(&fighter);
        }
    }
    if (!living.empty() && Rand_ZeroOne() < 0.4f) {
        Fighter* taunter = living[(size_t)(Rand_ZeroOne() * living.size()) % living.size()];
        PlayFoeSound(*taunter, taunter->def->tauntVoice);
    }
}

void ReleasePull() {
    sPulledTo = -1;
}

void HitFoe(int foe, bool killed, int delay, bool explosive) {
    Fighter& fighter = sFighters[foe];
    if (!fighter.alive) {
        return;
    }
    if (killed && !fighter.dies) {
        fighter.dies = true;
        SetDeathFlags(fighter.actor);
        GameInteractor_ExecuteOnEnemyDefeat(fighter.actor);
    }
    fighter.hitTimer = delay;
    fighter.explodes = explosive;
}

// Called where the game would have updated the actor
static void FreezeActors(void* actorRef, bool* result) {
    if (sStage == Stage::NONE || sStage == Stage::FADE_IN) {
        return;
    }
    *result = false;

    if (!sInArena) {
        return;
    }

    Actor* actor = static_cast<Actor*>(actorRef);
    Player* player = GET_PLAYER(gPlayState);

    if (actor == &player->actor) {
        if (sLive) {
            *result = true;
            BeforeLiveLink(player);
            return;
        }
        if (LinkAnimation_Update(gPlayState, &player->skelAnime) && sLinkActing) {
            sActingModelGroup = -1;
            PlayStance(-6.0f);
        }
        return;
    }
    for (Fighter& fighter : sFighters) {
        if (!fighter.alive || fighter.actor != actor) {
            continue;
        }
        if (sStrikeArmed && IsLiveAttacker(fighter)) {
            SubmitStrike(fighter);
        }
        bool done = SkelAnime_Update(fighter.skelAnime);
        if (fighter.dying) {
            if ((done && fighter.def->deathAnim != nullptr) || ++fighter.dyingTimer > 45) {
                FinishDying(fighter);
            }
        } else if (done && (fighter.attacking || fighter.reacting)) {
            fighter.attacking = fighter.reacting = false;
            PlayIdle(fighter, -6.0f);
        }
    }
}

} // namespace FearHunger::Arena

// OPEN_DISPS only links correctly outside a namespace
using namespace FearHunger::Arena;

static Vtx MakeVertex(float x, float y, float z) {
    Vtx vertex = {};
    vertex.v.ob[0] = static_cast<short>(x);
    vertex.v.ob[1] = static_cast<short>(y);
    vertex.v.ob[2] = static_cast<short>(z);
    vertex.v.cn[3] = 255;
    return vertex;
}

// A black drum around the fight: the ground inside stays, everything beyond is dark
static void DrawDarkness() {
    if (!sInArena) {
        return;
    }

    constexpr int SIDES = 16;
    constexpr float RADIUS = 400.0f;
    constexpr int TOP = 1 + SIDES;
    static Vtx vertices[2 + SIDES * 2];
    static bool built = false;

    if (!built) {
        built = true;
        vertices[0] = MakeVertex(0, -300, 0);
        vertices[TOP] = MakeVertex(0, 450, 0);
        for (int i = 0; i < SIDES; i++) {
            float angle = i * 2.0f * M_PI / SIDES;
            vertices[1 + i] = MakeVertex(sinf(angle) * RADIUS, -300, cosf(angle) * RADIUS);
            vertices[TOP + 1 + i] = MakeVertex(sinf(angle) * RADIUS, 450, cosf(angle) * RADIUS);
        }
    }

    GraphicsContext* gfxCtx = gPlayState->state.gfxCtx;
    Vec3f center = ArenaPoint(70.0f, 0.0f, 0.0f);

    OPEN_DISPS(gfxCtx);

    // Covers the sky
    Environment_FillScreen(gfxCtx, 0, 0, 0, 255, FILL_SCREEN_OPA);

    Gfx_SetupDL_25Opa(gfxCtx);
    gDPPipeSync(POLY_OPA_DISP++);
    gDPSetCycleType(POLY_OPA_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(POLY_OPA_DISP++, G_RM_ZB_OPA_SURF, G_RM_ZB_OPA_SURF2);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_SHADE, G_CC_SHADE);
    gSPClearGeometryMode(POLY_OPA_DISP++, G_LIGHTING | G_CULL_BOTH | G_FOG);
    gSPSetGeometryMode(POLY_OPA_DISP++, G_ZBUFFER | G_SHADE);

    Matrix_Translate(center.x, center.y, center.z, MTXMODE_NEW);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPVertex(POLY_OPA_DISP++, reinterpret_cast<uintptr_t>(vertices), 2 + SIDES * 2, 0);

    for (int i = 0; i < SIDES; i++) {
        int bottom = 1 + i;
        int bottomNext = 1 + (i + 1) % SIDES;
        int top = TOP + 1 + i;
        int topNext = TOP + 1 + (i + 1) % SIDES;
        gSP2Triangles(POLY_OPA_DISP++, bottom, bottomNext, topNext, 0, bottom, topNext, top, 0);
        gSP2Triangles(POLY_OPA_DISP++, 0, bottomNext, bottom, 0, TOP, top, topNext, 0);
    }

    CLOSE_DISPS(gfxCtx);
}

static Gfx* FillBlack(Gfx* gfx, int alpha) {
    gfx = Gfx_SetupDL_57(gfx);
    gDPSetAlphaDither(gfx++, G_AD_DISABLE);
    gDPSetColorDither(gfx++, G_CD_DISABLE);
    gDPSetPrimColor(gfx++, 0, 0, 0, 0, 0, std::clamp(alpha, 0, 255));
    gDPFillWideRectangle(gfx++, OTRGetRectDimensionFromLeftEdge(0), 0, OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH),
                         SCREEN_HEIGHT);
    return gfx;
}

// Black fog closes in around the fighters, and the scene's lights are dimmed
static void DarkenScene() {
    if (!sInArena) {
        return;
    }
    // The game sets these afresh each frame it updates; while paused it does not, so scale only once
    static u32 lastFrame = 0;
    if (gPlayState->gameplayFrames == lastFrame) {
        return;
    }
    lastFrame = gPlayState->gameplayFrames;

    LightContext& light = gPlayState->lightCtx;
    light.fogColor[0] = light.fogColor[1] = light.fogColor[2] = 0;
    light.fogNear = FOG_NEAR;
    for (int i = 0; i < 3; i++) {
        light.ambientColor[i] = light.ambientColor[i] * 2 / 5;
        gPlayState->envCtx.dirLight1.params.dir.color[i] = gPlayState->envCtx.dirLight1.params.dir.color[i] * 3 / 5;
        gPlayState->envCtx.dirLight2.params.dir.color[i] = gPlayState->envCtx.dirLight2.params.dir.color[i] * 3 / 5;
    }
}

static Gfx* FillFlash(Gfx* gfx, int alpha) {
    gfx = Gfx_SetupDL_57(gfx);
    gDPSetPrimColor(gfx++, 0, 0, sFlashColor.r, sFlashColor.g, sFlashColor.b, std::clamp(alpha, 0, 255));
    gDPFillWideRectangle(gfx++, OTRGetRectDimensionFromLeftEdge(0), 0, OTRGetRectDimensionFromRightEdge(SCREEN_WIDTH),
                         SCREEN_HEIGHT);
    return gfx;
}

// The blurred zoom and the fades, drawn over the world and under the HUD
static void DrawTransition() {
    if (sStage == Stage::FIGHT && sFlashTimer > 0) {
        GraphicsContext* gfxCtx = gPlayState->state.gfxCtx;
        OPEN_DISPS(gfxCtx);
        OVERLAY_DISP = FillFlash(OVERLAY_DISP, sFlashTimer * 20);
        CLOSE_DISPS(gfxCtx);
    }
    if (sStage == Stage::NONE || sStage == Stage::FIGHT) {
        return;
    }

    GraphicsContext* gfxCtx = gPlayState->state.gfxCtx;

    OPEN_DISPS(gfxCtx);
    Gfx* gfx = OVERLAY_DISP;

    if (sStage == Stage::ZOOM) {
        float t = static_cast<float>(sTimer) / ZOOM_FRAMES;
        float zoom = 1.0f + t * t * 1.4f;
        float spread = 0.01f + t * 0.07f;

        FB_CopyToFramebuffer(&gfx, 0, gReusableFrameBuffer, false, nullptr);
        // Each layer is a little larger; the falling alpha averages them evenly
        for (int i = 0; i < 7; i++) {
            float layer = zoom * (1.0f + i * spread);
            FB_DrawFromFramebufferScaled(&gfx, gReusableFrameBuffer, 255 / (i + 1), 1.0f - layer, 1.0f - layer);
        }
        // Black for the last third
        gfx = FillBlack(gfx, static_cast<int>((t - 0.66f) * 3.0f * 255.0f));
    } else if (sStage == Stage::FADE_OUT) {
        gfx = FillBlack(gfx, 255 * sTimer / FADE_FRAMES);
    } else {
        int frames = sStage == Stage::ARRIVE ? ARRIVE_FRAMES : FADE_FRAMES;
        gfx = FillBlack(gfx, 255 - 255 * sTimer / frames);
    }

    OVERLAY_DISP = gfx;
    CLOSE_DISPS(gfxCtx);
}

// The game's Z-target look: four triangles closing in on the target, and the arrow floating above it
static void DrawReticle(const Reticle& reticle, bool party, Color_RGB8 color) {
    Actor* actor = ReticleActor(reticle, party);
    if (actor == nullptr) {
        return;
    }
    Vec3f center = ReticleCenter(reticle, party);
    GraphicsContext* gfxCtx = gPlayState->state.gfxCtx;

    FrameInterpolation_RecordOpenChild(&reticle, reticle.target);
    OPEN_DISPS(gfxCtx);

    POLY_XLU_DISP = Gfx_SetupDL(POLY_XLU_DISP, 0x7);
    Matrix_Translate(center.x, center.y + (actor->targetArrowOffset * actor->scale.y) + 17.0f, center.z, MTXMODE_NEW);
    Matrix_RotateY(static_cast<u16>(gPlayState->gameplayFrames * 3000) * static_cast<float>(M_PI / 0x8000),
                   MTXMODE_APPLY);
    Matrix_Scale(0.035f, 0.06f, 0.05f, MTXMODE_APPLY);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, color.r, color.g, color.b, 255);
    gSPMatrix(POLY_XLU_DISP++, MATRIX_NEWMTX(gfxCtx), G_MTX_MODELVIEW | G_MTX_LOAD);
    gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gZTargetArrowDL);

    // The triangles are drawn flat on the screen, like the HUD
    Vec3f projected;
    f32 invW;
    Actor_ProjectPos(gPlayState, &center, &projected, &invW);
    float closeIn = (500.0f - reticle.radius) / 420.0f;
    float x = std::clamp(160.0f * projected.x * invW * closeIn, -320.0f, 320.0f);
    float y = std::clamp(120.0f * projected.y * invW * closeIn, -240.0f, 240.0f);
    float stretch = reticle.radius <= 120.0f ? 0.15f : (reticle.radius - 120.0f) * 0.001f + 0.15f;

    OVERLAY_DISP = Gfx_SetupDL(OVERLAY_DISP, 0x39);
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, color.r, color.g, color.b, 255);
    Matrix_Translate(x, y, 0.0f, MTXMODE_NEW);
    Matrix_Scale(stretch, 0.15f, 1.0f, MTXMODE_APPLY);
    Matrix_RotateZ((reticle.spin & 0x7F) * static_cast<float>(M_PI / 64), MTXMODE_APPLY);
    for (int i = 0; i < 4; i++) {
        Matrix_RotateZ(static_cast<float>(M_PI / 2), MTXMODE_APPLY);
        Matrix_Push();
        Matrix_Translate(reticle.radius, reticle.radius, 0.0f, MTXMODE_APPLY);
        gSPMatrix(OVERLAY_DISP++, MATRIX_NEWMTX(gfxCtx), G_MTX_MODELVIEW | G_MTX_LOAD);
        gSPDisplayList(OVERLAY_DISP++, (Gfx*)gZTargetLockOnTriangleDL);
        Matrix_Pop();
    }

    CLOSE_DISPS(gfxCtx);
    FrameInterpolation_RecordCloseChild();
}

static void DrawReticles() {
    if (ReticleActor(sFoeReticle, false) == nullptr && ReticleActor(sPartyReticle, true) == nullptr) {
        return;
    }
    // The HUD's flat projection; the HUD sets it again before drawing itself
    func_8008A994(&gPlayState->interfaceCtx);
    DrawReticle(sFoeReticle, false, { 255, 255, 0 });
    DrawReticle(sPartyReticle, true, { 255, 0, 0 });
}

static void RegisterArena() {
    COND_HOOK(ShouldActorUpdate, true, FreezeActors);
    COND_VB_SHOULD(VB_DRAW_SKELETON_LIMB, true, {
        Gfx** disp = va_arg(args, Gfx**);
        Gfx* dList = va_arg(args, Gfx*);
        int32_t limb = va_arg(args, int32_t);
        Vec3s* jointTable = va_arg(args, Vec3s*);

        CaptureStrikePoint(limb, dList, jointTable);
        if (DrawGlowingLimb(disp, dList, limb, jointTable)) {
            *should = false;
        }
    });
    COND_HOOK(OnPlayDrawBegin, true, [] { sStrikePoints.clear(); });
    COND_HOOK(OnPlayDrawAfterSkyboxFilters, true, DrawDarkness);
    COND_HOOK(OnPlayDrawBegin, true, DarkenScene);
    COND_HOOK(OnPlayDrawEnd, true, DrawTransition);
    COND_HOOK(OnPlayDrawEnd, true, DrawReticles);
}

static RegisterShipInitFunc initFunc(RegisterArena);
