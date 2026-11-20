#pragma once
#include "engine/Functions/ECS/Component/Asset/BgmComponent.h"
#include <optional>

namespace NoEngine {
class BgmPlayer final {
public:
	enum class State { Stopped, Paused, Playing };

	BgmPlayer() = default;
	~BgmPlayer();
	BgmPlayer(const BgmPlayer&) = delete;
	BgmPlayer& operator=(const BgmPlayer&) = delete;

	void Update(State state, const Component::BgmComponent* settings);
	void Stop();

private:
	std::optional<Component::BgmComponent> current_;
	std::string soundName_;
	bool paused_ = false;
};
}
