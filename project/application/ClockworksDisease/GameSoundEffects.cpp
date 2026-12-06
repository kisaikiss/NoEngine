#include "stdafx.h"
#include "GameSoundEffects.h"
#include "engine/Assets/Audio/Audio.h"
#include "engine/Utilities/Conversion/ConvertString.h"

namespace GameSoundEffects {
namespace {

constexpr char kEffectDirectory[] = "resources/game/ClockworksDisease/Sounds/Effect/";

struct SoundEffect {
	SoundEffect(const char* fileName, float volume)
		: path(std::string(kEffectDirectory) + fileName), volume(volume) {}

	std::string path;
	float volume;
};

const std::array kSounds{
	SoundEffect{"Player/jump.wav", 0.45f},
	SoundEffect{"Player/landing.wav", 0.4f},
	SoundEffect{"Player/attack.mp3", 0.55f},
	SoundEffect{"Player/shoot.wav", 0.55f},
	SoundEffect{"Player/death.mp3", 0.6f},
	SoundEffect{"enemyDamage.mp3", 0.5f},
	SoundEffect{"getItem.wav", 0.35f},
	SoundEffect{"getBigItem.mp3", 0.6f},
};
static_assert(kSounds.size() == static_cast<size_t>(Effect::kCount));

}

void Load() {
	for (const auto& sound : kSounds) {
		NoEngine::Asset::SoundLoad(NoEngine::ConvertString(sound.path), sound.path);
	}
}

void Play(Effect effect) {
	const auto& sound = kSounds[static_cast<size_t>(effect)];
	NoEngine::Asset::SoundEffectPlay(sound.path, sound.volume);
}

}
