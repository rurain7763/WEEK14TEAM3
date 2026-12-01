#pragma once

#include "Core/Types.h"
#include "Math/Box.h"

// UE: NavigationSystem/Public/NavigationSystemTypes.h

// 내비게이션을 만들 영역 하나 (NavMeshBoundsVolume 하나)
struct FNavigationBounds
{
	uint32 UniqueID = 0; // 볼륨의 UUID. 같은 볼륨의 갱신 · 삭제를 찾는 데 쓴다
	FBox AreaBox = FBox(0); // 월드 공간 AABB

	bool operator==(const FNavigationBounds& Other) const { return UniqueID == Other.UniqueID; }
};

// 볼륨 추가 · 삭제 · 이동 요청. 바로 처리하지 않고 내비 시스템 Tick에서 모아서 처리한다.
struct FNavigationBoundsUpdateRequest
{
	FNavigationBounds NavBounds;

	enum Type
	{
		Added,
		Removed,
		Updated,
	};

	Type UpdateRequest = Added;
};
