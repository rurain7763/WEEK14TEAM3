#include "EnginePCH.h"
#include "GameFramework/GameModeBase.h"

#include "Engine/EngineTypes.h"
#include "Engine/Level.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/MyPlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/GameStateBase.h"
#include <random>

AGameModeBase::AGameModeBase()
{
	DefaultPawnClass = ADefaultPawn::StaticClass();
	PlayerControllerClass = AMyPlayerController::StaticClass();
	GameStateClass = AGameStateBase::StaticClass();
}

void AGameModeBase::PreInitializeComponents()
{
	Super::PreInitializeComponents();
	AGameStateBase* GameState = Cast<AGameStateBase>(GetWorld()->SpawnActor(
	    GameStateClass, NAME_None, nullptr, EObjectFlags::RF_Transient));
	GetWorld()->SetGameState(GameState);
}

APlayerController* AGameModeBase::Login(const FURL& URL)
{
	AActor* StartSpot = FindPlayerStart(nullptr, URL.Portal);
	const FTransform Transform = StartSpot
	    ? FTransform(StartSpot->GetActorRotation(), StartSpot->GetActorLocation())
	    : FTransform::Identity;
	APlayerController* NewPlayer = Cast<APlayerController>(GetWorld()->SpawnActor(
	    PlayerControllerClass, NAME_None, &Transform, EObjectFlags::RF_Transient));
	if (NewPlayer)
		NewPlayer->StartSpot = StartSpot;
	return NewPlayer;
}

bool AGameModeBase::SpawnPlayerFromSimulate(const FVector& NewLocation, const FRotator& NewRotation)
{
	UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World->GetGameInstance();
	ULocalPlayer* LocalPlayer = GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr;
	if (!LocalPlayer)
		return false;
	if (!LocalPlayer->GetPlayerController(World) && !LocalPlayer->SpawnPlayActor(World->GetURL(), World))
		return false;

	APlayerController* PlayerController = LocalPlayer->GetPlayerController(World);
	APawn* Pawn = PlayerController->GetPawn();
	if (Pawn && Pawn->HasAnyFlags(EObjectFlags::RF_Transient) &&
	    (!PlayerController->StartSpot || Cast<AWorldSettings>(PlayerController->StartSpot)))
	{
		if (USceneComponent* RootComponent = Pawn->GetRootComponent())
			RootComponent->SetWorldLocationAndRotation(NewLocation, NewRotation, true);
		PlayerController->SetControlRotation(NewRotation);
	}
	return Pawn != nullptr;
}

void AGameModeBase::PostLogin(APlayerController* NewPlayer)
{
	HandleStartingNewPlayer(NewPlayer);
}

void AGameModeBase::HandleStartingNewPlayer(APlayerController* NewPlayer)
{
	RestartPlayer(NewPlayer);
}

void AGameModeBase::RestartPlayer(APlayerController* NewPlayer)
{
	if (!NewPlayer)
		return;

	NewPlayer->StartSpot = FindPlayerStart(NewPlayer);
	if (!NewPlayer->GetPawn())
	{
		if (APawn* Pawn = SpawnDefaultPawnFor(NewPlayer, NewPlayer->StartSpot))
		{
			NewPlayer->Possess(Pawn);
		}
		else
		{
			KRS_LOG(Warning, "RestartPlayer: failed to spawn the default pawn.");
		}
	}
}

AActor* AGameModeBase::FindPlayerStart(APlayerController* Player, const FString& IncomingName)
{
	if (!IncomingName.empty())
	{
		const FName IncomingPlayerStartTag(IncomingName);
		for (ULevel* Level : GetWorld()->GetLevels())
			for (AActor* Actor : Level->GetActors())
				if (APlayerStart* PlayerStart = Cast<APlayerStart>(Actor);
				    PlayerStart && PlayerStart->PlayerStartTag == IncomingPlayerStartTag)
					return PlayerStart;
	}
	if (Player && Player->StartSpot)
		return Player->StartSpot;
	if (AActor* StartSpot = ChoosePlayerStart(Player))
		return StartSpot;
	return GetWorld()->GetWorldSettings();
}

AActor* AGameModeBase::ChoosePlayerStart(APlayerController* Player)
{
	TArray<APlayerStart*> PlayerStarts;
	for (ULevel* Level : GetWorld()->GetLevels())
	{
		for (AActor* Actor : Level->GetActors())
		{
			if (APlayerStart* PlayerStart = Cast<APlayerStart>(Actor))
				PlayerStarts.Add(PlayerStart);
		}
	}
	if (PlayerStarts.IsEmpty())
		return nullptr;

	static std::mt19937 Random(std::random_device{}());
	std::uniform_int_distribution<int32> Pick(0, PlayerStarts.Num() - 1);
	return PlayerStarts[Pick(Random)];
}

APawn* AGameModeBase::SpawnDefaultPawnFor(APlayerController* NewPlayer, AActor* StartSpot)
{
	const FTransform SpawnTransform = StartSpot
	    ? FTransform(FRotator(0.0f, StartSpot->GetActorRotation().Yaw, 0.0f), StartSpot->GetActorLocation())
	    : FTransform::Identity;
	return Cast<APawn>(GetWorld()->SpawnActor(DefaultPawnClass, NAME_None, &SpawnTransform, EObjectFlags::RF_Transient));
}

void AGameModeBase::StartPlay()
{
	if (AGameStateBase* GameState = GetWorld()->GetGameState())
		GameState->HandleBeginPlay();
}
