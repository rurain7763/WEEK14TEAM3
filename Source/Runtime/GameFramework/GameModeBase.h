#pragma once

#include "GameFramework/Actor.h"
#include "GameModeBase.generated.h"

class APawn;
class APlayerController;
struct FURL;

UCLASS()
class AGameModeBase : public AActor
{
	GENERATED_BODY()

public:
	AGameModeBase();
	void PreInitializeComponents() override;

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) {}
	virtual void StartToLeaveMap() {}
	virtual void StartPlay();

	virtual APlayerController* Login(const FURL& URL);
	virtual bool SpawnPlayerFromSimulate(const FVector& NewLocation, const FRotator& NewRotation);
	virtual void PostLogin(APlayerController* NewPlayer);
	virtual void HandleStartingNewPlayer(APlayerController* NewPlayer);
	virtual void RestartPlayer(APlayerController* NewPlayer);
	virtual AActor* FindPlayerStart(APlayerController* Player, const FString& IncomingName = {});
	virtual AActor* ChoosePlayerStart(APlayerController* Player);
	virtual APawn* SpawnDefaultPawnFor(APlayerController* NewPlayer, AActor* StartSpot);
	virtual APawn* SpawnDefaultPawnAtTransform(APlayerController* NewPlayer, const FTransform& SpawnTransform);
	virtual UClass* GetDefaultPawnClassForController(APlayerController* InController);

protected:
	UClass* DefaultPawnClass = nullptr;
	UClass* PlayerControllerClass = nullptr;
	UClass* GameStateClass = nullptr;
};
