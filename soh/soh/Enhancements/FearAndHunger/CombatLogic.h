#pragma once

#include <functional>
#include <string>
#include <vector>

// Turn-based combat rules, kept free of game headers
namespace FearHunger {

enum Limb { ARM_LEFT, ARM_RIGHT, LEG_LEFT, LEG_RIGHT, LIMB_COUNT };
constexpr int NO_LIMB = LIMB_COUNT;
constexpr int LIMB_MAX_HP = 100;

struct Body {
    int hp[LIMB_COUNT] = { LIMB_MAX_HP, LIMB_MAX_HP, LIMB_MAX_HP, LIMB_MAX_HP };

    bool Has(int limb) const {
        return hp[limb] > 0;
    }
    int ArmCount() const {
        return Has(ARM_LEFT) + Has(ARM_RIGHT);
    }
    int LegCount() const {
        return Has(LEG_LEFT) + Has(LEG_RIGHT);
    }
};

struct EnemyStats {
    const char* name;
    int hp;
    int damage; // 16 is one heart
    int severPercent;
};

struct Input {
    bool up = false;
    bool down = false;
    bool a = false;
    bool b = false;
};

enum class Phase { MENU, SKILL_MENU, TARGET, SKILL_TIMING, ACTION_RESULT, DEFEND, DEFEND_RESULT, WON, FLED };

enum class Sound { NONE, CURSOR, CONFIRM, CANCEL, DENIED, SWING, HIT, PARRY, HURT, TELL };

struct StepResult {
    Sound sound = Sound::NONE;
    int damage = 0;
};

struct Option {
    std::string label;
    bool enabled;
};

class Battle {
  public:
    Battle(Body& body, const EnemyStats& stats, std::function<int(int)> roll);

    StepResult Step(const Input& input);

    Phase GetPhase() const {
        return mPhase;
    }
    int Cursor() const {
        return mCursor;
    }
    std::vector<Option> Options() const;
    std::string Intent() const;
    bool IsSevering() const {
        return mSevering;
    }
    const std::string& Message() const {
        return mMessage;
    }
    const EnemyStats& Enemy() const {
        return mStats;
    }
    int EnemyHp() const {
        return mEnemyHp;
    }
    bool WeaponBroken() const {
        return mWeaponHp <= 0;
    }
    bool LegsBroken() const {
        return mLegsHp <= 0;
    }
    int SkillCharges() const {
        return mCharges;
    }
    // Timing bar, all in game frames
    int Timer() const {
        return mTimer;
    }
    int Impact() const {
        return mImpact;
    }
    int ParryWindow() const;
    int DodgeWindow() const;
    int SkillWindow() const {
        return 4;
    }
    bool HasPressed() const {
        return mPressFrame >= 0;
    }

  private:
    enum class Action { ATTACK, GUARD, JUMP_SLASH, SHIELD_BASH, FLEE };
    enum class Target { BODY, HEAD, WEAPON, LEGS };
    enum class Press { NONE, PARRY, DODGE, SKILL };

    Body& mBody;
    EnemyStats mStats;
    std::function<int(int)> mRoll;

    Phase mPhase = Phase::MENU;
    Action mAction = Action::ATTACK;
    Target mTarget = Target::BODY;
    int mCursor = 0;
    int mEnemyHp;
    int mWeaponHp = 40;
    int mLegsHp = 40;
    int mCharges = 3;
    int mIntentLimb = NO_LIMB;
    bool mSevering = false;
    bool mGuarding = false;
    bool mExposed = false;
    bool mEnemyDone = false;
    bool mActionDone = false;
    bool mFled = false;
    int mTimer = 0;
    int mImpact = 0;
    int mPressFrame = -1;
    Press mPress = Press::NONE;
    std::string mMessage;

    void StartTurn();
    void Commit(StepResult& result);
    void ResolveAction(StepResult& result);
    void ResolveSkill(StepResult& result);
    void StartDefend(StepResult& result);
    void ResolveDefend(StepResult& result);
    void ShowResult(Phase phase);
    std::string DamageEnemy(int amount);
    std::string BasicAttackName() const;
    int BasicAttackDamage() const;
    int HitChance(Target target) const;
};

} // namespace FearHunger
