#include "stdafx.h"
#include "ItemGetSystem.h"
#include "application/ClockworksDisease/GameSoundEffects.h"
#include "../Game/CollisionEvents.h"
#include "../../Component/Item/ItemComponent.h"
#include "../../Component/Player/PlayerComponent.h"
#include "../../Component/Game/GameProgressComponent.h"
#include "../../Component/Game/GoalDirectionComponent.h"
#include "../../Component/Game/StageTransitionComponent.h"
#include "application/ClockworksDisease/Component/Camera/FollowCameraComponent.h"
#include "application/ClockworksDisease/Component/Camera/CameraIntroComponent.h"
#include "MainStageProgress.h"
#include "../../Progress/ProgressSession.h"

namespace {

bool ClaimItem(No::Registry& registry, No::Entity item, const std::string& sceneName, const StageCatalog::Stage* stage) {
	const auto* tag = registry.GetComponent<CollectibleItemTag>(item);
	if (!tag) return true;
	if (stage) {
		const auto id = MainStageProgress::PlacementId(registry, item, sceneName, tag->persistentId);
		if (!id.empty()) return ProgressSession::Collect(*stage, id);
	}
	for (auto e : registry.View<GameProgressComponent>()) {
		registry.GetComponent<GameProgressComponent>(e)->collectedItemCount++;
	}
	return true;
}

bool GoalDirectionInProgress(No::Registry& registry) {
	auto view = registry.View<GoalDirectionComponent>();
	return view.begin() != view.end();
}

// ゴール接触時、即座にシーン遷移せず演出用のGoalDirectionComponentを生成して開始する。
// 演出用カメラはシーンにあらかじめ配置しておき、GoalDirectorCameraTagで検索する。
void StartGoalDirection(No::Registry& registry, No::Entity player, No::Entity goalItem) {

	No::Entity directorCamera = No::INVALID_ENTITY;
	for (auto e : registry.View<GoalDirectorCameraTag>()) {
		directorCamera = e;
	}

	if (directorCamera == No::INVALID_ENTITY) return;

	auto director = registry.GenerateEntity();
	auto* dir = registry.AddComponent<GoalDirectionComponent>(director);
	dir->directorCamera = directorCamera;
	dir->goalEntity = goalItem;
	dir->player = player;

	// 演出用カメラへ主導権を渡す
	if (directorCamera != No::INVALID_ENTITY) {
		registry.AddComponent<No::ActiveCameraTag>(directorCamera);

		// 再利用に備え、演出パスを最初から再生する
		if (auto* camRoutine = registry.GetComponent<No::TransformRoutineComponent>(directorCamera)) {
			camRoutine->currentIndex = 0;
			camRoutine->elapsed = 0.0f;
			camRoutine->playing = true;
		}
	}

	// ゴールオブジェクト側の演出パスも同様に再生開始する(持っていなければ何もしない)
	if (auto* goalRoutine = registry.GetComponent<No::TransformRoutineComponent>(goalItem)) {
		goalRoutine->currentIndex = 0;
		goalRoutine->elapsed = 0.0f;
		goalRoutine->playing = true;
	}

	// プレイヤーの移動/ジャンプ/重力系Systemを止める
	registry.AddComponent<GoalDirectionLockTag>(player);
	if (auto* velocity = registry.GetComponent<No::VelocityComponent>(player)) {
		velocity->linear = No::Vector3::ZERO;
	}
}

} // namespace

void ItemGetSystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);

	auto events = registry.PollAllEvents<ItemGetEvent>();
	const auto sceneName = No::GetCurrentSceneName(registry);
	const auto* stage = StageCatalog::FindByScene(sceneName);
	bool warpInProgress = false;
	for (auto warp : registry.View<StageTransitionComponent>()) {
		if (registry.GetComponent<StageTransitionComponent>(warp)->transitionStarted) {
			warpInProgress = true;
			break;
		}
	}
	std::unordered_set<No::Entity> touchedCheckpoints;
	for (auto event : events) {
		// ゴールアイテムなら他の処理より先に演出を開始する(即座には遷移しない)
		if (registry.Has<GoalItemTag>(event.item)) {
			if (!GoalDirectionInProgress(registry)) {
				StartGoalDirection(registry, event.player, event.item);
			}
			continue;
		}

		if (registry.Has<PowerItemComponent>(event.item)) {
			if (registry.Has<PowerItemGetTag>(event.item) || !ClaimItem(registry, event.item, sceneName, stage)) continue;
			registry.AddComponent<PowerItemGetTag>(event.item)->playerEntity = event.player;
			registry.AddComponent<No::VelocityComponent>(event.item)->linear.y = registry.GetComponent<PowerItemComponent>(event.item)->riseSpeed;
			registry.RemoveComponent<No::SphereCollider>(event.item);
			constexpr uint32_t kPower = 1;
			registry.GetComponent<LevelComponent>(event.player)->power += kPower;
			GameSoundEffects::Play(GameSoundEffects::Effect::kGetItem);
			continue;
		}

		if (registry.Has<BigPowerItemComponent>(event.item)) {
			if (registry.Has<BigPowerGetTag>(event.item) || !ClaimItem(registry, event.item, sceneName, stage)) continue;
			registry.AddComponent<BigPowerGetTag>(event.item);
			registry.GetComponent<No::ParticleEmitterComponent>(event.item)->active = true;
			registry.RemoveComponent<No::SphereCollider>(event.item);

			registry.GetComponent<LevelComponent>(event.player)->power += registry.GetComponent<BigPowerItemComponent>(event.item)->grantPower;
			GameSoundEffects::Play(GameSoundEffects::Effect::kGetBigItem);
		}

		if (const auto* savePoint = registry.GetComponent<SavePointComponent>(event.item)) {
			const bool firstContact = touchedCheckpoints.insert(event.item).second;
			if (!firstContact || savePoint->touching) continue;
			auto* player = registry.GetComponent<PlayerComponent>(event.player);
			const auto* transform = registry.GetComponent<No::TransformComponent>(event.item);
			player->respawnPoint = transform->GetWorldPosition(registry);
			MainStageProgress::QueueSave(event.player, event.item);
		}

		if (registry.HasAll<StageTransitionComponent, No::TransformComponent, No::SphereCollider>(event.item)) {
			auto* transition = registry.GetComponent<StageTransitionComponent>(event.item);
			if (warpInProgress || transition->destinationScene.empty() || transition->transitionTime <= 0.f) continue;
			warpInProgress = true;
			transition->transitionStarted = true;
			registry.RemoveComponent<No::SphereCollider>(event.item);

			registry.GetComponent<No::MeshComponent>(event.player)->isVisible = false;
			registry.GetComponent<No::MaterialComponent>(event.player)->castShadow = false;
			registry.GetComponent<No::VelocityComponent>(event.player)->linear = No::Vector3::ZERO;
			if (registry.Has<No::ParticleEmitterSphereComponent>(event.player)) {
				registry.GetComponent<No::ParticleEmitterSphereComponent>(event.player)->active = false;
			}
			for (auto e : registry.View<FollowCameraComponent>()) {
				if (!registry.Has<CameraLockTag>(e)) registry.AddComponent<CameraLockTag>(e);
			}
			transition->scalingTimer = transition->transitionTime;
			transition->collidePosition = registry.GetComponent<No::TransformComponent>(event.item)->GetWorldPosition(registry);
		}
	}
	for (auto entity : registry.View<SavePointComponent>()) {
		registry.GetComponent<SavePointComponent>(entity)->touching = touchedCheckpoints.contains(entity);
	}
}

REGISTER_SYSTEM(::ItemGetSystem, "ItemGetSystem", "Gameplay")
