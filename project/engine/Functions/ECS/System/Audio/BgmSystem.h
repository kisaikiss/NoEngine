#pragma once
#include "../ISystem.h"

namespace NoEngine::ECS {
class BgmSystem final : public ISystem {
public:
	BgmSystem();
	void Update(Registry& registry, float deltaTime) override;

private:
	bool warnedAboutDuplicates_ = false;
};
}
