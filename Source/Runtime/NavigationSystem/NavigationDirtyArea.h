#pragma once

#include "Math/Box.h"

// UE: Engine/Public/AI/Navigation/NavigationDirtyArea.h
// 지오메트리가 바뀌어 다시 만들어야 하는 영역. 생성기는 이 상자와 겹치는 타일만 다시 만든다.
struct FNavigationDirtyArea
{
	FBox Bounds = FBox(0);

	FNavigationDirtyArea() = default;
	explicit FNavigationDirtyArea(const FBox& InBounds)
	    : Bounds(InBounds)
	{
	}
};
