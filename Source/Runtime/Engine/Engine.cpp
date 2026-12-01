#include "EnginePCH.h"
#include "Engine.h"
#include "UObject/CoreUObjectDelegates.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameSettings.h"
#include "NavigationSystem/NavigationSystemBase.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Core/Misc/Paths.h"
#include "Audio/AudioDevice.h"

#include "Serialization/JsonArchive.h"

UEngine* GEngine = nullptr;

namespace
{
	FString ResolveMapPath(const FString& MapName)
	{
		if (MapName.find_first_of("/\\") != FString::npos)
			return MapName;
		const bool bHasExtension = MapName.ends_with(".scene");
		return FPaths::ToUtf8(FPaths::ProjectScenesDir() / (MapName + (bHasExtension ? "" : ".scene")));
	}
}

bool UEngine::Init()
{
	// 모든 엔진 모드가 공통으로 쓰는 것만 여기서 준비한다. 월드와 뷰포트는 서브클래스의 Init이 만든다.
	InitializeAudioDevice(); // 실패해도 엔진은 계속 (UE도 장치가 없으면 Null 디바이스로 돈다)
	return true;
}

void UEngine::InitializeAudioDevice()
{
	MainAudioDevice = new FAudioDevice();
	if (!MainAudioDevice->Init())
	{
		KRS_LOG(Warning, "[Audio] No audio device. Sound disabled.");
		delete MainAudioDevice;
		MainAudioDevice = nullptr;
	}
}

void UEngine::ShutdownAudioDevice()
{
	if (!MainAudioDevice)
		return;
	MainAudioDevice->Teardown(); // 오디오 스레드 종료. 이후 USoundWave를 지워도 안전
	delete MainAudioDevice;
	MainAudioDevice = nullptr;
}

FWorldContext& UEngine::CreateNewWorldContext(EWorldType WorldType)
{
	FWorldContext* NewWorldContext = new FWorldContext();
	WorldList.Add(NewWorldContext);
	NewWorldContext->WorldType = WorldType;
	NewWorldContext->ContextHandle = FName("WorldContext_" + std::to_string(NextWorldContextHandle++));

	return *NewWorldContext;
}

FWorldContext* UEngine::GetWorldContextFromWorld(const UWorld* InWorld)
{
	if (!InWorld)
		return nullptr;
	for (FWorldContext& WorldContext : WorldList)
	{
		if (WorldContext.World() == InWorld)
		{
			return &WorldContext;
		}
	}
	return nullptr;
}

FWorldContext* UEngine::GetWorldContextFromType(EWorldType WorldType)
{
	for (FWorldContext& Context : WorldList)
		if (Context.WorldType == WorldType)
			return &Context;
	return nullptr;
}

FWorldContext* UEngine::GetWorldContextFromPIEInstance(int32 PIEInstance)
{
	for (FWorldContext& Context : WorldList)
		if (Context.WorldType == EWorldType::PIE && Context.PIEInstance == PIEInstance)
			return &Context;
	return nullptr;
}

UWorld* UEngine::GetEditorWorld() const
{
	for (const FWorldContext& Context : WorldList)
		if (Context.WorldType == EWorldType::Editor)
			return Context.World();
	return nullptr;
}

UWorld* UEngine::CreatePIEWorldByDuplication(FWorldContext& Context, UWorld* SourceWorld)
{
	return UWorld::GetDuplicatedWorldForPIE(SourceWorld);
}

bool UEngine::PostCreatePIEWorld(UWorld* World)
{
	return World->InitWorld();
}

bool UEngine::CreateGameViewport(FWorldContext& Context)
{
	Context.GameViewport = MakeShared<FGameViewportClient>();
	Context.GameViewport->Init(Context, Context.OwningGameInstance);
	return Context.GameViewport->SetupInitialLocalPlayer() != nullptr;
}

void UEngine::DestroyWorldContext(FWorldContext& Context)
{
	for (int32 Index = 0; Index < WorldList.Num(); ++Index)
	{
		if (&WorldList[Index] == &Context)
		{
			Context.SetCurrentWorld(nullptr);
			WorldList.RemoveAt(Index);
			return;
		}
	}
}

