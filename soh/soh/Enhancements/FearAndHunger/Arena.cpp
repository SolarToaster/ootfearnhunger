// The fight takes place where Link stands, with the world hidden and everything else frozen
#include <algorithm>
#include <utility>

#include "Arena.h"
#include "Combat.h"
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
#include "src/overlays/actors/ovl_En_Test/z_en_test.h"
#include "src/overlays/actors/ovl_En_Wf/z_en_wf.h"
#include "src/overlays/actors/ovl_En_Zf/z_en_zf.h"
#include "src/overlays/actors/ovl_En_Mb/z_en_mb.h"
#include "src/overlays/actors/ovl_En_Rd/z_en_rd.h"
#include "src/overlays/actors/ovl_En_Ik/z_en_ik.h"
#include "src/overlays/actors/ovl_En_Dekubaba/z_en_dekubaba.h"
#include "src/overlays/actors/ovl_En_Tite/z_en_tite.h"
#include "src/overlays/actors/ovl_En_Firefly/z_en_firefly.h"
#include "objects/object_sk2/object_sk2.h"
#include "objects/object_wf/object_wf.h"
#include "objects/object_zf/object_zf.h"
#include "objects/object_mb/object_mb.h"
#include "objects/object_rd/object_rd.h"
#include "objects/object_ik/object_ik.h"
#include "objects/object_dekubaba/object_dekubaba.h"
#include "objects/object_st/object_st.h"
#include "objects/object_tite/object_tite.h"
#include "objects/object_firefly/object_firefly.h"
extern PlayState* gPlayState;
int16_t OTRGetRectDimensionFromLeftEdge(float v);
int16_t OTRGetRectDimensionFromRightEdge(float v);
void EnDekubaba_DecideLunge(EnDekubaba* baba, PlayState* play);
}

