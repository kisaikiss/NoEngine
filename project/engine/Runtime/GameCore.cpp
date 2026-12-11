#include "GameCore.h"
#include "engine/Functions/ECS/System/PlayModeController.h"
#include "engine/Functions/ECS/System/PlayModeStaticState.h"
#include "engine/Window/WindowManager.h"
#include "engine/Functions/Debug/CrashHandler/ExportDump.h"
#include "engine/Functions/Debug/GraphicsResourceLeakChecker.h"
#include "engine/Functions/Particle/ParticleManager.h"
#include "engine/Runtime/GraphicsCore.h"
#include "engine/Runtime/Command/GraphicsContext.h"
#include "engine/Functions/Renderer/RenderPass/RenderPassScheduler.h"
#include "engine/Functions/Renderer/RaytracingManager.h"
#include "engine/Functions/Input/input.h"
#include "engine/Editor/Commands/EditorCommandOperator.h"
#include "engine/Assets/Audio/Audio.h"
#include "engine/Assets/AssetBrowserWindow.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Assets/Font/FontManager.h"

#ifdef USE_IMGUI
#include "engine/Editor/Panels/FrameProfiler.h"
#include "engine/Editor/Panels/ImGuiManager.h"
namespace {
NoEngine::ImGuiManager sImGuiManager;
}
#endif // USE_IMGUI

namespace NoEngine {
namespace GameCore {

namespace {
std::chrono::steady_clock::time_point sLastTickTime{ std::chrono::steady_clock::now() };

static float sElapsedTime = 0.f;
REGISTER_PLAY_MODE_STATIC(sElapsedTime);
}


void IGameApp::SetupRenderPass(RenderPassScheduler& renderPassScheduler) {
	CommonSetupRenderPass(renderPassScheduler);
	CommonSetupDebugRenderPass(renderPassScheduler);
}

bool IGameApp::Exit() {
	return Input::Keyboard::IsTrigger(VK_ESCAPE);
}

int RunApplication(std::unique_ptr<IGameApp> game) {
	// リソースリークチェッカー
	GraphicsResourceLeakChecker leakCheck;

	EngineInitialize();

	RenderPassScheduler renderPassScheduler;

	// ゲームアプリケーションの初期化を行います。
	game->Startup();
	game->SetupRenderPass(renderPassScheduler);
	renderPassScheduler.Compile();
#ifdef USE_IMGUI
	Editor::FrameProfiler frameProfiler;
#endif
	
	CalculateDeltaTime();
	// 終了コード(デバイスロスト等の異常終了時は 1)
	int exitCode = 0;
	// メインループ
	while (GraphicsCore::sWindowManager.ProcessMessage() == 0) {
#ifdef USE_IMGUI
		frameProfiler.BeginFrame();
#endif
		// デバイスが壊れていたら描画を続けずにループを抜ける(Release版でも有効)
		if (!GraphicsCore::CheckDeviceStatus()) {
			exitCode = 1;
			break;
		}

		UINT newWidth, newHeight;
		if (GraphicsCore::sWindowManager.GetMainWindow()->ConsumeResizeRequest(newWidth, newHeight)) {
			GraphicsCore::Resize(newWidth, newHeight);
			renderPassScheduler.Resize(newWidth, newHeight);
			Render::ResizeRaytracingDesc(newWidth, newHeight);
		}

		GraphicsContext& context = GraphicsContext::Begin();
		GraphicsCore::StartFrame(context);
		ComputeContext& ctx = ComputeContext::Begin(L"MainComputeContext", true);

		InputUpdate();

#ifdef USE_IMGUI
		sImGuiManager.BeginFrame();
		Editor::DrawAssetBrowserFolderWindow();
		Editor::DrawAssetBrowserWindow(game->GetRegistry());
#endif // USE_IMGUI

		float deltaTime = CalculateDeltaTime();
		sElapsedTime += deltaTime;
		AudioUpdate();
		game->Update(ctx, deltaTime);
		
		ctx.Finish(true);

		Editor::EditorCommandOperator::Update(deltaTime);
		renderPassScheduler.Render(context, game->GetRegistry());

#ifdef USE_IMGUI
		frameProfiler.Draw();
#endif
		Log::GetInstance().DrawImGuiWindow("Console");

		const bool presentSucceeded = GraphicsCore::EndFrame(context, renderPassScheduler.GetScreenDrawBuffer());
#ifdef USE_IMGUI
		frameProfiler.EndFrame();
#endif
		// Presentに失敗(デバイスロスト等)したら次のフレームを描画しない
		if (!presentSucceeded) {
			exitCode = 1;
			break;
		}
		if (game->Exit()) break;
	}

#ifdef USE_IMGUI
	frameProfiler.ReleaseGpuResources();
#endif
	game->Cleanup();
	EngineFinalize();

	return exitCode;
}

void EngineInitialize() {
	// 誰も捕捉しなかった場合に(Unhandled)、捕捉する関数を登録します。
	SetUnhandledExceptionFilter(ExportDump);

	//COM初期化
	HRESULT hr = CoInitializeEx(0, COINIT_MULTITHREADED);
	if (FAILED(hr)) {
		assert(false);
	}

	// ログを初期化します。
	Log::GetInstance().Initialize();
	Log::GetInstance().SetVerbosityLevel(VerbosityLevel::kDebug);

	// グラフィックス関連の基盤を初期化
	GraphicsCore::Initialize();

	
	InputInitialize();
	AudioInitialize();
	
	// 初期化に使うComputeContext
	ComputeContext& ctx = ComputeContext::Begin(L"InitializeComputeContext");
	ParticleManager::Initialize(ctx);
	ctx.Finish();

	AssetManager::CreateAddressableList();
	
#ifdef USE_IMGUI
	Editor::RefreshAssetBrowser();
	sImGuiManager.Initialize();
#endif // USE_IMGUI
}

void EngineFinalize() {
	Editor::EditorCommandOperator::Shutdown();
	ECS::PlayModeController::Shutdown();
#ifdef USE_IMGUI
	sImGuiManager.Shutdown();
#endif // USE_IMGUI
	ParticleManager::Shutdown();
	AudioShutdown();
	InputShutdown();
	FontManager::Shutdown();
	GraphicsCore::Shutdown();
	CoUninitialize();
}

float CalculateDeltaTime() {
	float deltaTime;
	{
		using namespace std::chrono;

		steady_clock::time_point tickTimePoint = steady_clock::now();
		duration<float> time_span = tickTimePoint - sLastTickTime;
		constexpr float kMaxDeltaTime = 1.0f / 15.0f; // 最低15FPS相当まで

		deltaTime = std::min(time_span.count(), kMaxDeltaTime);

		sLastTickTime = tickTimePoint;
	}
	return deltaTime;
}

float GetElapsedTime() {
	return sElapsedTime;
}

}
}
