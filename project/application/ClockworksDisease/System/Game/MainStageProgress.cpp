#include "stdafx.h"
#include "MainStageProgress.h"
#include "../../Component/Camera/CameraIntroComponent.h"
#include "../../Component/Camera/FollowCameraComponent.h"
#include "../../Component/Game/GameProgressComponent.h"
#include "../../Component/Game/StageTransitionComponent.h"
#include "../../Component/Item/ItemComponent.h"
#include "../../Component/Player/PlayerComponent.h"
#include "../../Component/Player/SkillProgressComponent.h"
#include "../../Component/UI/UserInterfaceComponent.h"
#include "../../Progress/ProgressSession.h"
#include "../../Progress/SaveRepository.h"
#include "../Camera/FollowCameraSystem.h"
#include "../Player/PlayerLevelUpSystem.h"
#include "engine/Editor/DataDriven/SceneSerializer.h"

namespace MainStageProgress {
namespace {
struct SceneSnapshot {
	nlohmann::json entities;
	std::optional<No::Vector3> returnPosition;
	std::string warpName;
	No::Vector3 warpPosition;
};

struct CheckpointRequest {
	No::Entity player;
	No::Entity checkpoint;
};

std::unordered_map<std::string, SceneSnapshot> sSceneSnapshots;
std::optional<CheckpointRequest> sCheckpointRequest;
No::Entity sDepartingWarp = No::INVALID_ENTITY;
std::optional<std::pair<float, float>> sStamina;
REGISTER_PLAY_MODE_STATIC(sSceneSnapshots);
REGISTER_PLAY_MODE_STATIC(sCheckpointRequest);
REGISTER_PLAY_MODE_STATIC(sDepartingWarp);
REGISTER_PLAY_MODE_STATIC(sStamina);

bool CapturePlayer(No::Registry& registry, No::Entity entity) {
	const auto* player = registry.GetComponent<PlayerComponent>(entity);
	const auto* level = registry.GetComponent<LevelComponent>(entity);
	if (!player || !level) return false;

	SavedPlayerProgress progress;
	progress.level = level->nowLevel;
	progress.experience = level->power;
	if (const auto* skills = registry.GetComponent<SkillProgressComponent>(entity)) {
		progress.skillPoints = skills->skillPoints;
		progress.purchasedSkillIds = skills->purchasedSkillIds;
	}
	ProgressSession::SetPlayer(std::move(progress));
	sStamina = std::pair{player->maxStamina, player->stamina};
	return true;
}

void ApplyPlayer(No::Registry& registry, No::Entity entity) {
	if (const auto& saved = ProgressSession::Player()) {
		auto* skills = registry.GetComponent<SkillProgressComponent>(entity);
		if (!skills) skills = registry.AddComponent<SkillProgressComponent>(entity);
		skills->skillPoints = saved->skillPoints;
		skills->purchasedSkillIds = saved->purchasedSkillIds;
		PlayerSkills::ApplyPurchasedAbilities(registry, entity);

		auto* level = registry.GetComponent<LevelComponent>(entity);
		level->nowLevel = saved->level;
		level->power = saved->experience;
		level->nextLevelUp = GetLevelRequirement(*level, level->nowLevel);
	}

	if (sStamina) {
		auto* player = registry.GetComponent<PlayerComponent>(entity);
		player->maxStamina = sStamina->first;
		player->stamina = std::min(sStamina->second, player->maxStamina);
	}
}

void SkipCameraIntro(No::Registry& registry) {
	for (auto camera : registry.View<FollowCameraComponent>()) {
		if (registry.Has<CameraLockTag>(camera)) registry.RemoveComponent<CameraLockTag>(camera);
		if (auto* intro = registry.GetComponent<CameraIntroComponent>(camera)) {
			intro->phase = CameraIntroComponent::Phase::kDone;
			if (auto* routine = registry.GetComponent<No::TransformRoutineComponent>(camera)) routine->playing = false;
		}
	}
}

void CaptureScene(No::Registry& registry, const std::string& sceneName, No::Entity warp) {
	SceneSnapshot snapshot;
	snapshot.entities = NoEngine::Editor::SaveScene(registry);
	const auto* transition = registry.GetComponent<StageTransitionComponent>(warp);
	const auto* tag = registry.GetComponent<No::EditTag>(warp);
	if (transition && tag) {
		snapshot.returnPosition = transition->returnPosition;
		snapshot.warpName = tag->name;
		snapshot.warpPosition = transition->collidePosition;
	}
	sSceneSnapshots[sceneName] = std::move(snapshot);
	for (auto entity : registry.View<PlayerComponent, LevelComponent>()) {
		CapturePlayer(registry, entity);
		break;
	}
}

std::optional<No::Vector3> RestoreScene(No::Registry& registry, const std::string& sceneName) {
	const auto found = sSceneSnapshots.find(sceneName);
	if (found == sSceneSnapshots.end()) return std::nullopt;

	const auto& snapshot = found->second;
	NoEngine::Editor::LoadScene(registry, snapshot.entities, true);
	const auto warp = NoEngine::Editor::FindEntityByName(registry, snapshot.warpName);
	if (auto* transform = registry.GetComponent<No::TransformComponent>(warp)) {
		transform->scale = No::Vector3::UNIT_SCALE;
		transform->SetWorldPosition(registry, snapshot.warpPosition);
		if (!registry.Has<No::SphereCollider>(warp)) registry.AddComponent<No::SphereCollider>(warp);
	}

	for (auto entity : registry.View<No::SpriteComponent, LevelUpTextComponent>()) {
		registry.GetComponent<No::SpriteComponent>(entity)->isVisible = false;
	}
	return snapshot.returnPosition;
}

std::optional<No::Vector3> FindCheckpoint(No::Registry& registry, const SaveResumePoint& resume) {
	for (auto entity : registry.View<SavePointComponent, No::TransformComponent>()) {
		auto* checkpoint = registry.GetComponent<SavePointComponent>(entity);
		if (PlacementId(registry, entity, resume.sceneName, checkpoint->persistentId) != resume.checkpointId) continue;
		checkpoint->touching = true;
		return registry.GetComponent<No::TransformComponent>(entity)->GetWorldPosition(registry);
	}
	return std::nullopt;
}

void SaveAtCheckpoint(No::Registry& registry, const std::string& sceneName, const CheckpointRequest& request) {
	auto* checkpoint = registry.GetComponent<SavePointComponent>(request.checkpoint);
	const auto* stage = StageCatalog::FindByScene(sceneName);
	if (!checkpoint || !stage || !CapturePlayer(registry, request.player)) return;

	bool saved = false;
	try {
		const auto id = PlacementId(registry, request.checkpoint, sceneName, checkpoint->persistentId);
		if (id.empty()) throw std::runtime_error("Checkpoint has no persistent ID");
		SaveRepository::Write(SaveRepository::SlotPath(), ProgressSession::CaptureForSave({stage->id, sceneName, id}));
		saved = true;
	} catch (const std::exception& error) {
		LogWarning(std::string("Save failed: ") + error.what());
	}
	checkpoint->rotateTimer = checkpoint->rotateTime;
	if (auto* animator = registry.GetComponent<No::AnimatorComponent>(request.checkpoint)) {
		animator->animationSpeedMagnification = 20.0f;
	}
	if (auto* material = registry.GetComponent<No::MaterialComponent>(request.checkpoint)) {
		material->color = (saved ? No::Color::YELLOW : No::Color::RED) * checkpoint->colorMagnification;
	}
}
}

std::string PlacementId(No::Registry& registry, No::Entity entity, const std::string& sceneName, const std::string& configuredId) {
	const auto* name = registry.GetComponent<No::EditTag>(entity);
	return StageCatalog::PlacementId(sceneName, name ? name->name : std::string{}, configuredId);
}

bool HasReachedStage(const std::string& id) {
	const auto* stage = StageCatalog::FindById(id);
	if (!stage) stage = StageCatalog::FindByScene(id);
	return stage && ProgressSession::HasReached(*stage);
}

void Reset() {
	sSceneSnapshots.clear();
	sCheckpointRequest.reset();
	sDepartingWarp = No::INVALID_ENTITY;
	sStamina.reset();
	ProgressSession::Reset();
}

std::optional<SaveData> ReadSave() {
	try {
		auto saved = SaveRepository::Load(SaveRepository::SlotPath());
		if (!saved) return std::nullopt;
		auto& resume = saved->resume.value();
		const auto* stage = StageCatalog::FindById(resume.stageId);
		if (!stage) throw std::runtime_error("Saved stage is unavailable");
		const auto checkpoints = stage->checkpointIdsByScene.find(resume.sceneName);
		if (checkpoints == stage->checkpointIdsByScene.end() || !checkpoints->second.contains(resume.checkpointId)) {
			resume.sceneName = stage->scenes.front();
			resume.checkpointId.clear();
		}
		return saved;
	} catch (const std::exception& error) {
		LogWarning(std::string("Load failed: ") + error.what());
		return std::nullopt;
	}
}

std::string StartFromSave(SaveData data) {
	const std::string sceneName = data.resume.value().sceneName;
	Reset();
	ProgressSession::StartFromSave(std::move(data));
	return sceneName;
}

void QueueCapture(No::Entity warp) { sDepartingWarp = warp; }

void QueueSave(No::Entity player, No::Entity checkpoint) {
	if (!sCheckpointRequest) sCheckpointRequest = CheckpointRequest{player, checkpoint};
}

void CaptureIfQueued(No::Registry& registry) {
	const auto request = std::exchange(sCheckpointRequest, std::nullopt);
	const auto warp = std::exchange(sDepartingWarp, No::INVALID_ENTITY);
	if (!request && warp == No::INVALID_ENTITY) return;
	const auto sceneName = No::GetCurrentSceneName(registry);
	if (request) SaveAtCheckpoint(registry, sceneName, *request);
	if (warp != No::INVALID_ENTITY && !sceneName.empty()) CaptureScene(registry, sceneName, warp);
}

void RestoreCurrentScene(No::Registry& registry) {
	const auto sceneName = No::GetCurrentSceneName(registry);
	const auto* stage = StageCatalog::FindByScene(sceneName);
	const auto positionAfterWarp = RestoreScene(registry, sceneName);
	const auto resume = ProgressSession::TakeResumePoint(sceneName);
	const auto positionAfterLoad = resume && !resume->checkpointId.empty() ? FindCheckpoint(registry, *resume) : std::nullopt;
	if (stage) {
		ProgressSession::Reach(*stage);
		for (auto entity : registry.View<CollectibleItemTag>()) {
			const auto* tag = registry.GetComponent<CollectibleItemTag>(entity);
			if (ProgressSession::HasCollected(*stage, PlacementId(registry, entity, sceneName, tag->persistentId))) {
				registry.DestroyEntity(entity);
			}
		}
		registry.FlushDestroy();
	}

	if (resume || positionAfterWarp) SkipCameraIntro(registry);
	for (auto entity : registry.View<PlayerComponent, LevelComponent, No::TransformComponent>()) {
		ApplyPlayer(registry, entity);
		auto* transform = registry.GetComponent<No::TransformComponent>(entity);
		if (resume) {
			const auto position = positionAfterLoad.value_or(transform->GetWorldPosition(registry));
			transform->SetWorldPosition(registry, position);
			registry.GetComponent<PlayerComponent>(entity)->respawnPoint = position;
			SnapFollowCamera(registry, position);
		} else if (positionAfterWarp) {
			transform->SetWorldPosition(registry, *positionAfterWarp);
			if (auto* mesh = registry.GetComponent<No::MeshComponent>(entity)) mesh->isVisible = true;
			if (auto* material = registry.GetComponent<No::MaterialComponent>(entity)) material->castShadow = true;
		}
	}
}
}

void MainStageProgressRestoreSystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);
	if (restored_) return;
	MainStageProgress::RestoreCurrentScene(registry);
	restored_ = true;
}

void MainStageProgressCaptureSystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);
	MainStageProgress::CaptureIfQueued(registry);
}

REGISTER_SYSTEM(::MainStageProgressRestoreSystem, "MainStageProgressRestoreSystem", "Gameplay")
REGISTER_SYSTEM(::MainStageProgressCaptureSystem, "MainStageProgressCaptureSystem", "Gameplay")
