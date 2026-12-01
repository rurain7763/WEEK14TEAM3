#pragma once

#include "Core/Delegate/Delegate.h"
#include "Core/EngineString.h"

struct FWorldContext;
class UWorld;

struct FLoadingScreenAttributes
{
	FString ImagePath;
};

class FDefaultGameMoviePlayer
{
public:
	~FDefaultGameMoviePlayer();
	void Initialize();
	void Shutdown();
	void SetupLoadingScreen(const FLoadingScreenAttributes& InLoadingScreenAttributes);

private:
	void OnPreLoadMap(const FWorldContext& Context, const FString& LevelName);
	void OnPostLoadMap(UWorld* LoadedWorld);

	FLoadingScreenAttributes LoadingScreenAttributes;
	FDelegateHandle PreLoadMapHandle = 0;
	FDelegateHandle PostLoadMapHandle = 0;
	bool bIsLoadingScreenVisible = false;
};
