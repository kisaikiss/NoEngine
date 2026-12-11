#pragma once
#include "Event/IWindowEvent.h"
#include "WindowCore.h"
#include "WindowSize.h"

#include "../Runtime/Graphics/GraphicsSwapChain.h"
#include "engine/Runtime/GpuResource/PixelBuffer/ColorBuffer.h"
#include "engine/Runtime/GpuResource/PixelBuffer/DepthBuffer.h"

namespace NoEngine {

class Window {
public:

	~Window();

	/// <summary>
	/// サイズ変更モード
	/// </summary>
	enum class SizeChangeMode {
		kNone,           // サイズ変更不可
		kNormal,         // 自由変更
		kFixedAspect,    // アスペクト比固定
	};

	/// <summary>
	/// ウィンドウモード
	/// </summary>
	enum class WindowMode {
		kWindow,         // ウィンドウ
		kFullScreen,     // フルスクリーン
	};

	/// <summary>
	/// ウィンドウを生成します。
	/// </summary>
	/// <param name="windowProc">ウィンドウプロシージャ</param>
	/// <param name="title">ウィンドウタイトル</param>
	/// <param name="width">ウィンドウの幅</param>
	/// <param name="height">ウィンドウの高さ</param>
	/// <param name="iconPath">アイコンパス</param>
	void Create(WNDPROC windowProc, const std::wstring& title, uint32_t width, uint32_t height, const std::wstring& iconPath = L"");

	/// <summary>
	/// ウィンドウハンドルを取得
	/// </summary>
	/// <returns>ウィンドウハンドル</returns>
	[[nodiscard]]
	HWND GetWindowHandle() const noexcept { return core_.hwnd; }

	/// <summary>
	/// ウィンドウを破壊する
	/// </summary>
	void Destroy();

	/// <summary>
	/// プロセスメッセージ
	/// </summary>
	/// <returns>true == 失敗、false == 成功</returns>
	bool ProcessMessage();

	/// <summary>
	/// ウィンドウイベントを追加
	/// </summary>
	/// <param name="event">追加したいウィンドウイベント</param>
	void RegisterWindowEvent(std::unique_ptr<IWindowEvent> event);

	/// <summary>
	/// ウィンドウプロシージャ内で行うイベント
	/// </summary>
	/// <param name="msg"></param>
	/// <param name="wparam"></param>
	/// <param name="lparam"></param>
	/// <returns></returns>
	std::optional<LRESULT> HandleEvent(UINT msg, WPARAM wparam, LPARAM lparam);

	void CalculateAspectRatio();

	void OnResizeSignal(UINT width, UINT height);
	// メインループから呼ぶ用（あれば true を返してサイズを渡す）
	bool ConsumeResizeRequest(UINT& outWidth, UINT& outHeight);

	/// <summary>
	/// 死んでるかどうか
	/// </summary>
	/// <returns></returns>
	bool IsDead() const { return isDead_; }

	std::wstring GetTitleName() const { return core_.title; }
	float GetAspectRatio() const noexcept { return size_.aspectRatio; }
	SizeChangeMode GetSizeChangeMode() const noexcept { return sizeChangeMode_; }
	const WindowSize& GetWindowSize()noexcept { return size_; }
	WindowMode GetWindowMode() const noexcept { return windowMode_; }
	void SetSizeChangeMode(SizeChangeMode sizeChangeMode);
	void SetWindowMode(WindowMode windowMode);
	void SetWindowSize(UINT width, UINT height);

private:
	std::unordered_map<UINT,std::unique_ptr<IWindowEvent>> eventMap_;
	
	SizeChangeMode sizeChangeMode_ = SizeChangeMode::kNormal;
	WindowMode windowMode_ = WindowMode::kWindow;
	WindowSize size_;
	WindowSize preWindowSize_{};

	WindowCore core_;
	bool isDead_;

	UINT pendingWidth_ = 0;
	UINT pendingHeight_ = 0;
	bool hasResizeRequest_ = false;
	 
	void AdjustWindowSize();
};
}

