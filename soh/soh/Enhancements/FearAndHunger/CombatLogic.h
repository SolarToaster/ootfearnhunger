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
    // Much bigger than Link: a hookshot pulls Link to it instead
    bool large = false;
};

struct Weapon {
    std::string name;
    int damage;
    // Chance in a hundred to break on each hit; it then uses up one of its count
    int breakPercent = 0;
    bool usesSticks = false;
    bool twoHanded = false;
};

enum class Drink { RED_POTION, GREEN_POTION, BLUE_POTION, MILK, HALF_MILK, FAIRY };

struct Bottle {
    Drink drink;
    // Which of the game's bottle slots it came from
    int slot;
    bool empty = false;
};

// What Link carries into the fight. Counts go down as they are used
struct Loadout {
    std::vector<Weapon> weapons;
    bool bow = false;
    int arrows = 0;
    int sticks = 0;
    int bombs = 0;
    int bombchus = 0;
    int nuts = 0;
    bool boomerang = false;
    bool hookshot = false;
    int magic = 0;
    int magicMax = 0;
    bool fireArrows = false;
    bool iceArrows = false;
    bool lightArrows = false;
    bool dinsFire = false;
    bool nayrusLove = false;
    bool faroresWind = false;
    std::vector<Bottle> bottles;
};

struct Input {
    bool up = false;
    bool down = false;
    bool a = false;
    bool b = false;
};

enum class Phase {
    MENU,
    ATTACK_MENU,
    ARROW_MENU,
    SKILL_MENU,
    MAGIC_MENU,
    ITEM_MENU,
    TOOL_MENU,
    ENEMY_SELECT,
    TARGET,
    SKILL_TIMING,
    ACTION_RESULT,
    DEFEND,
    DEFEND_RESULT,
    WON,
    FLED
};

enum class Sound {
    NONE,
    CURSOR,
    CONFIRM,
    CANCEL,
    DENIED,
    SWING,
    HIT,
    PARRY,
    HURT,
    TELL,
    OPEN,
    ARROW,
    EXPLODE,
    BREAK,
    FLASH,
    THROW,
    CHAIN
};

// What just happened, so it can be animated
enum class Event {
    NONE,
    SWORD,
    PUNCH,
    SHIELD_STRIKE,
    KICK,
    HEADBUTT,
    GUARD,
    JUMP_SLASH,
    SHIELD_BASH,
    BOW,
    BOMB,
    BOMBCHU,
    NUT,
    BOOMERANG,
    HOOKSHOT,
    DINS_FIRE,
    NAYRUS_LOVE,
    FARORES_WIND,
    DRINK,
    // Link is dragged to a large foe by his own hookshot
    PULLED,
    FLEE,
    FOE_ATTACK,
    PARRY,
    DODGE,
    BLOCKED,
    HURT,
};

struct StepResult {
    Sound sound = Sound::NONE;
    int damage = 0;
    Event event = Event::NONE;
    int foe = -1;
    // Hearts restored, in the game's units (16 to a heart)
    int heal = 0;
};

struct Option {
    std::string label;
    bool enabled;
};

struct Foe {
    EnemyStats stats;
    std::string name;
    int hp;
    int weaponHp = 40;
    int legsHp = 40;
    int intentLimb = NO_LIMB;
    bool severing = false;
    bool acted = false;
    // Hookshotted in close: the next hit on it does double damage
    bool pulledIn = false;

    bool Alive() const {
        return hp > 0;
    }
    bool WeaponBroken() const {
        return weaponHp <= 0;
    }
    bool LegsBroken() const {
        return legsHp <= 0;
    }
};

class Battle {
  public:
    // An ambush gives the enemies the first move
    Battle(Body& body, Loadout& loadout, const std::vector<EnemyStats>& enemies, std::function<int(int)> roll,
           bool ambush = false);
    // With a plain sword and nothing else
    Battle(Body& body, const std::vector<EnemyStats>& enemies, std::function<int(int)> roll, bool ambush = false);

    StepResult Step(const Input& input);

    Phase GetPhase() const {
        return mPhase;
    }
    int Cursor() const {
        return mCursor;
    }
    std::vector<Option> Options() const;
    const std::vector<Foe>& Foes() const {
        return mFoes;
    }
    // The foe whose attack is being defended against, or -1
    int Attacker() const {
        return mAttacker;
    }
    // The foe the player is aiming at while choosing, or -1
    int SelectedFoe() const;
    std::string Intent(int foe) const;
    bool IsGuarding() const {
        return mGuarding;
    }
    const std::string& Message() const {
        return mMessage;
    }
    // The most recent results, oldest first
    const std::vector<std::string>& Log() const {
        return mLog;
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
    enum class Action { ATTACK, GUARD, JUMP_SLASH, SHIELD_BASH, TOOL, SPELL, DRINK, FLEE };
    enum class Arrow { NORMAL, FIRE, ICE, LIGHT };
    enum class Spell { DINS_FIRE, NAYRUS_LOVE, FARORES_WIND };
    enum class Tool { BOMB, BOMBCHU, NUT, BOOMERANG, HOOKSHOT };
    struct Choice {
        enum class Kind { WEAPON, UNARMED, BOW } kind;
        int weapon = 0;
    };
    enum class Target { BODY, HEAD, WEAPON, LEGS };
    enum class Press { NONE, PARRY, DODGE, SKILL };

    Body& mBody;
    Loadout mDefaultLoadout;
    Loadout& mLoadout;
    std::vector<Foe> mFoes;
    std::function<int(int)> mRoll;

    Phase mPhase = Phase::MENU;
    Action mAction = Action::ATTACK;
    Target mTarget = Target::BODY;
    Choice mChoice = { Choice::Kind::UNARMED };
    Tool mTool = Tool::BOMB;
    Arrow mArrow = Arrow::NORMAL;
    Spell mSpell = Spell::DINS_FIRE;
    int mBottle = 0;
    bool mShielded = false;
    std::vector<std::string> mLog;
    int mCursor = 0;
    int mFoe = 0;
    int mAttacker = -1;
    int mExposed = -1;
    int mCharges = 3;
    bool mGuarding = false;
    bool mActionDone = false;
    bool mFled = false;
    bool mAmbush = false;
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
    std::string DamageFoe(Foe& foe, Target target, int amount);
    std::vector<int> LivingFoes() const;
    int NextAttacker() const;
    void ChooseFoe(StepResult& result, int foe);
    void Setup(const std::vector<EnemyStats>& enemies);
    std::vector<Choice> AttackChoices() const;
    bool ChoiceUsable(const Choice& choice) const;
    std::string ChoiceName(const Choice& choice) const;
    int ChoiceDamage(const Choice& choice) const;
    Event ChoiceEvent(const Choice& choice) const;
    std::vector<Tool> ToolChoices() const;
    bool ToolUsable(Tool tool) const;
    std::string ToolName(Tool tool) const;
    void ResolveTool(StepResult& result);
    std::vector<Arrow> ArrowChoices() const;
    int ArrowCost(Arrow arrow) const;
    std::string ArrowName(Arrow arrow) const;
    std::vector<Spell> SpellChoices() const;
    int SpellCost(Spell spell) const;
    std::string SpellName(Spell spell) const;
    void ResolveSpell(StepResult& result);
    std::vector<int> BottleChoices() const;
    std::string DrinkName(Drink drink) const;
    void ResolveDrink(StepResult& result);
    void ChooseBow(StepResult& result);
    std::string BasicAttackName() const;
    int BasicAttackDamage() const;
    Event BasicAttackEvent() const;
    int HitChance(Target target) const;
};

} // namespace FearHunger
