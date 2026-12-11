#include "CollisionFanc.h"
#include "engine/Functions/ECS/Component/Common/TransformComponent.h"
#include "../Types/Calculations/Vector3Calculations.h"

namespace NoEngine {
namespace Math {
using namespace MathCalculations;

Math::Vector3 ClosestPointOnTriangle(const Math::Vector3& p, const Math::Vector3& a, const Math::Vector3& b, const Math::Vector3& c) {
	// 辺 AB
	Math::Vector3 ab = b - a;
	Math::Vector3 ac = c - a;
	Math::Vector3 ap = p - a;

	float d1 = Dot(ab, ap);
	float d2 = Dot(ac, ap);

	if (d1 <= 0.0f && d2 <= 0.0f) return a;

	// 辺 BC
	Math::Vector3 bp = p - b;
	float d3 = Dot(ab, bp);
	float d4 = Dot(ac, bp);

	if (d3 >= 0.0f && d4 <= d3) return b;

	// 辺 CA
	Math::Vector3 cp = p - c;
	float d5 = Dot(ab, cp);
	float d6 = Dot(ac, cp);

	if (d6 >= 0.0f && d5 <= d6) return c;

	// 領域 AB 内
	float vc = d1 * d4 - d3 * d2;
	if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
		float v = d1 / (d1 - d3);
		return a + ab * v;
	}

	// 領域 AC 内
	float vb = d5 * d2 - d1 * d6;
	if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
		float w = d2 / (d2 - d6);
		return a + ac * w;
	}

