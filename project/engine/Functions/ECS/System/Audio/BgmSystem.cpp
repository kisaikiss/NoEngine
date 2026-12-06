#include "stdafx.h"
#include "BgmSystem.h"
#include "../SystemCatalog.h"
#include "engine/Functions/ECS/Component/Asset/BgmComponent.h"
#include "engine/Functions/ECS/Event/BgmRequestEvent.h"

namespace NoEngine::ECS {
BgmSystem::BgmSystem() {
	// 一時停止中も設定を渡し、再生位置の扱いは BgmPlayer に任せる。
	SetStopInPause(false);
	SetStopInGameStop(false);
}

void BgmSystem::Update(Registry& registry, float) {
	auto components = registry.View<Component::BgmComponent>();
	auto entity = components.begin();
	const auto end = components.end();
	if (entity != end) {
		const auto first = *entity;
		if (++entity != end) {
			if (!warnedAboutDuplicates_) {
				LogWarning("Multiple BgmComponents in the current scene. BGM is muted.");
				warnedAboutDuplicates_ = true;
			}
			return;
		}
		registry.EmitEvent(Event::BgmRequestEvent{ first });
	}
	warnedAboutDuplicates_ = false;
}
}

REGISTER_SYSTEM(NoEngine::ECS::BgmSystem, "BgmSystem", "Audio")
