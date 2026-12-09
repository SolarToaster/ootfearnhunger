#pragma once

#include <vector>

#include "CombatLogic.h"
#include "Enemies.h"

struct Actor;

// What a fight looks like: the zoom in, the arena, music, animations and camera
namespace FearHunger::Arena {

// Starts the blurred zoom. Fighters are moved once the screen is black
void Begin(const std::vector<Actor*>& foes, Music music);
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

// speed plays Link's move faster, for the quickening swings of a Flurry
void OnEvent(Event event, int foe, float speed = 1.0f);
// Each frame; attacker is -1 when nobody is attacking. While an enemy attacks, Link moves in real time,
// locked on to it: A with a direction dodges, R shields. Its weapon glints at the glint frame in the colour
// of what stops it, and its real swing has to touch Link to land
void UpdateDefend(int attacker, int timer, int glint, int impact, Counter counter);
// How the swing ended, once; NONE until it touches Link's shield or body
Defense TakeDefense();
void SetGuarding(bool guarding);
// Lights up one part of a foe (a Part), or the whole foe with -1; foe -1 for none
void SetGlow(int foe, int part);
// Z-target reticles: yellow on the foe being picked, red on the party member a foe is going for.
// -1 for none; party member 0 is Link
void SetReticles(int foe, int partyMember);
// Flashes the foe after delay frames, when the blow lands, and removes it if it died
void HitFoe(int foe, bool killed, int delay, bool explosive = false);
// No hits or deaths left to play out
bool Settled();
// A taunt now and then from a foe
void NewTurn();
// Lets go of Link after a hookshot dragged him to a foe
void ReleasePull();

} // namespace FearHunger::Arena
