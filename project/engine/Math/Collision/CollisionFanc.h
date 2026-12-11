#pragma once
#include "ColliderComponent.h"
#include "MeshColliderLoader.h"
#include "../Types/Transform.h"
#include "../Types/Transform2D.h"
#include "CollisionHelper.h"

namespace NoEngine {
namespace Math {

struct CapsuleCapsuleCollision {
	bool hit = false;
	Vector3 normal = Vector3::ZERO; // bからaへの方向
	float penetration = 0.0f;
};

struct CapsuleAABBCollision {
	bool hit = false;
	Vector3 closestOnCapsule;
	Vector3 closestOnBox;
	Vector3 normal;	// box -> capsule
	float penetration = 0.0f;
};

struct CapsuleOBBCollision {
	bool hit = false;
	Vector3 closestOnCapsule;
	Vector3 closestOnBox;
	Vector3 normal;	// box -> capsule
	float penetration = 0.0f;
};

struct CapsuleSphereCollision {
	bool hit = false;
	Vector3 closestOnCapsule;
	Vector3 closestOnSphere;
	Vector3 normal;	// sphere -> capsule
	float penetration = 0.0f;
};

struct CapsuleTriangleCollision {
	bool hit = false;
	Vector3 closestOnCapsule;
	Vector3 closestOnTriangle;
	Vector3 normal;	// triangle -> capsule
	float penetration = 0.0f;
	float distance = 0.0f;
};

struct CapsuleSweepHit {
	bool hit = false;
	float fraction = 1.0f;
	Vector3 normal = Vector3::ZERO;
	ECS::Entity entity = ECS::INVALID_ENTITY;
};

struct CapsuleMoveResult {
	Vector3 displacement = Vector3::ZERO;
	CapsuleSweepHit support;
};

inline constexpr float kCapsuleBoxContactTolerance = 0.001f;

// 並進のみの、両面連続衝突判定（球体の場合、p0 == p1 となる）。
CapsuleSweepHit SweepCapsuleTriangle(const CapsuleWorld& capsule, const Vector3& displacement,
	const TriangleCollider& triangle);
CapsuleSweepHit SweepCapsuleTerrain(ECS::Registry& registry, const CapsuleWorld& capsule,
	const Vector3& displacement);
CapsuleSweepHit SweepCapsuleBox(const CapsuleWorld& capsule, const Vector3& displacement,
	const OBBWorld& box);
// 初期の重なりを解消し、続いてスイープおよびスライドを行う。許容されるワールド空間での変位を返す。
// 追従距離が正なら、移動後に歩行可能な地面へ下向きに追従する。空中移動では0を指定する。
Vector3 MoveCapsuleTerrain(ECS::Registry& registry, const CapsuleWorld& capsule,
	const Vector3& displacement, Vector3* velocity = nullptr,
	float groundSnapDistance = 0.f, float minGroundNormalY = 0.75f);
// 動的カプセルの移動経路を、地形メッシュと固定・移動足場の箱に対して判定する。
CapsuleMoveResult MoveCapsule(ECS::Registry& registry, ECS::Entity mover, const CapsuleWorld& capsule,
	const Vector3& displacement, Vector3* velocity = nullptr,
	float groundSnapDistance = 0.f, float minGroundNormalY = 0.75f);

struct SpherePushResult {
	bool hit = false;
	Vector3 normal;      // triangle -> sphere
	float penetration = 0.0f;
};

struct RayTriangleHit {
	bool hit = false;
	float distance = 0.0f;
	Vector3 position = Vector3::ZERO;
	Vector3 normal = Vector3::UP;
};

struct Collision2D {
	bool hit = false;
	Vector2 closestOnA;
	Vector2 closestOnB;
	Vector2 normal;	// B -> A
	float penetration = 0.0f;
};


SpherePushResult TestSphereTriangle(const Vector3& center, float radius, const TriangleCollider& triangle);

/// <summary>有限長レイと三角形の交差を両面判定する。</summary>
RayTriangleHit IntersectRayTriangle(const Vector3& origin, const Vector3& direction,
	float maxDistance, const TriangleCollider& triangle);

/// <summary>中心と半サイズで表したAABB/OBBに対する有限長レイ判定。</summary>
RayTriangleHit IntersectRayBox(const Vector3& origin, const Vector3& direction,
	float maxDistance, const Vector3& center, const Vector3& halfExtents,
	const Quaternion& rotation = Quaternion::IDENTITY);

Math::Vector3 ClosestPointOnTriangle(const Math::Vector3& p, const Math::Vector3& a, const Math::Vector3& b, const Math::Vector3& c);
CapsuleAABBCollision TestCapsuleAABB(const Transform* capsuleTransform, const Math::CapsuleCollider* capsule,
	const Transform* aabbTransform, const Math::AABBCollider* aabb, ECS::Registry& registry,
	float contactTolerance = 0.0f);
CapsuleOBBCollision TestCapsuleOBB(const Transform* capsuleTransform, const Math::CapsuleCollider* capsule,
	const Transform* obbTransform, const Math::OBBCollider* obb, ECS::Registry& registry,
	float contactTolerance = 0.0f);

// カメラのレイキャストや弾丸判定など、CapsuleColliderコンポーネントを持たない用途向け。
CapsuleTriangleCollision TestSegmentTriangle(
	const Vector3& segA, const Vector3& segB, float radius,const TriangleCollider& triangle);

// CapsuleColliderコンポーネントを持つ用途向け
CapsuleTriangleCollision TestCapsuleTriangle(
	const Transform* capsuleTransform, const Math::CapsuleCollider* capsule, const Math::TriangleCollider& triangle, ECS::Registry& registry);

CapsuleSphereCollision TestCapsuleSphere(const Transform* capsuleTransform, const Math::CapsuleCollider* capsule, const Transform* sphereTransform, const Math::SphereCollider* sphere, ECS::Registry& registry);

// カプセルの中心軸間の最短距離で、表面の接触も含めて判定する。
CapsuleCapsuleCollision TestCapsuleCapsule(const CapsuleWorld& capsuleA, const CapsuleWorld& capsuleB);

Collision2D TestAABB2D(const Transform2D* transformA, const Math::AABBCollider2D* aabbA, const Transform2D* transformB, const Math::AABBCollider2D* aabbB);
Collision2D TestAABB2DHorizontal(const Transform2D* transformA, const Math::AABBCollider2D* aabbA, const Transform2D* transformB, const Math::AABBCollider2D* aabbB);
Collision2D TestAABB2DVertical(const Transform2D* transformA, const Math::AABBCollider2D* aabbA, const Transform2D* transformB, const Math::AABBCollider2D* aabbB);
bool IsCollision(const Vector2& positon, const AABBCollider2D* box, const Transform2D* transformA);
}

}
