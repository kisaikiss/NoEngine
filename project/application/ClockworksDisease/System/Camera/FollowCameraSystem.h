#pragma once
#include "engine/NoEngine.h"

void SnapFollowCamera(No::Registry& registry, const No::Vector3& playerPos);

class FollowCameraSystem : public No::ISystem {
public:
	void Update(No::Registry& registry, float deltaTime) override;
};

