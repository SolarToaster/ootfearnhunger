#pragma once

#include <vector>

struct Actor;

// What a fight looks like: the zoom in, the dark arena, stances and camera
namespace FearHunger::Arena {

// Starts the blurred zoom. Fighters are moved once the screen is black
void Begin(const std::vector<Actor*>& foes);
// Once per game frame
void Update();
// From the first frame of the zoom until the world is back
bool IsActive();
// The arena is on screen and the fight can run
bool IsReady();
// Fade out, put the world back, fade in
void Leave();
// Immediate, for when there is no time to fade. Pass false if the scene is already gone
void Reset(bool restore);

// -1 for nobody
void SetAttacker(int foe);
void HighlightFoe(int foe);
void FlashFoe(int foe);
void KillFoe(int foe);

} // namespace FearHunger::Arena
