#pragma once

struct Actor;

// Enemies killed in battle stay dead until the next day
namespace FearHunger::Graveyard {

// The home position is where the enemy was placed in the scene, before any fight moved it
void Bury(Actor* actor, float homeX, float homeY, float homeZ);

} // namespace FearHunger::Graveyard
