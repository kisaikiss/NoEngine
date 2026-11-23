#include "PlayerPushBackSystem.h"
#include "PlayerStateMachine.h"
#include "application/ClockworksDisease/GameSoundEffects.h"
#include "../Game/CollisionEvents.h"
#include "../Game/CollisionLayer.h"
#include "../Object/MagicScaffoldSystem.h"

namespace {
void ApplyGroundContact(No::Registry& registry, No::Entity entity, No::Entity platform,
    const No::Vector3& normal, PlayerComponent& player, No::GroundStateComponent& ground) {
    const auto* transform = registry.GetComponent<No::TransformComponent>(entity);
    const auto position = transform->GetWorldPosition(registry);
    const bool landed = !ground.isGrounded && !ground.preIsGrounded;
    ground.isGrounded = true;
    ground.groundHeight = position.y;
    ground.groundEntity = platform;
    player.groundNormal = normal;
    if (auto* move = registry.GetComponent<PlayerMoveTransientComponent>(entity)) {
        move->platformAirVelocity = No::Vector3::ZERO;
    }

    const bool hardLanding = player.yVelocity < -3.5f;
    if (landed && (hardLanding || player.state == PlayerState::kJump || player.state == PlayerState::kFall
        || player.state == PlayerState::kAirDash)) {
        GameSoundEffects::Play(GameSoundEffects::Effect::kLanding);
    }
    if (!ground.preIsGrounded && hardLanding) {
        registry.PlayEffect(entity, position);
    }
    player.yVelocity = 0.f;
}
}

void PlayerPushBackSystem::Update(No::Registry& registry, float deltaTime) {
    static_cast<void>(deltaTime);
    auto playerView = registry.View<PlayerComponent, No::GroundStateComponent>();
    auto view = registry.PollAllEvents<PlayerPushBackEvent>();

    // このフレームで一番確からしい接地normalを選ぶための一時マップ
    std::unordered_map<No::Entity, float> bestPenetration; // player entity -> 最大penetration

    for (const auto& event : view) {
        auto* player = registry.GetComponent<PlayerComponent>(event.player);
        auto* transient = registry.GetComponent<PlayerMoveTransientComponent>(event.player);
        // 衝突判定は移動前の位置で行われるため、踏み切り直後も足元に接触が残る。
        // ジャンプ開始フレームと上昇中は、その接触を着地として扱わない。
        const bool isTakingOff = (transient && transient->justJumped) || player->yVelocity > 0.f;

        const bool isWalkableGround =
            !isTakingOff &&
            event.position == No::ContactPosition::UP &&
            event.normal.y >= player->minGroundNormalY;

        if (isWalkableGround) {
            auto it = bestPenetration.find(event.player);
            if (it == bestPenetration.end() || event.penetration > it->second) {
                bestPenetration[event.player] = event.penetration;
                auto* ground = registry.GetComponent<No::GroundStateComponent>(event.player);
                ApplyGroundContact(registry, event.player, event.platform, event.normal, *player, *ground);
            }
        }
        if (event.position == No::ContactPosition::DOWN) {
            if (player->yVelocity > 0.f) player->yVelocity = 0.f;
        }
    }

    for (auto entity : playerView) {
        auto* player = registry.GetComponent<PlayerComponent>(entity);
        auto* ground = registry.GetComponent<No::GroundStateComponent>(entity);
        if (!ground->isGrounded) {
            player->groundNormal = No::Vector3::UP;
        }
    }
}

void PlayerLandingSystem::Update(No::Registry& registry, float deltaTime) {
    static_cast<void>(deltaTime);
    for (auto entity : registry.View<PlayerComponent, No::GroundStateComponent, No::VelocityComponent>()) {
        auto* player = registry.GetComponent<PlayerComponent>(entity);
        auto* ground = registry.GetComponent<No::GroundStateComponent>(entity);
        if (!ground->isGrounded && ground->movementGroundEntity != No::INVALID_ENTITY) {
            const auto* move = registry.GetComponent<PlayerMoveTransientComponent>(entity);
            const auto* layer = registry.GetComponent<CollisionLayerComponent>(ground->movementGroundEntity);
            const auto* action = registry.GetComponent<PlayerActionComponent>(entity);
            const bool airDashing = action && action->activeAction == PlayerActionType::kAirDash;
            if ((!move || !move->justJumped) && (player->yVelocity <= 0.f || airDashing) &&
                layer && (layer->layer & CollisionLayerComponent::Terrain) != 0 &&
                ground->movementGroundNormal.y >= player->minGroundNormalY) {
                ApplyGroundContact(registry, entity, ground->movementGroundEntity, ground->movementGroundNormal,
                    *player, *ground);
                if (!registry.Has<MagicScaffoldComponent>(ground->groundEntity)) player->canCreateScaffold = true;
            }
        }
        if (!ground->isGrounded || ground->preIsGrounded) continue;

        // 移動で着地したフレームのうちに、待機または歩行へ切り替える。
        const auto& velocity = registry.GetComponent<No::VelocityComponent>(entity)->linear;
        PlayerStateContext context{ *player, true, velocity.x != 0.f || velocity.z != 0.f, false };
        PlayerStates::Update(context);
    }
}

REGISTER_SYSTEM(::PlayerPushBackSystem, "PlayerPushBackSystem", "Gameplay")
REGISTER_SYSTEM(::PlayerLandingSystem, "PlayerLandingSystem", "Gameplay")
