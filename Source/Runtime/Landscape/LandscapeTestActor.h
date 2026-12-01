#pragma once

#include "GameFramework/Actor.h"
#include "LandscapeTestActor.generated.h"

UCLASS()
class ALandscapeTestActor : public AActor
{
	GENERATED_BODY()

public:
	ALandscapeTestActor();
	void BeginPlay() override;
};
