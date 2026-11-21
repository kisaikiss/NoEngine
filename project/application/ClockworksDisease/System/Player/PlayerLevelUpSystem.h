#pragma once
#include "engine/NoEngine.h"
#include "../../Component/Player/PlayerComponent.h"

struct LevelUpEffectTag{};

uint32_t GetLevelRequirement(const LevelComponent& level, uint32_t levelNumber);

class PlayerLevelUpSystem : public No::ISystem {
public:
	void Update(No::Registry& registry, float deltaTime) override;
};
