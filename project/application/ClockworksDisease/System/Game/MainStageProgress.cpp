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
#include "../Camera/CameraIntroSystem.h"
#include "../Camera/FollowCameraSystem.h"
#include "../Player/PlayerLevelUpSystem.h"
#include "engine/Editor/DataDriven/SceneSerializer.h"

namespace MainStageProgress {
namespace {
struct WarpArrival {
	std::string fromScene;
	std::string toScene;
	std::optional<SavedWarpConnection> connection;
};

struct CheckpointRequest {
	No::Entity player;
	No::Entity checkpoint;
};

std::unordered_map<std::string, nlohmann::json> sSceneSnapshots;
std::optional<WarpArrival> sPendingWarpArrival;
std::optional<CheckpointRequest> sCheckpointRequest;
No::Entity sDepartingWarp = No::INVALID_ENTITY;
std::optional<std::pair<float, float>> sStamina;
REGISTER_PLAY_MODE_STATIC(sSceneSnapshots);
REGISTER_PLAY_MODE_STATIC(sPendingWarpArrival);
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
	sStamina = std::pair{ player->maxStamina, player->stamina };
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

void ReleaseWarpCameraLocks(No::Registry& registry) {
	for (auto camera : registry.View<FollowCameraComponent>()) {
		const auto* intro = registry.GetComponent<CameraIntroComponent>(camera);
		if ((!intro || intro->phase == CameraIntroComponent::Phase::kDone) && registry.Has<CameraLockTag>(camera)) {
			registry.RemoveComponent<CameraLockTag>(camera);
		}
	}
}

void CaptureScene(No::Registry& registry, const std::string& sceneName, No::Entity warp) {
	auto snapshot = NoEngine::Editor::SaveScene(registry);
	// 途中で退出したカメラ演出は、再訪時にシーンの元の状態から始める。
	for (auto camera : registry.View<CameraIntroComponent, No::EditTag>()) {
		const auto* intro = registry.GetComponent<CameraIntroComponent>(camera);
		if (intro->phase != CameraIntroComponent::Phase::kDone) {
			snapshot["entities"].erase(registry.GetComponent<No::EditTag>(camera)->name);
		}
	}
	const auto* transition = registry.GetComponent<StageTransitionComponent>(warp);
	if (transition && !transition->destinationScene.empty() && transition->destinationScene != sceneName) {
		WarpArrival arrival{ sceneName, transition->destinationScene, std::nullopt };
		const auto id = PlacementId(registry, warp, sceneName, transition->persistentId);
		if (!id.empty()) {
			const auto& position = transition->returnPosition;
			arrival.connection = SavedWarpConnection{ id,{ position.x, position.y, position.z } };
		}
		sPendingWarpArrival = std::move(arrival);
	}
	if (const auto* tag = registry.GetComponent<No::EditTag>(warp)) {
		// 使用済みブロックは元のシーン配置で復元し、縮んだ状態や衝突判定の消失を引き継がない。
		snapshot["entities"].erase(tag->name);
	}
	sSceneSnapshots[sceneName] = std::move(snapshot);
	for (auto entity : registry.View<PlayerComponent, LevelComponent>()) {
		CapturePlayer(registry, entity);
		break;
	}
}

bool RestoreScene(No::Registry& registry, const std::string& sceneName) {
	const auto found = sSceneSnapshots.find(sceneName);
	if (found == sSceneSnapshots.end()) return false;
	NoEngine::Editor::LoadScene(registry, found->second, true);

	for (auto entity : registry.View<No::SpriteComponent, LevelUpTextComponent>()) {
		registry.GetComponent<No::SpriteComponent>(entity)->isVisible = false;
	}
	return true;
}

std::optional<No::Vector3> FindWarpReturn(No::Registry& registry, const std::string& sceneName, const std::string& fromScene) {
	// 到着元へ向かう経路の記録を引き、別の部屋へ使ったブロックと区別する。
	const auto* connection = ProgressSession::FindWarpConnection(sceneName, fromScene);
	if (!connection) return std::nullopt;
	for (auto warp : registry.View<StageTransitionComponent, No::TransformComponent, No::SphereCollider>()) {
		const auto* transition = registry.GetComponent<StageTransitionComponent>(warp);
		if (transition->destinationScene != fromScene ||
			PlacementId(registry, warp, sceneName, transition->persistentId) != connection->blockId) continue;
		const auto& position = connection->returnPosition;
		return No::Vector3{ position[0], position[1], position[2] };
	}
	return std::nullopt;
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

	if (!checkpoint) return;
	checkpoint->rotateTimer = checkpoint->rotateTime;
	if (auto* animator = registry.GetComponent<No::AnimatorComponent>(request.checkpoint)) {
		animator->animationSpeedMagnification = 20.0f;
	}
	if (auto* material = registry.GetComponent<No::MaterialComponent>(request.checkpoint)) {
		material->color = No::Color::YELLOW * checkpoint->colorMagnification;
	}

	if (!stage || !CapturePlayer(registry, request.player))return;

	bool saved = false;
	try {
		const auto id = PlacementId(registry, request.checkpoint, sceneName, checkpoint->persistentId);
		if (id.empty()) throw std::runtime_error("Checkpoint has no persistent ID");
		SaveRepository::Write(SaveRepository::SlotPath(), ProgressSession::CaptureForSave({ stage->id, sceneName, id }));
		saved = true;
	}
	catch (const std::exception& error) {
		LogWarning(std::string("Save failed: ") + error.what());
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
	sPendingWarpArrival.reset();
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
	}
	catch (const std::exception& error) {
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
	if (!sCheckpointRequest) sCheckpointRequest = CheckpointRequest{ player, checkpoint };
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
	auto arrival = std::exchange(sPendingWarpArrival, std::nullopt);
	const bool arrivedByWarp = arrival && arrival->toScene == sceneName;
	if (arrivedByWarp && arrival->connection) {
		ProgressSession::RecordWarpConnection(arrival->fromScene, sceneName, std::move(*arrival->connection));
	}
	std::optional<No::Vector3> defaultSpawn;
	if (arrivedByWarp && sSceneSnapshots.contains(sceneName)) {
		for (auto player : registry.View<PlayerComponent, No::TransformComponent>()) {
			defaultSpawn = registry.GetComponent<No::TransformComponent>(player)->GetWorldPosition(registry);
			break;
		}
	}
	const bool restoredScene = RestoreScene(registry, sceneName);
	auto positionAfterWarp = arrivedByWarp ? FindWarpReturn(registry, sceneName, arrival->fromScene) : std::nullopt;
	if (!positionAfterWarp) positionAfterWarp = defaultSpawn;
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

	CameraIntroSystem::PrepareSceneEntry(registry, sceneName);
	if (resume || restoredScene) ReleaseWarpCameraLocks(registry);
	auto activeIntros = registry.View<CameraIntroComponent, CameraLockTag>();
	const bool hasActiveIntro = activeIntros.begin() != activeIntros.end();
	for (auto entity : registry.View<PlayerComponent, LevelComponent, No::TransformComponent>()) {
		ApplyPlayer(registry, entity);
		auto* transform = registry.GetComponent<No::TransformComponent>(entity);
		if (resume) {
			const auto position = positionAfterLoad.value_or(transform->GetWorldPosition(registry));
			transform->SetWorldPosition(registry, position);
			registry.GetComponent<PlayerComponent>(entity)->respawnPoint = position;
			if (!hasActiveIntro) SnapFollowCamera(registry, position);
		} else if (positionAfterWarp) {
			transform->SetWorldPosition(registry, *positionAfterWarp);
			if (!hasActiveIntro) SnapFollowCamera(registry, *positionAfterWarp);
		}
		if (restoredScene) {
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
