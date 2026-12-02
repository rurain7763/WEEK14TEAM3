#pragma once

#include "Math/Vector.h"
#include "Math/Box.h"

// UE: NavigationSystem/Public/NavMesh/RecastHelpers.h
// Unreal (X 앞, Y 오른쪽, Z 위) ↔ Recast (Y 위) 좌표 변환. RecastGeometryExport::ConvertCoordDataToRecast와 같은 규칙이다.

// (x, y, z) → (-x, z, -y)
inline FVector Unreal2RecastPoint(const FVector& UnrealPoint)
{
	return FVector(-UnrealPoint.X, UnrealPoint.Z, -UnrealPoint.Y);
}

inline FVector Unreal2RecastPoint(const float* UnrealPoint)
{
	return FVector(-UnrealPoint[0], UnrealPoint[2], -UnrealPoint[1]);
}

// 축 부호가 뒤집히므로 두 꼭짓점을 변환한 뒤 Min/Max를 다시 고른다
inline FBox Unreal2RecastBox(const FBox& UnrealBox)
{
	const FVector A = Unreal2RecastPoint(UnrealBox.Min);
	const FVector B = Unreal2RecastPoint(UnrealBox.Max);
	return FBox(FVector(std::min(A.X, B.X), std::min(A.Y, B.Y), std::min(A.Z, B.Z)),
	            FVector(std::max(A.X, B.X), std::max(A.Y, B.Y), std::max(A.Z, B.Z)));
}

// (x, y, z) → (-x, -z, y)
inline FVector Recast2UnrealPoint(const float* RecastPoint)
{
	return FVector(-RecastPoint[0], -RecastPoint[2], RecastPoint[1]);
}

inline FVector Recast2UnrealPoint(const FVector& RecastPoint)
{
	return FVector(-RecastPoint.X, -RecastPoint.Z, RecastPoint.Y);
}

inline FBox Recast2UnrealBox(const float* RecastMin, const float* RecastMax)
{
	const FVector A = Recast2UnrealPoint(RecastMin);
	const FVector B = Recast2UnrealPoint(RecastMax);
	return FBox(FVector(std::min(A.X, B.X), std::min(A.Y, B.Y), std::min(A.Z, B.Z)),
	            FVector(std::max(A.X, B.X), std::max(A.Y, B.Y), std::max(A.Z, B.Z)));
}
