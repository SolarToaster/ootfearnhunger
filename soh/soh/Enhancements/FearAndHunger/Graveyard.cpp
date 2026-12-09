#include <cmath>
#include <vector>

#include "Enemies.h"
#include "Graveyard.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipInit.hpp"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
extern PlayState* gPlayState;
}

namespace FearHunger::Graveyard {

struct Grave {
    s16 scene;
    s8 room;
    s16 actorId;
    s16 params;
    Vec3f home;
};

static std::vector<Grave> sGraves;
static s32 sDay = -1;

static void StartDayIfNew() {
    if (gSaveContext.totalDays != sDay) {
        sDay = gSaveContext.totalDays;
        sGraves.clear();
    }
}

void Bury(Actor* actor, float homeX, float homeY, float homeZ) {
    const EnemyDef* def = FindEnemy(actor);
    // Bosses and minibosses stay dead through their own flags
    if (def == nullptr || def->music == Music::BOSS) {
        return;
    }
    StartDayIfNew();
    sGraves.push_back({ gPlayState->sceneNum, actor->room, actor->id, actor->params, { homeX, homeY, homeZ } });
}

static bool IsBuried(Actor* actor) {
    StartDayIfNew();
    for (const Grave& grave : sGraves) {
        if (grave.scene == gPlayState->sceneNum && grave.room == actor->room && grave.actorId == actor->id &&
            grave.params == actor->params && fabsf(grave.home.x - actor->home.pos.x) < 1.0f &&
            fabsf(grave.home.y - actor->home.pos.y) < 1.0f && fabsf(grave.home.z - actor->home.pos.z) < 1.0f) {
            return true;
        }
    }
    return false;
}

static void RegisterGraveyard() {
    COND_HOOK(OnActorInit, true, [](void* actorRef) {
        Actor* actor = static_cast<Actor*>(actorRef);
        if (gPlayState != nullptr && actor->update != nullptr && FindEnemy(actor) != nullptr && IsBuried(actor)) {
            Actor_Kill(actor);
        }
    });
    COND_HOOK(OnLoadGame, true, [](int32_t) {
        sGraves.clear();
        sDay = -1;
    });
}

static RegisterShipInitFunc initFunc(RegisterGraveyard);

} // namespace FearHunger::Graveyard
