#include "stdafx.h"
#include "application/ClockworksDisease/GameSoundEffects.h"
#include "application/ClockworksDisease/Component/Player/PlayerComponent.h"
#include "application/ClockworksDisease/Component/Player/PlayerMoveTags.h"
#include "application/ClockworksDisease/System/Game/CollisionEvents.h"
#include "application/ClockworksDisease/System/Game/CollisionLayer.h"
#include "engine/Functions/ECS/Gameplay/GameplayCatalog.h"

struct PistolTargetTag {};

REFLECT_STRUCT_BEGIN(PistolTargetTag, "ApplicationTag")
REFLECT_STRUCT_END(PistolTargetTag)

namespace {
constexpr float kShotRange = 30.0f;
constexpr float kProjectileSpeed = 25.0f;
constexpr float kProjectileRadius = 0.06f;
const No::Vector3 kMuzzleOffset{0.0f, 0.1f, 0.18f};

struct PistolModelComponent {
	No::Entity player;
};

struct PistolProjectileComponent {
	No::Entity player;
	No::Vector3 direction;
	float remainingDistance = kShotRange;
};

No::Entity FindOrCreatePistol(No::Registry& registry, No::Entity player) {
	for (auto model : registry.View<PistolModelComponent, No::MeshComponent, No::TransformComponent>()) {
		if (registry.GetComponent<PistolModelComponent>(model)->player == player) return model;
	}

	const auto model = registry.GenerateEntity();
	registry.AddComponent<PistolModelComponent>(model)->player = player;
	registry.AddComponent<No::TransformComponent>(model)->parent = player;
	registry.AddComponent<No::MaterialComponent>(model);
	auto* mesh = registry.AddComponent<No::MeshComponent>(model);
	mesh->meshName = "Pistol";
	mesh->isVisible = false;
	return model;
}

std::optional<No::Matrix4x4> GetPistolLocalPose(No::Registry& registry, No::Entity player) {
	const auto* animator = registry.GetComponent<No::AnimatorComponent>(player);
	const auto* mesh = registry.GetComponent<No::MeshComponent>(player);
	if (!animator || !mesh || !mesh->isVisible || animator->runtime.meshHandle != mesh->handle
		|| animator->runtime.skeletonHandle != animator->skeletonHandle) return std::nullopt;

	const auto& skeleton = animator->runtime.skeleton;
	const auto hand = skeleton.jointMap.find("mixamorig:RightHand");
	if (hand == skeleton.jointMap.end()) return std::nullopt;

	// PistolIdleの右手に合わせてグリップの位置と銃身の向きを補正する。
	static const auto grip = [] {
		No::Quaternion rotation;
		rotation.LookRotation({-0.239f, 0.971f, -0.013f}, {-0.901f, -0.227f, -0.371f});
		No::Matrix4x4 matrix;
		matrix.MakeAffine(No::Vector3::UNIT_SCALE, rotation, {0.014f, 0.053f, 0.031f});
		return matrix;
	}();
	return grip * skeleton.joints[hand->second].skeletonSpaceMatrix * animator->local.MakeAffineMatrix4x4(registry);
}

std::optional<float> FindObstruction(No::Registry& registry, const No::Vector3& origin,
	const No::Vector3& direction, float maxDistance, bool traceTargetsSeparately = false) {
	const auto terrain = No::SweepCapsuleTerrain(registry, {origin, origin, kProjectileRadius}, direction * maxDistance);
	std::optional<float> distance;
	if (terrain.hit) distance = terrain.fraction * maxDistance;
	const No::Vector3 radius{kProjectileRadius, kProjectileRadius, kProjectileRadius};
	for (auto entity : registry.View<CollisionLayerComponent, No::TransformComponent>()) {
		const auto* layer = registry.GetComponent<CollisionLayerComponent>(entity);
		if (!(layer->layer & CollisionLayerComponent::Terrain)) continue;
		if (traceTargetsSeparately && registry.Has<PistolTargetTag>(entity)) continue;
		const auto* body = registry.GetComponent<No::CollisionBody>(entity);
		if (body && body->type == NoEngine::Component::BodyType::Through) continue;
		const auto* transform = registry.GetComponent<No::TransformComponent>(entity);
		if (const auto* aabb = registry.GetComponent<No::AABBCollider>(entity)) {
			const auto box = NoEngine::GetWorldAABB(transform, aabb, registry);
			const auto hit = No::IntersectRayBox(origin, direction, distance.value_or(maxDistance),
				(box.min + box.max) * 0.5f, (box.max - box.min) * 0.5f + radius);
			if (hit.hit) distance = hit.distance;
		}
		if (const auto* obb = registry.GetComponent<No::OBBCollider>(entity)) {
			const auto box = NoEngine::GetWorldOBB(transform, obb, registry);
			const auto hit = No::IntersectRayBox(origin, direction, distance.value_or(maxDistance),
				box.center, box.halfExtents + radius, box.rotation);
			if (hit.hit) distance = hit.distance;
		}
	}
	return distance;
}

enum class ProjectileHitKind { Obstruction, Enemy, Target };

struct ProjectileContact {
	float distance;
	ProjectileHitKind kind = ProjectileHitKind::Obstruction;
	No::Entity entity = No::INVALID_ENTITY;
};

std::optional<ProjectileContact> TraceProjectile(No::Registry& registry, const No::Vector3& origin,
	const No::Vector3& direction, float distance) {
	std::optional<ProjectileContact> closest;
	if (const auto wall = FindObstruction(registry, origin, direction, distance, true)) {
		closest = ProjectileContact{*wall};
	}
	for (auto enemy : registry.View<CollisionLayerComponent, No::TransformComponent, No::CapsuleCollider>()) {
		const auto* layer = registry.GetComponent<CollisionLayerComponent>(enemy);
		if (!(layer->layer & CollisionLayerComponent::Enemy)) continue;
		const auto capsule = NoEngine::GetWorldCapsule(registry.GetComponent<No::TransformComponent>(enemy),
			registry.GetComponent<No::CapsuleCollider>(enemy), registry);
		const auto intersects = [&](float length) {
			return NoEngine::Math::TestCapsuleCapsule(
				{origin, origin + direction * length, kProjectileRadius}, capsule).hit;
		};
		float upper = closest ? closest->distance : distance;
		if (!intersects(upper)) continue;

		// このフレームの移動区間を調べ、細い敵もすり抜けないようにする。
		float lower = 0.0f;
		if (intersects(0.0f)) upper = 0.0f;
		for (int i = 0; i < 15 && upper > lower; ++i) {
			const float middle = (lower + upper) * 0.5f;
			if (intersects(middle)) upper = middle;
			else lower = middle;
		}
		if (!closest || upper < closest->distance) closest = ProjectileContact{upper, ProjectileHitKind::Enemy, enemy};
	}
	for (auto target : registry.View<PistolTargetTag, No::TransformComponent>()) {
		const auto* transform = registry.GetComponent<No::TransformComponent>(target);
		const auto checkBox = [&](const NoEngine::OBBWorld& box) {
			const float limit = closest ? closest->distance : distance;
			const auto hit = NoEngine::Math::SweepCapsuleBox({origin, origin, kProjectileRadius}, direction * limit, box);
			if (!hit.hit) return;
			const float hitDistance = hit.fraction * limit;
			if (!closest || hitDistance < closest->distance) {
				closest = ProjectileContact{hitDistance, ProjectileHitKind::Target, target};
			}
		};
		if (const auto* aabb = registry.GetComponent<No::AABBCollider>(target)) {
			const auto box = NoEngine::GetWorldAABB(transform, aabb, registry);
			checkBox({(box.min + box.max) * 0.5f, No::Quaternion::IDENTITY, (box.max - box.min) * 0.5f});
		}
		if (const auto* obb = registry.GetComponent<No::OBBCollider>(target)) {
			checkBox(NoEngine::GetWorldOBB(transform, obb, registry));
		}
	}
	return closest;
}

void SpawnProjectile(No::Registry& registry, No::Entity player, const No::Vector3& muzzle,
	const No::Vector3& direction, const No::Vector3& playerPosition) {
	// 銃口が壁にめり込んでいても、壁の向こうから弾を出さない。
	const float muzzleDistance = (muzzle - playerPosition).Dot(direction);
	if (muzzleDistance > 0.0f
		&& FindObstruction(registry, muzzle - direction * muzzleDistance, direction, muzzleDistance)) return;

	const auto bullet = registry.GenerateEntity();
	*registry.AddComponent<PistolProjectileComponent>(bullet) = {player, direction};
	auto* transform = registry.AddComponent<No::TransformComponent>(bullet);
	transform->translate = muzzle;
	transform->rotation.LookRotation(direction, No::Vector3::UP);
	transform->scale = {0.24f, 0.24f, 0.52f};
	registry.AddComponent<No::MeshComponent>(bullet)->meshName = "resources/engine/Model/ball.obj";
	auto* material = registry.AddComponent<No::MaterialComponent>(bullet);
	material->color = No::Color(1.0f, 0.8f, 0.35f, 1.0f);
	material->unlit = true;
	material->castShadow = false;
	material->receiveShadow = false;
}

void UpdateProjectiles(No::Registry& registry, float deltaTime) {
	for (auto entity : registry.View<PistolProjectileComponent, No::TransformComponent, No::MeshComponent>()) {
		auto* projectile = registry.GetComponent<PistolProjectileComponent>(entity);
		if (projectile->remainingDistance <= 0.0f) continue;
		auto* transform = registry.GetComponent<No::TransformComponent>(entity);
		const float step = std::min(kProjectileSpeed * deltaTime, projectile->remainingDistance);
		const auto hit = TraceProjectile(registry, transform->translate, projectile->direction, step);
		if (hit && hit->kind == ProjectileHitKind::Enemy) {
			registry.EmitEvent(PistolProjectileHitEvent{projectile->player, hit->entity, projectile->direction});
		} else if (hit && hit->kind == ProjectileHitKind::Target) {
			NoEngine::Gameplay::EmitGameplayEvent(registry, hit->entity, PlayerGameplayId::PistolHit, projectile->player);
		}
		transform->translate += projectile->direction * (hit ? hit->distance : step);
		projectile->remainingDistance -= step;
		if (hit || projectile->remainingDistance <= 0.0f) {
			projectile->remainingDistance = 0.0f;
			registry.GetComponent<No::MeshComponent>(entity)->isVisible = false;
			registry.DestroyEntity(entity);
		}
	}
}

class PlayerPistolSystem : public No::ISystem {
public:
	void Update(No::Registry& registry, float deltaTime) override {
		if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) return;
		UpdateProjectiles(registry, deltaTime);
		for (auto model : registry.View<PistolModelComponent, No::MeshComponent>()) {
			const auto player = registry.GetComponent<PistolModelComponent>(model)->player;
			auto* mesh = registry.GetComponent<No::MeshComponent>(model);
			mesh->isVisible = false;
			if (!registry.Has<PlayerComponent>(player) || !registry.Has<PistolTag>(player)) {
				registry.DestroyEntity(model);
			}
		}