	// 領域 BC 内
	float va = d3 * d6 - d5 * d4;
	if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
		float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
		return b + (c - b) * w;
	}

	// 内部領域（重心座標）
	float denom = 1.0f / (va + vb + vc);
	float v = vb * denom;
	float w = vc * denom;
	return a + ab * v + ac * w;
}
CapsuleTriangleCollision TestSegmentTriangle(const Vector3& segA, const Vector3& segB, float radius, const TriangleCollider& triangle) {
	CapsuleTriangleCollision result;

	Vector3 A = triangle.v[0];
	Vector3 B = triangle.v[1];
	Vector3 C = triangle.v[2];
	float   r = radius;
	// カメラの球体では、同じ点を端点・中点・三辺として繰り返し調べない。
	if (segA == segB) {
		result.closestOnCapsule = segA;
		result.closestOnTriangle = ClosestPointOnTriangle(segA, A, B, C);
		const Vector3 separation = segA - result.closestOnTriangle;
		result.distance = separation.Length();
		if (result.distance > 1e-6f) {
			result.normal = separation / result.distance;
		} else {
			const float normalLength = triangle.normal.Length();
			if (normalLength <= 1e-6f) return result;
			result.normal = triangle.normal / normalLength;
			if ((segA - A).Dot(result.normal) < 0.0f) result.normal *= -1.0f;
		}
		result.hit = result.distance <= r;
		if (result.hit) result.penetration = r - result.distance;
		return result;
	}
	// ----------------------------------------------------------------
//  Step 1. カプセル線分の各端点 → 三角形 の最近接点を調べる
//          （線分が面に突き刺さるケースをここで捕捉）
// ----------------------------------------------------------------
	auto testPoint = [&](const Vector3& pt) -> std::pair<Vector3, float> {
		Vector3 onTri = ClosestPointOnTriangle(pt, A, B, C);
		float   dist = (pt - onTri).Length();
		return { onTri, dist };
		};

	float   bestDist = 1e30f;
	Vector3 bestOnCap = segA;
	Vector3 bestOnTri = A;

	auto tryPair = [&](const Vector3& onCap, const Vector3& onTri) {
		float d = (onCap - onTri).Length();
		if (d < bestDist) {
			bestDist = d;
			bestOnCap = onCap;
			bestOnTri = onTri;
		}
		};

	// 端点 p0, p1 から三角形への最近接
	{
		auto [onTri0, d0] = testPoint(segA);
		tryPair(segA, onTri0);
		auto [onTri1, d1] = testPoint(segB);
		tryPair(segB, onTri1);
		// 中点も追加（急斜面で線分が三角形を跨ぐケース）
		Vector3 mid = (segA + segB) * 0.5f;
		auto [onTriM, dM] = testPoint(mid);
		tryPair(mid, onTriM);
	}

	// 線分が三角形面を横切る場合、両端点や中点の最近接点だけでは
	// 面との交差を取りこぼすことがあるため、線分と面の交点も調べる。
	Vector3 planeNormal = triangle.normal;
	float planeNormalLength = planeNormal.Length();
	if (planeNormalLength > 1e-6f) {
		planeNormal = planeNormal / planeNormalLength;
		float distanceA = (segA - A).Dot(planeNormal);
		float distanceB = (segB - A).Dot(planeNormal);
		float denominator = distanceA - distanceB;
		if (distanceA * distanceB <= 0.0f && std::abs(denominator) > 1e-8f) {
			float t = std::clamp(distanceA / denominator, 0.0f, 1.0f);
			Vector3 intersection = segA + (segB - segA) * t;
			Vector3 onTriangle = ClosestPointOnTriangle(intersection, A, B, C);
			if ((intersection - onTriangle).LengthSquared() <= 1e-8f) {
				tryPair(intersection, onTriangle);
			}
		}
	}

	// ----------------------------------------------------------------
	//  Step 2. カプセル線分 × 三角形の3辺 の最近接点ペアを調べる
	//          （辺方向の接触はここで捕捉）
	// ----------------------------------------------------------------
	auto closestSegSeg = [&](
		const Vector3& p0, const Vector3& p1,   // カプセル線分
		const Vector3& q0, const Vector3& q1,   // 三角形の辺
		Vector3& outOnCap, Vector3& outOnEdge) {
			Vector3 d1 = p1 - p0;
			Vector3 d2 = q1 - q0;
			Vector3 r_ = p0 - q0;

			float a = d1.Dot(d1);
			float e = d2.Dot(d2);
			float f = d2.Dot(r_);

			float s, t;

			if (a < 1e-8f && e < 1e-8f) {
				// 両方縮退
				s = t = 0.0f;
			} else if (a < 1e-8f) {
				// p が縮退
				s = 0.0f;
				t = std::clamp(f / e, 0.0f, 1.0f);
			} else {
				float c = d1.Dot(r_);
				if (e < 1e-8f) {
					// q が縮退
					t = 0.0f;
					s = std::clamp(-c / a, 0.0f, 1.0f);
				} else {
					float b_ = d1.Dot(d2);
					float denom = a * e - b_ * b_;

					if (std::abs(denom) > 1e-8f) {
						s = std::clamp((b_ * f - c * e) / denom, 0.0f, 1.0f);
					} else {
						s = 0.0f;
					}

					t = (b_ * s + f) / e;

					if (t < 0.0f) {
						t = 0.0f;
						s = std::clamp(-c / a, 0.0f, 1.0f);
					} else if (t > 1.0f) {
						t = 1.0f;
						s = std::clamp((b_ - c) / a, 0.0f, 1.0f);
					}
				}
			}

			outOnCap = p0 + d1 * s;
			outOnEdge = q0 + d2 * t;
		};

	// 3辺それぞれと比較
	auto tryEdge = [&](const Vector3& q0, const Vector3& q1) {
		Vector3 onCap, onEdge;
		closestSegSeg(segA, segB, q0, q1, onCap, onEdge);
		tryPair(onCap, onEdge);
		};

	tryEdge(A, B);
	tryEdge(B, C);
	tryEdge(C, A);

	// ----------------------------------------------------------------
	//  Step 3. 衝突判定
	// ----------------------------------------------------------------
	result.distance = bestDist;
	result.closestOnCapsule = bestOnCap;
	result.closestOnTriangle = bestOnTri;
	if (bestDist > 1e-6f) result.normal = (bestOnCap - bestOnTri) / bestDist;
	if (bestDist > r) return result;   // 衝突なし

	// ----------------------------------------------------------------
	//  Step 4. 法線と貫通量
	// ----------------------------------------------------------------
	result.hit = true;
	result.closestOnCapsule = bestOnCap;
	result.closestOnTriangle = bestOnTri;
	result.penetration = r - bestDist;

	if (bestDist > 1e-6f) {
		result.normal = (bestOnCap - bestOnTri) / bestDist;
	} else {
		// 線分が面を横切る場合は、カプセル中心がある側へ向けて押し出す。
		Vector3 n = triangle.normal;
		float normalLength = n.Length();
		if (normalLength <= 1e-6f) return CapsuleTriangleCollision{};
		n = n / normalLength;
		float signedA = (segA - A).Dot(n);
		float signedB = (segB - A).Dot(n);
		if (signedA + signedB < 0.0f) n = n * -1.0f;
		result.normal = n;
		// 線分の反対側の端まで面の外に出す深さを含め、地面を通り抜けないようにする。
		float minSignedDistance = std::min((segA - A).Dot(n), (segB - A).Dot(n));
		result.penetration = r - minSignedDistance;
	}

	return result;
}

