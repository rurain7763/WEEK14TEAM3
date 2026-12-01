#include "EnginePCH.h"
#include "Engine/GameInstance.h"

#include "Engine/Engine.h"
#include "Engine/GameSettings.h"
#include "NavigationSystem/NavigationSystemBase.h"
#include "Engine/LocalPlayer.h"
#include "UObject/UObjectHash.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"

void UGameInstance::Shutdown()
{
	for (ULocalPlayer* LocalPlayer : LocalPlayers)
	{
		if (APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld()))
			PlayerController->SetPlayer(nullptr);
		delete LocalPlayer;
	}
	LocalPlayers.Reset();
	WorldContext = nullptr;
}

UWorld* UGameInstance::GetWorld() const
{
	return WorldContext ? WorldContext->World() : nullptr;
}

bool UGameInstance::InitializeForPlayInEditor(int32 PIEInstance)
{
	UEngine* Engine = GetEngine();
	UWorld* EditorWorld = Engine ? Engine->GetEditorWorld() : nullptr;
	if (!EditorWorld || WorldContext)
		return false;

	FWorldContext* ExistingContext = Engine->GetWorldContextFromPIEInstance(PIEInstance);
	if (ExistingContext && ExistingContext->OwningGameInstance)
		return false;

	WorldContext = ExistingContext ? ExistingContext : &Engine->CreateNewWorldContext(EWorldType::PIE);
	WorldContext->PIEInstance = PIEInstance;
	WorldContext->OwningGameInstance = this;

	UWorld* NewWorld = Engine->CreatePIEWorldByDuplication(*WorldContext, EditorWorld);
	if (!NewWorld)
		return false;

	NewWorld->SetGameInstance(this);
	WorldContext->SetCurrentWorld(NewWorld);
	Init();
	return Engine->PostCreatePIEWorld(NewWorld);
}

bool UGameInstance::StartPlayInEditorGameInstance(const FString& MapName, ULocalPlayer* LocalPlayer)
{
	UWorld* PlayWorld = GetWorld();
	const FURL URL(nullptr, MapName, TRAVEL_Absolute);
	if (!PlayWorld || !PlayWorld->IsInitialized() || !PlayWorld->SetGameMode(URL))
		return false;

	PlayWorld->InitializeActorsForPlay(URL);
	FNavigationSystem::AddNavigationSystemToWorld(*PlayWorld);
	WorldContext->LastURL = URL;
	if (LocalPlayer && !LocalPlayer->SpawnPlayActor(URL, PlayWorld))
		return false;

	PlayWorld->BeginPlay();
	return true;
}

bool UGameInstance::InitializeStandalone()
{
	if (WorldContext || !GetEngine())
		return false;
	WorldContext = &GetEngine()->CreateNewWorldContext(EWorldType::Game);
	WorldContext->OwningGameInstance = this;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, FName("Untitled"));
	if (!World)
		return false;
	World->SetGameInstance(this);
	WorldContext->SetCurrentWorld(World);
	Init();
	return true;
}

bool UGameInstance::StartGameInstance()
{
	if (!WorldContext)
		return false;

	const FGameMapsSettings Settings = FGameMapsSettings::Load();
	const FString& GameDefaultMap = Settings.GetGameDefaultMap();
	FString Error;
	if (GetEngine()->Browse(*WorldContext, FURL(nullptr, GameDefaultMap, TRAVEL_Absolute), Error))
		return true;
	KRS_LOG(Error, "Failed to open startup map '{}': {}", GameDefaultMap, Error);
	return false;
}

ULocalPlayer* UGameInstance::CreateLocalPlayer()
{
	if (ULocalPlayer* LocalPlayer = GetFirstGamePlayer())
		return LocalPlayer;
	ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(this);
	if (LocalPlayer)
		LocalPlayers.Add(LocalPlayer);
	return LocalPlayer;
}

AGameModeBase* UGameInstance::CreateGameModeForURL(const FURL& URL, UWorld* InWorld)
{
	UClass* GameModeClass = nullptr;
	for (const FString& Option : URL.Op)
	{
		const size_t Separator = Option.find('=');
		if (Separator != FString::npos && FName(Option.substr(0, Separator)) == FName("Game"))
		{
			GameModeClass = FindClass(Option.substr(Separator + 1));
			break;
		}
	}
	if (!GameModeClass || !GameModeClass->IsChildOf(AGameModeBase::StaticClass()))
		if (const AWorldSettings* WorldSettings = InWorld->GetWorldSettings(); WorldSettings && !WorldSettings->DefaultGameMode.empty())
			GameModeClass = FindClass(WorldSettings->DefaultGameMode);
	if (!GameModeClass || !GameModeClass->IsChildOf(AGameModeBase::StaticClass()))
		GameModeClass = FindClass(FGameMapsSettings::Load().GetGlobalDefaultGameMode());
	if (!GameModeClass || !GameModeClass->IsChildOf(AGameModeBase::StaticClass()))
		GameModeClass = AGameModeBase::StaticClass();

	return Cast<AGameModeBase>(InWorld->SpawnActor(GameModeClass, NAME_None, nullptr, EObjectFlags::RF_Transient));
}

UEngine* UGameInstance::GetEngine() const
{
	return GEngine;
}
