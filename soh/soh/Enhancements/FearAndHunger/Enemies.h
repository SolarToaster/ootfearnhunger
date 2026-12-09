#pragma once

#include <cstddef>
#include <cstdint>

#include "CombatLogic.h"

struct Actor;
struct SkelAnime;

namespace FearHunger {

enum class Music { NORMAL, BOSS };

// Actor params are 16 bits, so this never matches a real value
constexpr int ANY_PARAMS = 0x10000;

// Everything the turn-based combat needs to know about one kind of enemy.
// Animations are asset paths, the same strings the game's asset headers define.
struct EnemyDef {
    int16_t actorId;
    int params = ANY_PARAMS;
    EnemyStats stats;
    Music music = Music::NORMAL;
    // Where the actor keeps its SkelAnime; most actors put it right after the Actor
    size_t skelAnimeOffset;
    const char* idleAnim = nullptr;
    float idleSpeed = 1.0f;
    const char* attackAnim = nullptr;
    // Frame of attackAnim where the blow lands; below zero means the last frame
    float hitFrame = -1.0f;
    // How far off the ground it fights, for flyers
    float height = 0.0f;
    // Some enemies wait small or hidden; zero keeps the actor's own scale
    float scale = 0.0f;
    bool (*canFight)(Actor* actor) = nullptr;
};

// Call from a RegisterShipInitFunc. A later entry for the same actor and params replaces the earlier one
void RegisterEnemy(const EnemyDef& def);
const EnemyDef* FindEnemy(Actor* actor);
SkelAnime* SkelAnimeOf(Actor* actor, const EnemyDef& def);

} // namespace FearHunger
