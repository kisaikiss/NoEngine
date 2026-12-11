#include "stdafx.h"
#include "Audio.h"

#include <xaudio2.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "Mf.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "Mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace NoEngine {

namespace {
struct SourceVoiceDeleter {
	void operator()(IXAudio2SourceVoice* voice) const { voice->DestroyVoice(); }
};

struct SoundData {
	std::wstring filePath;
	std::unique_ptr<WAVEFORMATEX, decltype(&CoTaskMemFree)> waveFormat{ nullptr, CoTaskMemFree };
	std::vector<BYTE> mediaData;
	// 再生ボイスは参照先の音声データより先に破棄する。
	std::unique_ptr<IXAudio2SourceVoice, SourceVoiceDeleter> sourceVoice;
	std::vector<std::unique_ptr<IXAudio2SourceVoice, SourceVoiceDeleter>> effectVoices;
};

Microsoft::WRL::ComPtr<IXAudio2> xAudio2;
IXAudio2MasteringVoice* masterVoice = nullptr;
std::map<std::string, SoundData> soundData;

SoundData* FindSound(const std::string& name) {
	const auto found = soundData.find(name);
	if (found != soundData.end()) return &found->second;

	LogDebug("Sound not loaded: " + name);
	return nullptr;
}

bool CheckAudioResult(HRESULT result, const char* operation, const std::string& name) {
	if (SUCCEEDED(result)) return true;
	LogWarning(std::string(operation) + " failed for '" + name + "' (HRESULT " + std::to_string(result) + ")");
	return false;
}

HRESULT DecodeSound(const std::wstring& filePath, SoundData& sound) {
	using Microsoft::WRL::ComPtr;
	constexpr DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
	ComPtr<IMFSourceReader> reader;
	HRESULT result = MFCreateSourceReaderFromURL(filePath.c_str(), nullptr, reader.GetAddressOf());
	if (FAILED(result)) return result;

	ComPtr<IMFMediaType> mediaType;
	result = MFCreateMediaType(mediaType.GetAddressOf());
	if (FAILED(result)) return result;
	result = mediaType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	if (FAILED(result)) return result;
	result = mediaType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
	if (FAILED(result)) return result;
	result = reader->SetCurrentMediaType(stream, nullptr, mediaType.Get());
	if (FAILED(result)) return result;
	result = reader->GetCurrentMediaType(stream, mediaType.ReleaseAndGetAddressOf());
	if (FAILED(result)) return result;

	WAVEFORMATEX* waveFormat = nullptr;
	result = MFCreateWaveFormatExFromMFMediaType(mediaType.Get(), &waveFormat, nullptr);
	sound.waveFormat.reset(waveFormat);
	if (FAILED(result)) return result;

	DWORD flags = 0;
	do {
		ComPtr<IMFSample> sample;
		result = reader->ReadSample(stream, 0, nullptr, &flags, nullptr, sample.GetAddressOf());
		if (FAILED(result)) return result;
		if (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) {
			return MF_E_INVALIDMEDIATYPE;
		}
		if (!sample) continue;

		ComPtr<IMFMediaBuffer> buffer;
		result = sample->ConvertToContiguousBuffer(buffer.GetAddressOf());
		if (FAILED(result)) return result;
		DWORD byteCount = 0;
		result = buffer->GetCurrentLength(&byteCount);
		if (FAILED(result)) return result;
		if (byteCount == 0) continue;

		const size_t offset = sound.mediaData.size();
		if (byteCount > XAUDIO2_MAX_BUFFER_BYTES - offset) return MF_E_INVALIDMEDIATYPE;
		sound.mediaData.resize(offset + byteCount);

		BYTE* bytes = nullptr;
		result = buffer->Lock(&bytes, nullptr, nullptr);
		if (FAILED(result)) return result;
		memcpy(sound.mediaData.data() + offset, bytes, byteCount);
		buffer->Unlock();
	} while (!(flags & MF_SOURCE_READERF_ENDOFSTREAM));

	return sound.mediaData.empty() ? MF_E_INVALIDMEDIATYPE : S_OK;
}

bool StartSound(IXAudio2SourceVoice& voice, const SoundData& sound,
	const std::string& name, float volume, bool loop) {
	XAUDIO2_BUFFER buffer{};
	buffer.pAudioData = sound.mediaData.data();
	buffer.Flags = XAUDIO2_END_OF_STREAM;
	buffer.AudioBytes = static_cast<UINT32>(sound.mediaData.size());
	buffer.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;

	return CheckAudioResult(voice.SetVolume(volume), "SetVolume", name)
		&& CheckAudioResult(voice.SubmitSourceBuffer(&buffer), "SubmitSourceBuffer", name)
		&& CheckAudioResult(voice.Start(), "Start", name);
}
}

