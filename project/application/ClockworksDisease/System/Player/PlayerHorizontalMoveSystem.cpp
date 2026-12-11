#include "PlayerHorizontalMoveSystem.h"
#include "application/ClockworksDisease/Component/Player/PlayerComponent.h"
#include "PlayerStateMachine.h"
#include "application/ClockworksDisease/Component/Camera/FollowCameraComponent.h"
#include "application/ClockworksDisease/Component/Game/GoalDirectionComponent.h"
#include "../../Component/Camera/CameraIntroComponent.h"
#include "../../Component/Dialogue/DialogueComponent.h"
#include "../../Component/Player/PlayerDeathComponent.h"

namespace {

constexpr float kPlatformInertiaHalfLife = 0.35f;
constexpr float kMinPlatformAirSpeed = 0.05f;

void FacePlayerTowardsMoveDirection(No::TransformComponent* transform, const No::Vector3& worldDir, float deltaTime) {
	const No::Vector3 lookDir = { worldDir.x, 0.f, worldDir.z };
	if (lookDir.Length() <= 1e-6f) {
		return;
	}
	No::Quaternion newRotation;
	newRotation.LookRotation(lookDir, No::Vector3::UP);
	constexpr float kSlerpScale = 20.f;
	transform->rotation = transform->rotation.Slerp(transform->rotation, newRotation, deltaTime * kSlerpScale);
}

void SetPlayerWorldFacing(No::Registry& registry, No::TransformComponent& transform, const No::Vector3& worldDirection) {
	auto direction = worldDirection;
	auto up = No::Vector3::UP;
	if (const auto* parent = registry.GetComponent<No::TransformComponent>(transform.parent)) {
		auto inverseParent = parent->MakeAffineMatrix4x4(registry);
		inverseParent.Inverse();
		direction = inverseParent.TransformNormal(direction);
		up = inverseParent.TransformNormal(up);
	}
	transform.rotation.LookRotation(direction, up);
}

// 水平方向の単位ベクトルを、地面の法線が作る平面上に投影する
No::Vector3 ProjectOnGroundPlane(const No::Vector3& horizontalDir, const No::Vector3& groundNormal) {
	No::Vector3 projected = horizontalDir - groundNormal * horizontalDir.Dot(groundNormal);
	const float len = projected.Length();
	if (len > 1e-6f) {
		return projected * (1.f / len);
	}
	return horizontalDir;
}

} // namespace