namespace {
constexpr float kTerrainSkin = 0.0001f;

AABBCollider SweptCapsuleBounds(const CapsuleWorld& capsule, const Vector3& displacement) {
	AABBCollider bounds;
	bounds.Expand(capsule.p0);
	bounds.Expand(capsule.p1);
	bounds.Expand(capsule.p0 + displacement);
	bounds.Expand(capsule.p1 + displacement);
	const float r = capsule.radius + kTerrainSkin;
	bounds.min -= Vector3{ r, r, r };
	bounds.max += Vector3{ r, r, r };
	return bounds;
}

bool IsSolidTerrain(ECS::Registry& registry, ECS::Entity entity) {
	auto* body = registry.GetComponent<Component::CollisionBody>(entity);
	return !body || body->type != Component::BodyType::Through;
}

// カプセルを囲む箱を点へ縮め、膨張させたノードとの交差区間を求める。
// 移動全体のAABBより狭く絞れ、既知の最近接接触より奥の枝も除外できる。
bool SweepBoundsEntry(const AABBCollider& bounds, const Vector3& origin,
	const Vector3& extent, const Vector3& displacement, float maximum, float& entry) {
	entry = 0.0f;
	float exit = maximum;
	const auto axis = [&](float low, float high, float start, float size, float movement) {
		low -= size;
		high += size;
		if (movement == 0.0f) return start >= low && start <= high;
		float nearTime = (low - start) / movement;
		float farTime = (high - start) / movement;
		if (nearTime > farTime) std::swap(nearTime, farTime);
		entry = std::max(entry, nearTime);
		exit = std::min(exit, farTime);
		return entry <= exit;
	};
	return axis(bounds.min.x, bounds.max.x, origin.x, extent.x, displacement.x)
		&& axis(bounds.min.y, bounds.max.y, origin.y, extent.y, displacement.y)
		&& axis(bounds.min.z, bounds.max.z, origin.z, extent.z, displacement.z);
}

void SweepTerrainNode(const BVHNode* node, const std::vector<TriangleCollider>& triangles,
	const CapsuleWorld& capsule, const Vector3& origin, const Vector3& extent,
	const Vector3& displacement, CapsuleSweepHit& nearest) {
	float entry;
	if (!node || !SweepBoundsEntry(node->bounds, origin, extent, displacement, nearest.fraction, entry)) return;
	if (node->IsLeaf()) {
		for (int index : node->triIndices) {
			const auto hit = SweepCapsuleTriangle(capsule, displacement, triangles[index]);
			if (hit.hit && (!nearest.hit || hit.fraction < nearest.fraction)) nearest = hit;
			if (nearest.hit && nearest.fraction == 0.0f) return;
		}
		return;
	}
	float leftEntry = 0.0f, rightEntry = 0.0f;
	const auto* first = node->left.get();
	const auto* second = node->right.get();
	const bool leftHit = first && SweepBoundsEntry(first->bounds, origin, extent, displacement, nearest.fraction, leftEntry);
	const bool rightHit = second && SweepBoundsEntry(second->bounds, origin, extent, displacement, nearest.fraction, rightEntry);
	if (!leftHit) first = nullptr;
	if (!rightHit) second = nullptr;
	if (rightHit && (!leftHit || rightEntry < leftEntry)) std::swap(first, second);
	SweepTerrainNode(first, triangles, capsule, origin, extent, displacement, nearest);
	if (nearest.hit && nearest.fraction == 0.0f) return;
	SweepTerrainNode(second, triangles, capsule, origin, extent, displacement, nearest);
}
}

CapsuleSweepHit SweepCapsuleTriangle(const CapsuleWorld& capsule, const Vector3& displacement,
	const TriangleCollider& triangle) {
	CapsuleSweepHit result;
	float fraction = 0.0f;
	Vector3 normal = Vector3::ZERO;
	// 保守的な前進（conservative advancement）では、最も近い点における分離平面を用いる。
	// 端点同士の重なりを調べる手法とは異なり、この手法では薄い三角形を飛び越えてしまうことはない。
	for (int iteration = 0; iteration < 64; ++iteration) {
		const Vector3 offset = displacement * fraction;
		const auto contact = TestSegmentTriangle(capsule.p0 + offset, capsule.p1 + offset,
			capsule.radius, triangle);
		normal = contact.normal;
		const float closing = -displacement.Dot(normal);
		// A touching capsule must still be able to move along or away from a wall.
		if (closing <= 1e-8f) return result;
		const float gap = contact.distance - capsule.radius;
		if (gap <= kTerrainSkin) return { true, fraction, normal };
		const float step = (gap - kTerrainSkin * 0.5f) / closing;
		if (fraction + step > 1.0f) return result;
		if (step <= 1e-7f) return { true, fraction, normal };
		fraction += step;
	}
	// 接触（かすめるような接触）が収束しない場合は、最後に確認された安全な位置を保持する。
	return { true, fraction, normal };
}

