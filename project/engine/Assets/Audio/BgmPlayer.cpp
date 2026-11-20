#include "stdafx.h"
#include "BgmPlayer.h"
#include "Audio.h"
#include "engine/Utilities/Conversion/ConvertString.h"
#include <cmath>

namespace NoEngine {
BgmPlayer::~BgmPlayer() {
	Stop();
}

void BgmPlayer::Update(State state, const Component::BgmComponent* settings) {
	if (state == State::Stopped || !settings || settings->filePath.empty()) {
		Stop();
		return;
	}

	if (current_ && (current_->filePath != settings->filePath || current_->loop != settings->loop)) {
		Stop();
	}

	const float volume = std::isfinite(settings->volume) ? std::clamp(settings->volume, 0.0f, 1.0f) : 1.0f;
	if (!current_) {
		if (state == State::Paused) return;

		// 読み込みに失敗した設定も記録し、毎フレームの再試行を防ぐ。
		current_ = *settings;
		current_->volume = volume;
		const std::string name = "bgm:" + settings->filePath;
		if (Asset::SoundLoad(ConvertString(settings->filePath), name)) {
			if (Asset::SoundPlay(name, volume, settings->loop)) {
				soundName_ = name;
			} else {
				Asset::SoundUnload(name);
			}
		}
		return;
	}

	if (soundName_.empty()) return;
	if (current_->volume != volume) {
		Asset::SetVolume(soundName_, volume);
		current_->volume = volume;
	}

	if (state == State::Paused && !paused_) {
		if (Asset::SoundStop(soundName_)) paused_ = true;
		else Stop();
	} else if (state == State::Playing && paused_) {
		if (Asset::SoundResume(soundName_)) paused_ = false;
		else Stop();
	}
}

void BgmPlayer::Stop() {
	if (!soundName_.empty()) {
		// 専用 Voice の破棄で旧バッファを解放し、同じ曲も先頭から再生できるようにする。
		Asset::SoundUnload(soundName_);
		soundName_.clear();
	}
	current_.reset();
	paused_ = false;
}
}
