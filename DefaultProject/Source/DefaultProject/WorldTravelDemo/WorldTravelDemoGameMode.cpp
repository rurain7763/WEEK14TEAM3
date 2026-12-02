#include "EnginePCH.h"
#include "WorldTravelDemo/WorldTravelDemoGameMode.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "MoviePlayer/MoviePlayer.h"
#include "UI/Image.h"
#include "UI/TextBlock.h"
#include "UObject/CoreUObjectDelegates.h"

namespace
{
	struct FTravelScreen
	{
		const char* URL;
		const char* ImagePath;
		const char* Title;
		const char* Description;
		FLinearColor Accent;
	};

	const FTravelScreen Arena{
	    "WorldTravelDemoArena", "UI/WorldTravelLoading/Arena.png",
	    "아레나", "바닥을 클릭해 NavMesh 경로를 따라 이동하세요.", {0.35f, 0.94f, 0.80f, 1.0f}};
	const FTravelScreen StationClear{
	    "WorldTravelDemoStation#Clear", "UI/WorldTravelLoading/StationClear.png",
	    "정거장 · 빈 시작점", "파란 패드의 PlayerStart에서 그대로 시작합니다.", {0.38f, 0.82f, 1.0f, 1.0f}};
	const FTravelScreen StationAdjust{
	    "WorldTravelDemoStation#Adjust", "UI/WorldTravelLoading/StationAdjust.png",
	    "정거장 · 겹친 시작점", "벽과 겹친 PlayerStart에서 빈 위치를 찾아 배치합니다.", {1.0f, 0.67f, 0.36f, 1.0f}};
	const FTravelScreen Missing{
	    "WorldTravelDemoMissing", "UI/WorldTravelLoading/Recovery.png",
	    "누락된 맵", "존재하지 않는 맵으로 전환을 시도합니다.", {1.0f, 0.74f, 0.42f, 1.0f}};
	const FTravelScreen Recovery{
	    nullptr, "UI/WorldTravelLoading/Recovery.png",
	    "아레나로 복구", "대상 맵을 열 수 없어 기본 맵으로 돌아갑니다.", {1.0f, 0.74f, 0.42f, 1.0f}};

	const FVector4 BottomBand{0.0f, 1.0f, 1.0f, 1.0f};

	class FWorldTravelLoadingWidget final : public UUserWidget
	{
	public:
		FWorldTravelLoadingWidget(FDefaultGameMoviePlayer& InMoviePlayer, const FTravelScreen& Screen, bool bRestart)
		    : MoviePlayer(InMoviePlayer), Accent(Screen.Accent)
		{
			auto* Canvas = NewObject<UCanvasPanel>();
			SetRootWidget(Canvas);

			auto* Background = AddImage(*Canvas, {0, 0, 1, 1}, {0, 0, 0, 0}, {1, 1, 1, 1});
			Background->TexturePath = Screen.ImagePath;
			Background->OnLoaded();
			AddImage(*Canvas, BottomBand, {0, -294, 0, 294}, {0.035f, 0.058f, 0.083f, 0.97f});
			AddImage(*Canvas, BottomBand, {0, -294, 0, 2}, {Accent.R, Accent.G, Accent.B, 0.65f});
			AddImage(*Canvas, BottomBand, {72, -104, 72, 1}, {0.79f, 0.87f, 0.95f, 0.22f});

			const FLinearColor White{0.96f, 0.98f, 1.0f, 1.0f};
			const FLinearColor Secondary{0.76f, 0.84f, 0.91f, 1.0f};
			AddText(*Canvas, {72, -266, 72, 28}, 23.0f, Accent, bRestart ? "현재 맵 다시 시작" : "월드 전환");
			AddText(*Canvas, {72, -229, 72, 70}, 61.0f, White, Screen.Title);
			AddText(*Canvas, {72, -150, 72, 36}, 29.0f, Secondary, Screen.Description);
			Status = AddText(*Canvas, {72, -84, 72, 48}, 29.0f, Secondary, "맵을 불러오는 중…");
		}

	protected:
		void NativeTick(float) override
		{
			if (MoviePlayer.IsLoadingFinished())
			{
				Status->SetText("로드 완료   ·   키 또는 마우스 버튼을 눌러 계속");
				Status->ColorAndOpacity = Accent;
			}
		}

	private:
		static UImage* AddImage(UCanvasPanel& Canvas, const FVector4& Anchors, const FVector4& Offsets, const FLinearColor& Color)
		{
			auto* Image = NewObject<UImage>();
			Image->Anchors = Anchors;
			Image->Offsets = Offsets;
			Image->ColorAndOpacity = Color;
			Canvas.AddChild(Image);
			return Image;
		}

		static UTextBlock* AddText(UCanvasPanel& Canvas, const FVector4& Offsets, float FontSize, const FLinearColor& Color, const char* Text)
		{
			auto* Block = NewObject<UTextBlock>();
			Block->Anchors = BottomBand;
			Block->Offsets = Offsets;
			Block->bAutoSize = false;
			Block->FontSize = FontSize;
			Block->ColorAndOpacity = Color;
			Block->SetText(Text);
			Canvas.AddChild(Block);
			return Block;
		}

		FDefaultGameMoviePlayer& MoviePlayer;
		FLinearColor Accent;
		UTextBlock* Status = nullptr;
	};

	void SetupLoadingScreen(FDefaultGameMoviePlayer& MoviePlayer, const FTravelScreen& Screen, bool bManualStop, bool bRestart = false)
	{
		FLoadingScreenAttributes Attributes;
		Attributes.WidgetLoadingScreen = MakeUnique<FWorldTravelLoadingWidget>(MoviePlayer, Screen, bRestart);
		Attributes.bWaitForManualStop = bManualStop;
		Attributes.MinimumLoadingScreenDisplayTime = 2.0f;
		MoviePlayer.SetupLoadingScreen(std::move(Attributes));
	}

	void SetupRecoveryOnLoadFailure()
	{
		// The failed transition tears down the demo GameMode before the notification.
		static FDelegateHandle PostLoadMapHandle = 0;
		auto& PostLoadMap = FCoreUObjectDelegates::PostLoadMapWithWorld;
		PostLoadMap.Remove(PostLoadMapHandle);
		PostLoadMapHandle = PostLoadMap.Add([](UWorld* LoadedWorld)
		{
			FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
			PostLoadMapHandle = 0;
			if (!LoadedWorld)
			{
				if (auto* MoviePlayer = GetMoviePlayer())
					SetupLoadingScreen(*MoviePlayer, Recovery, true);
			}
		});
	}
}

void AWorldTravelDemoGameMode::StartToLeaveMap()
{
	ATopDownGameMode::StartToLeaveMap();

	UWorld* World = GetWorld();
	auto* MoviePlayer = GetMoviePlayer();
	if (!MoviePlayer || !World || World->GetWorldType() != EWorldType::Game)
		return;

	const UGameInstance* GameInstance = World->GetGameInstance();
	const FWorldContext* Context = GameInstance ? GameInstance->GetWorldContext() : nullptr;
	if (!Context)
		return;

	for (const FTravelScreen* Screen : {&Arena, &StationClear, &StationAdjust, &Missing})
	{
		if (Context->TravelURL == Screen->URL)
		{
			const bool bMissing = Screen == &Missing;
			const bool bRestart = GameInstance->GetValue("WorldTravelDemo.Restart") != 0;
			SetupLoadingScreen(*MoviePlayer, *Screen, !bMissing, bRestart);
			if (bMissing)
				SetupRecoveryOnLoadFailure();
			return;
		}
	}
}
