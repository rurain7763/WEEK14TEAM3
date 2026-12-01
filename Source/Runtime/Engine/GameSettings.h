#pragma once

#include <string>

#include "Core/Types.h"
#include "Core/EngineString.h"
#include "Render/SceneRenderOptions.h"

struct FGameMapsSettings
{
	const FString& GetGameDefaultMap() const { return GameDefaultMap; }
	const FString& GetGlobalDefaultGameMode() const { return GlobalDefaultGameMode; }

	static FGameMapsSettings Load();

private:
	FString GameDefaultMap = "Content/Scenes/Main.scene";
	FString GlobalDefaultGameMode = "AGameModeBase";
};

// Window and renderer settings for the packaged game.
struct FGameSettings
{
	std::wstring WindowTitle = L"Kurisu Engine";
	uint32 Width = 1600;
	uint32 Height = 900;
	bool bBorderless = false;
	bool bVSync = true;
	FString LoadingScreenImage = "Engine/Splash/KurisuSplash.png";

	FSceneRenderOptions RenderOptions;

	FGameSettings()
	{
		RenderOptions.DirectionalShadowMapSize = 1024;
		RenderOptions.PointShadowMapSize = 512;
		RenderOptions.SpotShadowMapSize = 512;
	}

	static FGameSettings Load(const FString& Path);
};
