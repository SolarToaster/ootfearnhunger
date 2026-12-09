#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "CombatLogic.h"

struct Actor;
struct SkelAnime;

namespace FearHunger {

enum class Music { NORMAL, BOSS };

// Actor params are 16 bits, so this never matches a real value
// In the same order as the target menu
enum class Part { BODY, HEAD, WEAPON, LEGS };

// Limbs by index (1 is the root, as in each enemy's limb list) or by display list asset name
struct PartLimbs {
    std::vector<int> limbs;
    std::vector<const char*> displayLists;

    bool Empty() const {
        return limbs.empty() && displayLists.empty();
    }
};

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
    const char* hurtAnim = nullptr;
    const char* deathAnim = nullptr;
    // Sound effect ids; zero for none
    uint16_t attackVoice = 0;
    uint16_t attackSound = 0;
    uint16_t hurtVoice = 0;
    uint16_t deathVoice = 0;
    // Now and then at the start of a turn
    uint16_t tauntVoice = 0;
    // Hits clank instead of cutting
    bool armored = false;
    // How far off the ground it fights, for flyers
    float height = 0.0f;
    // Where the lock-on reticle sits, above where the actor is placed
    float aimHeight = 40.0f;
    // Some enemies wait small or hidden; zero keeps the actor's own scale
    float scale = 0.0f;
    bool (*canFight)(Actor* actor) = nullptr;
    // Bosses only: whether the intro cutscene has played. The fight then starts as soon as Link can move
    bool (*introOver)(Actor* actor) = nullptr;
    // Head, weapon arm and legs, for the glow when aiming. The body is every other limb.
    // A part left empty lights up the whole enemy
    PartLimbs head;
    PartLimbs weapon;
    PartLimbs legs;
};

// Call from a RegisterShipInitFunc. A later entry for the same actor and params replaces the earlier one
void RegisterEnemy(const EnemyDef& def);
const EnemyDef* FindEnemy(Actor* actor);
SkelAnime* SkelAnimeOf(Actor* actor, const EnemyDef& def);

} // namespace FearHunger
