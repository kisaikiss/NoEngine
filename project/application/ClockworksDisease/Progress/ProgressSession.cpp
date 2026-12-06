#include "stdafx.h"
#include "ProgressSession.h"
#include "engine/Functions/ECS/System/PlayModeStaticState.h"

namespace ProgressSession {
namespace {
SaveData sProgress;
REGISTER_PLAY_MODE_STATIC(sProgress);

const SavedStageProgress* FindProgress(const StageCatalog::Stage& stage) {
	const auto found = sProgress.stages.find(stage.id);
	return found == sProgress.stages.end() ? nullptr : &found->second;
}

std::string IntroKey(IntroKind kind, const std::string& id) {
	return (kind == IntroKind::Camera ? "camera/" : "stage-title/") + id;
}
}

void Reset() { sProgress = {}; }
void StartFromSave(SaveData data) { sProgress = std::move(data); }

std::optional<SaveResumePoint> TakeResumePoint(const std::string& sceneName) {
	if (!sProgress.resume || sProgress.resume->sceneName != sceneName) return std::nullopt;
	return std::exchange(sProgress.resume, std::nullopt);
}

const std::optional<SavedPlayerProgress>& Player() { return sProgress.player; }
void SetPlayer(SavedPlayerProgress player) { sProgress.player = std::move(player); }
void Reach(const StageCatalog::Stage& stage) { sProgress.stages[stage.id].reached = true; }

bool HasReached(const StageCatalog::Stage& stage) {
	const auto* progress = FindProgress(stage);
	return progress && progress->reached;
}

bool Collect(const StageCatalog::Stage& stage, const std::string& itemId) {
	return sProgress.stages[stage.id].collectedItemIds.insert(itemId).second;
}

bool HasCollected(const StageCatalog::Stage& stage, const std::string& itemId) {
	const auto* progress = FindProgress(stage);
	return progress && progress->collectedItemIds.contains(itemId);
}

void AddPlayTime(const StageCatalog::Stage& stage, float seconds) {
	if (seconds <= 0.f || !std::isfinite(seconds)) return;
	auto& total = sProgress.stages[stage.id].playSeconds;
	total = std::min(total + seconds, static_cast<double>(std::numeric_limits<uint32_t>::max()));
}

void RecordDeath(const StageCatalog::Stage& stage) {
	auto& count = sProgress.stages[stage.id].deathCount;
	if (count != std::numeric_limits<uint32_t>::max()) ++count;
}

StageTotal GetTotal(const StageCatalog::Stage& stage) {
	StageTotal total;
	total.total = static_cast<uint32_t>(stage.collectibleIds.size());
	if (const auto* progress = FindProgress(stage)) {
		for (const auto& id : progress->collectedItemIds) {
			if (stage.collectibleIds.contains(id)) ++total.collected;
		}
		total.playSeconds = progress->playSeconds;
		total.deaths = progress->deathCount;
	}
	return total;
}

bool HasCompletedDialogue(const std::string& id) { return sProgress.completedDialogueIds.contains(id); }
void CompleteDialogue(const std::string& id) { if (!id.empty()) sProgress.completedDialogueIds.insert(id); }

bool HasCompletedIntro(IntroKind kind, const std::string& id) {
	return !id.empty() && sProgress.completedIntroIds.contains(IntroKey(kind, id));
}

void CompleteIntro(IntroKind kind, const std::string& id) {
	if (!id.empty()) sProgress.completedIntroIds.insert(IntroKey(kind, id));
}

void RecordWarpConnection(const std::string& fromScene, const std::string& toScene, SavedWarpConnection connection) {
	sProgress.warpConnections[fromScene][toScene] = std::move(connection);
}

const SavedWarpConnection* FindWarpConnection(const std::string& fromScene, const std::string& toScene) {
	const auto from = sProgress.warpConnections.find(fromScene);
	if (from == sProgress.warpConnections.end()) return nullptr;
	const auto to = from->second.find(toScene);
	return to == from->second.end() ? nullptr : &to->second;
}

SaveData CaptureForSave(SaveResumePoint resume) {
	auto data = sProgress;
	data.resume = std::move(resume);
	return data;
}
}
