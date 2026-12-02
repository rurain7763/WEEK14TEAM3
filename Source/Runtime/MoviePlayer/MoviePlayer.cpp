#include "EnginePCH.h"
#include "MoviePlayer/MoviePlayer.h"

#include "Asset/AssetManager.h"
#include "Core/Misc/Paths.h"
#include "Core/Window.h"
#include "Engine/Engine.h"
#include "Launch/LaunchEngineLoop.h"
#include "Render/Swapchain.h"
#include "Render/Texture2D.h"
#include "Text/Font.h"
#include "UI/UIDrawList.h"
#include "UI/UIRenderer.h"
#include "UObject/CoreUObjectDelegates.h"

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
	LoadingScreenImage = nullptr;
	LoadingScreenFont = nullptr;
	bLoadingScreenEnabled = false;
	bIsMovieCurrentlyPlaying = false;
}

void FDefaultGameMoviePlayer::SetupLoadingScreen(const FLoadingScreenAttributes& InLoadingScreenAttributes)
{
	const FString& ImagePath = InLoadingScreenAttributes.ImagePath;
	bLoadingScreenEnabled = !ImagePath.empty();
	LoadingScreenImage = bLoadingScreenEnabled ? UAssetManager::Get().LoadTexture(ImagePath, false) : nullptr;
	LoadingScreenFont = bLoadingScreenEnabled ? UAssetManager::GetAssetByPath<UFont>("Engine/Fonts/Pretendard.json") : nullptr;
}

void FDefaultGameMoviePlayer::OnPreLoadMap(const FWorldContext& Context, const FString& LevelName)
{
	if (Context.WorldType == EWorldType::Game && bLoadingScreenEnabled && !bIsMovieCurrentlyPlaying)
		PlayMovie(LevelName);
}

void FDefaultGameMoviePlayer::OnPostLoadMap(UWorld*)
{
	// The next normal frame replaces the presented loading image.
	bIsMovieCurrentlyPlaying = false;
}

void FDefaultGameMoviePlayer::PlayMovie(const FString& LevelName)
{
	const FWindow* Window = EngineLoop->GetMainWindow();
	const HWND WindowHandle = Window ? Window->GetHandle() : nullptr;
	if (!WindowHandle || !IsWindowVisible(WindowHandle) || IsIconic(WindowHandle))
		return;

	const uint32 Width = EngineLoop->GetViewportWidth();
	const uint32 Height = EngineLoop->GetViewportHeight();
	const FSwapchain* Swapchain = EngineLoop->GetSwapchain();
	if (!Width || !Height || !Swapchain || !Swapchain->GetBackbuffer())
		return;

	const float W = static_cast<float>(Width);
	const float H = static_cast<float>(Height);
	const float Margin = H * 0.04f;
	const float CaptionHeight = H * 0.10f;
	const float ImageAreaHeight = H - CaptionHeight - Margin * 2.0f;

	FUIDrawList DrawList;
	DrawList.AddRect({0.0f, 0.0f, W, H}, FLinearColor(0.025f, 0.035f, 0.047f, 1.0f));
	if (LoadingScreenImage && LoadingScreenImage->GetWidth() && LoadingScreenImage->GetHeight() && W > Margin * 2.0f)
	{
		const float ImageWidth = static_cast<float>(LoadingScreenImage->GetWidth());
		const float ImageHeight = static_cast<float>(LoadingScreenImage->GetHeight());
		const float Scale = std::min((W - Margin * 2.0f) / ImageWidth, ImageAreaHeight / ImageHeight);
		const float DrawWidth = ImageWidth * Scale;
		const float DrawHeight = ImageHeight * Scale;
		DrawList.AddImage({(W - DrawWidth) * 0.5f, Margin + (ImageAreaHeight - DrawHeight) * 0.5f, DrawWidth, DrawHeight},
		                  LoadingScreenImage, FLinearColor(1.0f, 1.0f, 1.0f, 1.0f));
	}
	if (LoadingScreenFont)
	{
		const FString MapName = FPaths::ToUtf8(FPaths::FromUtf8(LevelName).stem());
		DrawList.AddText({0.0f, H - CaptionHeight - Margin * 0.5f, W, CaptionHeight},
		                 "Loading " + MapName, *LoadingScreenFont, FMath::Clamp(H * 0.032f, 16.0f, 32.0f),
		                 FLinearColor(0.90f, 0.94f, 0.96f, 1.0f), 1);
	}

	// DWM keeps this frame in the game window while LoadMap blocks the game thread.
	bIsMovieCurrentlyPlaying = true;
	EngineLoop->BeginBackbufferPass();
	UIRenderer->Render(DrawList, Width, Height);
	EngineLoop->EndBackbufferPass();
	EngineLoop->Present();
}
