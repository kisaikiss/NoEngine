#include "stdafx.h"
#include "PlayerAnimationSystem.h"
#include "application/ClockworksDisease/Component/Player/PlayerComponent.h"
#include "PlayerStateMachine.h"

void PlayerAnimationSystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);
	auto view = registry.View<PlayerComponent, No::AnimatorComponent>();

	for (auto entity : view) {
		auto* playerVariables = registry.GetComponent<PlayerComponent>(entity);
		auto* animator = registry.GetComponent<No::AnimatorComponent>(entity);
		const auto* action = registry.GetComponent<PlayerActionComponent>(entity);
		// 攻撃の単発再生は移動状態のアニメーションで上書きしない。
		if (action && action->activeAction == PlayerActionType::kSpinAttack) continue;
		const auto* move = registry.GetComponent<PlayerMoveTransientComponent>(entity);
		if (move && move->backflipPhase != PlayerBackflipPhase::kNone) continue;
		animator->loop = true;
		if (action && action->activeAction == PlayerActionType::kPistolAim) {
			animator->animationSpeedMagnification = 1.0f;
			// 銃口が待機ポーズの位置に残らないよう、構えには即座に切り替える。
			if (animator->SetAnimation("PistolIdle")) animator->isBlending = false;
			continue;
		}
		if (move && move->crouching) {
			animator->animationSpeedMagnification = 1.0f;
			animator->SetAnimation("Kneeling");
			continue;
		}

		const bool moving = false;
		PlayerStateContext stateContext{ *playerVariables, false, moving, false };
		animator->SetAnimation(PlayerStates::Get(playerVariables->state).AnimationName(stateContext));

	}

}

REGISTER_SYSTEM(::PlayerAnimationSystem, "PlayerAnimationSystem", "Gameplay")
