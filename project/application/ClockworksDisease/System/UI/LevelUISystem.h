#pragma once
#include "engine/NoEngine.h"

struct LevelGaugeTag{};

struct LevelNumberTag{};

struct SkillGaugeFillTag{};

struct SkillPointNumberTag {
	No::Entity firstDigit = No::INVALID_ENTITY;
	std::vector<No::Entity> extraDigits;
};

class LevelUISystem : public No::ISystem {
public:
	void Update(No::Registry& registry, float deltaTime) override;
};
