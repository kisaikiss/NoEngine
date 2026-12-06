#include "PlayerInputSystem.h"
#include "application/ClockworksDisease/Component/Player/PlayerComponent.h"
#include "application/ClockworksDisease/Component/Player/PlayerMoveTags.h"

void PlayerInputSystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);
	for (auto entity : registry.View<PlayerInputComponent>()) {
		auto* input = registry.GetComponent<PlayerInputComponent>(entity);
		if (!input) continue;
		if (registry.Has<PlayerControlLockTag>(entity)) {
			*input = {};
			if (auto* pistol = registry.GetComponent<PlayerPistolControlComponent>(entity)) *pistol = {};
			continue;
		}

		input->moveAxis.x = No::GetInputAxisValue("Lateral");
		input->moveAxis.y = 0.0f;
		input->moveAxis.z = No::GetInputAxisValue("Forward");
		input->jumpTriggered = No::InputIsTrigger("Jump");
		input->jumpReleased = No::InputIsRelease("Jump");
		input->crouchPressed = No::GetInputAxisValue("Crouch") > 0.0f;
		input->airDashTriggered = No::InputIsTrigger("AirDash");
		input->createScaffoldTriggered = No::InputIsTrigger("CreateScaffold");
		input->attackTriggered = No::InputIsTrigger("Attack");
		if (registry.Has<PistolTag>(entity)) {
			auto* pistol = registry.AddComponent<PlayerPistolControlComponent>(entity);
			pistol->aimHeld = No::InputIsPress("PistolAim");
			pistol->fireTriggered = No::InputIsTrigger("PistolFire");
		}
	}
}

REGISTER_SYSTEM(::PlayerInputSystem, "PlayerInputSystem", "Gameplay")