namespace FearHunger::Arena {

enum class Stage { NONE, ZOOM, ARRIVE, FIGHT, FADE_OUT, FADE_IN };

constexpr int ZOOM_FRAMES = 18;
constexpr int ARRIVE_FRAMES = 10;
constexpr int FADE_FRAMES = 8;
constexpr float FOE_DISTANCE = 140.0f;

// z_en_st.h does not compile as C++; this is the start of EnSt
struct SkulltulaStart {
    Actor actor;
    SkelAnime skelAnime;
};

struct Fighter {
    Actor* actor = nullptr;
    bool alive = true;
    Vec3f slot = {};
    float height = 0.0f;
    float step = 0.0f;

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
};

static Stage sStage = Stage::NONE;
static int sTimer = 0;
static int sAttacker = -1;
static std::vector<Fighter> sFighters;
static std::vector<std::pair<Actor*, ActorFunc>> sHidden;
static bool sInArena = false;

static Vec3f sLinkPos;
static s16 sYaw;
static s16 sCamId = SUBCAM_NONE;
static s16 sPrevHideRoom;
static u8 sPrevSunMoonDisabled;
static SkelAnime sLinkSkelAnime;
static s32 sLinkModelGroup;
static u8 sLinkModelAnimType;
static s32 sStanceModelGroup;

// A point on the arena floor, measured from Link towards the enemies and to the right of the screen
static Vec3f ArenaPoint(float forward, float right, float up) {
    Vec3f point;
    point.x = sLinkPos.x + Math_SinS(sYaw) * forward + Math_SinS(sYaw - 0x4000) * right;
    point.y = sLinkPos.y + up;
    point.z = sLinkPos.z + Math_CosS(sYaw) * forward + Math_CosS(sYaw - 0x4000) * right;
    return point;
}

static SkelAnime* SkelAnimeOf(Actor* actor) {
    switch (actor->id) {
        case ACTOR_EN_TEST:
            return &((EnTest*)actor)->skelAnime;
        case ACTOR_EN_WF:
            return &((EnWf*)actor)->skelAnime;
        case ACTOR_EN_ZF:
            return &((EnZf*)actor)->skelAnime;
        case ACTOR_EN_MB:
            return &((EnMb*)actor)->skelAnime;
        case ACTOR_EN_RD:
            return &((EnRd*)actor)->skelAnime;
        case ACTOR_EN_IK:
            return &((EnIk*)actor)->skelAnime;
        case ACTOR_EN_DEKUBABA:
            return &((EnDekubaba*)actor)->skelAnime;
        case ACTOR_EN_ST:
            return &((SkulltulaStart*)actor)->skelAnime;
        case ACTOR_EN_TITE:
            return &((EnTite*)actor)->skelAnime;
        case ACTOR_EN_FIREFLY:
            return &((EnFirefly*)actor)->skelAnime;
        default:
            return nullptr;
    }
}

static void Loop(SkelAnime* skelAnime, const char* animation) {
    Animation_PlayLoop(skelAnime, (AnimationHeader*)animation);
}

// Each enemy's idle, and whatever it takes to make a dormant one stand up
static void PoseFoe(Fighter& fighter) {
    Actor* actor = fighter.actor;
    SkelAnime* skelAnime = fighter.skelAnime;

    switch (actor->id) {
        case ACTOR_EN_TEST:
            Actor_SetScale(actor, 0.015f);
            Loop(skelAnime, gStalfosMiddleGuardAnim);
            break;
        case ACTOR_EN_WF:
            Actor_SetScale(actor, actor->params == 0 ? 0.0075f : 0.01f);
            Loop(skelAnime, gWolfosWaitingAnim);
            break;
        case ACTOR_EN_ZF: {
            EnZf* zf = (EnZf*)actor;
            fighter.zfAlpha = zf->alpha;
            fighter.zfSheathed = zf->swordSheathed;
            zf->alpha = actor->shape.shadowAlpha = 255;
            zf->swordSheathed = false;
            Loop(skelAnime, gZfCryingAnim);
            break;
        }
        case ACTOR_EN_MB:
            Loop(skelAnime, actor->params == 0 ? gEnMbClubStandStillClubDownAnim : gEnMbSpearStandStillAnim);
            break;
        case ACTOR_EN_RD:
            Loop(skelAnime, gGibdoRedeadIdleAnim);
            break;
        case ACTOR_EN_IK:
            Loop(skelAnime, object_ik_Anim_00DD50);
            skelAnime->playSpeed = 0.0f;
            break;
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
            Loop(skelAnime, gDekuBabaFastChompAnim);
            break;
        }
        case ACTOR_EN_ST:
            fighter.height = 25.0f;
            Loop(skelAnime, object_st_Anim_000304);
            break;
        case ACTOR_EN_TITE:
            Loop(skelAnime, object_tite_Anim_0012E4);
            break;
        case ACTOR_EN_FIREFLY:
            fighter.height = 45.0f;
            Loop(skelAnime, gKeeseFlyAnim);
            break;
    }
}

