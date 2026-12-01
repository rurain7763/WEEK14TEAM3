#pragma once

#include "GameFramework/Actor.h"
#include "PlayerStart.generated.h"

UCLASS()
class APlayerStart : public AActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	FName PlayerStartTag;
};
