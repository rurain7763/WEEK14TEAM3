#include "EnginePCH.h"
#include "MoviePlayer/MoviePlayer.h"

#include "Core/CoreGlobals.h"
#include "Input/InputSystem.h"
#include "Core/Window.h"
#include "Core/Windows/WindowsPlatformTime.h"
#include "Engine/GameEngine.h"
#include "Launch/LaunchEngineLoop.h"
#include "Render/Swapchain.h"
#include "UI/UIDrawList.h"
#include "UI/UIRenderer.h"
#include "UObject/CoreUObjectDelegates.h"
#include <algorithm>
#include <cmath>

FDefaultGameMoviePlayer* GetMoviePlayer()
{
	UGameEngine* GameEngine = Cast<UGameEngine>(GEngine);
	return GameEngine ? &GameEngine->MoviePlayer : nullptr;
}

FDefaultGameMoviePlayer::FDefaultGameMoviePlayer() = default;

FDefaultGameMoviePlayer::~FDefaultGameMoviePlayer()
{
	Shutdown();
}

void FDefaultGameMoviePlayer::Initialize(FEngineLoop& InEngineLoop, FUIRenderer& InUIRenderer)
{
	if (PreLoadMapHandle)
		return;

	EngineLoop = &InEngineLoop;
	UIRenderer = &InUIRenderer;
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMapWithContext.AddRaw(this, &FDefaultGameMoviePlayer::OnPreLoadMap);
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddRaw(this, &FDefaultGameMoviePlayer::OnPostLoadMap);
}

void FDefaultGameMoviePlayer::Shutdown()
{
	if (PreLoadMapHandle)
	{
		FCoreUObjectDelegates::PreLoadMapWithContext.Remove(PreLoadMapHandle);
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
		PreLoadMapHandle = PostLoadMapHandle = 0;
	}
	EngineLoop = nullptr;
	UIRenderer = nullptr;
	LoadingScreenAttributes = {};
	ActiveLoadingScreenAttributes = {};
	LoadingIsDone = true;
}

void FDefaultGameMoviePlayer::SetupLoadingScreen(FLoadingScreenAttributes InLoadingScreenAttributes)
{
	UUserWidget* Widget = InLoadingScreenAttributes.WidgetLoadingScreen.get();
	if (Widget && Widget->IsInViewport())
	{
		// The viewport already owns this widget.
		InLoadingScreenAttributes.WidgetLoadingScreen.release();
		KRS_LOG(Warning, "MoviePlayer: loading screen widget is already in a viewport");
		return;
	}
	if (Widget && Widget->GetOwningWorld())
	{
		KRS_LOG(Warning, "MoviePlayer: loading screen widget must be independent of the world");
		return;
	}

	LoadingScreenAttributes = std::move(InLoadingScreenAttributes);
}

void FDefaultGameMoviePlayer::OnPreLoadMap(const FWorldContext& Context, const FString&)
{
	if (Context.WorldType == EWorldType::Game)
		PlayMovie();
}

void FDefaultGameMoviePlayer::OnPostLoadMap(UWorld* LoadedWorld)
{
	if (!ActiveLoadingScreenAttributes.WidgetLoadingScreen)
		return;

	if (LoadedWorld)
		WaitForMovieToFinish();
	LoadingIsDone = true;

	ActiveLoadingScreenAttributes = {};
}

bool FDefaultGameMoviePlayer::PlayMovie()
{
	if (!LoadingScreenAttributes.WidgetLoadingScreen || ActiveLoadingScreenAttributes.WidgetLoadingScreen)
		return false;

	ActiveLoadingScreenAttributes = std::move(LoadingScreenAttributes);
	LoadingScreenAttributes = {};
	LoadingIsDone = false;
	if (DrawLoadingScreen())
	{
		LastPlayTime = FPlatformTime::Seconds();
		return true;
	}

	LoadingScreenAttributes = std::move(ActiveLoadingScreenAttributes);
	ActiveLoadingScreenAttributes = {};
	LoadingIsDone = true;
	return false;
}

