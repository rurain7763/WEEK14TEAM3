#pragma once

#include "Engine.h"
#include "Engine/GameSettings.h"
#include "MoviePlayer/MoviePlayer.h"

#include "UI/UIRenderer.h"
#include "UI/UIDrawList.h"
#include "GameEngine.generated.h"

class FGameViewportClient;

UCLASS()
class UGameEngine : public UEngine
{
	GENERATED_BODY()

	friend FDefaultGameMoviePlayer* GetMoviePlayer();

public:
	FEngineConfig GetConfig() const override;

	// Prepare the game instance, placeholder world and viewport.
	bool Init() override;
	// 시작 맵을 열고 BeginPlay를 호출한다.
	bool Start() override;
	void Tick(float DeltaTime) override;
	void PreExit() override;

protected:
	void PostLoadMap(FWorldContext& Context) override;

private:
	void UpdateMouseCursor(const UWorld* World);
	void DispatchInput(FGameViewportClient& Viewport, float DeltaTime);
	// 게임 뷰포트를 다시 그린다. UE의 UGameEngine::RedrawViewports에 해당한다.
	void RedrawViewports(FGameViewportClient& Viewport);

	// GetConfig(클래스 기본 객체에서 const로 불린다)와 Init이 각각 읽는다.
	mutable FGameSettings Settings;

	TUniquePtr<FUIRenderer> UIRenderer;
	FDefaultGameMoviePlayer MoviePlayer;
};