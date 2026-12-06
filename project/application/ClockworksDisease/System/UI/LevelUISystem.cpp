#include "stdafx.h"
#include "LevelUISystem.h"
#include "NumberDisplaySystem.h"
#include "../../Component/Player/PlayerComponent.h"
#include "../../Component/Player/SkillProgressComponent.h"

REFLECT_STRUCT_BEGIN(LevelGaugeTag, "ApplicationTag")
REFLECT_STRUCT_END(LevelGaugeTag)

REFLECT_STRUCT_BEGIN(LevelNumberTag, "ApplicationTag")
REFLECT_STRUCT_END(LevelNumberTag)

REFLECT_STRUCT_BEGIN(SkillGaugeFillTag, "ApplicationTag")
REFLECT_STRUCT_END(SkillGaugeFillTag)

REFLECT_STRUCT_BEGIN(SkillPointNumberTag, "ApplicationTag")
REFLECT_FIELD(firstDigit)
REFLECT_STRUCT_END(SkillPointNumberTag)

namespace {
struct SkillPointDigitTag {};

No::Entity FindFirstSkillPointDigit(No::Registry& registry, No::Entity owner, No::Entity configuredDigit) {
	if (registry.HasAll<No::SpriteComponent, No::Transform2DComponent>(configuredDigit)) return configuredDigit;

	// 数字の参照がないシーンでは、ゲージ直下に配置された数字スプライトを使う。
	for (auto digit : registry.View<No::Transform2DComponent, No::SpriteComponent>()) {
		const auto* transform = registry.GetComponent<No::Transform2DComponent>(digit);
		const auto* sprite = registry.GetComponent<No::SpriteComponent>(digit);
		if (transform->parent == owner && sprite->textureName == "levelNumbers" && !registry.Has<SkillPointDigitTag>(digit)) {
			return digit;
		}
	}
	return No::INVALID_ENTITY;
}

void UpdateSkillPointDigits(No::Registry& registry, std::string_view value) {
	for (auto digit : registry.View<SkillPointDigitTag, No::Transform2DComponent, No::SpriteComponent>()) {
		const auto parent = registry.GetComponent<No::Transform2DComponent>(digit)->parent;
		if (!registry.Has<SkillPointNumberTag>(parent)) {
			registry.GetComponent<No::SpriteComponent>(digit)->isVisible = false;
			registry.DestroyEntity(digit);
		}
	}

	for (auto owner : registry.View<SkillPointNumberTag, No::Transform2DComponent>()) {
		auto& display = *registry.GetComponent<SkillPointNumberTag>(owner);
		const auto firstDigit = FindFirstSkillPointDigit(registry, owner, display.firstDigit);
		if (firstDigit == No::INVALID_ENTITY) continue;
		display.firstDigit = firstDigit;

		// シーンに配置済みの1桁目を使い、複数桁になったときにスプライトを追加する。
		const size_t extraCount = value.size() - 1;
		auto& extraDigits = display.extraDigits;
		if (extraDigits.size() < extraCount) {
			const auto style = *registry.GetComponent<No::SpriteComponent>(firstDigit);
			while (extraDigits.size() < extraCount) {
				const auto digit = registry.GenerateEntity();
				registry.AddComponent<SkillPointDigitTag>(digit);
				registry.AddComponent<No::Transform2DComponent>(digit)->parent = owner;
				*registry.AddComponent<No::SpriteComponent>(digit) = style;
				extraDigits.push_back(digit);
			}
		}

		constexpr float kMaxDigitSize = 34.f;
		constexpr float kMaxNumberWidth = 60.f;
		constexpr float kDigitAdvance = 0.9f;
		const float lastIndex = static_cast<float>(extraCount);
		const float digitSize = std::min(kMaxDigitSize, kMaxNumberWidth / (1.f + lastIndex * kDigitAdvance));
		for (size_t index = 0; index <= extraDigits.size(); ++index) {
			const auto digit = index == 0 ? firstDigit : extraDigits[index - 1];
			auto* sprite = registry.GetComponent<No::SpriteComponent>(digit);
			sprite->isVisible = index < value.size();
			if (!sprite->isVisible) continue;
			NumberDisplaySystem::SetDigitUV(*sprite, static_cast<uint32_t>(value[index] - '0'));
			auto* transform = registry.GetComponent<No::Transform2DComponent>(digit);
			transform->scale = { digitSize, digitSize };
			transform->translate = { (static_cast<float>(index) - lastIndex * 0.5f) * digitSize * kDigitAdvance, 0.f };
		}
	}
}
}

void LevelUISystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);

	const LevelComponent* level = nullptr;
	const SkillProgressComponent* skills = nullptr;
	for (auto player : registry.View<PlayerComponent, LevelComponent>()) {
		level = registry.GetComponent<LevelComponent>(player);
		skills = registry.GetComponent<SkillProgressComponent>(player);
		break;
	}

	const bool hasRequirement = level && level->nextLevelUp > 0;
	const float progress = hasRequirement
		? std::min(1.f, static_cast<float>(level->power) / static_cast<float>(level->nextLevelUp))
		: 0.f;
	for (auto e : registry.View<No::SpriteComponent, SkillGaugeFillTag>()) {
		registry.GetComponent<No::SpriteComponent>(e)->nonRenderAngle = 2.f * PI * (1.f - progress);
	}

	UpdateSkillPointDigits(registry, std::to_string(skills ? skills->skillPoints : 0u));

	// 旧シーンのゲージと数字スプライトも更新できるようにする。
	if (!hasRequirement) return;
	for (auto e : registry.View<No::SpriteComponent, LevelGaugeTag>()) {
		registry.GetComponent<No::SpriteComponent>(e)->fill = progress;
	}
	for (auto e : registry.View<No::SpriteComponent, LevelNumberTag>()) {
		auto* sprite = registry.GetComponent<No::SpriteComponent>(e);
		sprite->uv.width = 1.f / 10.f;
		sprite->uv.x = static_cast<float>(level->nowLevel) / 10.f;
	}
}

REGISTER_SYSTEM(::LevelUISystem, "LevelUISystem", "UI")
