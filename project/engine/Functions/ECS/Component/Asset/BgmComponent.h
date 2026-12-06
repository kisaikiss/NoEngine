#pragma once

namespace NoEngine::Component {
struct BgmComponent {
	std::string filePath;
	float volume = 1.0f;
	bool loop = true;
};
}
