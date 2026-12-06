#pragma once
#include "../Entity.h"

namespace NoEngine::Event {
// シーン更新の最後に、このエンティティの BGM 設定を適用する。
struct BgmRequestEvent {
	ECS::Entity entity;
};
}
