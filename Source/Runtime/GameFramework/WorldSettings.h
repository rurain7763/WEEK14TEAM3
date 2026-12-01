#pragma once

#include "GameFramework/Actor.h"
#include "WorldSettings.generated.h"

UCLASS()
class AWorldSettings : public AActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	FString DefaultGameMode;

	void NotifyBeginPlay();
};
