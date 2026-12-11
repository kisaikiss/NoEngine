#pragma once

namespace NoEngine {
void AudioInitialize();
void AudioUpdate();
void AudioShutdown();

namespace Asset {
/// <summary>
/// 音声データ読み込み
/// </summary>
/// <param name="filePath">ファイルパス</param>
/// <param name="name">音声データ識別用の名前</param>
bool SoundLoad(const std::wstring& filePath, const std::string& name);

/// <summary>
/// 音声データアンロード
/// </summary>
/// <param name="name">音声データ識別用の名前</param>
void SoundUnload(const std::string& name);

/// <summary>
/// 音声データ再生(ループ再生する場合は停止する関数を呼ぶまでループし続ける)
/// </summary>
/// <param name="name">音声データ識別用の名前</param>
/// <param name="volume">音量</param>
/// <param name="isLoop">ループ再生するかどうか</param>
bool SoundPlay(const std::string& name, float volume, bool isLoop);

/// <summary>
/// 音声データを重なりを許して再生
/// </summary>
/// <param name="name">音声データ識別用の名前</param>
/// <param name="volume">音量</param>
void SoundEffectPlay(const std::string& name, float volume);

/// <summary>
/// 音声データ再生一時停止
/// </summary>
/// <param name="name">音声データ識別用の名前</param>
bool SoundStop(const std::string& name);

// 一時停止した Voice を、バッファを追加せずに再開する。
bool SoundResume(const std::string& name);

/// <summary>
/// 音声データ再生完全停止(次回再生するときは最初から)
/// </summary>
/// <param name="name">音声データ識別用の名前</param>
void SoundCompleteStop(const std::string& name);

/// <summary>
/// 全ての音声データを完全停止する(次回再生するときは最初から)
/// </summary>
void SoundAllCompleteStop();

/// <summary>
/// 音量のセッタ
/// </summary>
/// <param name="name">音声データ識別用の名前</param>
/// <param name="volume">音量</param>
void SetVolume(const std::string& name, float volume);

/// <summary>
/// 音楽のピッチ調節
/// </summary>
/// <param name="name">音声データ識別用の名前</param>
/// <param name="pitch">ピッチ</param>
void SetPitch(const std::string& name, float pitch);
}
}
