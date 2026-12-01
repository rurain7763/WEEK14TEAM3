#pragma once

#include "Containers/Array.h"
#include "NavigationDirtyArea.h"

class ANavigationData;

// UE: NavigationSystem/Public/NavigationDirtyAreasController.h
// 옥트리 원소가 들어오거나 빠질 때 그 바운드를 모아 두었다가, 내비 시스템 Tick에서 내비 데이터에 한꺼번에 넘긴다.
// 같은 프레임에 여러 물체가 움직여도 타일을 한 번씩만 다시 만들기 위해서다.
struct FNavigationDirtyAreasController
{
	TArray<FNavigationDirtyArea> DirtyAreas;

	// 끄면 영역을 모으지 않는다 (게임 월드처럼 NavMesh를 다시 만들지 않는 경우)
	bool bCanAccumulateDirtyAreas = true;

	void AddArea(const FBox& NewArea);

	bool IsDirty() const { return DirtyAreas.Num() > 0; }

	// 모은 영역을 내비 데이터마다 넘기고 비운다
	void Tick(const TArray<ANavigationData*>& NavDataSet);

	void Reset() { DirtyAreas.Empty(); }
};
