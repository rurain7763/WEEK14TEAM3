#pragma once

#include "Core/Delegate/Delegate.h"
#include "Core/EngineString.h"
#include "UI/UserWidget.h"

struct FWorldContext;
class FEngineLoop;
class FUIRenderer;
class UWorld;

struct FLoadingScreenAttributes
{
	// Transfers ownership of a widget that is independent of the world and viewport.
	TUniquePtr<UUserWidget> WidgetLoadingScreen;
	bool bWaitForManualStop = false;
	// Seconds from the first displayed frame. A negative value disables the minimum.
	float MinimumLoadingScreenDisplayTime = -1.0f;
};

class FDefaultGameMoviePlayer
{
public:
	FDefaultGameMoviePlayer();
	~FDefaultGameMoviePlayer();
	void Initialize(FEngineLoop& InEngineLoop, FUIRenderer& InUIRenderer);
	void Shutdown();
	void SetupLoadingScreen(FLoadingScreenAttributes InLoadingScreenAttributes);
	bool IsLoadingFinished() const { return LoadingIsDone; }

private:
	void OnPreLoadMap(const FWorldContext& Context, const FString& LevelName);
	void OnPostLoadMap(UWorld* LoadedWorld);
	bool PlayMovie();
	void WaitForMovieToFinish();
	bool DrawLoadingScreen();

	FEngineLoop* EngineLoop = nullptr;
	FUIRenderer* UIRenderer = nullptr;
	FDelegateHandle PreLoadMapHandle = 0;
	FDelegateHandle PostLoadMapHandle = 0;
	FLoadingScreenAttributes LoadingScreenAttributes;
	FLoadingScreenAttributes ActiveLoadingScreenAttributes;
	bool LoadingIsDone = true;
	double LastPlayTime = 0.0;
};

// Returns the active standalone game player, owned by UGameEngine.
FDefaultGameMoviePlayer* GetMoviePlayer();