void UEngine::DestroyLocalPlayerActors(FWorldContext& Context)
{
	UWorld* World = Context.World();
	UGameInstance* GameInstance = Context.OwningGameInstance;
	if (!World || !GameInstance)
		return;

	for (ULocalPlayer* LocalPlayer : GameInstance->GetLocalPlayers())
		if (APlayerController* PlayerController = LocalPlayer->GetPlayerController(World))
		{
			World->DestroyActor(PlayerController->GetPawn());
			World->DestroyActor(PlayerController);
			LocalPlayer->SetPlayerController(nullptr);
		}
}

void UEngine::ShutdownWorld(FWorldContext& Context, EEndPlayReason::Type EndPlayReason)
{
	UWorld* World = Context.World();
	if (World)
		World->BeginTearingDown();

	const bool bEndingPIE = EndPlayReason == EEndPlayReason::EndPlayInEditor;
	if (bEndingPIE)
	{
		if (Context.GameViewport)
			Context.GameViewport->Reset();
		DestroyLocalPlayerActors(Context);
	}
	if (World)
		World->EndPlay(EndPlayReason);
	if (!bEndingPIE && Context.GameViewport)
		Context.GameViewport->Reset();

	UGameInstance* GameInstance = Context.OwningGameInstance;
	if (GameInstance)
		GameInstance->Shutdown();
	Context.GameViewport.reset();
	CleanupWorld(Context);
	Context.OwningGameInstance = nullptr;
	delete GameInstance;
	DestroyWorldContext(Context);
}

void UEngine::CleanupWorld(FWorldContext& Context)
{
	if (UWorld* World = Context.World())
	{
		World->CleanupWorld();
		if (MainAudioDevice)
			MainAudioDevice->Flush(World);
		Context.SetCurrentWorld(nullptr);
		delete World;
	}
}

void UEngine::DestroyWorld(UWorld* InWorld, EEndPlayReason::Type EndPlayReason)
{
	if (!InWorld)
		return;

	InWorld->BeginTearingDown();
	InWorld->EndPlay(EndPlayReason);
	if (FWorldContext* Context = GetWorldContextFromWorld(InWorld))
	{
		CleanupWorld(*Context);
		return;
	}
	InWorld->CleanupWorld();
	if (MainAudioDevice)
		MainAudioDevice->Flush(InWorld);
	delete InWorld;
}

void UEngine::SetClientTravel(UWorld* InWorld, const FString& NextURL, ETravelType InTravelType)
{
	if (!InWorld || !InWorld->IsGameWorld() || InWorld->IsTearingDown())
		return;

	if (FWorldContext* Context = GetWorldContextFromWorld(InWorld))
	{
		Context->TravelURL = NextURL;
		Context->TravelType = InTravelType;
	}
}

void UEngine::TickWorldTravel(FWorldContext& Context)
{
	if (Context.TravelURL.empty())
		return;

	if (UWorld* World = Context.World())
		if (AGameModeBase* GameMode = World->GetAuthGameMode())
			GameMode->StartToLeaveMap();

	const FURL URL(&Context.LastURL, Context.TravelURL, Context.TravelType);
	FString Error;
	if (!Browse(Context, URL, Error))
	{
		KRS_LOG(Error, "Client travel to '{}' failed: {}", URL.Map, Error);
		if (!Context.World())
			BrowseToDefaultMap(Context);
	}
}

bool UEngine::Browse(FWorldContext& Context, FURL URL, FString& Error)
{
	Context.TravelURL.clear();
	if (!URL.Valid || !Context.OwningGameInstance ||
	    (Context.WorldType != EWorldType::Game && Context.WorldType != EWorldType::PIE))
	{
		Error = "Invalid local map URL or world context.";
		return false;
	}
	return LoadMap(Context, URL, Error);
}

bool UEngine::MakeSureMapNameIsValid(const FString& MapName) const
{
	const FString MapPath = ResolveMapPath(MapName);
	std::error_code Error;
	return std::filesystem::is_regular_file(FPaths::FromUtf8(FPaths::ResolveContentPath(MapPath)), Error);
}