static void PlaceFoe(Fighter& fighter) {
    Actor* actor = fighter.actor;
    s16 yaw = Math_Vec3f_Yaw(&fighter.slot, &sLinkPos);
    Vec3f pos = fighter.slot;

    pos.x += (sLinkPos.x - pos.x) * fighter.step * 0.35f;
    pos.z += (sLinkPos.z - pos.z) * fighter.step * 0.35f;

    actor->shape.rot.x = actor->shape.rot.z = 0;
    actor->shape.rot.y = actor->world.rot.y = yaw;
    actor->floorHeight = sLinkPos.y;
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
        pos.y += fighter.height;
    }
    actor->world.pos = actor->prevPos = actor->focus.pos = pos;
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

    // The stance Link takes while locked on
    const char* stance = gPlayerAnim_link_normal_waitR_free;
    if (player->modelAnimType == PLAYER_ANIMTYPE_1 || player->modelAnimType == PLAYER_ANIMTYPE_2) {
        stance = gPlayerAnim_link_anchor_waitR;
    } else if (player->modelAnimType == PLAYER_ANIMTYPE_3) {
        stance = gPlayerAnim_link_fighter_waitR_long;
    }
    LinkAnimation_PlayLoop(gPlayState, &player->skelAnime, (LinkAnimationHeader*)stance);

    player->linearVelocity = player->actor.speedXZ = 0.0f;
    player->actor.shape.rot.x = player->actor.shape.rot.z = 0;
    player->actor.shape.rot.y = player->actor.world.rot.y = player->yaw = sYaw;
    player->headLimbRot = {};
    player->upperLimbRot = {};
    player->invincibilityTimer = 0;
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
    sYaw = Math_Vec3f_Yaw(&sLinkPos, &sFighters[0].actor->world.pos);
    sInArena = true;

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
        fighter.skelAnime = SkelAnimeOf(actor);
        fighter.savedSkelAnime = *fighter.skelAnime;
        fighter.slot = ArenaPoint(FOE_DISTANCE, (i - (count - 1) * 0.5f) * 75.0f, 0.0f);

        actor->flags |= ACTOR_FLAG_UPDATE_CULLING_DISABLED | ACTOR_FLAG_DRAW_CULLING_DISABLED;
        PoseFoe(fighter);
        PlaceFoe(fighter);
    }
    PoseLink();

    ForEachActor([player](Actor* actor) {
        if (actor != &player->actor && !IsFighter(actor) && actor->draw != nullptr) {
            sHidden.push_back({ actor, actor->draw });
            actor->draw = nullptr;
        }
    });

    sPrevHideRoom = VREG(94);
    VREG(94) = 1;
    sPrevSunMoonDisabled = gPlayState->envCtx.sunMoonDisabled;
    gPlayState->envCtx.sunMoonDisabled = true;

    sCamId = Play_CreateSubCamera(gPlayState);
    if (sCamId != SUBCAM_NONE) {
        Play_ChangeCameraStatus(gPlayState, CAM_ID_MAIN, CAM_STAT_WAIT);
        Play_ChangeCameraStatus(gPlayState, sCamId, CAM_STAT_ACTIVE);
    }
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
            }
        }
    });
    sHidden.clear();

    Player* player = GET_PLAYER(gPlayState);
    player->skelAnime = sLinkSkelAnime;
    Player_SetModelGroup(player, sLinkModelGroup);
    player->modelAnimType = sLinkModelAnimType;

    VREG(94) = sPrevHideRoom;
    gPlayState->envCtx.sunMoonDisabled = sPrevSunMoonDisabled;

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
        away += left * left * 0.8f;
    }

    // Two or three foes need a little more room
    away += (sFighters.size() - 1) * 0.12f;

    Vec3f at = ArenaPoint(75.0f, -5.0f, 20.0f);
    Vec3f eye = ArenaPoint(75.0f - 215.0f * away, -5.0f + 95.0f * away, 20.0f + 80.0f * away);
    Play_CameraSetAtEye(gPlayState, sCamId, &at, &eye);
    Play_CameraSetFov(gPlayState, sCamId, 60.0f);
}

void Begin(const std::vector<Actor*>& foes) {
    sFighters.clear();
    for (Actor* actor : foes) {
        Fighter fighter;
        fighter.actor = actor;
        sFighters.push_back(fighter);
    }
    sAttacker = -1;
    sStage = Stage::ZOOM;
    sTimer = 0;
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
    Player_SetModelGroup(GET_PLAYER(gPlayState), sStanceModelGroup);

    for (int i = 0; i < static_cast<int>(sFighters.size()); i++) {
        Fighter& fighter = sFighters[i];
        if (fighter.alive) {
            Math_SmoothStepToF(&fighter.step, i == sAttacker ? 1.0f : 0.0f, 0.4f, 0.25f, 0.02f);
            PlaceFoe(fighter);
        }
    }
    UpdateCamera();
}

bool IsActive() {
    return sStage != Stage::NONE;
}

bool IsReady() {
    return sStage == Stage::FIGHT;
}

void Leave() {
    sAttacker = -1;
    sStage = Stage::FADE_OUT;
    sTimer = 0;
}

