#pragma once

#include "Window.h"
#include "engine/Runtime/Command/GraphicsContext.h"


namespace NoEngine {
/// <summary>
/// ウィンドウを管理するクラス
/// </summary>
class WindowManager final {
public:
	Window* Create(const std::wstring& title, uint32_t width, uint32_t height, const std::wstring& iconPath = L"resources/engine/noicon.ico");

	void Shutdown();

	bool ProcessMessage();

	void SetMainWindowName(const std::wstring& title);

	Window* GetWindow(const std::wstring& windowTitle);

	Window* GetMainWindow();

private:
	bool isDead_ = false;
};

}
