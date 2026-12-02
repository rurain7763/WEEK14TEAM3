#include "EnginePCH.h"
#include "NavMeshPath.h"

float FNavMeshPath::GetTotalPathLength() const
{
	float Length = 0.f;
	for (int32 i = 1; i < PathPoints.Num(); ++i)
	{
		Length += (PathPoints[i].Location - PathPoints[i - 1].Location).Length();
	}
	return Length;
}

void FNavMeshPath::ResetForRepath()
{
	PathPoints.Empty();
	PathCorridor.Empty();
	PathCorridorCosts.Empty();
	bStringPulled = false;
	bIsPartial = false;
	bIsReady = false;
}
