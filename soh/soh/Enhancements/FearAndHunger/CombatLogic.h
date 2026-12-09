#pragma once

#include <functional>
#include <string>
#include <vector>

// Turn-based combat rules, kept free of game headers
namespace FearHunger {

enum Limb { ARM_LEFT, ARM_RIGHT, LEG_LEFT, LEG_RIGHT, LIMB_COUNT };
constexpr int NO_LIMB = LIMB_COUNT;
constexpr int LIMB_MAX_HP = 100;
// Legs are never lost, only hurt
constexpr int LEG_INJURED_HP = 50;
constexpr int LEG_CRIPPLED_HP = 20;
// Link's speed with healthy legs; enemies faster than him act before he does
constexpr int BASE_SPEED = 10;

struct Body {
    int hp[LIMB_COUNT] = { LIMB_MAX_HP, LIMB_MAX_HP, LIMB_MAX_HP, LIMB_MAX_HP };

    bool Has(int limb) const {
        return hp[limb] > 0;
    }
    int ArmCount() const {
        return Has(ARM_LEFT) + Has(ARM_RIGHT);
    }
    // A crippled leg also counts as injured
    int InjuredLegs() const {
        return (hp[LEG_LEFT] <= LEG_INJURED_HP) + (hp[LEG_RIGHT] <= LEG_INJURED_HP);
    }
    int CrippledLegs() const {
        return (hp[LEG_LEFT] <= LEG_CRIPPLED_HP) + (hp[LEG_RIGHT] <= LEG_CRIPPLED_HP);
    }
    int Speed() const {
        return BASE_SPEED - 2 * InjuredLegs() - 2 * CrippledLegs();
    }
    // How fast Link runs outside a fight
    float MoveFactor() const {
        return 1.0f - 0.15f * static_cast<float>(InjuredLegs() + CrippledLegs());
    }
    int FleeChance() const {
        return 75 - 20 * InjuredLegs() - 15 * CrippledLegs();
    }
};

// What an enemy's attack allows, shown by the colour its weapon glints as it commits to the swing:
// PARRY_ONLY keeps tracking Link so it can't be dodged, DODGE_ONLY breaks through a shield
enum class Counter { EITHER, PARRY_ONLY, DODGE_ONLY };

// How an enemy's attack ended, as seen in the arena where Link dodges and shields in real time
enum class Defense { NONE, HIT, BLOCKED, COUNTERED, DODGED };

struct EnemyStats {
    const char* name;
    int hp;
    int damage; // 16 is one heart
    int severPercent;
    // Much bigger than Link: a hookshot pulls Link to it instead
    bool large = false;
    // Varies by up to 3 either way in each fight
    int speed = BASE_SPEED;
    // Too heavy to parry or too quick to dodge; EITHER lets each attack pick
    Counter counter = Counter::EITHER;
    // Out of melee reach until knocked down; attacks with an energy ball that can be hit back
    bool floating = false;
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
    // Pressed this frame
    bool up = false;
    bool down = false;
    bool a = false;
    bool b = false;
    // Held, for the direction of a Flurry swing
    bool holdUp = false;
    bool holdLeft = false;
    bool holdRight = false;
    // Reported by the arena while defending
    Defense defense = Defense::NONE;
};

// The side whose hit started the fight moves first; otherwise speed decides
enum class Opening { BY_SPEED, LINK_FIRST, ENEMIES_FIRST };

enum class Swing { RIGHT, OVERHEAD, LEFT, STAB };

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
    FLURRY,
    // Hitting a floating enemy's energy ball back and forth
    RALLY,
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
    FLURRY_RIGHT,
    FLURRY_OVERHEAD,
    FLURRY_LEFT,
    FLURRY_STAB,
    RALLY_RETURN,
    // Its own energy ball knocks a floating enemy down
    GROUNDED,
    // A grounded enemy gets back up instead of attacking
    RISES,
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
    int speed = BASE_SPEED;
    // Until its next turn
    bool grounded = false;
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
    bool OutOfReach() const {
        return stats.floating && !grounded;
    }
};

class Battle {
  public:
    Battle(Body& body, Loadout& loadout, const std::vector<EnemyStats>& enemies, std::function<int(int)> roll,
           Opening opening = Opening::BY_SPEED);
    // With a plain sword and nothing else
    Battle(Body& body, const std::vector<EnemyStats>& enemies, std::function<int(int)> roll,
           Opening opening = Opening::BY_SPEED);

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
    // Timing, all in game frames
    int Timer() const {
        return mTimer;
    }
    int Impact() const {
        return mImpact;
    }
    // While defending: the weapon glints when the swing commits, and the blow lands on Impact()
    int Glint() const {
        return mImpact - 8;
    }
    // A swing that has touched nothing by now missed
    int MissFrame() const {
        return mImpact + 14;
    }
    Counter AttackCounter() const {
        return mCounter;
    }
    int SkillWindow() const {
        return 4;
    }
    // The swing to input next, and frames left to do it
    Swing FlurrySwing() const {
        return mSwing;
    }
    int FlurryTimeLeft() const {
        return mFlurryLimit - mTimer;
    }
    int FlurryHits() const {
        return mFlurryHits;
    }
    // The ball goes from 0 (the enemy) to RallyTravel() (Link); press RallyButtonB() ? B : A as it arrives
    int RallyTravel() const {
        return mRallyTravel;
    }
    int RallyWindow() const {
        return mRallyWindow;
    }
    bool RallyButtonB() const {
        return mRallyReturns % 2 == 1;
    }
    int RallyReturns() const {
        return mRallyReturns;
    }
    int RallyNeeded() const {
        return mRallyNeeded;
    }
    int LinkSpeed() const {
        return mBody.Speed();
    }
    bool FlurryUsed() const {
        return mFlurryUsed;
    }
    bool HasPressed() const {
        return mPressFrame >= 0;
    }

  private:
    enum class Action { ATTACK, GUARD, JUMP_SLASH, SHIELD_BASH, FLURRY, TOOL, SPELL, DRINK, FLEE };
    enum class Arrow { NORMAL, FIRE, ICE, LIGHT };
    enum class Spell { DINS_FIRE, NAYRUS_LOVE, FARORES_WIND };
    enum class Tool { BOMB, BOMBCHU, NUT, BOOMERANG, HOOKSHOT };
    struct Choice {
        enum class Kind { WEAPON, UNARMED, BOW } kind;
        int weapon = 0;
    };
    enum class Target { BODY, HEAD, WEAPON, LEGS };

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
    bool mLinkFirst = false;
    int mTimer = 0;
    int mImpact = 0;
    Counter mCounter = Counter::EITHER;
    bool mFlurryUsed = false;
    Swing mSwing = Swing::OVERHEAD;
    int mFlurryLimit = 0;
    int mFlurryHits = 0;
    int mFlurryDamage = 0;
    int mRallyTravel = 0;
    int mRallyWindow = 0;
    int mRallyReturns = 0;
    int mRallyNeeded = 0;
    int mPressFrame = -1;
    std::string mMessage;

    void StartTurn();
    void Commit(StepResult& result);
    void ResolveAction(StepResult& result);
    void ResolveSkill(StepResult& result);
    void StartDefend(StepResult& result);
    void ResolveDefend(StepResult& result, Defense defense);
    int CounterDamage() const;
    void StartFlurry(StepResult& result);
    void StepFlurry(const Input& input, StepResult& result);
    void EndFlurry(const std::string& why);
    void StartRally(StepResult& result);
    void StepRally(const Input& input, StepResult& result);
    bool IsMelee() const;
    bool CanReach(int foe) const;
    int FlurryHitDamage() const;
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
