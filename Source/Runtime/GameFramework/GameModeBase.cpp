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
	UWorld* World = GetWorld();
	UClass* ControllerClass = PlayerControllerClass;
	if (GetClass() == AGameModeBase::StaticClass() && !World->PlayerControllerClass.empty())
	{
		UClass* LegacyClass = FindClass(World->PlayerControllerClass);
		if (LegacyClass && LegacyClass->IsChildOf(APlayerController::StaticClass()))
			ControllerClass = LegacyClass;
		else
			KRS_LOG(Warning, "PlayerControllerClass '{}' is not a player controller class. Using the GameMode default.", World->PlayerControllerClass);
	}
	APlayerController* NewPlayer = Cast<APlayerController>(World->SpawnActor(
	    ControllerClass, NAME_None, &Transform, EObjectFlags::RF_Transient));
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
	TArray<APlayerStart*> UnOccupiedStartPoints;
	TArray<APlayerStart*> OccupiedStartPoints;
	UClass* PawnClass = GetDefaultPawnClassForController(Player);
	const APawn* PawnToFit = PawnClass ? Cast<APawn>(PawnClass->GetDefaultObject()) : nullptr;
	UWorld* World = GetWorld();
	for (ULevel* Level : GetWorld()->GetLevels())
	{
		for (AActor* Actor : Level->GetActors())
		{
			if (APlayerStart* PlayerStart = Cast<APlayerStart>(Actor))
			{
				FVector Location = PlayerStart->GetActorLocation();
				const FRotator Rotation = PlayerStart->GetActorRotation();
				if (!World->EncroachingBlockingGeometry(PawnToFit, Location, Rotation))
					UnOccupiedStartPoints.Add(PlayerStart);
				else if (World->FindTeleportSpot(PawnToFit, Location, Rotation))
					OccupiedStartPoints.Add(PlayerStart);
			}
		}
	}
	const auto& PlayerStarts = UnOccupiedStartPoints.IsEmpty() ? OccupiedStartPoints : UnOccupiedStartPoints;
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
	return SpawnDefaultPawnAtTransform(NewPlayer, SpawnTransform);
}

APawn* AGameModeBase::SpawnDefaultPawnAtTransform(APlayerController* NewPlayer, const FTransform& SpawnTransform)
{
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.ObjectFlags = EObjectFlags::RF_Transient;
	return GetWorld()->SpawnActor<APawn>(GetDefaultPawnClassForController(NewPlayer), SpawnTransform, SpawnParameters);
}

UClass* AGameModeBase::GetDefaultPawnClassForController(APlayerController* InController)
{
	return DefaultPawnClass;
}

void AGameModeBase::StartPlay()
{
	if (AGameStateBase* GameState = GetWorld()->GetGameState())
		GameState->HandleBeginPlay();
}