void PlayerHorizontalMoveSystem::Update(No::Registry& registry, float deltaTime) {
	auto view = registry.View<PlayerComponent, PlayerInputComponent, PlayerActionComponent,
		No::TransformComponent, No::VelocityComponent,
		No::GroundStateComponent, PlayerMoveTransientComponent>();

	bool isSkip = false;
	for (auto e : registry.View<No::TransformComponent, No::CameraComponent, FollowCameraComponent>()) {
		if (registry.Has<CameraLockTag>(e)) isSkip = true; // 演出中は操作できない
	}

	for (auto entity : view) {
		if (isSkip) continue;
		// 死亡後はリスポーン地点へ移動するまで操作を止める。
		// PlayerDeathSystemがkBlackOutへ進めた時点で位置が更新済みなので、暗転中から操作可能。
		auto* deathSequence = registry.GetComponent<PlayerDeathSequenceComponent>(entity);
		if (deathSequence && deathSequence->phase != PlayerDeathSequenceComponent::Phase::kBlackOut &&
			deathSequence->phase != PlayerDeathSequenceComponent::Phase::kFadeIn) {
			continue;
		}

		auto* transform = registry.GetComponent<No::TransformComponent>(entity);
		auto* playerVariables = registry.GetComponent<PlayerComponent>(entity);
		auto* playerInput = registry.GetComponent<PlayerInputComponent>(entity);
		auto* playerAction = registry.GetComponent<PlayerActionComponent>(entity);

		// 水平移動の可否は現在Stateに委譲する。
		if (!PlayerStates::Get(playerVariables->state).CanMoveHorizontally()) continue;

		auto* velocity = registry.GetComponent<No::VelocityComponent>(entity);
		auto* groundState = registry.GetComponent<No::GroundStateComponent>(entity);
		auto* particleEmitterSphere = registry.GetComponent<No::ParticleEmitterSphereComponent>(entity);
		auto* particleEmitter = registry.GetComponent<No::ParticleEmitterComponent>(entity);
		auto* transientState = registry.GetComponent<PlayerMoveTransientComponent>(entity);
		auto* animator = registry.GetComponent<No::AnimatorComponent>(entity);

		if (registry.Has<GoalDirectionLockTag>(entity) || registry.Has<DialogueLockTag>(entity) || registry.Has<PlayerControlLockTag>(entity)) {
			velocity->linear = No::Vector3::ZERO;
			transientState->slopeY = 0.f;
			transientState->platformAirVelocity = No::Vector3::ZERO;
			if (particleEmitterSphere) particleEmitterSphere->active = false;
			if (particleEmitter) particleEmitter->active = false;
			continue;
		}

		// 垂直速度は PlayerVerticalVelocitySystem が管理する。空中移動の慣性を
		// 保持するため、ここでは現在の水平速度だけを退避しておく。
		const No::Vector3 currentHorizontalVelocity = { velocity->linear.x, 0.f, velocity->linear.z };
		velocity->linear = No::Vector3::ZERO;
		auto& platformAirVelocity = transientState->platformAirVelocity;
		// 衝突などで速度が変わったら、補正後の速度をそのまま使う。
		if (groundState->isGrounded || currentHorizontalVelocity != transientState->lastAirHorizontalVelocity) {
			platformAirVelocity = No::Vector3::ZERO;
		}

		const auto backflipPhase = transientState->backflipPhase;
		const bool isBackflipping = backflipPhase != PlayerBackflipPhase::kNone;
		const bool aiming = playerAction->activeAction == PlayerActionType::kPistolAim;
		if (aiming) {
			const auto& inputDir = playerInput->moveAxis;
			auto direction = GetPlayerMovementCameraRotation(registry, inputDir).RotateVector(inputDir);
			direction.y = 0.f;
			if (direction.LengthSquared() > 1e-6f) SetPlayerWorldFacing(registry, *transform, direction);
			transientState->slopeY = 0.f;
		}
		if (aiming || transientState->crouching
			|| backflipPhase == PlayerBackflipPhase::kWindup
			|| backflipPhase == PlayerBackflipPhase::kLanding) {
			platformAirVelocity = No::Vector3::ZERO;
			if (particleEmitterSphere) particleEmitterSphere->active = false;
			if (particleEmitter) particleEmitter->active = false;
			continue;
		}

		if (playerAction->activeAction == PlayerActionType::kAirDash) {
			platformAirVelocity = No::Vector3::ZERO;
			if (deltaTime > 0.f) {
				// 最終フレームは残り時間ぶんだけ進み、フレーム時間による射程の超過を防ぐ。
				const float remainingTime = playerVariables->airDashDuration - playerAction->elapsedTime;
				const float stepTime = std::min(deltaTime, remainingTime);
				const auto& dashDirection = playerAction->airDashDirection;
				velocity->linear = dashDirection * (playerVariables->airDashSpeed * (stepTime / deltaTime));
				playerAction->elapsedTime += stepTime;

				// モデルの正面を、発動時に確定したダッシュ方向へ合わせる。
				SetPlayerWorldFacing(registry, *transform, dashDirection);
			}
			transientState->slopeY = 0.f;
			if (animator) animator->animationSpeedMagnification = 1.2f;
			if (particleEmitterSphere) particleEmitterSphere->active = true;
			if (particleEmitter) particleEmitter->active = true;
			continue;
		}

		const No::Vector3& inputDir = playerInput->moveAxis;
		// 倒した方向によらず同じ長さで判定し、キーボードの斜め入力は1に収める。
		const float inputForce = std::clamp(inputDir.Length(), 0.0f, 1.0f);
		const bool hasInput = (inputDir.x != 0.f || inputDir.z != 0.f);
		const bool isSpinAttacking = playerAction->activeAction == PlayerActionType::kSpinAttack;
		if (particleEmitterSphere) particleEmitterSphere->active = hasInput;
		if (particleEmitter) particleEmitter->active = hasInput;

		const No::Vector3& groundNormal = playerVariables->groundNormal;

		No::Vector3 worldDir = No::Vector3::ZERO;
		const No::Quaternion cameraRotate = GetPlayerMovementCameraRotation(registry, inputDir);
		if (hasInput) {
			worldDir = cameraRotate.RotateVector(inputDir);
			worldDir.y = 0.f;
		}

		const float len = worldDir.Length();
		No::Vector3 horizontalDir = (len > 1e-6f) ? worldDir * (1.f / len) : No::Vector3::ZERO;

		// 接地中なら、水平方向を地面平面へ投影して
		// 実際の斜面に沿った方向ベクトルにする
		No::Vector3 finalDir = horizontalDir;
		const bool followsGround = groundState->isGrounded && !transientState->justJumped;
		if (followsGround && horizontalDir.Length() > 1e-6f) {
			finalDir = ProjectOnGroundPlane(horizontalDir, groundNormal);
		}

		const bool isRunning = inputForce > playerVariables->dashStartInput;
		if (animator && !isSpinAttacking && !isBackflipping) {
			const bool isWalking = playerVariables->state == PlayerState::kWalk && !isRunning;
			animator->animationSpeedMagnification = isWalking ? 0.8f : 1.2f;
		}
		const float speed = isRunning ? playerVariables->moveSpeed : playerVariables->walkSpeed;
		// 加減速は水平成分だけで行い、上下成分は確定した水平速度から求める。
		const No::Vector3 targetVelocity{ finalDir.x * speed, 0.f, finalDir.z * speed };
		No::Vector3 finalVelocity = targetVelocity;

		// 空中では入力を目標速度として扱い、加速量を制限して現在の速度から
		// 徐々に近づける。接地中は accelerationTime で最高速までの時間を調整する。
		// 入力を離した場合も同じく徐々に減速する。
		const No::Vector3 steeringVelocity = currentHorizontalVelocity - platformAirVelocity;
		const No::Vector3 velocityDelta = targetVelocity - steeringVelocity;
		const float deltaLength = velocityDelta.Length();
		const float maxSpeedChange = groundState->isGrounded
			? (playerVariables->accelerationTime > 0.f
				? speed * deltaTime / playerVariables->accelerationTime
				: deltaLength)
			: playerVariables->airAcceleration * deltaTime;
		if (deltaLength > maxSpeedChange && deltaLength > 1e-6f) {
			finalVelocity = steeringVelocity + velocityDelta * (maxSpeedChange / deltaLength);
		}

		if (platformAirVelocity.LengthSquared() > 0.f) {
			// 足場由来の速度は入力の加減速とは別に減衰させる。
			platformAirVelocity *= std::exp2(-deltaTime / kPlatformInertiaHalfLife);
			if (platformAirVelocity.LengthSquared() < kMinPlatformAirSpeed * kMinPlatformAirSpeed) {
				platformAirVelocity = No::Vector3::ZERO;
			}
		}
		velocity->linear = finalVelocity + platformAirVelocity;
		transientState->lastAirHorizontalVelocity = velocity->linear;

		// 加速中・減速中・方向転換中も、実際の移動速度を地面の接平面に合わせる。
		transientState->slopeY = followsGround && groundNormal.y > 1e-6f
			? -(finalVelocity.x * groundNormal.x + finalVelocity.z * groundNormal.z) / groundNormal.y
			: 0.f;

		// 回転攻撃中の見た目の回転はHurricaneKickに任せる。
		if (!isSpinAttacking && !isBackflipping) FacePlayerTowardsMoveDirection(transform, finalVelocity, deltaTime);
	}
}

REGISTER_SYSTEM(::PlayerHorizontalMoveSystem, "PlayerHorizontalMoveSystem", "Gameplay")
