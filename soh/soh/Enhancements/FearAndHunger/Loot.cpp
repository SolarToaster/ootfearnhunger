// Crates hold random loot, and Deku Sticks turn up often in grass, bushes and pots
#include <vector>

#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/Notification/Notification.h"
#include "soh/ShipInit.hpp"
#include "soh/ShipUtils.h"

extern "C" {
#include "z64.h"
#include "macros.h"
#include "functions.h"
#include "variables.h"
#include "src/overlays/actors/ovl_Obj_Kibako2/z_obj_kibako2.h"
extern PlayState* gPlayState;
}

namespace FearHunger {

constexpr int STICK_PERCENT = 20;

static int Roll(int n) {
    return static_cast<int>(ShipUtils::RandomDouble() * n) % n;
}

struct Gear {
    u8 item;
    const char* name;
    bool (*owned)();
};

#define OWNS(type, value) []() { return CHECK_OWNED_EQUIP(type, value) != 0; }

// Swords, shields, armor, boots and gauntlets, only ever ones Link does not have yet
static const std::vector<Gear>& GearTable() {
    static const std::vector<Gear> table = {
        { ITEM_SWORD_KOKIRI, "Kokiri Sword", OWNS(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_KOKIRI) },
        { ITEM_SWORD_KNIFE, "Giant's Knife", OWNS(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_BIGGORON) },
        { ITEM_SHIELD_DEKU, "Deku Shield", OWNS(EQUIP_TYPE_SHIELD, EQUIP_INV_SHIELD_DEKU) },
        { ITEM_SHIELD_HYLIAN, "Hylian Shield", OWNS(EQUIP_TYPE_SHIELD, EQUIP_INV_SHIELD_HYLIAN) },
        { ITEM_SHIELD_MIRROR, "Mirror Shield", OWNS(EQUIP_TYPE_SHIELD, EQUIP_INV_SHIELD_MIRROR) },
        { ITEM_TUNIC_GORON, "Goron Tunic", OWNS(EQUIP_TYPE_TUNIC, EQUIP_INV_TUNIC_GORON) },
        { ITEM_TUNIC_ZORA, "Zora Tunic", OWNS(EQUIP_TYPE_TUNIC, EQUIP_INV_TUNIC_ZORA) },
        { ITEM_BOOTS_IRON, "Iron Boots", OWNS(EQUIP_TYPE_BOOTS, EQUIP_INV_BOOTS_IRON) },
        { ITEM_BOOTS_HOVER, "Hover Boots", OWNS(EQUIP_TYPE_BOOTS, EQUIP_INV_BOOTS_HOVER) },
        { ITEM_BRACELET, "Goron's Bracelet", []() { return CUR_UPG_VALUE(UPG_STRENGTH) >= 1; } },
        { ITEM_GAUNTLETS_SILVER, "Silver Gauntlets", []() { return CUR_UPG_VALUE(UPG_STRENGTH) != 1; } },
        { ITEM_GAUNTLETS_GOLD, "Golden Gauntlets", []() { return CUR_UPG_VALUE(UPG_STRENGTH) != 2; } },
    };
    return table;
}

#undef OWNS

static void Found(const char* name) {
    Notification::Emit({ .message = std::string("Found ") + name, .remainingTime = 4.0f });
    Sfx_PlaySfxCentered(NA_SE_SY_TRE_BOX_APPEAR);
}

static bool GiveGear() {
    std::vector<const Gear*> missing;
    for (const Gear& gear : GearTable()) {
        if (!gear.owned()) {
            missing.push_back(&gear);
        }
    }
    if (missing.empty()) {
        return false;
    }
    const Gear* gear = missing[Roll(static_cast<int>(missing.size()))];
    Item_Give(gPlayState, gear->item);
    Found(gear->name);
    return true;
}

static void DropLoot(Vec3f* pos) {
    int roll = Roll(100);

    // Rare: a piece of gear
    if (roll < 3 && GiveGear()) {
        return;
    }
    // Uncommon: a potion, if there is a bottle to put it in
    if (roll < 10 && Inventory_HasEmptyBottle()) {
        Item_Give(gPlayState, ITEM_POTION_RED);
        Found("a Red Potion");
        return;
    }

    roll = Roll(100);
    if (roll < 30) {
        Item_DropCollectible(gPlayState, pos, ITEM00_HEART);
    } else if (roll < 60) {
        Item_DropCollectible(gPlayState, pos, ITEM00_STICK);
    } else if (roll < 75) {
        Item_DropCollectible(gPlayState, pos, ITEM00_NUTS);
    } else if (roll < 85 && gSaveContext.magicLevel > 0) {
        Item_DropCollectible(gPlayState, pos, ITEM00_MAGIC_SMALL);
    } else if (roll < 95 && INV_CONTENT(ITEM_BOW) == ITEM_BOW) {
        Item_DropCollectible(gPlayState, pos, ITEM00_ARROWS_SMALL);
    } else {
        Item_DropCollectible(gPlayState, pos, ITEM00_HEART);
    }
}

// A crate with a fixed, saved item keeps it; every other crate rolls for loot
static void CrateLoot(Actor* crate, bool* should, bool hasFixedItem) {
    if (*should && hasFixedItem) {
        return;
    }
    *should = false;
    DropLoot(&crate->world.pos);
}

static void MaybeStick(Actor* actor, bool* should) {
    if (Roll(100) < STICK_PERCENT) {
        *should = false;
        Item_DropCollectible(gPlayState, &actor->world.pos, ITEM00_STICK);
    }
}

static void RegisterLoot() {
    COND_VB_SHOULD(VB_SMALL_CRATE_DROP_ITEM, !IS_RANDO, {
        Actor* crate = va_arg(args, Actor*);
        CrateLoot(crate, should, ((crate->params >> 8) & 0x3F) != 0);
    });
    COND_VB_SHOULD(VB_CRATE_DROP_ITEM, !IS_RANDO, {
        ObjKibako2* crate = va_arg(args, ObjKibako2*);
        CrateLoot(&crate->dyna.actor, should, crate->collectibleFlag != 0);
    });
    COND_VB_SHOULD(VB_GRASS_DROP_ITEM, !IS_RANDO, { MaybeStick(va_arg(args, Actor*), should); });
    COND_VB_SHOULD(VB_BUSH_DROP_ITEM, !IS_RANDO, { MaybeStick(va_arg(args, Actor*), should); });
    COND_VB_SHOULD(VB_POT_DROP_ITEM, !IS_RANDO, { MaybeStick(va_arg(args, Actor*), should); });
}

static RegisterShipInitFunc initFunc(RegisterLoot, { "IS_RANDO" });

} // namespace FearHunger
