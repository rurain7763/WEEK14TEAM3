#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Containers/Map.h"
#include "NavigationOctree.h"
#include "NavigationDirtyElement.h"
#include "NavigationElement.h"

// 옥트리와, 아직 옥트리에 넣지 않은 등록 요청(대기열)을 함께 들고 있다.
struct FNavigationOctreeController
{
	// UE: FNavigationOctreeController::EOctreeUpdateMode (비트 플래그)
	enum EOctreeUpdateMode
	{
		OctreeUpdate_Default = 0, // 보통 갱신
		OctreeUpdate_Refresh = 4, // 갱신 중의 해제: 대기 중인 요청을 무효로 만들지 않는다
		// UE의 Geometry(1) · Modifiers(2) · ParentChain(8)은 dirty area · 모디파이어 · 부모 요소용이라 아직 없다
	};

	// 등록 대기열. 다음 Tick의 FNavigationDataHandler::ProcessPendingOctreeUpdates()가 한꺼번에 옥트리에 넣는다.
	// UE는 요소 핸들을 키로 하는 TSet이다. Kurisu TMap은 순서가 없으므로 들어온 순서를 지키게 배열 + 인덱스 맵으로 둔다.
	TArray<FNavigationDirtyElement> PendingUpdates;
	TMap<FNavigationElementHandle, int32> PendingUpdateIndices;

	TSharedPtr<FNavigationOctree> NavOctree;

	bool IsValid() const { return NavOctree != nullptr; }

	FNavigationDirtyElement* FindPendingUpdate(FNavigationElementHandle Handle)
	{
		const int32* Index = PendingUpdateIndices.Find(Handle);
		return Index ? &PendingUpdates[*Index] : nullptr;
	}

	// 요소가 옥트리 안 어디에 있는지. 없으면 nullptr
	const FOctreeElementId2* GetNavOctreeIdForElement(FNavigationElementHandle Element) const
	{
		return NavOctree ? NavOctree->ElementToOctreeId.Find(Element) : nullptr;
	}

	bool HasElementNavOctreeId(FNavigationElementHandle Element) const
	{
		return GetNavOctreeIdForElement(Element) != nullptr;
	}

	bool IsValidElement(const FOctreeElementId2& ElementId) const
	{
		return NavOctree && NavOctree->IsValidElementId(ElementId);
	}

	// 옥트리에 있는 요소의 현재 바운드 (갱신 전 자리를 기억할 때 쓴다)
	bool GetNavOctreeElementData(FNavigationElementHandle Element, FBox& OutBounds) const
	{
		const FOctreeElementId2* ElementId = GetNavOctreeIdForElement(Element);
		if (ElementId && IsValidElement(*ElementId))
		{
			OutBounds = NavOctree->GetElementById(*ElementId).Bounds;
			return true;
		}
		return false;
	}

	const FNavigationRelevantData* GetDataForElement(FNavigationElementHandle Element) const
	{
		const FOctreeElementId2* ElementId = GetNavOctreeIdForElement(Element);
		return ElementId ? NavOctree->GetDataForID(*ElementId) : nullptr;
	}

	// 원소를 트리에서 빼고 핸들 맵에서도 지운다
	void RemoveNode(const FOctreeElementId2 ElementId, const FNavigationElementHandle ElementHandle)
	{
		if (NavOctree)
		{
			NavOctree->RemoveNode(ElementId);
			NavOctree->ElementToOctreeId.Remove(ElementHandle);
		}
	}

	// 옥트리와 대기 중인 요청을 모두 버린다 (월드 정리, 레벨 전환)
	void Reset()
	{
		NavOctree.reset();
		PendingUpdates.Empty();
		PendingUpdateIndices.Empty();
	}
};
