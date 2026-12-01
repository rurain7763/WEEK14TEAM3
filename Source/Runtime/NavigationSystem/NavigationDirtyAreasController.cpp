#include "EnginePCH.h"
#include "NavigationDirtyAreasController.h"
#include "NavigationData.h"

void FNavigationDirtyAreasController::AddArea(const FBox& NewArea)
{
	if (!bCanAccumulateDirtyAreas || !NewArea.IsValid())
	{
		return;
	}

	DirtyAreas.Add(FNavigationDirtyArea(NewArea));
}

void FNavigationDirtyAreasController::Tick(const TArray<ANavigationData*>& NavDataSet)
{
	if (DirtyAreas.Num() == 0)
	{
		return;
	}

	// UE는 DirtyAreasUpdateFreq(기본 60Hz)로 묶어서 넘긴다. Kurisu는 매 Tick 넘긴다.
	for (ANavigationData* NavData : NavDataSet)
	{
		if (NavData)
		{
			NavData->RebuildDirtyAreas(DirtyAreas);
		}
	}

	DirtyAreas.Empty();
}
