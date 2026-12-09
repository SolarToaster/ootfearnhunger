#include "CombatLogic.h"

#include <algorithm>

namespace FearHunger {

static const char* sLimbNames[] = { "LEFT ARM", "RIGHT ARM", "LEFT LEG", "RIGHT LEG", "BODY" };

constexpr int RESULT_FRAMES = 30;
constexpr int SKILL_IMPACT = 24;

Battle::Battle(Body& body, const std::vector<EnemyStats>& enemies, std::function<int(int)> roll, bool ambush)
    : mBody(body), mLoadout(mDefaultLoadout), mRoll(std::move(roll)), mAmbush(ambush) {
    mDefaultLoadout.weapons.push_back({ "Sword", 20 });
    Setup(enemies);
}

Battle::Battle(Body& body, Loadout& loadout, const std::vector<EnemyStats>& enemies, std::function<int(int)> roll,
               bool ambush)
    : mBody(body), mLoadout(loadout), mRoll(std::move(roll)), mAmbush(ambush) {
    Setup(enemies);
}

void Battle::Setup(const std::vector<EnemyStats>& enemies) {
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
    mShielded = false;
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

// Attacks without a weapon, by whatever limbs are left
std::string Battle::BasicAttackName() const {
    if (mBody.Has(ARM_LEFT)) {
        return "Punch";
    }
    if (mBody.Has(ARM_RIGHT)) {
        return "Shield Strike";
    }
    return mBody.LegCount() == 2 ? "Kick" : "Headbutt";
}

Event Battle::BasicAttackEvent() const {
    if (mBody.Has(ARM_LEFT)) {
        return Event::PUNCH;
    }
    if (mBody.Has(ARM_RIGHT)) {
        return Event::SHIELD_STRIKE;
    }
    return mBody.LegCount() == 2 ? Event::KICK : Event::HEADBUTT;
}

int Battle::BasicAttackDamage() const {
    if (mBody.Has(ARM_RIGHT) && !mBody.Has(ARM_LEFT)) {
        return 12;
    }
    if (mBody.Has(ARM_LEFT) || mBody.LegCount() == 2) {
        return mBody.Has(ARM_LEFT) ? 10 : 12;
    }
    return 8;
}

std::vector<Battle::Choice> Battle::AttackChoices() const {
    std::vector<Choice> choices;

    if (mBody.Has(ARM_LEFT) && !mLoadout.weapons.empty()) {
        for (int i = 0; i < (int)mLoadout.weapons.size(); i++) {
            choices.push_back({ Choice::Kind::WEAPON, i });
        }
    } else {
        choices.push_back({ Choice::Kind::UNARMED });
    }
    if (mLoadout.bow) {
        choices.push_back({ Choice::Kind::BOW });
    }
    return choices;
}

bool Battle::ChoiceUsable(const Choice& choice) const {
    switch (choice.kind) {
        case Choice::Kind::WEAPON: {
            const Weapon& weapon = mLoadout.weapons[choice.weapon];
            return !(weapon.usesSticks && mLoadout.sticks <= 0) && !(weapon.twoHanded && !mBody.Has(ARM_RIGHT));
        }
        case Choice::Kind::BOW:
            return mBody.ArmCount() == 2 && mLoadout.arrows > 0;
        default:
            return true;
    }
}

std::string Battle::ChoiceName(const Choice& choice) const {
    switch (choice.kind) {
        case Choice::Kind::WEAPON:
            return mLoadout.weapons[choice.weapon].name;
        case Choice::Kind::BOW:
            return "arrow";
        default:
            return BasicAttackName();
    }
}

int Battle::ChoiceDamage(const Choice& choice) const {
    switch (choice.kind) {
        case Choice::Kind::WEAPON:
            return mLoadout.weapons[choice.weapon].damage;
        case Choice::Kind::BOW:
            return 15;
        default:
            return BasicAttackDamage();
    }
}

Event Battle::ChoiceEvent(const Choice& choice) const {
    switch (choice.kind) {
        case Choice::Kind::WEAPON:
            return Event::SWORD;
        case Choice::Kind::BOW:
            return Event::BOW;
        default:
            return BasicAttackEvent();
    }
}

std::vector<Battle::Tool> Battle::ToolChoices() const {
    std::vector<Tool> tools;
    if (mLoadout.bombs > 0) {
        tools.push_back(Tool::BOMB);
    }
    if (mLoadout.bombchus > 0) {
        tools.push_back(Tool::BOMBCHU);
    }
    if (mLoadout.nuts > 0) {
        tools.push_back(Tool::NUT);
    }
    if (mLoadout.boomerang) {
        tools.push_back(Tool::BOOMERANG);
    }
    if (mLoadout.hookshot) {
        tools.push_back(Tool::HOOKSHOT);
    }
    return tools;
}

bool Battle::ToolUsable(Tool tool) const {
    switch (tool) {
        case Tool::BOOMERANG:
            return mBody.Has(ARM_LEFT);
        case Tool::HOOKSHOT:
            return mBody.Has(ARM_RIGHT);
        default:
            return mBody.ArmCount() > 0;
    }
}

std::string Battle::ToolName(Tool tool) const {
    switch (tool) {
        case Tool::BOMB:
            return "Bombs (" + std::to_string(mLoadout.bombs) + ")";
        case Tool::BOMBCHU:
            return "Bombchus (" + std::to_string(mLoadout.bombchus) + ")";
        case Tool::NUT:
            return "Deku Nuts (" + std::to_string(mLoadout.nuts) + ")";
        case Tool::BOOMERANG:
            return "Boomerang (left arm)";
        default:
            return "Hookshot (right arm)";
    }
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
        std::vector<Choice> choices = AttackChoices();
        std::string attack = choices.size() == 1 ? "Attack (" + ChoiceName(choices[0]) + ")" : "Attack";
        return {
            { attack, true },
            { "Guard", mBody.Has(ARM_RIGHT) },
            { "Skills (" + std::to_string(mCharges) + ")", mCharges > 0 || !SpellChoices().empty() },
            { "Items", !ToolChoices().empty() || !BottleChoices().empty() },
            { "Flee", mBody.LegCount() > 0 },
        };
    }
    if (mPhase == Phase::ATTACK_MENU) {
        std::vector<Option> options;
        for (const Choice& choice : AttackChoices()) {
            std::string label = ChoiceName(choice);
            if (choice.kind == Choice::Kind::BOW) {
                label = "Bow (" + std::to_string(mLoadout.arrows) + " arrows)";
            } else if (choice.kind == Choice::Kind::WEAPON && mLoadout.weapons[choice.weapon].usesSticks) {
                label += " (" + std::to_string(mLoadout.sticks) + ")";
            }
            options.push_back({ label, ChoiceUsable(choice) });
        }
        return options;
    }
    if (mPhase == Phase::TOOL_MENU) {
        std::vector<Option> options;
        for (Tool tool : ToolChoices()) {
            options.push_back({ ToolName(tool), ToolUsable(tool) });
        }
        return options;
    }
    if (mPhase == Phase::SKILL_MENU) {
        return {
            { "Jump Slash (left arm, both legs)", mCharges > 0 && mBody.Has(ARM_LEFT) && mBody.LegCount() == 2 },
            { "Shield Bash (right arm)", mCharges > 0 && mBody.Has(ARM_RIGHT) },
            { "Magic", !SpellChoices().empty() },
        };
    }
    if (mPhase == Phase::ARROW_MENU) {
        std::vector<Option> options;
        for (Arrow arrow : ArrowChoices()) {
            options.push_back({ ArrowName(arrow), mLoadout.arrows > 0 && mLoadout.magic >= ArrowCost(arrow) });
        }
        return options;
    }
    if (mPhase == Phase::MAGIC_MENU) {
        std::vector<Option> options;
        for (Spell spell : SpellChoices()) {
            options.push_back({ SpellName(spell), mLoadout.magic >= SpellCost(spell) });
        }
        return options;
    }
    if (mPhase == Phase::ITEM_MENU) {
        std::vector<Option> options;
        if (!ToolChoices().empty()) {
            options.push_back({ "Tools", true });
        }
        for (int i : BottleChoices()) {
            Drink drink = mLoadout.bottles[i].drink;
            options.push_back({ DrinkName(drink), drink == Drink::FAIRY || mBody.ArmCount() > 0 });
        }
        return options;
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
    if (foe.pulledIn) {
        foe.pulledIn = false;
        amount *= 2;
    }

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
    if (!mMessage.empty()) {
        mLog.push_back(mMessage);
        if (mLog.size() > 6) {
            mLog.erase(mLog.begin());
        }
    }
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
        case Action::ATTACK: {
            // A limb the choice needed may have been lost to a foe that moved first
            if (!ChoiceUsable(mChoice) || (mChoice.kind == Choice::Kind::WEAPON && !mBody.Has(ARM_LEFT))) {
                mChoice = { Choice::Kind::UNARMED };
            }
            bool bow = mChoice.kind == Choice::Kind::BOW;
            std::string name = ChoiceName(mChoice);
            result.sound = bow ? Sound::ARROW : Sound::SWING;
            result.event = ChoiceEvent(mChoice);
            result.foe = mFoe;
            int damage = ChoiceDamage(mChoice);
            if (bow) {
                mLoadout.arrows--;
                mLoadout.magic -= ArrowCost(mArrow);
                if (mArrow == Arrow::FIRE) {
                    damage += 12;
                    name = "fire arrow";
                } else if (mArrow == Arrow::LIGHT) {
                    damage *= 2;
                    name = "light arrow";
                } else if (mArrow == Arrow::ICE) {
                    name = "ice arrow";
                }
            }
            if (mRoll(100) < HitChance(mTarget)) {
                std::string note = DamageFoe(mFoes[mFoe], mTarget, damage);
                if (bow && mArrow == Arrow::ICE && mFoes[mFoe].Alive() && !mFoes[mFoe].acted) {
                    mFoes[mFoe].acted = true;
                    note += " It freezes solid.";
                }
                mMessage = "Your " + name + " hits." + note;
                result.sound = Sound::HIT;
                if (mChoice.kind == Choice::Kind::WEAPON) {
                    const Weapon& weapon = mLoadout.weapons[mChoice.weapon];
                    if (weapon.usesSticks && mRoll(100) < weapon.breakPercent) {
                        mLoadout.sticks--;
                        mMessage += " The " + weapon.name + " snaps!";
                        result.sound = Sound::BREAK;
                    }
                }
            } else {
                mMessage = "Your " + name + " misses.";
            }
            break;
        }
        case Action::TOOL:
            ResolveTool(result);
            return;
        case Action::SPELL:
            ResolveSpell(result);
            return;
        case Action::DRINK:
            ResolveDrink(result);
            return;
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

void Battle::ResolveTool(StepResult& result) {
    Foe& foe = mFoes[mFoe];
    result.foe = mFoe;

    if (!ToolUsable(mTool)) {
        mMessage = "You can no longer do that.";
        ShowResult(Phase::ACTION_RESULT);
        return;
    }

    switch (mTool) {
        case Tool::BOMB: {
            mLoadout.bombs--;
            mMessage = "The bomb blasts them all.";
            for (Foe& target : mFoes) {
                if (target.Alive()) {
                    mMessage += DamageFoe(target, Target::BODY, 25);
                }
            }
            result.sound = Sound::EXPLODE;
            result.event = Event::BOMB;
            result.foe = -1;
            break;
        }
        case Tool::BOMBCHU:
            mLoadout.bombchus--;
            mMessage = "The Bombchu finds " + foe.name + "." + DamageFoe(foe, Target::BODY, 40);
            result.sound = Sound::EXPLODE;
            result.event = Event::BOMBCHU;
            break;
        case Tool::NUT:
            mLoadout.nuts--;
            mMessage = "A blinding flash! They reel.";
            for (Foe& target : mFoes) {
                target.acted = true;
            }
            result.sound = Sound::FLASH;
            result.event = Event::NUT;
            result.foe = -1;
            break;
        case Tool::BOOMERANG:
            mMessage = "The boomerang stuns " + foe.name + "." + DamageFoe(foe, Target::BODY, 6);
            foe.acted = true;
            result.sound = Sound::THROW;
            result.event = Event::BOOMERANG;
            break;
        case Tool::HOOKSHOT:
            result.sound = Sound::CHAIN;
            if (foe.stats.large) {
                mMessage = foe.name + " is too heavy. The chain drags YOU in, wide open!";
                mExposed = mFoe;
                result.event = Event::PULLED;
            } else {
                mMessage = "You drag " + foe.name + " in close. Your next hit on it lands twice as hard.";
                foe.pulledIn = true;
                result.event = Event::HOOKSHOT;
            }
            break;
    }
    ShowResult(Phase::ACTION_RESULT);
}

std::vector<Battle::Arrow> Battle::ArrowChoices() const {
    std::vector<Arrow> arrows = { Arrow::NORMAL };
    if (mLoadout.fireArrows) {
        arrows.push_back(Arrow::FIRE);
    }
    if (mLoadout.iceArrows) {
        arrows.push_back(Arrow::ICE);
    }
    if (mLoadout.lightArrows) {
        arrows.push_back(Arrow::LIGHT);
    }
    return arrows;
}

int Battle::ArrowCost(Arrow arrow) const {
    switch (arrow) {
        case Arrow::FIRE:
        case Arrow::ICE:
            return 4;
        case Arrow::LIGHT:
            return 8;
        default:
            return 0;
    }
}

std::string Battle::ArrowName(Arrow arrow) const {
    switch (arrow) {
        case Arrow::FIRE:
            return "Fire Arrow (4 MP)";
        case Arrow::ICE:
            return "Ice Arrow (4 MP)";
        case Arrow::LIGHT:
            return "Light Arrow (8 MP)";
        default:
            return "Arrows (" + std::to_string(mLoadout.arrows) + ")";
    }
}

std::vector<Battle::Spell> Battle::SpellChoices() const {
    std::vector<Spell> spells;
    if (mLoadout.dinsFire) {
        spells.push_back(Spell::DINS_FIRE);
    }
    if (mLoadout.nayrusLove) {
        spells.push_back(Spell::NAYRUS_LOVE);
    }
    if (mLoadout.faroresWind) {
        spells.push_back(Spell::FARORES_WIND);
    }
    return spells;
}

int Battle::SpellCost(Spell spell) const {
    return spell == Spell::NAYRUS_LOVE ? 24 : 12;
}

std::string Battle::SpellName(Spell spell) const {
    switch (spell) {
        case Spell::DINS_FIRE:
            return "Din's Fire (12 MP)";
        case Spell::NAYRUS_LOVE:
            return "Nayru's Love (24 MP)";
        default:
            return "Farore's Wind (12 MP)";
    }
}

std::vector<int> Battle::BottleChoices() const {
    std::vector<int> bottles;
    for (int i = 0; i < (int)mLoadout.bottles.size(); i++) {
        if (!mLoadout.bottles[i].empty) {
            bottles.push_back(i);
        }
    }
    return bottles;
}

std::string Battle::DrinkName(Drink drink) const {
    switch (drink) {
        case Drink::RED_POTION:
            return "Red Potion";
        case Drink::GREEN_POTION:
            return "Green Potion";
        case Drink::BLUE_POTION:
            return "Blue Potion";
        case Drink::MILK:
            return "Lon Lon Milk";
        case Drink::HALF_MILK:
            return "Lon Lon Milk (half)";
        default:
            return "Fairy";
    }
}

void Battle::ResolveSpell(StepResult& result) {
    mLoadout.magic -= SpellCost(mSpell);
    result.foe = -1;

    switch (mSpell) {
        case Spell::DINS_FIRE:
            mMessage = "Din's Fire engulfs them.";
            for (Foe& foe : mFoes) {
                if (foe.Alive()) {
                    mMessage += DamageFoe(foe, Target::BODY, 30);
                }
            }
            result.sound = Sound::EXPLODE;
            result.event = Event::DINS_FIRE;
            break;
        case Spell::NAYRUS_LOVE:
            mShielded = true;
            mMessage = "Nayru's Love surrounds you.";
            result.sound = Sound::PARRY;
            result.event = Event::NAYRUS_LOVE;
            break;
        case Spell::FARORES_WIND:
            mFled = true;
            mMessage = "Farore's Wind carries you away.";
            result.sound = Sound::CONFIRM;
            result.event = Event::FARORES_WIND;
            break;
    }
    ShowResult(Phase::ACTION_RESULT);
}

void Battle::ResolveDrink(StepResult& result) {
    Bottle& bottle = mLoadout.bottles[mBottle];
    int limbHeal = 0;

    mMessage = "You drink the " + DrinkName(bottle.drink) + ".";
    switch (bottle.drink) {
        case Drink::RED_POTION:
            result.heal = 999;
            limbHeal = 40;
            break;
        case Drink::GREEN_POTION:
            mLoadout.magic = mLoadout.magicMax;
            break;
        case Drink::BLUE_POTION:
            result.heal = 999;
            limbHeal = 40;
            mLoadout.magic = mLoadout.magicMax;
            break;
        case Drink::MILK:
        case Drink::HALF_MILK:
            result.heal = 80;
            limbHeal = 20;
            break;
        case Drink::FAIRY:
            mMessage = "The fairy mends you.";
            result.heal = 128;
            limbHeal = 60;
            break;
    }
    for (int& hp : mBody.hp) {
        if (hp > 0) {
            hp = std::min(LIMB_MAX_HP, hp + limbHeal);
        }
    }
    if (bottle.drink == Drink::MILK) {
        bottle.drink = Drink::HALF_MILK;
    } else {
        bottle.empty = true;
    }
    result.sound = Sound::CONFIRM;
    result.event = Event::DRINK;
    ShowResult(Phase::ACTION_RESULT);
}

void Battle::ChooseBow(StepResult& result) {
    if (ArrowChoices().size() > 1) {
        mPhase = Phase::ARROW_MENU;
        mCursor = 0;
    } else {
        mArrow = Arrow::NORMAL;
        ChooseFoe(result, -1);
    }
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

    if (mShielded) {
        mMessage = "Nayru's Love turns the blow aside.";
        result.sound = Sound::PARRY;
        result.event = Event::BLOCKED;
    } else if (timed && mPress == Press::PARRY) {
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
        case Phase::ATTACK_MENU:
        case Phase::ARROW_MENU:
        case Phase::MAGIC_MENU:
        case Phase::ITEM_MENU:
        case Phase::TOOL_MENU:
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
                        std::vector<Choice> choices = AttackChoices();
                        if (choices.size() == 1) {
                            mChoice = choices[0];
                            ChooseFoe(result, -1);
                        } else {
                            mPhase = Phase::ATTACK_MENU;
                            mCursor = 0;
                        }
                    } else if (mCursor == 1) {
                        mAction = Action::GUARD;
                        Commit(result);
                    } else if (mCursor == 2) {
                        mPhase = Phase::SKILL_MENU;
                        mCursor = 0;
                    } else if (mCursor == 3) {
                        mPhase = Phase::ITEM_MENU;
                        mCursor = 0;
                    } else {
                        mAction = Action::FLEE;
                        Commit(result);
                    }
                } else if (mPhase == Phase::ATTACK_MENU) {
                    mChoice = AttackChoices()[mCursor];
                    if (mChoice.kind == Choice::Kind::BOW) {
                        ChooseBow(result);
                    } else {
                        ChooseFoe(result, -1);
                    }
                } else if (mPhase == Phase::ARROW_MENU) {
                    mArrow = ArrowChoices()[mCursor];
                    ChooseFoe(result, -1);
                } else if (mPhase == Phase::MAGIC_MENU) {
                    mAction = Action::SPELL;
                    mSpell = SpellChoices()[mCursor];
                    ChooseFoe(result, -1);
                } else if (mPhase == Phase::ITEM_MENU) {
                    int index = mCursor - (ToolChoices().empty() ? 0 : 1);
                    if (index < 0) {
                        mPhase = Phase::TOOL_MENU;
                        mCursor = 0;
                    } else {
                        mAction = Action::DRINK;
                        mBottle = BottleChoices()[index];
                        ChooseFoe(result, -1);
                    }
                } else if (mPhase == Phase::TOOL_MENU) {
                    mAction = Action::TOOL;
                    mTool = ToolChoices()[mCursor];
                    ChooseFoe(result, -1);
                } else if (mPhase == Phase::SKILL_MENU) {
                    if (mCursor == 2) {
                        mPhase = Phase::MAGIC_MENU;
                        mCursor = 0;
                    } else {
                        mAction = mCursor == 0 ? Action::JUMP_SLASH : Action::SHIELD_BASH;
                        ChooseFoe(result, -1);
                    }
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
    // Bombs and nuts hit everyone
    bool everyone = (mAction == Action::TOOL && (mTool == Tool::BOMB || mTool == Tool::NUT)) ||
                    mAction == Action::SPELL || mAction == Action::DRINK;
    if (foe < 0 && living.size() > 1 && !everyone) {
        mPhase = Phase::ENEMY_SELECT;
        mCursor = 0;
        return;
    }

    mFoe = foe < 0 ? living[0] : foe;
    if (mAction == Action::ATTACK || mAction == Action::JUMP_SLASH) {
        mPhase = Phase::TARGET;
        mCursor = 0;
    } else {
        Commit(result);
    }
}

} // namespace FearHunger