void UEngine::BrowseToDefaultMap(FWorldContext& Context)
{
	const FURL URL(nullptr, FGameMapsSettings::Load().GetGameDefaultMap(), TRAVEL_Absolute);
	FString Error;
	if (!Browse(Context, URL, Error))
	{
		KRS_LOG(Error, "Failed to load default map '{}': {}", URL.Map, Error);
		// Keep the context usable when even the configured default map cannot be opened.
		Context.SetCurrentWorld(UWorld::CreateWorld(Context.WorldType, false));
		if (Context.GameViewport)
			Context.GameViewport->SetWorld(Context.World());
		PostLoadMap(Context);
	}
}

bool UEngine::LoadMap(FWorldContext& Context, const FURL& URL, FString& Error)
{
	struct FPostLoadMapCaller
	{
		UWorld* LoadedWorld = nullptr;
		~FPostLoadMapCaller() { FCoreUObjectDelegates::PostLoadMapWithWorld.Broadcast(LoadedWorld); }
	} PostLoadMapCaller;
	FCoreUObjectDelegates::PreLoadMapWithContext.Broadcast(Context, URL.Map);
	if (UWorld* OldWorld = Context.World())
	{
		PreLoadMap(Context);
		OldWorld->BeginTearingDown();
		if (Context.GameViewport)
		{
			Context.GameViewport->ClearViewportWidgets();
			Context.GameViewport->SetWorld(nullptr);
		}

		DestroyLocalPlayerActors(Context);
		OldWorld->EndPlay(EEndPlayReason::LevelTransition);
		CleanupWorld(Context);
	}

	const FString MapPath = ResolveMapPath(URL.Map);
	UWorld* NewWorld = UWorld::CreateWorld(Context.WorldType, true, NAME_None, nullptr, true);
	if (!NewWorld || !FJsonArchive::LoadWorld(NewWorld, MapPath))
	{
		DestroyWorld(NewWorld);
		Error = "Unable to read the scene file.";
		return false;
	}

	NewWorld->SetGameInstance(Context.OwningGameInstance);
	Context.SetCurrentWorld(NewWorld);
	if (Context.GameViewport)
		Context.GameViewport->SetWorld(NewWorld);

	const bool bInitialized = Context.WorldType == EWorldType::PIE
	    ? PostCreatePIEWorld(NewWorld)
	    : NewWorld->InitWorld();
	if (bInitialized && NewWorld->SetGameMode(URL))
	{
		NewWorld->InitializeActorsForPlay(URL);
		FNavigationSystem::AddNavigationSystemToWorld(*NewWorld);
		Context.LastURL = URL;

		bool bSpawnedPlayers = true;
		for (ULocalPlayer* LocalPlayer : Context.OwningGameInstance->GetLocalPlayers())
		{
			if (!LocalPlayer->SpawnPlayActor(URL, NewWorld))
			{
				bSpawnedPlayers = false;
				break;
			}
		}
		if (bSpawnedPlayers)
		{
			NewWorld->BeginPlay();
			PostLoadMap(Context);
			PostLoadMapCaller.LoadedWorld = NewWorld;
			KRS_LOG(Info, "Map loaded: {}", MapPath);
			return true;
		}
	}

	if (Context.GameViewport)
	{
		Context.GameViewport->ClearViewportWidgets();
		Context.GameViewport->SetWorld(nullptr);
	}
	NewWorld->BeginTearingDown();
	DestroyLocalPlayerActors(Context);
	NewWorld->EndPlay(EEndPlayReason::LevelTransition);
	CleanupWorld(Context);
	Error = "Unable to initialize the destination world.";
	return false;
}

void FWorldContext::AddRef(UWorld*& WorldPtr)
{
	if (!ExternalReferences.Contains(&WorldPtr))
		ExternalReferences.Add(&WorldPtr);
	WorldPtr = ThisCurrentWorld;
}

void FWorldContext::SetCurrentWorld(UWorld* World)
{
	UWorld* OldWorld = ThisCurrentWorld;
	for (UWorld** WorldPtr : ExternalReferences)
		if (*WorldPtr == OldWorld)
			*WorldPtr = World;

	ThisCurrentWorld = World;
	if (OwningGameInstance)
		OwningGameInstance->OnWorldChanged(OldWorld, ThisCurrentWorld);
}
