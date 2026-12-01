#pragma once

#include "GameFramework/Actor.h"
#include "GameStateBase.generated.h"

UCLASS()
class AGameStateBase : public AActor
{
	GENERATED_BODY()

public:
	virtual void HandleBeginPlay();
};
