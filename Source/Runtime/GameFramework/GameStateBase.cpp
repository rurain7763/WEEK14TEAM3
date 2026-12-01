#include "EnginePCH.h"
#include "GameFramework/GameStateBase.h"

#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"

void AGameStateBase::HandleBeginPlay()
{
	if (AWorldSettings* WorldSettings = GetWorld()->GetWorldSettings())
		WorldSettings->NotifyBeginPlay();
}