CapsuleSweepHit SweepCapsuleTerrain(ECS::Registry& registry, const CapsuleWorld& capsule,
	const Vector3& displacement) {
	CapsuleSweepHit nearest;
	const Vector3 origin = (capsule.p0 + capsule.p1) * 0.5f;
	const Vector3 halfSegment = (capsule.p1 - capsule.p0) * 0.5f;
	const float padding = capsule.radius + kTerrainSkin;
	const Vector3 extent{ std::abs(halfSegment.x) + padding,
		std::abs(halfSegment.y) + padding, std::abs(halfSegment.z) + padding };
	for (auto entity : registry.View<TerrainMesh>()) {
		if (!IsSolidTerrain(registry, entity)) continue;
		auto* terrain = registry.GetComponent<TerrainMesh>(entity);
		const auto previousHit = nearest;
		SweepTerrainNode(terrain->bvhRoot.get(), terrain->triangles, capsule, origin, extent, displacement, nearest);
		if (nearest.hit && (!previousHit.hit || nearest.fraction < previousHit.fraction)) nearest.entity = entity;
		if (nearest.hit && nearest.fraction == 0.0f) break;
	}
	return nearest;
}

namespace {
struct MovementBox {
	OBBWorld shape;
	ECS::Entity entity;
	bool carriesMover;
};

CapsuleMoveResult MoveCapsuleAgainstTerrainAndBoxes(ECS::Registry& registry, const CapsuleWorld& startCapsule,
	const Vector3& displacement, Vector3* velocity, float groundSnapDistance, float minGroundNormalY,
	std::span<const MovementBox> boxes, bool checkSupport) {
	// 押し出しやスライドで位置を更新するため、作業用のコピーを持つ。
	CapsuleWorld capsule = startCapsule;
	const auto sweep = [&](const Vector3& motion) {
		auto nearest = SweepCapsuleTerrain(registry, capsule, motion);
		bool carriesMover = false;
		for (const auto& box : boxes) {
			if (nearest.hit && nearest.fraction == 0.0f) break;
			const auto hit = SweepCapsuleBox(capsule, motion, box.shape);
			if (hit.hit && (!nearest.hit || hit.fraction < nearest.fraction)) {
				nearest = hit;
				nearest.entity = box.entity;
				carriesMover = box.carriesMover;
			}
		}
		return std::pair{ nearest, carriesMover };
	};

	CapsuleMoveResult result;
	auto& moved = result.displacement;
	std::vector<int> candidates;
	// 修正のたびに再クエリを行うこと。ある面を押し出すと、別の面に影響が及ぶ可能性があるためである。
	for (int iteration = 0; iteration < 8; ++iteration) {
		CapsuleTriangleCollision deepest;
		const auto bounds = SweptCapsuleBounds(capsule, Vector3::ZERO);
		for (auto entity : registry.View<TerrainMesh>()) {
			if (!IsSolidTerrain(registry, entity)) continue;
			auto* terrain = registry.GetComponent<TerrainMesh>(entity);
			candidates.clear();
			QueryBVH(terrain->bvhRoot.get(), bounds, terrain->triangles, candidates);
			for (int index : candidates) {
				auto contact = TestSegmentTriangle(capsule.p0, capsule.p1, capsule.radius,
					terrain->triangles[index]);
				if (contact.hit && contact.penetration > deepest.penetration) deepest = contact;
			}
		}
		if (deepest.penetration <= 0.0f) break;
		const Vector3 correction = deepest.normal * (deepest.penetration + kTerrainSkin);
		capsule.p0 += correction;
		capsule.p1 += correction;
		moved += correction;
	}

	Vector3 remaining = displacement;
	std::vector<Vector3> normals;
	for (int iteration = 0; iteration < 8 && remaining.LengthSquared() > 1e-12f; ++iteration) {
		const auto hit = sweep(remaining).first;
		const Vector3 step = remaining * hit.fraction;
		capsule.p0 += step;
		capsule.p1 += step;
		moved += step;
		if (!hit.hit) break;
		remaining *= 1.0f - hit.fraction;
		normals.push_back(hit.normal);
		// 以前の面を再適用し、後から現れるスライドが角に戻り込まないようにする。
		for (int pass = 0; pass < 4; ++pass) {
			for (const auto& normal : normals) {
				const float inward = remaining.Dot(normal);
				if (inward < 0.0f) remaining -= normal * inward;
				if (velocity) {
					const float speed = velocity->Dot(normal);
					if (speed < 0.0f) *velocity -= normal * speed;
				}
			}
		}
	}
	// 移動先の足元をカプセル全体で調べ、曲面で接平面から離れた分だけ下へ追従する。
	// 最初の障害物が壁や急斜面なら、その先にある地面には吸着しない。
	if (groundSnapDistance > 0.f) {
		const Vector3 down{ 0.f, -groundSnapDistance, 0.f };
		const auto [ground, carriesMover] = sweep(down);
		// 乗っている移動足場への追従は、この後の足場追従システムが行う。
		if (ground.hit && !carriesMover && ground.normal.y >= minGroundNormalY) {
			const Vector3 step = down * ground.fraction;
			capsule.p0 += step;
			capsule.p1 += step;
			moved += step;
		}
	}
	if (checkSupport) {
		// スライドで足場の外まで移動する場合があるので、最終位置のすぐ下で接地を確かめる。
		const auto support = sweep({ 0.f, -0.002f, 0.f }).first;
		if (support.hit && support.normal.y >= minGroundNormalY) result.support = support;
	}
	return result;
}
}

