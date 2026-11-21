#pragma once
#include "engine/NoEngine.h"

struct TitleCursorComponent {
	enum class Options {
		kStart,
		kContinue,
		kQuit
	};
	Options options = Options::kStart;
	float positionDuration = 30.0f;
	No::Entity continueLabel = No::INVALID_ENTITY;
	bool selected = false;
};
