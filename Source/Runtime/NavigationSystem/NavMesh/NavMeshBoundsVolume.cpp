#include "EnginePCH.h"
#include "NavMeshBoundsVolume.h"
#include "NavigationSystem/NavigationSystem.h"
#include "Engine/World.h"
#include "UObject/Casts.h"

static UNavigationSystemV1* GetNavSys(const AActor& Actor)
{
	UWorld* World = Actor.GetWorld();
	return World ? Cast<UNavigationSystemV1>(World->GetNavigationSystem()) : nullptr;
}

void ANavMeshBoundsVolume::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	if (UNavigationSystemV1* NavSys = GetNavSys(*this))
	{
		NavSys->OnNavigationBoundsAdded(this);
	}
}

void ANavMeshBoundsVolume::PostUnregisterAllComponents()
{
	Super::PostUnregisterAllComponents();

	if (UNavigationSystemV1* NavSys = GetNavSys(*this))
	{
		NavSys->OnNavigationBoundsRemoved(this);
	}
}

void ANavMeshBoundsVolume::PostEditMove(const bool bFinished)
{
	Super::PostEditMove(bFinished);

	if (!bFinished)
	{
		return;
	}

	if (UNavigationSystemV1* NavSys = GetNavSys(*this))
	{
		NavSys->OnNavigationBoundsUpdated(this);
	}
}