Vector3 MoveCapsuleTerrain(ECS::Registry& registry, const CapsuleWorld& capsule,
	const Vector3& displacement, Vector3* velocity, float groundSnapDistance, float minGroundNormalY) {
	return MoveCapsuleAgainstTerrainAndBoxes(registry, capsule, displacement, velocity, groundSnapDistance,
		minGroundNormalY, {}, false).displacement;
}

CapsuleMoveResult MoveCapsule(ECS::Registry& registry, ECS::Entity mover, const CapsuleWorld& capsule,
	const Vector3& displacement, Vector3* velocity, float groundSnapDistance, float minGroundNormalY) {
	const auto* ground = registry.GetComponent<Component::GroundStateComponent>(mover);
	const auto blocksMovement = [&](ECS::Entity box) {
		const auto* body = registry.GetComponent<Component::CollisionBody>(box);
		return box != mover && (!body || body->type == Component::BodyType::Static);
	};
	const auto getCarryingPlatform = [&](ECS::Entity box) -> const Component::PlatformDeltaComponent* {
		if (ground && ground->isGrounded && ground->groundEntity == box) {
			return registry.GetComponent<Component::PlatformDeltaComponent>(box);
		}
		return nullptr;
	};
	std::vector<MovementBox> boxes;
	for (auto entity : registry.View<AABBCollider, Component::TransformComponent>()) {
		if (!blocksMovement(entity)) continue;
		const auto box = GetWorldAABB(registry.GetComponent<Component::TransformComponent>(entity),
			registry.GetComponent<AABBCollider>(entity), registry);
		boxes.push_back({ { (box.min + box.max) * 0.5f, Quaternion::IDENTITY, (box.max - box.min) * 0.5f },
			entity, getCarryingPlatform(entity) != nullptr });
	}
	for (auto entity : registry.View<OBBCollider, Component::TransformComponent>()) {
		if (!blocksMovement(entity)) continue;
		auto box = GetWorldOBB(registry.GetComponent<Component::TransformComponent>(entity),
			registry.GetComponent<OBBCollider>(entity), registry);
		const auto* platform = getCarryingPlatform(entity);
		if (platform && platform->hasPreviousTransform) {
			// 乗っている間は回転前の姿勢で歩行を解決し、その後に足場の回転を適用する。
			box.center = platform->previousTranslate;
			box.rotation = platform->previousRotation;
		}
		boxes.push_back({ box, entity, platform != nullptr });
	}
	const bool checkSupport = ground && !ground->isGrounded && displacement.y <= 0.0f;
	return MoveCapsuleAgainstTerrainAndBoxes(registry, capsule, displacement, velocity, groundSnapDistance,
		minGroundNormalY, boxes, checkSupport);
}

}
}
