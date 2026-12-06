#pragma once
#include "engine/NoEngine.h"

class DebugSkillPointGrantSystem : public No::ISystem {
public:
	void Update(No::Registry& registry, float deltaTime) override;
};
