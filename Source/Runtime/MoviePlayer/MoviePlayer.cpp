#include "EnginePCH.h"
#include "MoviePlayer/MoviePlayer.h"
#include "Core/SplashScreen.h"
#include "Engine/Engine.h"
#include "UObject/CoreUObjectDelegates.h"

FDefaultGameMoviePlayer::~FDefaultGameMoviePlayer()
{
	Shutdown();
}

void FDefaultGameMoviePlayer::Initialize()
{
	if (PreLoadMapHandle) return;
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMapWithContext.AddRaw(this, &FDefaultGameMoviePlayer::OnPreLoadMap);
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddRaw(this, &FDefaultGameMoviePlayer::OnPostLoadMap);
}

void FDefaultGameMoviePlayer::Shutdown()
{
	if (!PreLoadMapHandle) return;
	FCoreUObjectDelegates::PreLoadMapWithContext.Remove(PreLoadMapHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	PreLoadMapHandle = PostLoadMapHandle = 0;
	OnPostLoadMap(nullptr);
}

void FDefaultGameMoviePlayer::SetupLoadingScreen(const FLoadingScreenAttributes& InLoadingScreenAttributes)
{
	LoadingScreenAttributes = InLoadingScreenAttributes;
}

void FDefaultGameMoviePlayer::OnPreLoadMap(const FWorldContext& Context, const FString& LevelName)
{
	if (Context.WorldType != EWorldType::Game || LoadingScreenAttributes.ImagePath.empty() || FSplashScreen::IsShown())
		return;

	FSplashScreen::SetText("Loading " + LevelName);
	FSplashScreen::Show(GetModuleHandleW(nullptr), LoadingScreenAttributes.ImagePath, false);
	bIsLoadingScreenVisible = FSplashScreen::IsShown();
}

void FDefaultGameMoviePlayer::OnPostLoadMap(UWorld* LoadedWorld)
{
	if (!bIsLoadingScreenVisible) return;
	FSplashScreen::Hide();
	bIsLoadingScreenVisible = false;
}
