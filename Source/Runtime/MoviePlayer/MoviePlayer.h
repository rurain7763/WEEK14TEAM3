#pragma once

#include "Core/Delegate/Delegate.h"
#include "Core/EngineString.h"

struct FWorldContext;
class FEngineLoop;
class FUIRenderer;
class UFont;
class UTexture2D;
class UWorld;

struct FLoadingScreenAttributes
{
	FString ImagePath;
};

class FDefaultGameMoviePlayer
{
public:
	~FDefaultGameMoviePlayer();
	void Initialize(FEngineLoop& InEngineLoop, FUIRenderer& InUIRenderer);
	void Shutdown();
	void SetupLoadingScreen(const FLoadingScreenAttributes& InLoadingScreenAttributes);

private:
	void OnPreLoadMap(const FWorldContext& Context, const FString& LevelName);
	void OnPostLoadMap(UWorld* LoadedWorld);
	void PlayMovie(const FString& LevelName);

	FEngineLoop* EngineLoop = nullptr;
	FUIRenderer* UIRenderer = nullptr;
	UTexture2D* LoadingScreenImage = nullptr;
	UFont* LoadingScreenFont = nullptr;
	FDelegateHandle PreLoadMapHandle = 0;
	FDelegateHandle PostLoadMapHandle = 0;
	bool bLoadingScreenEnabled = false;
	bool bIsMovieCurrentlyPlaying = false;
};
