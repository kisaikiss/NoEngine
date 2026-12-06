#include "stdafx.h"
#include "CameraIntroSystem.h"
#include "../../Component/Camera/CameraIntroComponent.h"
#include "engine/Runtime/GraphicsCore.h"
#include "../../Component/Player/PlayerComponent.h"
#include "../../Progress/ProgressSession.h"
#include "../Game/MainStageProgress.h"

void CameraIntroSystem::PrepareSceneEntry(No::Registry& registry, const std::string& sceneName) {
	for (auto entity : registry.View<CameraIntroComponent, No::TransformComponent>()) {
		auto* intro = registry.GetComponent<CameraIntroComponent>(entity);
		const auto id = MainStageProgress::PlacementId(registry, entity, sceneName, intro->introId);
		bool skip = ProgressSession::HasCompletedIntro(ProgressSession::IntroKind::Camera, id);
#ifdef USE_IMGUI
		skip = skip || !intro->playInEditor;
#endif
		if (!skip) continue;

		// 移動システムより先にパスを止め、完了イベントや会話を再発火させない。
		if (auto* routine = registry.GetComponent<No::TransformRoutineComponent>(entity)) {
			routine->playing = false;
			const auto* route = routine->GetActiveRoutine();
			if (intro->phase != CameraIntroComponent::Phase::kDone && route && !route->keyframes.empty()) {
				const auto& last = route->keyframes.back();
				auto* transform = registry.GetComponent<No::TransformComponent>(entity);
				transform->translate = last.translate;
				transform->rotation = last.rotation;
				transform->scale = last.scale;
			}
		}
		if (intro->overlayEntity != No::INVALID_ENTITY) {
			registry.DestroyEntity(intro->overlayEntity);
			intro->overlayEntity = No::INVALID_ENTITY;
		}
		registry.RemoveComponent<CameraLockTag>(entity);
		intro->phase = CameraIntroComponent::Phase::kDone;
	}
}

void CameraIntroSystem::Update(No::Registry& registry, float deltaTime) {
	if (!initialized_) {
		PrepareSceneEntry(registry, No::GetCurrentSceneName(registry));
		initialized_ = true;
	}
	// 注意: Viewの絞り込み条件にCameraLockTagは含めない。
	// kFadeOut完了時にRemoveComponent<CameraLockTag>するため、
	// 含めてしまうと次フレーム以降このEntityがViewから外れ、
	// kFadeIn(暗転復帰)が二度と処理されなくなる。
	for (auto e : registry.View<CameraIntroComponent, No::TransformComponent>()) {
		auto* intro = registry.GetComponent<CameraIntroComponent>(e);

		switch (intro->phase) {
		case CameraIntroComponent::Phase::kPlayingRoutine: {
			auto* routine = registry.GetComponent<No::TransformRoutineComponent>(e);
			// loop=falseのTransformRoutineが最後まで再生し終えるとplayingがfalseになる
			if (!routine || !routine->playing) {
				intro->overlayEntity = CreateFadeOverlay(registry);
				intro->fadeTimer = 0.0f;
				intro->phase = CameraIntroComponent::Phase::kFadeOut;
			}
			break;
		}
		case CameraIntroComponent::Phase::kFadeOut: {
			intro->fadeTimer += deltaTime;
			float t = intro->fadeOutDuration > 0.0f
				? std::clamp(intro->fadeTimer / intro->fadeOutDuration, 0.0f, 1.0f)
				: 1.0f;
			SetOverlayAlpha(registry, intro->overlayEntity, t);

			if (t >= 1.0f) {
				intro->fadeTimer = 0.0f;
				intro->phase = CameraIntroComponent::Phase::kBlackOut;
			}
			break;
		}
		case CameraIntroComponent::Phase::kBlackOut: {
			intro->fadeTimer += deltaTime;
			float t = intro->blackOutDuration > 0.0f
				? std::clamp(intro->fadeTimer / intro->blackOutDuration, 0.0f, 1.0f)
				: 1.0f;
			if (t >= 1.0f) {
				// 暗転から復帰するタイミングでプレイヤー追従へ切り替える
				registry.RemoveComponent<CameraLockTag>(e);
				intro->fadeTimer = 0.0f;
				intro->phase = CameraIntroComponent::Phase::kFadeIn;
				auto* transform = registry.GetComponent<No::TransformComponent>(e);
				for (auto playerEntity : registry.View<PlayerComponent, No::TransformComponent>()) {
					transform->SetWorldPosition(registry, registry.GetComponent<No::TransformComponent>(playerEntity)->GetWorldPosition(registry));
				}
			}
			break;
		}
		case CameraIntroComponent::Phase::kFadeIn: {
			intro->fadeTimer += deltaTime;
			float t = intro->fadeInDuration > 0.0f
				? std::clamp(intro->fadeTimer / intro->fadeInDuration, 0.0f, 1.0f)
				: 1.0f;
			SetOverlayAlpha(registry, intro->overlayEntity, 1.0f - t);

			if (t >= 1.0f) {
				if (intro->overlayEntity != No::INVALID_ENTITY) registry.DestroyEntity(intro->overlayEntity);
				intro->overlayEntity = No::INVALID_ENTITY;
				intro->phase = CameraIntroComponent::Phase::kDone;
				const auto id = MainStageProgress::PlacementId(registry, e, No::GetCurrentSceneName(registry), intro->introId);
				ProgressSession::CompleteIntro(ProgressSession::IntroKind::Camera, id);
			}
			break;
		}
		case CameraIntroComponent::Phase::kDone:
		default:
			break;
		}
	}
}

No::Entity CameraIntroSystem::CreateFadeOverlay(No::Registry& registry) {
	auto overlay = registry.GenerateEntity();

	No::Vector2 windowSize = NoEngine::GraphicsCore::GetWindowSize();

	auto* t2d = registry.AddComponent<No::Transform2DComponent>(overlay);
	t2d->scale = windowSize;
	t2d->translate = windowSize / 2.f;

	auto* sprite = registry.AddComponent<No::SpriteComponent>(overlay);
	sprite->space = NoEngine::SpriteSpace::Screen;
	sprite->textureHandle = NoEngine::TextureManager::LoadCovertTexture("resources/engine/white1x1.png");
	sprite->color = No::Color(0.f, 0.f, 0.f, 0.f);
	sprite->layer = 1000000; // 他の全UIより手前に描画する

	return overlay;
}

void CameraIntroSystem::SetOverlayAlpha(No::Registry& registry, No::Entity overlay, float alpha) {
	if (overlay == No::INVALID_ENTITY) return;
	if (auto* sprite = registry.GetComponent<No::SpriteComponent>(overlay)) {
		sprite->color.a = std::clamp(alpha, 0.0f, 1.0f);
	}
}

REGISTER_SYSTEM(::CameraIntroSystem, "CameraIntroSystem", "Camera")
