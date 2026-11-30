#pragma once

#include "Core/Types.h"

struct FNavigationElement;

// UE: Engine/Classes/AI/Navigation/NavigationDirtyElement.h
// 옥트리 등록 대기열(FNavigationOctreeController::PendingUpdates)의 한 칸.
// "이 요소를 다음 Tick에 옥트리에 넣어라"는 요청이다.
struct FNavigationDirtyElement
{
	TSharedPtr<const FNavigationElement> NavigationElement;

	// 처리 전에 등록이 해제된 요청. 대기열에서 지우는 대신 표시만 해 두고, 처리할 때 건너뛴다.
	bool bInvalidRequest = false;

	// UE는 이전 바운드(PrevBounds)와 dirty 플래그도 들고 있다가, 무효 요청이면 그 영역의 타일을 다시 빌드하게 한다.
	// TODO(dirty area): 타일 재빌드 영역 추적을 만들 때 추가한다.

	FNavigationDirtyElement() = default;

	explicit FNavigationDirtyElement(const TSharedPtr<const FNavigationElement>& InElement)
	    : NavigationElement(InElement)
	{
	}
};
