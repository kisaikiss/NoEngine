#include "stdafx.h"
#include "DebugSkillPointGrantSystem.h"
#include "../../Component/Player/PlayerComponent.h"
#include "../../Component/Player/SkillProgressComponent.h"
#include <limits>

void DebugSkillPointGrantSystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);
	if (!No::Keyboard::IsTrigger(VK_F8)) return;

	for (auto player : registry.View<PlayerComponent>()) {
		if (registry.Has<PlayerControlLockTag>(player)) continue;

		auto* progress = registry.GetComponent<SkillProgressComponent>(player);
		if (!progress) progress = registry.AddComponent<SkillProgressComponent>(player);
		if (progress->skillPoints < std::numeric_limits<uint32_t>::max()) {
			++progress->skillPoints;
		}
	}
}

REGISTER_SYSTEM(::DebugSkillPointGrantSystem, "DebugSkillPointGrantSystem", "Gameplay")
