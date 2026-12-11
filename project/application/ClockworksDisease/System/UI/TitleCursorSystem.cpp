#include "stdafx.h"
#include "TitleCursorSystem.h"
#include "../../Component/UI/TitleUIComponent.h"
#include "../../Component/Game/GameQuitEvent.h"
#include "../Game/MainStageProgress.h"

void TitleCursorSystem::Update(No::Registry& registry, float deltaTime) {
	static_cast<void>(deltaTime);
	using Option = TitleCursorComponent::Options;

	if (!checkedSave_) {
		canContinue_ = MainStageProgress::ReadSave().has_value();
		checkedSave_ = true;
	}
	for (auto entity : registry.View<No::Transform2DComponent, TitleCursorComponent>()) {
		auto* cursor = registry.GetComponent<TitleCursorComponent>(entity);
		if (cursor->selected) continue;

		const float input = No::GetInputAxisValue("MenuVertical");
		const float previousInput = No::GetInputPreAxisValue("MenuVertical");
		const bool down = No::InputIsTrigger("Down") || (input < 0.f && previousInput >= 0.f);
		const bool up = No::InputIsTrigger("Up") || (input > 0.f && previousInput <= 0.f);
		const auto previous = cursor->options;
		if (down && previous != Option::kQuit) {
			cursor->options = previous == Option::kStart && canContinue_ ? Option::kContinue : Option::kQuit;
		} else if (up && previous != Option::kStart) {
			cursor->options = previous == Option::kQuit && canContinue_ ? Option::kContinue : Option::kStart;
		}
		auto* transform = registry.GetComponent<No::Transform2DComponent>(entity);
		const auto rowsMoved = static_cast<int>(cursor->options) - static_cast<int>(previous);
		transform->translate.y += static_cast<float>(rowsMoved) * cursor->positionDuration;

		if (No::InputIsTrigger("Choise")) {
			No::SceneChangeEvent event;
			switch (cursor->options) {
			case Option::kStart:
				MainStageProgress::Reset();
				event.nextScene = "TutorialStage";
				break;
			case Option::kContinue:
				if (auto save = MainStageProgress::ReadSave()) {
					event.nextScene = MainStageProgress::StartFromSave(std::move(*save));
				} else {
					canContinue_ = false;
					cursor->options = Option::kStart;
					transform->translate.y -= cursor->positionDuration;
				}
				break;
			case Option::kQuit:
				registry.EmitEvent(GameQuitEvent{});
				cursor->selected = true;
				break;
			}
			if (!event.nextScene.empty()) {
				registry.EmitEvent(event);
				cursor->selected = true;
			}
		}
		if (auto* label = registry.GetComponent<No::TextComponent>(cursor->continueLabel)) {
			label->color = canContinue_ ? No::Color(0.05f, 0.05f, 0.05f, 1.f) : No::Color(0.30f, 0.30f, 0.30f, 1.f);
		}
	}
}

REGISTER_SYSTEM(::TitleCursorSystem, "TitleCursorSystem", "UI")
