#include "CombatLogic.h"

#include <algorithm>

namespace FearHunger {

static const char* sLimbNames[] = { "LEFT ARM", "RIGHT ARM", "LEFT LEG", "RIGHT LEG", "BODY" };

constexpr int RESULT_FRAMES = 30;
constexpr int SKILL_IMPACT = 24;

Battle::Battle(Body& body, const EnemyStats& stats, std::function<int(int)> roll)
    : mBody(body), mStats(stats), mRoll(std::move(roll)), mEnemyHp(stats.hp) {
    StartTurn();
}

void Battle::StartTurn() {
    mPhase = Phase::MENU;
    mCursor = 0;
    mGuarding = false;
    mExposed = false;
    mEnemyDone = false;
    mActionDone = false;
    mMessage.clear();

    std::vector<int> limbs;
    for (int i = 0; i < LIMB_COUNT; i++) {
        if (mBody.Has(i)) {
            limbs.push_back(i);
        }
    }

    mIntentLimb = (limbs.empty() || mRoll(100) < 25) ? NO_LIMB : limbs[mRoll((int)limbs.size())];
    mSevering = mIntentLimb != NO_LIMB && !WeaponBroken() && mRoll(100) < mStats.severPercent;
}

std::string Battle::Intent() const {
    std::string text =
        std::string(mStats.name) + (mSevering ? " winds up a SEVERING STRIKE at your " : " aims at your ");
    return text + sLimbNames[mIntentLimb];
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
    return LegsBroken() ? 5 : 3;
}

int Battle::DodgeWindow() const {
    return (mSevering ? 3 : 6) + (LegsBroken() ? 2 : 0);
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
    if (mPhase == Phase::TARGET) {
        bool sure = mAction == Action::JUMP_SLASH;
        auto label = [&](const char* name, Target target) {
            return std::string(name) + (sure ? "" : "  " + std::to_string(HitChance(target)) + "%");
        };
        return {
            { label("Body", Target::BODY), true },
            { label("Head", Target::HEAD), true },
            { label("Weapon arm", Target::WEAPON), !WeaponBroken() },
            { label("Legs", Target::LEGS), !LegsBroken() },
        };
    }
    return {};
}

std::string Battle::DamageEnemy(int amount) {
    std::string note;

    switch (mTarget) {
        case Target::BODY:
            mEnemyHp -= amount;
            break;
        case Target::HEAD:
            mEnemyHp -= mAction == Action::JUMP_SLASH ? amount * 3 / 2 : amount * 5 / 2;
            break;
        case Target::WEAPON:
            mWeaponHp -= amount;
            mEnemyHp -= amount / 2;
            if (WeaponBroken()) {
                note = " Its weapon arm comes off!";
                mSevering = false;
            }
            break;
        case Target::LEGS:
            mLegsHp -= amount;
            mEnemyHp -= amount / 2;
            if (LegsBroken()) {
                note = " Its leg gives out!";
            }
            break;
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

    switch (mAction) {
        case Action::ATTACK:
            result.sound = Sound::SWING;
            if (mRoll(100) < HitChance(mTarget)) {
                std::string note = DamageEnemy(BasicAttackDamage());
                mMessage = "Your " + BasicAttackName() + " hits." + note;
                result.sound = Sound::HIT;
            } else {
                mMessage = "Your " + BasicAttackName() + " misses.";
            }
            break;
        case Action::GUARD:
            mMessage = "You raise your shield.";
            result.sound = Sound::CONFIRM;
            break;
        case Action::JUMP_SLASH:
        case Action::SHIELD_BASH:
            mCharges--;
            mPhase = Phase::SKILL_TIMING;
            mTimer = 0;
            mImpact = SKILL_IMPACT;
            mPressFrame = -1;
            return;
        case Action::FLEE:
            mFled = mRoll(100) < (mBody.LegCount() == 2 ? 75 : 30);
            mMessage = mFled ? "You get away." : "You fail to get away.";
            result.sound = mFled ? Sound::CONFIRM : Sound::DENIED;
            break;
    }
    ShowResult(Phase::ACTION_RESULT);
}

void Battle::ResolveSkill(StepResult& result) {
    bool success = mPressFrame >= mImpact - SkillWindow() + 1 && mPressFrame <= mImpact + 1;

    if (mAction == Action::JUMP_SLASH) {
        if (success) {
            std::string note = DamageEnemy(45);
            mMessage = "Jump Slash lands!" + note;
            result.sound = Sound::HIT;
        } else {
            DamageEnemy(10);
            mMessage = "You stumble. Your LEFT ARM is exposed!";
            result.sound = Sound::DENIED;
            if (!mEnemyDone) {
                mIntentLimb = ARM_LEFT;
                mExposed = true;
            }
        }
    } else {
        mTarget = Target::BODY;
        DamageEnemy(success ? 15 : 5);
        if (success && !mEnemyDone) {
            mEnemyDone = true;
            mMessage = "Shield Bash staggers it. Its attack is stopped!";
        } else {
            mMessage = success ? "Shield Bash connects." : "Your bash glances off.";
        }
        result.sound = success ? Sound::PARRY : Sound::HIT;
    }
    ShowResult(Phase::ACTION_RESULT);
}

void Battle::StartDefend(StepResult& result) {
    mPhase = Phase::DEFEND;
    mTimer = 0;
    mImpact = 24 + mRoll(14);
    mPressFrame = -1;
    mPress = Press::NONE;
    mMessage.clear();
    result.sound = Sound::TELL;
}

void Battle::ResolveDefend(StepResult& result) {
    mEnemyDone = true;

    int window = mPress == Press::PARRY ? ParryWindow() : DodgeWindow();
    bool timed = mPress != Press::NONE && mPressFrame >= mImpact - window + 1 && mPressFrame <= mImpact + 1;
    int damage = WeaponBroken() ? mStats.damage / 2 : mStats.damage;
    int wear = mExposed ? 2 : 1;
    bool limbHit = mIntentLimb != NO_LIMB && mBody.Has(mIntentLimb);

    if (timed && mPress == Press::PARRY) {
        mTarget = Target::BODY;
        DamageEnemy(15);
        mMessage = "PERFECT PARRY! You counter.";
        result.sound = Sound::PARRY;
    } else if (timed) {
        mMessage = "You dodge.";
        result.sound = Sound::SWING;
    } else if (mGuarding && mBody.Has(ARM_RIGHT)) {
        result.damage = damage / 2;
        if (limbHit) {
            int loss = (mSevering ? 60 : 25) * wear;
            mBody.hp[mIntentLimb] = std::max(1, mBody.hp[mIntentLimb] - loss);
        }
        mMessage = "Your guard holds.";
        result.sound = Sound::PARRY;
    } else {
        result.damage = damage;
        result.sound = Sound::HURT;
        mMessage = "You are hit.";
        if (limbHit) {
            mBody.hp[mIntentLimb] = mSevering ? 0 : std::max(0, mBody.hp[mIntentLimb] - 40 * wear);
            if (!mBody.Has(mIntentLimb)) {
                mMessage = std::string("Your ") + sLimbNames[mIntentLimb] + " is SEVERED!";
            }
        }
    }
    ShowResult(Phase::DEFEND_RESULT);
}

StepResult Battle::Step(const Input& input) {
    StepResult result;

    switch (mPhase) {
        case Phase::MENU:
        case Phase::SKILL_MENU:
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
                        mPhase = Phase::TARGET;
                        mCursor = 0;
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
                    if (mCursor == 0) {
                        mAction = Action::JUMP_SLASH;
                        mPhase = Phase::TARGET;
                        mCursor = 0;
                    } else {
                        mAction = Action::SHIELD_BASH;
                        Commit(result);
                    }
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
            if (mEnemyHp <= 0) {
                mPhase = Phase::WON;
            } else if (mFled) {
                mPhase = Phase::FLED;
            } else if (!mEnemyDone) {
                StartDefend(result);
            } else {
                StartTurn();
            }
            break;
        case Phase::DEFEND_RESULT:
            if (++mTimer < RESULT_FRAMES) {
                break;
            }
            if (mEnemyHp <= 0) {
                mPhase = Phase::WON;
            } else if (!mActionDone) {
                ResolveAction(result);
            } else {
                StartTurn();
            }
            break;
        case Phase::WON:
        case Phase::FLED:
            break;
    }

    return result;
}

} // namespace FearHunger