void AudioInitialize() {
	MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET);
	HRESULT hr = XAudio2Create(&xAudio2, 0, XAUDIO2_DEFAULT_PROCESSOR);
	assert(SUCCEEDED(hr));
	hr = xAudio2->CreateMasteringVoice(&masterVoice);
	assert(SUCCEEDED(hr));
}

void AudioUpdate() {
	for (auto& [key, sound] : soundData) {
		std::erase_if(sound.effectVoices, [](const auto& voice) {
			XAUDIO2_VOICE_STATE state{};
			voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
			return state.BuffersQueued == 0;
		});
	}
}

void AudioShutdown() {
	soundData.clear();
	if (masterVoice) masterVoice->DestroyVoice();
	masterVoice = nullptr;
	xAudio2.Reset();
	MFShutdown();
	LogInfo("Audio Finalized\n");
}

namespace Asset {
bool SoundLoad(const std::wstring& filePath, const std::string& name) {
	if (filePath.empty() || name.empty() || !xAudio2) {
		LogWarning("Sound could not be loaded: " + name);
		return false;
	}
	if (const auto found = soundData.find(name); found != soundData.end()) {
		if (found->second.filePath == filePath) return true;
		LogWarning("Sound name is already taken: " + name);
		return false;
	}

	SoundData sound;
	sound.filePath = filePath;
	if (!CheckAudioResult(DecodeSound(filePath, sound), "SoundLoad", name)) return false;

	IXAudio2SourceVoice* voice = nullptr;
	if (!CheckAudioResult(xAudio2->CreateSourceVoice(&voice, sound.waveFormat.get()),
		"CreateSourceVoice", name)) return false;
	sound.sourceVoice.reset(voice);
	soundData.emplace(name, std::move(sound));
	return true;
}

void SoundUnload(const std::string& name) {
	soundData.erase(name);
}

bool SoundPlay(const std::string& name, float volume, bool isLoop) {
	auto* sound = FindSound(name);
	return sound && StartSound(*sound->sourceVoice, *sound, name, volume, isLoop);
}

void SoundEffectPlay(const std::string& name, float volume) {
	auto* sound = FindSound(name);
	if (!sound) return;

	IXAudio2SourceVoice* voice = nullptr;
	if (!CheckAudioResult(xAudio2->CreateSourceVoice(&voice, sound->waveFormat.get()),
		"CreateSourceVoice", name)) return;
	std::unique_ptr<IXAudio2SourceVoice, SourceVoiceDeleter> effectVoice(voice);
	if (StartSound(*voice, *sound, name, volume, false)) {
		sound->effectVoices.push_back(std::move(effectVoice));
	}
}

bool SoundStop(const std::string& name) {
	auto* sound = FindSound(name);
	return sound && CheckAudioResult(sound->sourceVoice->Stop(), "Stop", name);
}

bool SoundResume(const std::string& name) {
	auto* sound = FindSound(name);
	return sound && CheckAudioResult(sound->sourceVoice->Start(), "Resume", name);
}

void SoundCompleteStop(const std::string& name) {
	if (SoundStop(name)) {
		CheckAudioResult(soundData.at(name).sourceVoice->FlushSourceBuffers(), "FlushSourceBuffers", name);
	}
}

void SoundAllCompleteStop() {
	for (auto& [name, sound] : soundData) {
		sound.effectVoices.clear();
		if (CheckAudioResult(sound.sourceVoice->Stop(), "Stop", name)) {
			CheckAudioResult(sound.sourceVoice->FlushSourceBuffers(), "FlushSourceBuffers", name);
		}
	}
}

void SetVolume(const std::string& name, float volume) {
	if (auto* sound = FindSound(name)) sound->sourceVoice->SetVolume(volume);
}

void SetPitch(const std::string& name, float pitch) {
	if (auto* sound = FindSound(name)) sound->sourceVoice->SetFrequencyRatio(pitch);
}
}
}