		for (auto player : registry.View<PlayerActionComponent, PlayerComponent>()) {
			const auto* action = registry.GetComponent<PlayerActionComponent>(player);
			if (!registry.Has<PistolTag>(player)) continue;
			auto* control = registry.GetComponent<PlayerPistolControlComponent>(player);
			const bool fire = control && std::exchange(control->fireRequested, false);
			const bool aiming = action->activeAction == PlayerActionType::kPistolAim;
			auto pose = aiming && action->elapsedTime > 0.0f ? GetPistolLocalPose(registry, player) : std::nullopt;
			const auto model = FindOrCreatePistol(registry, player);
			if (pose) {
				auto* pistol = registry.GetComponent<No::TransformComponent>(model);
				const auto right = pose->TransformNormal({1.0f, 0.0f, 0.0f});
				const auto up = pose->TransformNormal(No::Vector3::UP);
				const auto forward = pose->TransformNormal(No::Vector3::FORWARD);
				pistol->translate = pose->GetTranslate();
				pistol->rotation.LookRotation(forward, up);
				pistol->scale = {right.Length(), up.Length(), forward.Length()};
				registry.GetComponent<No::MeshComponent>(model)->isVisible = true;
			}
			if (!aiming || !fire) continue;
			const auto* transform = registry.GetComponent<No::TransformComponent>(player);
			if (!transform) continue;
			auto playerWorld = transform->MakeAffineMatrix4x4(registry);
			const auto direction = transform->GetWorldRotation(registry).RotateVector(No::Vector3::FORWARD).Normalize();
			// 構えと発砲が同じフレームなら、PistolIdleの開始ポーズに合わせた銃口位置を使う。
			const auto localMuzzle = pose ? pose->Transform(kMuzzleOffset) : No::Vector3{0.056f, 1.04f, 0.52f};
			const auto muzzle = playerWorld.Transform(localMuzzle);
			GameSoundEffects::Play(GameSoundEffects::Effect::kShoot);
			PlayMuzzleFlash(registry, muzzle);
			SpawnProjectile(registry, player, muzzle, direction, playerWorld.GetTranslate());
		}
	}

private:
	void PlayMuzzleFlash(No::Registry& registry, const No::Vector3& position) {
		if (!flashTexture_.IsValid()) {
			flashTexture_ = NoEngine::TextureManager::LoadCovertTexture("resources/game/ClockworksDisease/Texture/Effect/getEffect.png");
		}
		if (!flashTexture_.IsValid()) return;
		No::EffectPreset preset;
		preset.count = 1;
		preset.spawnShape = No::EffectSpawnShape::kPoint;
		preset.minScale = preset.maxScale = {0.24f, 0.24f, 0.24f};
		preset.minSpeed = preset.maxSpeed = No::Vector3::ZERO;
		preset.minLifeTime = preset.maxLifeTime = 0.07f;
		preset.color = No::Color(1.0f, 0.8f, 0.35f, 1.0f);
		preset.texture = flashTexture_;
		registry.PlayEffect(preset, position);
	}

	NoEngine::TextureRef flashTexture_;
};
}

REGISTER_SYSTEM(PlayerPistolSystem, "PlayerPistolSystem", "Gameplay")
