#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Math/GenericOctree.h"
#include "NavigationElement.h"

struct FNavigationDirtyElement;
struct FNavigationOctreeController;
struct FNavigationOctreeElement;
struct FNavigationDirtyAreasController;

// UE: NavigationSystem/Public/NavigationDataHandler.h
// 옥트리 등록 · 해제 로직. 필요할 때 스택에 만들어 쓰는 임시 객체다.
struct FNavigationDataHandler
{
	FNavigationOctreeController& OctreeController;
	FNavigationDirtyAreasController& DirtyAreasController;

	FNavigationDataHandler(FNavigationOctreeController& InOctreeController, FNavigationDirtyAreasController& InDirtyAreasController);

	// Origin을 중심으로 반 크기 Radius인 옥트리를 만든다
	void ConstructNavOctree(const FVector& Origin, float Radius);

	// 옥트리에서 원소를 빼고, 원소가 있던 영역을 dirty로 표시한다
	void RemoveFromNavOctree(const FOctreeElementId2& ElementId, int32 UpdateFlags);

	// 상자와 겹치는 옥트리 원소를 모은다 (타일 빌드가 그 타일의 지오메트리를 찾을 때 쓴다)
	void FindElementsInNavOctree(const FBox& QueryBox, TArray<FNavigationOctreeElement>& Elements);

	// 요소를 등록 대기열에 넣는다. 실제 옥트리 추가는 ProcessPendingOctreeUpdates()에서 한다.
	void RegisterElementWithNavOctree(const TSharedPtr<const FNavigationElement>& ElementRef);

	// 대기 중인 요청을 무효로 표시한다. 이미 옥트리에 있으면 원소를 뺀다(TODO).
	// UpdateFlags에 OctreeUpdate_Refresh가 있으면(갱신 중의 해제) 대기 중인 요청은 건드리지 않는다.
	// UE는 ElementRef를 받는다. 해제 시점에는 핸들만 있으면 되므로 핸들을 받는다.
	bool UnregisterElementWithNavOctree(FNavigationElementHandle ElementHandle, int32 UpdateFlags = 0);

	// 이미 등록된 요소를 새 정보로 바꾼다: 해제(Refresh) 후 다시 등록
	void UpdateNavOctreeElement(FNavigationElementHandle ElementHandle, const TSharedPtr<const FNavigationElement>& UpdatedElement, int32 UpdateFlags);

	// 대기열의 요청을 들어온 순서대로 옥트리에 넣는다
	void ProcessPendingOctreeUpdates();

	void AddElementToNavOctree(const FNavigationDirtyElement& DirtyElement);
};
