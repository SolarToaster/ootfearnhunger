#include "CombatLogic.h"

#include <algorithm>

namespace FearHunger {

static const char* sLimbNames[] = { "LEFT ARM", "RIGHT ARM", "LEFT LEG", "RIGHT LEG", "BODY" };

constexpr int RESULT_FRAMES = 30;
constexpr int SKILL_IMPACT = 24;

Battle::Battle(Body& body, const std::vector<EnemyStats>& enemies, std::function<int(int)> roll, bool ambush)
    : mBody(body), mRoll(std::move(roll)), mAmbush(ambush) {
    for (const EnemyStats& stats : enemies) {
        int sameKind = 0;
        int before = 0;
        for (size_t i = 0; i < enemies.size(); i++) {
            if (std::string(enemies[i].name) == stats.name) {
                sameKind++;
                before += i < mFoes.size();
            }
        }

        Foe foe;
        foe.stats = stats;
        foe.name = stats.name;
        if (sameKind > 1) {
            foe.name += std::string(" ") + static_cast<char>('A' + before);
        }
        foe.hp = stats.hp;
        mFoes.push_back(foe);
    }
    StartTurn();
    if (mAmbush) {
        StepResult ignored;
        mActionDone = true;
        StartDefend(ignored);
    }
}

void Battle::StartTurn() {
    mPhase = Phase::MENU;
    mCursor = 0;
    mAttacker = -1;
    mExposed = -1;
    mGuarding = false;
    mActionDone = false;
    mMessage.clear();

    std::vector<int> limbs;
    for (int i = 0; i < LIMB_COUNT; i++) {
        if (mBody.Has(i)) {
            limbs.push_back(i);
        }
    }

    for (Foe& foe : mFoes) {
        foe.acted = false;
        if (!foe.Alive()) {
            continue;
        }
        foe.intentLimb = (limbs.empty() || mRoll(100) < 25) ? NO_LIMB : limbs[mRoll((int)limbs.size())];
        foe.severing = foe.intentLimb != NO_LIMB && !foe.WeaponBroken() && mRoll(100) < foe.stats.severPercent;
    }
}

std::vector<int> Battle::LivingFoes() const {
    std::vector<int> living;
    for (int i = 0; i < (int)mFoes.size(); i++) {
        if (mFoes[i].Alive()) {
            living.push_back(i);
        }
    }
    return living;
}

int Battle::NextAttacker() const {
    for (int i = 0; i < (int)mFoes.size(); i++) {
        if (mFoes[i].Alive() && !mFoes[i].acted) {
            return i;
        }
    }
    return -1;
}

int Battle::SelectedFoe() const {
    if (mPhase == Phase::ENEMY_SELECT) {
        return LivingFoes()[mCursor];
    }
    return mPhase == Phase::TARGET ? mFoe : -1;
}

std::string Battle::Intent(int index) const {
    const Foe& foe = mFoes[index];
    std::string text = foe.name + (foe.severing ? " winds up a SEVERING STRIKE at your " : " aims at your ");
    return text + sLimbNames[foe.intentLimb];
}

std::string Battle::BasicAttackName() const {
    if (mBody.Has(ARM_LEFT)) {
        return "Sword";
    }
    if (mBody.Has(ARM_RIGHT)) {
        return "Shield Strike";
    }
    return mBody.LegCount() == 2 ? "Kick" : "Headbutt";
}

Event Battle::BasicAttackEvent() const {
    if (mBody.Has(ARM_LEFT)) {
        return Event::SWORD;
    }
    if (mBody.Has(ARM_RIGHT)) {
        return Event::SHIELD_STRIKE;
    }
    return mBody.LegCount() == 2 ? Event::KICK : Event::HEADBUTT;
}

int Battle::BasicAttackDamage() const {
    if (mBody.Has(ARM_LEFT)) {
        return 20;
    }
    if (mBody.Has(ARM_RIGHT) || mBody.LegCount() == 2) {
        return 12;
    }
    return 8;
}

int Battle::HitChance(Target target) const {
    switch (target) {
        case Target::HEAD:
            return 40;
        case Target::WEAPON:
            return 65;
        case Target::LEGS:
            return 70;
        default:
            return 95;
    }
}

int Battle::ParryWindow() const {
    return mAttacker >= 0 && mFoes[mAttacker].LegsBroken() ? 5 : 3;
}

int Battle::DodgeWindow() const {
    if (mAttacker < 0) {
        return 6;
    }
    const Foe& foe = mFoes[mAttacker];
    return (foe.severing ? 3 : 6) + (foe.LegsBroken() ? 2 : 0);
}

std::vector<Option> Battle::Options() const {
    if (mPhase == Phase::MENU) {
        return {
            { "Attack (" + BasicAttackName() + ")", true },
            { "Guard", mBody.Has(ARM_RIGHT) },
            { "Skills (" + std::to_string(mCharges) + ")", mCharges > 0 },
            { "Flee", mBody.LegCount() > 0 },
        };
    }
    if (mPhase == Phase::SKILL_MENU) {
        return {
            { "Jump Slash (left arm, both legs)", mBody.Has(ARM_LEFT) && mBody.LegCount() == 2 },
            { "Shield Bash (right arm)", mBody.Has(ARM_RIGHT) },
        };
    }
    if (mPhase == Phase::ENEMY_SELECT) {
        std::vector<Option> options;
        for (int i : LivingFoes()) {
            options.push_back({ mFoes[i].name + "  HP " + std::to_string(mFoes[i].hp), true });
        }
        return options;
    }
    if (mPhase == Phase::TARGET) {
        bool sure = mAction == Action::JUMP_SLASH;
        auto label = [&](const char* name, Target target) {
            return std::string(name) + (sure ? "" : "  " + std::to_string(HitChance(target)) + "%");
        };
        return {
            { label("Body", Target::BODY), true },
            { label("Head", Target::HEAD), true },
            { label("Weapon arm", Target::WEAPON), !mFoes[mFoe].WeaponBroken() },
            { label("Legs", Target::LEGS), !mFoes[mFoe].LegsBroken() },
        };
    }
    return {};
}

std::string Battle::DamageFoe(Foe& foe, Target target, int amount) {
    std::string note;

    switch (target) {
        case Target::BODY:
            foe.hp -= amount;
            break;
        case Target::HEAD:
            foe.hp -= mAction == Action::JUMP_SLASH ? amount * 3 / 2 : amount * 5 / 2;
            break;
        case Target::WEAPON:
            foe.weaponHp -= amount;
            foe.hp -= amount / 2;
            if (foe.WeaponBroken()) {
                note = " Its weapon arm comes off!";
                foe.severing = false;
            }
            break;
        case Target::LEGS:
            foe.legsHp -= amount;
            foe.hp -= amount / 2;
            if (foe.LegsBroken()) {
                note = " Its leg gives out!";
            }
            break;
    }
    if (!foe.Alive()) {
        foe.hp = 0;
        note = " " + foe.name + " falls!";
    }
    return note;
}

void Battle::ShowResult(Phase phase) {
    mPhase = phase;
    mTimer = 0;
}

void Battle::Commit(StepResult& result) {
    mGuarding = mAction == Action::GUARD;
    // With no legs the enemy moves first
    if (mBody.LegCount() == 0) {
        StartDefend(result);
    } else {
        ResolveAction(result);
    }
}

void Battle::ResolveAction(StepResult& result) {
    mActionDone = true;
    // The chosen foe may already have fallen to a counter when it moved first
    if (!mFoes[mFoe].Alive()) {
        mFoe = LivingFoes()[0];
    }

    switch (mAction) {
        case Action::ATTACK:
            result.sound = Sound::SWING;
            result.event = BasicAttackEvent();
            result.foe = mFoe;
            if (mRoll(100) < HitChance(mTarget)) {
                std::string note = DamageFoe(mFoes[mFoe], mTarget, BasicAttackDamage());
                mMessage = "Your " + BasicAttackName() + " hits." + note;
                result.sound = Sound::HIT;
            } else {
                mMessage = "Your " + BasicAttackName() + " misses.";
            }
            break;
        case Action::GUARD:
            mMessage = "You raise your shield.";
            result.sound = Sound::CONFIRM;
            result.event = Event::GUARD;
            break;
        case Action::JUMP_SLASH:
        case Action::SHIELD_BASH:
            mCharges--;
            result.event = mAction == Action::JUMP_SLASH ? Event::JUMP_SLASH : Event::SHIELD_BASH;
            result.foe = mFoe;
            mPhase = Phase::SKILL_TIMING;
            mTimer = 0;
            mImpact = SKILL_IMPACT;
            mPressFrame = -1;
            return;
        case Action::FLEE:
            mFled = mRoll(100) < (mBody.LegCount() == 2 ? 75 : 30);
            result.event = Event::FLEE;
            mMessage = mFled ? "You get away." : "You fail to get away.";
            result.sound = mFled ? Sound::CONFIRM : Sound::DENIED;
            break;
    }
    ShowResult(Phase::ACTION_RESULT);
}

void Battle::ResolveSkill(StepResult& result) {
    bool success = mPressFrame >= mImpact - SkillWindow() + 1 && mPressFrame <= mImpact + 1;
    Foe& foe = mFoes[mFoe];

    if (mAction == Action::JUMP_SLASH) {
        if (success) {
            std::string note = DamageFoe(foe, mTarget, 45);
            mMessage = "Jump Slash lands!" + note;
            result.sound = Sound::HIT;
        } else {
            std::string note = DamageFoe(foe, mTarget, 10);
            mMessage = "You stumble." + note;
            result.sound = Sound::DENIED;
            int next = NextAttacker();
            if (next >= 0) {
                mFoes[next].intentLimb = ARM_LEFT;
                mExposed = next;
                mMessage += " Your LEFT ARM is exposed!";
            }
        }
    } else {
        std::string note = DamageFoe(foe, Target::BODY, success ? 15 : 5);
        if (success && foe.Alive() && !foe.acted) {
            foe.acted = true;
            mMessage = "Shield Bash staggers " + foe.name + ". Its attack is stopped!";
        } else {
            mMessage = (success ? "Shield Bash connects." : "Your bash glances off.") + note;
        }
        result.sound = success ? Sound::PARRY : Sound::HIT;
    }
    ShowResult(Phase::ACTION_RESULT);
}

void Battle::StartDefend(StepResult& result) {
    mAttacker = NextAttacker();
    mPhase = Phase::DEFEND;
    mTimer = 0;
    mImpact = 24 + mRoll(14);
    mPressFrame = -1;
    mPress = Press::NONE;
    mMessage = mAmbush ? "Ambush!" : "";
    mAmbush = false;
    result.sound = Sound::TELL;
    result.event = Event::FOE_ATTACK;
    result.foe = mAttacker;
}

void Battle::ResolveDefend(StepResult& result) {
    Foe& foe = mFoes[mAttacker];
    foe.acted = true;

    int window = mPress == Press::PARRY ? ParryWindow() : DodgeWindow();
    bool timed = mPress != Press::NONE && mPressFrame >= mImpact - window + 1 && mPressFrame <= mImpact + 1;
    int damage = foe.WeaponBroken() ? foe.stats.damage / 2 : foe.stats.damage;
    int wear = mExposed == mAttacker ? 2 : 1;
    bool limbHit = foe.intentLimb != NO_LIMB && mBody.Has(foe.intentLimb);

    if (timed && mPress == Press::PARRY) {
        std::string note = DamageFoe(foe, Target::BODY, 15);
        mMessage = "PERFECT PARRY! You counter." + note;
        result.sound = Sound::PARRY;
        result.event = Event::PARRY;
    } else if (timed) {
        mMessage = "You dodge.";
        result.sound = Sound::SWING;
        result.event = Event::DODGE;
    } else if (mGuarding && mBody.Has(ARM_RIGHT)) {
        result.damage = damage / 2;
        if (limbHit) {
            int loss = (foe.severing ? 60 : 25) * wear;
            mBody.hp[foe.intentLimb] = std::max(1, mBody.hp[foe.intentLimb] - loss);
        }
        mMessage = "Your guard holds.";
        result.sound = Sound::PARRY;
        result.event = Event::BLOCKED;
    } else {
        result.damage = damage;
        result.sound = Sound::HURT;
        result.event = Event::HURT;
        mMessage = "You are hit.";
        if (limbHit) {
            mBody.hp[foe.intentLimb] = foe.severing ? 0 : std::max(0, mBody.hp[foe.intentLimb] - 40 * wear);
            if (!mBody.Has(foe.intentLimb)) {
                mMessage = std::string("Your ") + sLimbNames[foe.intentLimb] + " is SEVERED!";
            }
        }
    }
    result.foe = mAttacker;
    ShowResult(Phase::DEFEND_RESULT);
}

StepResult Battle::Step(const Input& input) {
    StepResult result;

    switch (mPhase) {
        case Phase::MENU:
        case Phase::SKILL_MENU:
        case Phase::ENEMY_SELECT:
        case Phase::TARGET: {
            std::vector<Option> options = Options();
            int count = (int)options.size();

            if (input.up || input.down) {
                mCursor = (mCursor + (input.up ? count - 1 : 1)) % count;
                result.sound = Sound::CURSOR;
            } else if (input.b && mPhase != Phase::MENU) {
                mPhase = Phase::MENU;
                mCursor = 0;
                result.sound = Sound::CANCEL;
            } else if (input.a) {
                if (!options[mCursor].enabled) {
                    result.sound = Sound::DENIED;
                    break;
                }
                result.sound = Sound::CONFIRM;
                if (mPhase == Phase::MENU) {
                    if (mCursor == 0) {
                        mAction = Action::ATTACK;
                        ChooseFoe(result, -1);
                    } else if (mCursor == 1) {
                        mAction = Action::GUARD;
                        Commit(result);
                    } else if (mCursor == 2) {
                        mPhase = Phase::SKILL_MENU;
                        mCursor = 0;
                    } else {
                        mAction = Action::FLEE;
                        Commit(result);
                    }
                } else if (mPhase == Phase::SKILL_MENU) {
                    mAction = mCursor == 0 ? Action::JUMP_SLASH : Action::SHIELD_BASH;
                    ChooseFoe(result, -1);
                } else if (mPhase == Phase::ENEMY_SELECT) {
                    ChooseFoe(result, LivingFoes()[mCursor]);
                } else {
                    mTarget = static_cast<Target>(mCursor);
                    Commit(result);
                }
            }
            break;
        }
        case Phase::SKILL_TIMING:
            mTimer++;
            if (input.a && mPressFrame < 0) {
                mPressFrame = mTimer;
            }
            if (mTimer > mImpact) {
                // The limb the skill needs may have been lost to an enemy that moved first
                bool usable =
                    mAction == Action::JUMP_SLASH ? mBody.Has(ARM_LEFT) && mBody.LegCount() == 2 : mBody.Has(ARM_RIGHT);
                if (usable) {
                    ResolveSkill(result);
                } else {
                    mMessage = "You can no longer do that.";
                    ShowResult(Phase::ACTION_RESULT);
                }
            }
            break;
        case Phase::DEFEND:
            mTimer++;
            if (mPressFrame < 0 && (input.a || input.b)) {
                bool canParry = mBody.Has(ARM_RIGHT);
                bool canDodge = mBody.LegCount() == 2;
                if (input.b && canParry) {
                    mPress = Press::PARRY;
                    mPressFrame = mTimer;
                } else if (input.a && canDodge) {
                    mPress = Press::DODGE;
                    mPressFrame = mTimer;
                } else {
                    result.sound = Sound::DENIED;
                }
            }
            if (mTimer > mImpact) {
                ResolveDefend(result);
            }
            break;
        case Phase::ACTION_RESULT:
            if (++mTimer < RESULT_FRAMES) {
                break;
            }
            if (LivingFoes().empty()) {
                mPhase = Phase::WON;
            } else if (mFled) {
                mPhase = Phase::FLED;
            } else if (NextAttacker() >= 0) {
                StartDefend(result);
            } else {
                StartTurn();
                result.sound = Sound::OPEN;
            }
            break;
        case Phase::DEFEND_RESULT:
            if (++mTimer < RESULT_FRAMES) {
                break;
            }
            if (LivingFoes().empty()) {
                mPhase = Phase::WON;
            } else if (NextAttacker() >= 0) {
                StartDefend(result);
            } else if (!mActionDone) {
                mAttacker = -1;
                ResolveAction(result);
            } else {
                StartTurn();
                result.sound = Sound::OPEN;
            }
            break;
        case Phase::WON:
        case Phase::FLED:
            break;
    }

    return result;
}

// Picks who to act on, asking only when there is more than one
void Battle::ChooseFoe(StepResult& result, int foe) {
    std::vector<int> living = LivingFoes();
    if (foe < 0 && living.size() > 1) {
        mPhase = Phase::ENEMY_SELECT;
        mCursor = 0;
        return;
    }

    mFoe = foe < 0 ? living[0] : foe;
    if (mAction == Action::SHIELD_BASH) {
        Commit(result);
    } else {
        mPhase = Phase::TARGET;
        mCursor = 0;
    }
}

} // namespace FearHunger
