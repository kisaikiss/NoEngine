#include "stdafx.h"
#include "PlatformRideSystem.h"
#include "../../Component/Player/PlayerComponent.h"
#include "engine/Math/Collision/CollisionFanc.h"

namespace {

No::Vector3 GetAngularDisplacement(const No::Quaternion& sourceRotation) {
	// 同じ回転を表すクォータニオンのうち、回転角が小さい方を使う。
	const No::Quaternion rotation = sourceRotation.w < 0.f ? -sourceRotation : sourceRotation;
	const No::Vector3 axis{ rotation.x, rotation.y, rotation.z };
	const float sinHalfAngle = axis.Length();
	const float scale = sinHalfAngle > 1e-6f
		? 2.f * std::atan2(sinHalfAngle, rotation.w) / sinHalfAngle
		: 2.f;
	return axis * scale;
}

}

void PlatformRideSystem::Update(No::Registry& registry, float deltaTime) {
	for (auto e : registry.View<PlayerComponent, No::TransformComponent, No::GroundStateComponent>()) {
		auto* ground = registry.GetComponent<No::GroundStateComponent>(e);
		if (!ground->isGrounded) continue;

		auto* move = registry.GetComponent<PlayerMoveTransientComponent>(e);
		if (move) move->platformVelocity = No::Vector3::ZERO;
		const auto platform = ground->groundEntity;
		const auto* delta = registry.GetComponent<No::PlatformDeltaComponent>(platform);
		if (!delta) continue;

		auto* transform = registry.GetComponent<No::TransformComponent>(e);
		auto* player = registry.GetComponent<PlayerComponent>(e);
		const No::Vector3 playerPos = transform->GetWorldPosition(registry);
		const auto* platformTransform = registry.GetComponent<No::TransformComponent>(platform);
		const auto* obb = registry.GetComponent<No::OBBCollider>(platform);
		const auto* aabb = registry.GetComponent<No::AABBCollider>(platform);
		const auto* capsule = registry.GetComponent<No::CapsuleCollider>(e);
		// カプセルは直立したままなので、OBBの回転には足元の球の中心を追従させる。
		const No::Vector3 anchorOffset = obb && capsule
			? (capsule->localP0.y <= capsule->localP1.y ? capsule->localP0 : capsule->localP1)
			: No::Vector3::ZERO;
		const No::Vector3 anchor = playerPos + anchorOffset;

		No::Quaternion previousRotation = delta->previousRotation;
		No::Quaternion currentRotation = delta->currentRotation;
		if (aabb && !obb) {
			// AABBの衝突形状は回転しない。
			previousRotation = currentRotation = No::Quaternion::IDENTITY;
		}
		previousRotation.Normalize();
		currentRotation.Normalize();
		No::Quaternion inversePrevious = previousRotation;
		inversePrevious.Inverse();
		const No::Quaternion deltaRotation = currentRotation * inversePrevious;

		const bool landedDuringMove = ground->movementGroundEntity == platform;
		bool onCurrentPose = landedDuringMove;
		if (landedDuringMove && obb && capsule && platformTransform) {
			// 移動で着地したあとにOBBが回転する場合もあるので、現在の姿勢で接触を確かめる。
			const auto contact = No::TestCapsuleOBB(transform, capsule, platformTransform, obb,
				registry, No::kCapsuleBoxContactTolerance);
			onCurrentPose = contact.hit && contact.normal.y >= player->minGroundNormalY;
			if (onCurrentPose) player->groundNormal = contact.normal;
		}

		No::Vector3 groundAdjustment = No::Vector3::ZERO;
		if (!onCurrentPose && capsule && (obb || aabb)) {
			// 歩行後の位置を、追従を適用する前の足場姿勢で調べる。
			const auto worldCapsule = NoEngine::GetWorldCapsule(transform, capsule, registry);
			NoEngine::OBBWorld previousBox;
			if (obb) {
				previousBox = { delta->previousTranslate, previousRotation, obb->extents * 0.5f };
			} else {
				previousBox = { delta->previousTranslate + (aabb->min + aabb->max) * 0.5f,
					No::Quaternion::IDENTITY, (aabb->max - aabb->min) * 0.5f };
			}
			const No::Vector3 probe{ 0.f, -0.002f, 0.f };
			const auto support = No::SweepCapsuleBox(worldCapsule, probe, previousBox);
			const auto currentNormal = deltaRotation.RotateVector(support.normal);
			if (!support.hit || support.normal.y < player->minGroundNormalY || currentNormal.y < player->minGroundNormalY) {
				ground->isGrounded = false;
				ground->groundEntity = No::INVALID_ENTITY;
				ground->groundHeight = 0.f;
				player->groundNormal = No::Vector3::UP;
				if (landedDuringMove && !support.hit) continue;
			} else {
				player->groundNormal = currentNormal;
				if (obb) groundAdjustment = probe * support.fraction;
			}
		}

		const No::Vector3 offset = onCurrentPose
			? anchor - delta->currentTranslate
			: deltaRotation.RotateVector(anchor + groundAdjustment - delta->previousTranslate);
		if (move && deltaTime > 0.f) {
			const auto tangential = GetAngularDisplacement(deltaRotation).Cross(offset);
			move->platformVelocity = (delta->frameDelta + tangential) / deltaTime;
		}
		if (onCurrentPose) continue;

		const auto newPosition = delta->currentTranslate + offset - anchorOffset;
		transform->SetWorldPosition(registry, newPosition);
		if (!ground->isGrounded) continue;
		ground->groundHeight = newPosition.y;

		// 足場のY回転量だけプレイヤーの向きも回す。
		const No::Vector3 f = deltaRotation.RotateVector(No::Vector3::FORWARD);
		if (std::fabsf(f.x) + std::fabsf(f.z) > 1e-6f) {
			No::Quaternion yaw;
			yaw.FromAxisAngle(No::Vector3::UP, std::atan2f(f.x, f.z));
			transform->rotation = yaw * transform->rotation;
		}
	}
}

REGISTER_SYSTEM(::PlatformRideSystem, "PlatformRideSystem", "Gameplay")