void FDefaultGameMoviePlayer::WaitForMovieToFinish()
{
	const bool bWaitForManualStop = ActiveLoadingScreenAttributes.bWaitForManualStop;
	const float MinimumDisplayTime = ActiveLoadingScreenAttributes.MinimumLoadingScreenDisplayTime;
	const double MinimumDisplayEndTime = LastPlayTime + (std::isfinite(MinimumDisplayTime) ? MinimumDisplayTime : -1.0f);
	if (IsEngineExitRequested() || (!bWaitForManualStop && FPlatformTime::Seconds() >= MinimumDisplayEndTime))
		return;

	FWindow* Window = EngineLoop->GetMainWindow();
	const HWND WindowHandle = Window->GetHandle();
	bool bRunning = true;
	bool bAcceptInput = false;
	bool bConfirmed = false;
	UINT ReleaseMessage = 0;
	WPARAM ConfirmKey = 0;

	const auto ConsumeInput = [&](const MSG& Message)
	{
		if (Message.hwnd != WindowHandle)
			return false;

		UINT ButtonRelease = 0;
		switch (Message.message)
		{
		case WM_KEYDOWN:
			if (!(Message.lParam & (1L << 30)))
				ButtonRelease = WM_KEYUP;
			break;
		case WM_LBUTTONDOWN: ButtonRelease = WM_LBUTTONUP; break;
		case WM_RBUTTONDOWN: ButtonRelease = WM_RBUTTONUP; break;
		case WM_MBUTTONDOWN: ButtonRelease = WM_MBUTTONUP; break;
		case WM_KEYUP:
		case WM_LBUTTONUP:
		case WM_RBUTTONUP:
		case WM_MBUTTONUP:
			if (Message.message == ReleaseMessage &&
			    (ReleaseMessage != WM_KEYUP || Message.wParam == ConfirmKey))
				bConfirmed = true;
			break;
		case WM_CHAR:
		case WM_MOUSEWHEEL:
		case WM_MOUSEHWHEEL:
			break;
		case WM_KILLFOCUS:
			ReleaseMessage = 0;
			return false;
		default:
			return false;
		}

		if (bAcceptInput && !ReleaseMessage && ButtonRelease)
		{
			ReleaseMessage = ButtonRelease;
			ConfirmKey = Message.wParam;
		}
		return true;
	};

	// Keep the loading frame visible until the minimum has elapsed. Early input is discarded.
	Window->ProcessMessage(bRunning, ConsumeInput);
	while (bRunning && !IsEngineExitRequested())
	{
		const double RemainingSeconds = MinimumDisplayEndTime - FPlatformTime::Seconds();
		if (RemainingSeconds <= 0.0)
			break;

		const DWORD WaitMs = static_cast<DWORD>(std::ceil(std::min(RemainingSeconds * 1000.0, 100.0)));
		MsgWaitForMultipleObjectsEx(0, nullptr, WaitMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
		Window->ProcessMessage(bRunning, ConsumeInput);
	}

	// Give the widget the completed state before accepting fresh confirmation input.
	LoadingIsDone = true;
	if (bWaitForManualStop && bRunning && !IsEngineExitRequested() && DrawLoadingScreen())
	{
		Window->ProcessMessage(bRunning, ConsumeInput);
		// Confirm on release so the key cannot repeat into gameplay.
		bAcceptInput = true;
		while (bRunning && !bConfirmed && !IsEngineExitRequested())
		{
			MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
			Window->ProcessMessage(bRunning, ConsumeInput);
		}
	}

	FInputSystem::ClearAllStates();
	FInputSystem::UpdateInputStates();
	if (!bRunning)
		RequestEngineExit("main window closed during map loading");
}

bool FDefaultGameMoviePlayer::DrawLoadingScreen()
{
	const FWindow* Window = EngineLoop->GetMainWindow();
	const HWND WindowHandle = Window ? Window->GetHandle() : nullptr;
	if (!WindowHandle || !IsWindowVisible(WindowHandle) || IsIconic(WindowHandle))
		return false;

	const uint32 Width = EngineLoop->GetViewportWidth();
	const uint32 Height = EngineLoop->GetViewportHeight();
	const FSwapchain* Swapchain = EngineLoop->GetSwapchain();
	if (!Width || !Height || !Swapchain || !Swapchain->GetBackbuffer())
		return false;

	const float W = static_cast<float>(Width);
	const float H = static_cast<float>(Height);
	UUserWidget& Widget = *ActiveLoadingScreenAttributes.WidgetLoadingScreen;
	FUIDrawList DrawList;
	DrawList.AddRect({0.0f, 0.0f, W, H}, FLinearColor(0.025f, 0.035f, 0.047f, 1.0f));
	Widget.Arrange({{0.0f, 0.0f, W, H}, H / 1080.0f});
	Widget.Tick(0.0f);
	Widget.Paint(DrawList, 1.0f);

	// DWM keeps this frame in the game window while LoadMap blocks the game thread.
	EngineLoop->BeginBackbufferPass();
	UIRenderer->Render(DrawList, Width, Height);
	EngineLoop->EndBackbufferPass();
	EngineLoop->Present();
	return true;
}
