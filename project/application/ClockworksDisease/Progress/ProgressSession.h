#pragma once
#include "SaveData.h"
#include "StageCatalog.h"

namespace ProgressSession {
enum class IntroKind { Camera, StageTitle };

struct StageTotal {
	uint32_t collected = 0;
	uint32_t total = 0;
	double playSeconds = 0.0;
	uint32_t deaths = 0;
};

void Reset();
void StartFromSave(SaveData data);
std::optional<SaveResumePoint> TakeResumePoint(const std::string& sceneName);
const std::optional<SavedPlayerProgress>& Player();
void SetPlayer(SavedPlayerProgress player);
void Reach(const StageCatalog::Stage& stage);
bool HasReached(const StageCatalog::Stage& stage);
bool Collect(const StageCatalog::Stage& stage, const std::string& itemId);
bool HasCollected(const StageCatalog::Stage& stage, const std::string& itemId);
void AddPlayTime(const StageCatalog::Stage& stage, float seconds);
void RecordDeath(const StageCatalog::Stage& stage);
StageTotal GetTotal(const StageCatalog::Stage& stage);
bool HasCompletedDialogue(const std::string& id);
void CompleteDialogue(const std::string& id);
bool HasCompletedIntro(IntroKind kind, const std::string& id);
void CompleteIntro(IntroKind kind, const std::string& id);
void RecordWarpConnection(const std::string& fromScene, const std::string& toScene, SavedWarpConnection connection);
const SavedWarpConnection* FindWarpConnection(const std::string& fromScene, const std::string& toScene);
SaveData CaptureForSave(SaveResumePoint resume);
}
