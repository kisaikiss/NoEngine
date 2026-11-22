#include "CollisionFanc.h"
#include "../MathUtility.h"
#include "../Types/Calculations/Vector3Calculations.h"

namespace NoEngine {
namespace Math {
using namespace MathCalculations;

CapsuleCapsuleCollision TestCapsuleCapsule(const CapsuleWorld& capsuleA, const CapsuleWorld& capsuleB) {
	CapsuleCapsuleCollision result;
	if (!std::isfinite(capsuleA.radius) || !std::isfinite(capsuleB.radius)
		|| capsuleA.radius < 0.0f || capsuleB.radius < 0.0f) return result;
	const Vector3 axisA = capsuleA.p1 - capsuleA.p0;
	const Vector3 axisB = capsuleB.p1 - capsuleB.p0;
	const Vector3 offset = capsuleA.p0 - capsuleB.p0;
	const float lengthA = axisA.LengthSquared();
	const float lengthB = axisB.LengthSquared();
	const float projectionA = axisA.Dot(offset);
	const float projectionB = axisB.Dot(offset);
	constexpr float epsilon = 1e-8f;
	float parameterA = 0.0f;
	float parameterB = 0.0f;

	if (lengthA <= epsilon && lengthB <= epsilon) {
		// 両方の中心軸が点に縮退した場合は、球同士として扱う。
	} else if (lengthA <= epsilon) {
		parameterB = std::clamp(projectionB / lengthB, 0.0f, 1.0f);
	} else if (lengthB <= epsilon) {
		parameterA = std::clamp(-projectionA / lengthA, 0.0f, 1.0f);
	} else {
		const float axesDot = axisA.Dot(axisB);
		const float denominator = lengthA * lengthB - axesDot * axesDot;
		if (denominator > epsilon * lengthA * lengthB) {
			parameterA = std::clamp((axesDot * projectionB - projectionA * lengthB) / denominator, 0.0f, 1.0f);
		}
		parameterB = (axesDot * parameterA + projectionB) / lengthB;
		if (parameterB < 0.0f) {
			parameterB = 0.0f;
			parameterA = std::clamp(-projectionA / lengthA, 0.0f, 1.0f);
		} else if (parameterB > 1.0f) {
			parameterB = 1.0f;
			parameterA = std::clamp((axesDot - projectionA) / lengthA, 0.0f, 1.0f);
		}
	}
	const Vector3 separation = offset + axisA * parameterA - axisB * parameterB;
	const float radii = capsuleA.radius + capsuleB.radius;
	const float distanceSquared = separation.LengthSquared();
	if (!std::isfinite(distanceSquared) || !std::isfinite(radii)
		|| distanceSquared > radii * radii) return result;
	const float distance = std::sqrt(distanceSquared);
	result.hit = true;
	result.penetration = std::max(radii - distance, 0.0f);
	if (distanceSquared > epsilon) {
		result.normal = separation / distance;
	} else {
		// 中心軸が重なる場合も、有限で長さ1の補正方向を返す。
		const auto centerOffset = (capsuleA.p0 + capsuleA.p1 - capsuleB.p0 - capsuleB.p1) * 0.5f;
		const float centerDistance = centerOffset.Length();
		result.normal = std::isfinite(centerDistance) && centerDistance > 1e-4f
			? centerOffset / centerDistance : Vector3{1.0f, 0.0f, 0.0f};
	}
	return result;
}

SpherePushResult TestSphereTriangle(const Vector3& center, float radius, const TriangleCollider& triangle) {
	SpherePushResult result;
	Vector3 closest = ClosestPointOnTriangle(center, triangle.v[0], triangle.v[1], triangle.v[2]);
	Vector3 diff = center - closest;
	float dist = diff.Length();
	if (dist < radius) {
		result.hit = true;
		result.penetration = radius - dist;
		result.normal = (dist > 1e-6f) ? diff / dist : triangle.normal;
	}
	return result;
}

RayTriangleHit IntersectRayTriangle(const Vector3& origin, const Vector3& direction,
	float maxDistance, const TriangleCollider& triangle) {
	RayTriangleHit result;
	if (maxDistance < 0.0f || direction.LengthSquared() < 1e-12f) return result;

	// Moller–Trambore交差判定。三角形のどちらの面も許容する。
	constexpr float epsilon = 1e-6f;
	const Vector3 edge1 = triangle.v[1] - triangle.v[0];
	const Vector3 edge2 = triangle.v[2] - triangle.v[0];
	const Vector3 p = direction.Cross(edge2);
	const float determinant = edge1.Dot(p);
	if (std::abs(determinant) < epsilon) return result;

	const float inverseDeterminant = 1.0f / determinant;
	const Vector3 fromVertex = origin - triangle.v[0];
	const float u = fromVertex.Dot(p) * inverseDeterminant;
	if (u < 0.0f || u > 1.0f) return result;

	const Vector3 q = fromVertex.Cross(edge1);
	const float v = direction.Dot(q) * inverseDeterminant;
	if (v < 0.0f || u + v > 1.0f) return result;

	const float distance = edge2.Dot(q) * inverseDeterminant;
	if (distance < 0.0f || distance > maxDistance) return result;

	result.hit = true;
	result.distance = distance;
	result.position = origin + direction * distance;
	result.normal = triangle.normal;
	if (result.normal.LengthSquared() < epsilon) {
		result.normal = edge1.Cross(edge2).Normalize();
	} else {
		result.normal = result.normal.Normalize();
	}
	if (result.normal.Dot(direction) > 0.0f) result.normal = -result.normal;
	return result;
}

RayTriangleHit IntersectRayBox(const Vector3& origin, const Vector3& direction,
	float maxDistance, const Vector3& center, const Vector3& halfExtents,
	const Quaternion& rotation) {
	RayTriangleHit result;
	if (maxDistance < 0.0f || direction.LengthSquared() < 1e-12f) return result;

	Quaternion inverseRotation = rotation;
	inverseRotation.Inverse();
	const Vector3 localOrigin = inverseRotation.RotateVector(origin - center);
	const Vector3 localDirection = inverseRotation.RotateVector(direction);
	float enterDistance = 0.0f;
	float exitDistance = maxDistance;
	Vector3 enterNormal = Vector3::ZERO;
	const float origins[3] = { localOrigin.x, localOrigin.y, localOrigin.z };
	const float directions[3] = { localDirection.x, localDirection.y, localDirection.z };
	const float extents[3] = { std::abs(halfExtents.x), std::abs(halfExtents.y), std::abs(halfExtents.z) };
	for (int axis = 0; axis < 3; ++axis) {
		if (std::abs(directions[axis]) < 1e-7f) {
			if (origins[axis] < -extents[axis] || origins[axis] > extents[axis]) return result;
			continue;
		}

		float nearDistance = (-extents[axis] - origins[axis]) / directions[axis];
		float farDistance = (extents[axis] - origins[axis]) / directions[axis];
		float nearSign = -1.0f;
		if (nearDistance > farDistance) {
			std::swap(nearDistance, farDistance);
			nearSign = 1.0f;
		}
		if (nearDistance > enterDistance) {
			enterDistance = nearDistance;
			enterNormal = Vector3::ZERO;
			if (axis == 0) enterNormal.x = nearSign;
			if (axis == 1) enterNormal.y = nearSign;
			if (axis == 2) enterNormal.z = nearSign;
		}
		exitDistance = std::min(exitDistance, farDistance);
		if (enterDistance > exitDistance) return result;
	}

	// レイ開始点がボックス内部にある場合、下面を地面として誤検出しない。
	if (enterDistance <= 1e-6f || enterDistance > maxDistance || enterNormal.LengthSquared() == 0.0f) return result;
	result.hit = true;
	result.distance = enterDistance;
	result.position = origin + direction * enterDistance;
	result.normal = rotation.RotateVector(enterNormal).Normalize();
	if (result.normal.Dot(direction) > 0.0f) result.normal = -result.normal;
	return result;
}

namespace {
constexpr float kBoxSweepSkin = 0.0001f;
constexpr std::array kBoxAxes{ &Vector3::x, &Vector3::y, &Vector3::z };

bool OverlapsBoxBounds(const CapsuleWorld& capsule, const Vector3& displacement,
	const AABBWorld& box, float padding) {
	if (!std::isfinite(capsule.radius) || capsule.radius < 0.0f) return false;
	for (auto axis : kBoxAxes) {
		const float low = std::min(capsule.p0.*axis, capsule.p1.*axis);
		const float high = std::max(capsule.p0.*axis, capsule.p1.*axis);
		if (box.min.*axis > box.max.*axis ||
			low + std::min(0.0f, displacement.*axis) - padding > box.max.*axis ||
			high + std::max(0.0f, displacement.*axis) + padding < box.min.*axis) return false;
	}
	return true;
}

float ClosestSegmentBoxFraction(const Vector3& start, const Vector3& delta, const AABBWorld& box) {
	// 箱の面を横切る点で線分を区切る。区間内では箱までの距離の二乗が二次式になる。
	std::array<float, 8> divisions{ 0.0f, 1.0f };
	size_t count = 2;
	for (auto axis : kBoxAxes) {
		if (delta.*axis == 0.0f) continue;
		for (float face : { box.min.*axis, box.max.*axis }) {
			const float fraction = (face - start.*axis) / (delta.*axis);
			if (fraction > 0.0f && fraction < 1.0f) divisions[count++] = fraction;
		}
	}
	std::sort(divisions.begin(), divisions.begin() + count);
	for (size_t i = 1; i < count; ++i) {
		const float begin = divisions[i - 1];
		const float end = divisions[i];
		if (begin == end) continue;
		const Vector3 midpoint = start + delta * ((begin + end) * 0.5f);
		const Vector3 closest = Clamp(midpoint, box.min, box.max);
		float slope = 0.0f;
		float offset = 0.0f;
		for (auto axis : kBoxAxes) {
			if (midpoint.*axis == closest.*axis) continue;
			slope += (delta.*axis) * (delta.*axis);
			offset += (start.*axis - closest.*axis) * (delta.*axis);
		}
		if (slope == 0.0f) return begin;
		const float minimum = -offset / slope;
		if (minimum <= end) return std::max(begin, minimum);
	}
	return 1.0f;
}

CapsuleAABBCollision EvaluateCapsuleBox(const CapsuleWorld& capsule, const AABBWorld& box, float& distance) {
	const Vector3 segment = capsule.p1 - capsule.p0;
	CapsuleAABBCollision result;
	result.closestOnCapsule = capsule.p0 + segment * ClosestSegmentBoxFraction(capsule.p0, segment, box);
	result.closestOnBox = Clamp(result.closestOnCapsule, box.min, box.max);
	const Vector3 separation = result.closestOnCapsule - result.closestOnBox;
	distance = separation.Length();
	if (distance > 0.0f) {
		result.normal = separation / distance;
		result.penetration = std::max(0.0f, capsule.radius - distance);
		return result;
	}

	// 中心軸が箱に入った場合は、カプセル全体が面の外に出る最短の面方向を選ぶ。
	float depth = FLT_MAX;
	for (auto axis : kBoxAxes) {
		const Vector3& low = segment.*axis >= 0.0f ? capsule.p0 : capsule.p1;
		const Vector3& high = segment.*axis >= 0.0f ? capsule.p1 : capsule.p0;
		const float positiveDepth = box.max.*axis - low.*axis;
		const float negativeDepth = high.*axis - box.min.*axis;
		const bool positive = positiveDepth < negativeDepth;
		const float faceDepth = positive ? positiveDepth : negativeDepth;
		if (faceDepth >= depth) continue;
		depth = faceDepth;
		result.normal = Vector3::ZERO;
		result.normal.*axis = positive ? 1.0f : -1.0f;
		result.closestOnCapsule = positive ? low : high;
		result.closestOnBox = Clamp(result.closestOnCapsule, box.min, box.max);
		result.closestOnBox.*axis = positive ? box.max.*axis : box.min.*axis;
	}
	result.penetration = capsule.radius + depth;
	return result;
}

CapsuleAABBCollision TestCapsuleBoxOverlap(const CapsuleWorld& capsule, const AABBWorld& box, float tolerance) {
	const float reach = capsule.radius + tolerance;
	if (!OverlapsBoxBounds(capsule, Vector3::ZERO, box, reach)) return {};
	float distance;
	auto result = EvaluateCapsuleBox(capsule, box, distance);
	result.hit = distance <= reach;
	return result;
}
}

CapsuleAABBCollision TestCapsuleAABB(const Transform* capsuleTransform, const Math::CapsuleCollider* capsule,
	const Transform* aabbTransform, const Math::AABBCollider* aabb, ECS::Registry& registry, float contactTolerance) {
	return TestCapsuleBoxOverlap(GetWorldCapsule(capsuleTransform, capsule, registry),
		GetWorldAABB(aabbTransform, aabb, registry), contactTolerance);
}

CapsuleOBBCollision TestCapsuleOBB(const Transform* capsuleTransform, const Math::CapsuleCollider* capsule,
	const Transform* obbTransform, const Math::OBBCollider* obb, ECS::Registry& registry, float contactTolerance) {
	const auto cap = GetWorldCapsule(capsuleTransform, capsule, registry);
	const auto box = GetWorldOBB(obbTransform, obb, registry);
	Quaternion inverse = box.rotation;
	inverse.Inverse();
	const CapsuleWorld local{ inverse.RotateVector(cap.p0 - box.center),
		inverse.RotateVector(cap.p1 - box.center), cap.radius };
	const auto contact = TestCapsuleBoxOverlap(local, { -box.halfExtents, box.halfExtents }, contactTolerance);
	if (!contact.hit) return {};
	return { true, box.center + box.rotation.RotateVector(contact.closestOnCapsule),
		box.center + box.rotation.RotateVector(contact.closestOnBox), box.rotation.RotateVector(contact.normal),
		contact.penetration };
}

CapsuleSweepHit SweepCapsuleBox(const CapsuleWorld& capsule, const Vector3& displacement, const OBBWorld& box) {
	const bool aligned = box.rotation == Quaternion::IDENTITY;
	Quaternion inverse = box.rotation;
	if (!aligned) inverse.Inverse();
	const auto toLocal = [&](const Vector3& direction) {
		return aligned ? direction : inverse.RotateVector(direction);
	};
	const CapsuleWorld local{ toLocal(capsule.p0 - box.center), toLocal(capsule.p1 - box.center), capsule.radius };
	const Vector3 motion = toLocal(displacement);
	const AABBWorld bounds{ -box.halfExtents, box.halfExtents };
	if (!OverlapsBoxBounds(local, motion, bounds, local.radius + kBoxSweepSkin)) return {};

	const float tangentTolerance = std::min(motion.Length() * 1e-6f, kBoxSweepSkin * 0.5f);
	float fraction = 0.0f;
	Vector3 normal = Vector3::ZERO;
	// 最近接点の分離平面まで進むことで、移動の途中にある薄い箱も検出する。
	for (int iteration = 0; iteration < 64; ++iteration) {
		const Vector3 offset = motion * fraction;
		float distance;
		const auto contact = EvaluateCapsuleBox({ local.p0 + offset, local.p1 + offset, local.radius }, bounds, distance);
		normal = contact.normal;
		const float closing = -motion.Dot(normal);
		if (closing <= tangentTolerance) return {};
		const float gap = distance - local.radius;
		if (gap <= kBoxSweepSkin) break;
		const float next = fraction + (gap - kBoxSweepSkin * 0.5f) / closing;
		if (next > 1.0f) return {};
		if (next == fraction) break;
		fraction = next;
	}
	return { true, fraction, aligned ? normal : box.rotation.RotateVector(normal) };
}

CapsuleTriangleCollision TestCapsuleTriangle(
	const Transform* capsuleTransform,
	const Math::CapsuleCollider* capsule,
	const Math::TriangleCollider& triangle, ECS::Registry& registry) {
	CapsuleWorld cap = GetWorldCapsule(capsuleTransform, capsule, registry);
	// 静止状態の接触にCCDスキンを含めることで、スイープ停止時にも接地状態が維持されるようにする。
	auto result = TestSegmentTriangle(cap.p0, cap.p1, cap.radius + 0.001f, triangle);
	result.penetration = std::max(0.0f, result.penetration - 0.001f);
	return result;
}

CapsuleSphereCollision TestCapsuleSphere(const Transform* capsuleTransform, const Math::CapsuleCollider* capsule,
	const Transform* sphereTransform, const Math::SphereCollider* sphere, ECS::Registry& registry) {
	CapsuleSphereCollision result{};
	CapsuleWorld cap = GetWorldCapsule(capsuleTransform, capsule, registry);
	SphereWorld sph = GetWorldSphere(sphereTransform, sphere, registry);


	Vector3 v = cap.p1 - cap.p0;    // 線分の方向ベクトル
	Vector3 w = sph.center - cap.p0;     // 点からp0への方向ベクトル

	// 線分の長さの2乗
	float l = v.LengthSquared();

	// 投影比率 t を内積から計算
	// 端点が一致したカプセルは球として扱い、ゼロ除算を防ぐ。
	float t = l > 1e-12f ? w.Dot(v) / l : 0.0f;

	// 線分の範囲内にクランプ
	t = std::clamp(t, 0.0f, 1.0f);

	//  線分上の最近接点を求める
	Vector3 nearPoint = cap.p0 + v * t;

	// 距離を算出
	Vector3 delta = nearPoint - sph.center;
	float distanceSquared = delta.LengthSquared();
	float radiusSum = cap.radius + sph.radius;

	// 半径の合計以下かどうかを返す
	result.hit = distanceSquared <= radiusSum * radiusSum;
	if (!result.hit) return result;

	float distance = std::sqrt(distanceSquared);
	if (distanceSquared > 1e-12f) {
		result.normal = delta / distance;
	} else if (l > 1e-12f) {
		// 中心が軸上にある場合は、軸に垂直な方向へ押し出す。
		Vector3 axis = v / std::sqrt(l);
		Vector3 reference = std::abs(axis.x) < 0.9f ? Vector3::RIGHT : Vector3::UP;
		result.normal = axis.Cross(reference).Normalize();
	} else {
		// 球同士の中心も一致した場合は、一定の方向を選ぶ。
		result.normal = Vector3::RIGHT;
	}
	result.penetration = std::max(radiusSum - distance, 0.0f);
	result.closestOnCapsule = nearPoint;
	result.closestOnSphere = sph.center + result.normal * sph.radius;

	return result;
}

Collision2D TestAABB2D(const Transform2D* transformA, const Math::AABBCollider2D* aabbA, const Transform2D* transformB, const Math::AABBCollider2D* aabbB) {
	AABBWorld2D boxA = GetWorldAABB2D(transformA, aabbA);
	AABBWorld2D boxB = GetWorldAABB2D(transformB, aabbB);

	Collision2D result;

	// 軸ごとの重なり量
	float overlapX = std::min(boxA.max.x, boxB.max.x) - std::max(boxA.min.x, boxB.min.x);
	float overlapY = std::min(boxA.max.y, boxB.max.y) - std::max(boxA.min.y, boxB.min.y);

	// どちらかの軸で重なっていなければ衝突なし
	if (overlapX <= 0.0f || overlapY <= 0.0f) {
		return result;
	}

	result.hit = true;

	// AABBの中心
	Vector2 centerA = 0.5f * (boxA.max + boxA.min);
	Vector2 centerB = 0.5f * (boxB.max + boxB.min);

	// 最小の重なり軸で押し戻す（MTV）
	if (overlapX <= overlapY) {
		// X方向
		float dir = (centerA.x < centerB.x) ? -1.0f : 1.0f;
		result.penetration = overlapX;
		result.normal = { dir, 0 };

		// 最近接点
		result.closestOnA = { (dir < 0 ? boxA.max.x : boxA.min.x), centerA.y };
		result.closestOnB = { (dir < 0 ? boxB.min.x : boxB.max.x), centerB.y };

	} else {
		// Y方向
		float dir = (centerA.y < centerB.y) ? -1.0f : 1.0f;
		result.penetration = overlapY;
		result.normal = { 0, dir };

		result.closestOnA = { centerA.x, (dir < 0 ? boxA.max.y : boxA.min.y) };
		result.closestOnB = { centerB.x, (dir < 0 ? boxB.min.y : boxB.max.y) };
	}

	return result;
}

Collision2D TestAABB2DHorizontal(const Transform2D* transformA, const Math::AABBCollider2D* aabbA, const Transform2D* transformB, const Math::AABBCollider2D* aabbB) {
	AABBWorld2D boxA = GetWorldAABB2D(transformA, aabbA);
	AABBWorld2D boxB = GetWorldAABB2D(transformB, aabbB);

	Collision2D result;

	// 軸ごとの重なり量
	float overlapX = std::min(boxA.max.x, boxB.max.x) - std::max(boxA.min.x, boxB.min.x);
	float overlapY = std::min(boxA.max.y, boxB.max.y) - std::max(boxA.min.y, boxB.min.y);

	// どちらかの軸で重なっていなければ衝突なし
	if (overlapX <= 0.0f || overlapY <= 0.0f) {
		return result;
	}

	result.hit = true;

	// AABBの中心
	Vector2 centerA = 0.5f * (boxA.max + boxA.min);
	Vector2 centerB = 0.5f * (boxB.max + boxB.min);

	// 最小の重なり軸で押し戻す（MTV）

	// X方向
	float dir = (centerA.x < centerB.x) ? -1.0f : 1.0f;
	result.penetration = overlapX;
	result.normal = { dir, 0 };

	// 最近接点
	result.closestOnA = { (dir < 0 ? boxA.max.x : boxA.min.x), centerA.y };
	result.closestOnB = { (dir < 0 ? boxB.min.x : boxB.max.x), centerB.y };


	return result;
}

Collision2D TestAABB2DVertical(const Transform2D* transformA, const Math::AABBCollider2D* aabbA, const Transform2D* transformB, const Math::AABBCollider2D* aabbB) {
	AABBWorld2D boxA = GetWorldAABB2D(transformA, aabbA);
	AABBWorld2D boxB = GetWorldAABB2D(transformB, aabbB);

	Collision2D result;

	// 軸ごとの重なり量
	float overlapX = std::min(boxA.max.x, boxB.max.x) - std::max(boxA.min.x, boxB.min.x);
	float overlapY = std::min(boxA.max.y, boxB.max.y) - std::max(boxA.min.y, boxB.min.y);

	// どちらかの軸で重なっていなければ衝突なし
	if (overlapX <= 0.0f || overlapY <= 0.0f) {
		return result;
	}

	result.hit = true;

	// AABBの中心
	Vector2 centerA = 0.5f * (boxA.max + boxA.min);
	Vector2 centerB = 0.5f * (boxB.max + boxB.min);

	// 最小の重なり軸で押し戻す（MTV）

	// Y方向
	float dir = (centerA.y < centerB.y) ? -1.0f : 1.0f;
	result.penetration = overlapY;
	result.normal = { 0, dir };

	result.closestOnA = { centerA.x, (dir < 0 ? boxA.max.y : boxA.min.y) };
	result.closestOnB = { centerB.x, (dir < 0 ? boxB.min.y : boxB.max.y) };


	return result;
}

bool IsCollision(const Vector2& positon, const AABBCollider2D* aabb, const Transform2D* transform) {
	AABBWorld2D box = GetWorldAABB2D(transform, aabb);

	if (box.min.x < positon.x && positon.x < box.max.x) {
		if (box.min.y < positon.y && positon.y < box.max.y) {
			return true;
		}
	}
	return false;
}

}
}
