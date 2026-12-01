#include "EnginePCH.h"
#include "GameFramework/WorldSettings.h"

#include "Engine/World.h"

void AWorldSettings::NotifyBeginPlay()
{
	GetWorld()->NotifyBeginPlay();
}
