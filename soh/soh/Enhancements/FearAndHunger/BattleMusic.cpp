// Battle music: the game's own tracks, or custom ones from a music pack in the mods folder.
// Custom tracks are used when the pack has a folder named "battle" (normal fights) or "boss".
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

#include "BattleMusic.h"
#include "soh/Enhancements/audio/AudioCollection.h"
#include "soh/Enhancements/game-interactor/GameInteractor.h"
#include "soh/ShipUtils.h"

extern "C" {
#include "z64.h"
#include "functions.h"
#include "variables.h"
extern char** sequenceMap;
extern size_t sequenceMapSize;
}

namespace FearHunger::BattleMusic {

static std::vector<uint16_t> sCustomNormal;
static std::vector<uint16_t> sCustomBoss;
static bool sScanned = false;
static bool sPlaying = false;
// One of the four volume multipliers each music player has; the game uses this one to quieten music while
// Link talks, so it is free during a fight
constexpr u8 VOLUME_SLOT = 2;

static void ScanCustomTracks() {
    sScanned = true;

    for (auto& [seqId, info] : AudioCollection::Instance->GetAllSequences()) {
        if (info.canBeReplaced || seqId >= sequenceMapSize + 0xF || sequenceMap[seqId] == nullptr) {
            continue;
        }

        std::string path = sequenceMap[seqId];
        std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) { return std::tolower(c); });

        if (path.find("/boss/") != std::string::npos) {
            sCustomBoss.push_back(seqId);
        } else if (path.find("/battle/") != std::string::npos) {
            sCustomNormal.push_back(seqId);
        }
    }
}

static uint16_t Pick(const std::vector<uint16_t>& tracks) {
    return tracks[static_cast<size_t>(ShipUtils::RandomDouble() * tracks.size()) % tracks.size()];
}

static uint16_t ChooseTrack(Music music) {
    if (!sScanned) {
        ScanCustomTracks();
    }

    const std::vector<uint16_t>& custom = music == Music::BOSS ? sCustomBoss : sCustomNormal;
    if (!custom.empty()) {
        return Pick(custom);
    }

    std::vector<uint16_t> game = { NA_BGM_ENEMY };
    if (music == Music::BOSS) {
        game = { NA_BGM_MINI_BOSS, NA_BGM_BOSS, NA_BGM_FIRE_BOSS };
    }
    return AudioCollection::Instance->GetReplacementSequence(Pick(game));
}

static void StopPlayer(u8 player) {
    Audio_QueueSeqCmd(0x100000FF | (player << 24) | (10 << 16));
}

// The battle track plays on the second music player while the area's music keeps running, silenced,
// on the main one, so it carries on where it was once the fight is over
void Start(Music music) {
    if (sPlaying) {
        return;
    }
    sPlaying = true;

    Audio_SetVolScale(SEQ_PLAYER_BGM_MAIN, VOLUME_SLOT, 0, 8);
    StopPlayer(SEQ_PLAYER_BGM_SUB);
    for (u8 slot = 0; slot < 4; slot++) {
        Audio_SetVolScale(SEQ_PLAYER_BGM_SUB, slot, 0x7F, 0);
    }
    gAudioContext.seqReplaced[SEQ_PLAYER_BGM_SUB] = 1;
    gAudioContext.seqToPlay[SEQ_PLAYER_BGM_SUB] = ChooseTrack(music);
    Audio_QueueSeqCmd((SEQ_PLAYER_BGM_SUB << 24) | 1);
}

void Stop() {
    if (!sPlaying) {
        return;
    }
    sPlaying = false;
    StopPlayer(SEQ_PLAYER_BGM_SUB);
    Audio_SetVolScale(SEQ_PLAYER_BGM_MAIN, VOLUME_SLOT, 0x7F, 10);
}

void Forget() {
    sPlaying = false;
    Audio_SetVolScale(SEQ_PLAYER_BGM_MAIN, VOLUME_SLOT, 0x7F, 0);
}

} // namespace FearHunger::BattleMusic