void Reset(bool restore) {
    if (restore) {
        LeaveArena();
    } else if (sInArena) {
        sInArena = false;
        sCamId = SUBCAM_NONE;
        VREG(94) = sPrevHideRoom;
        sHidden.clear();
    }
    sFighters.clear();
    sStage = Stage::NONE;
}

void SetAttacker(int foe) {
    sAttacker = foe;
}

void FlashFoe(int foe) {
    if (sInArena && sFighters[foe].alive) {
        Actor_SetColorFilter(sFighters[foe].actor, 0x4000, 255, 0, 8);
    }
}

void HighlightFoe(int foe) {
    if (sInArena && foe >= 0 && sFighters[foe].alive && sFighters[foe].actor->colorFilterTimer <= 2) {
        Actor_SetColorFilter(sFighters[foe].actor, 0, 255, 0, 2);
    }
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
                func_800F5B58();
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

void KillFoe(int foe) {
    Fighter& fighter = sFighters[foe];
    if (!fighter.alive) {
        return;
    }
    fighter.alive = false;
    SetDeathFlags(fighter.actor);
    GameInteractor_ExecuteOnEnemyDefeat(fighter.actor);
    Actor_Kill(fighter.actor);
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
        LinkAnimation_Update(gPlayState, &player->skelAnime);
        return;
    }
    for (Fighter& fighter : sFighters) {
        if (fighter.alive && fighter.actor == actor) {
            SkelAnime_Update(fighter.skelAnime);
        }
    }
}

} // namespace FearHunger::Arena

// OPEN_DISPS only links correctly outside a namespace
using namespace FearHunger::Arena;

static Vtx MakeVertex(float x, float z, u8 red, u8 green, u8 blue) {
    Vtx vertex = {};
    vertex.v.ob[0] = static_cast<short>(x);
    vertex.v.ob[2] = static_cast<short>(z);
    vertex.v.cn[0] = red;
    vertex.v.cn[1] = green;
    vertex.v.cn[2] = blue;
    vertex.v.cn[3] = 255;
    return vertex;
}

// A round stone floor fading into the dark
static void DrawFloor() {
    if (!sInArena) {
        return;
    }

    constexpr int SIDES = 12;
    static Vtx vertices[1 + SIDES * 2];
    static bool built = false;

    if (!built) {
        built = true;
        vertices[0] = MakeVertex(0, 0, 92, 80, 70);
        for (int i = 0; i < SIDES; i++) {
            float angle = i * 2.0f * M_PI / SIDES;
            vertices[1 + i] = MakeVertex(sinf(angle) * 170, cosf(angle) * 170, 52, 45, 40);
            vertices[1 + SIDES + i] = MakeVertex(sinf(angle) * 290, cosf(angle) * 290, 0, 0, 0);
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
    gSPSetGeometryMode(POLY_OPA_DISP++, G_ZBUFFER | G_SHADE | G_SHADING_SMOOTH);

    Matrix_Translate(center.x, center.y, center.z, MTXMODE_NEW);
    gSPMatrix(POLY_OPA_DISP++, MATRIX_NEWMTX(gfxCtx), G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPVertex(POLY_OPA_DISP++, reinterpret_cast<uintptr_t>(vertices), 1 + SIDES * 2, 0);

    for (int i = 0; i < SIDES; i++) {
        int inner = 1 + i;
        int innerNext = 1 + (i + 1) % SIDES;
        gSP1Triangle(POLY_OPA_DISP++, 0, inner, innerNext, 0);
        gSP2Triangles(POLY_OPA_DISP++, inner, inner + SIDES, innerNext + SIDES, 0, inner, innerNext + SIDES, innerNext,
                      0);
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

// The blurred zoom and the fades, drawn over the world and under the HUD
static void DrawTransition() {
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

static void RegisterArena() {
    COND_HOOK(ShouldActorUpdate, true, FreezeActors);
    COND_HOOK(OnPlayDrawAfterSkyboxFilters, true, DrawFloor);
    COND_HOOK(OnPlayDrawEnd, true, DrawTransition);
}

static RegisterShipInitFunc initFunc(RegisterArena);
