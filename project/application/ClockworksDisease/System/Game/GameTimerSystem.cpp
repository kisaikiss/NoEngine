#include "stdafx.h"
#include "GameTimerSystem.h"
#include "../../Component/Game/GameProgressComponent.h"
#include "../../Progress/ProgressSession.h"

void GameTimerSystem::Update(No::Registry& registry, float deltaTime) {
	for (auto control : registry.View<No::PauseComponent>()) {
		if (registry.GetComponent<No::PauseComponent>(control)->isPause) return;
	}
	if (const auto* stage = StageCatalog::FindByScene(No::GetCurrentSceneName(registry))) {
		ProgressSession::AddPlayTime(*stage, deltaTime);
	}
	for (auto e : registry.View<GameProgressComponent>()) {
		registry.GetComponent<GameProgressComponent>(e)->elapsedTime += deltaTime;
	}
}

REGISTER_SYSTEM(::GameTimerSystem, "GameTimerSystem", "Gameplay")
