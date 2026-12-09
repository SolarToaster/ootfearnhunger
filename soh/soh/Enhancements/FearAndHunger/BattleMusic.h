#pragma once

#include "Enemies.h"

namespace FearHunger::BattleMusic {

void Start(Music music);
// Puts back what was playing before the fight
void Stop();
// For when the scene changes and its own music takes over
void Forget();

} // namespace FearHunger::BattleMusic
