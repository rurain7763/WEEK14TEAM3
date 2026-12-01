#include "EnginePCH.h"
#include "NavigationDataHandler.h"
#include "NavigationElement.h"
#include "NavigationDirtyElement.h"
#include "NavigationOctreeController.h"
#include "NavigationDirtyAreasController.h"
#include "Core/EngineLog.h"
#include <utility>

FNavigationDataHandler::FNavigationDataHandler(FNavigationOctreeController& InOctreeController, FNavigationDirtyAreasController& InDirtyAreasController)
    : OctreeController(InOctreeController), DirtyAreasController(InDirtyAreasController)
{
}

void FNavigationDataHandler::ConstructNavOctree(const FVector& Origin, float Radius)
{
	// UE: MakeShareable(new FNavigationOctree(Origin, Radius))
	OctreeController.NavOctree = MakeShared<FNavigationOctree>(Origin, Radius);
}

void FNavigationDataHandler::RemoveFromNavOctree(const FOctreeElementId2& ElementId, int32 UpdateFlags)
{
	if (OctreeController.IsValidElement(ElementId))
	{
		const FNavigationOctreeElement& ElementData = OctreeController.NavOctree->GetElementById(ElementId);

		// 이 물체가 있던 자리의 타일을 다시 만들게 한다
		DirtyAreasController.AddArea(ElementData.Bounds);

		// RemoveNode가 원소를 지우므로 핸들을 먼저 복사해 둔다
		const FNavigationElementHandle ElementHandle = ElementData.GetSourceElement()->GetHandle();
		OctreeController.RemoveNode(ElementId, ElementHandle);
	}
}

void FNavigationDataHandler::FindElementsInNavOctree(const FBox& QueryBox, TArray<FNavigationOctreeElement>& Elements)
{
	if (OctreeController.IsValid() == false)
	{
		KRS_LOG(Warning, "FindElementsInNavOctree gets called while NavOctree is null");
		return;
	}

	OctreeController.NavOctree->FindElementsWithBoundsTest(FBoxCenterAndExtent(QueryBox), [&Elements](const FNavigationOctreeElement& Element)
	{
		Elements.Add(Element);
	});
}

void FNavigationDataHandler::RegisterElementWithNavOctree(const TSharedPtr<const FNavigationElement>& ElementRef)
{
	if (!ElementRef)
	{
		return;
	}

	if (OctreeController.IsValid() == false)
	{
		KRS_LOG(Warning, "IGNORE(RegisterElementWithNavOctree) {}: octree not created yet", ElementRef->GetName());
		return;
	}

	// 이미 옥트리에 들어간 요소는 다시 넣지 않는다. 바뀐 요소는 갱신 흐름이 먼저 빼고 다시 등록한다.
	const FNavigationElementHandle Handle = ElementRef->GetHandle();
	if (OctreeController.HasElementNavOctreeId(Handle))
	{
		return;
	}

	// 같은 컴포넌트의 요청이 이미 대기 중이면 새 요청으로 덮어쓴다.
	// 한 프레임에 등록 · 이동이 여러 번 일어나도 마지막 상태로 한 번만 처리하기 위해서다.
	if (FNavigationDirtyElement* Existing = OctreeController.FindPendingUpdate(Handle))
	{
		*Existing = FNavigationDirtyElement(ElementRef);
	}
	else
	{
		OctreeController.PendingUpdateIndices.Add(Handle, OctreeController.PendingUpdates.Num());
		OctreeController.PendingUpdates.Add(FNavigationDirtyElement(ElementRef));
	}
}

bool FNavigationDataHandler::UnregisterElementWithNavOctree(FNavigationElementHandle ElementHandle, int32 UpdateFlags)
{
	if (OctreeController.IsValid() == false)
	{
		return false;
	}

	bool bUnregistered = false;

	// 이미 옥트리에 있으면 원소를 뺀다
	if (const FOctreeElementId2* OctreeElementId = OctreeController.GetNavOctreeIdForElement(ElementHandle))
	{
		const FOctreeElementId2 ElementIdCopy = *OctreeElementId; // RemoveNode가 맵에서 지우므로 복사해 둔다
		RemoveFromNavOctree(ElementIdCopy, UpdateFlags);
		bUnregistered = true;
	}

	// 아직 처리 전인 요청은 무효로 표시한다. 대기열에서 지우지 않는 이유는 다른 요청의 인덱스를 그대로 두기 위해서다.
	// 레벨 전환으로 컴포넌트가 사라졌는데 요청이 남아 있으면, 처리할 때 사라진 컴포넌트에 삼각형을 요청하게 된다.
	// 갱신(Refresh) 중이면 바로 다시 등록할 것이므로 건드리지 않는다.
	const bool bCanInvalidateQueue = (UpdateFlags & FNavigationOctreeController::OctreeUpdate_Refresh) == 0;
	if (bCanInvalidateQueue)
	{
		if (FNavigationDirtyElement* DirtyElement = OctreeController.FindPendingUpdate(ElementHandle))
		{
			bUnregistered |= (DirtyElement->bInvalidRequest == false);
			DirtyElement->bInvalidRequest = true;
		}
	}

	return bUnregistered;
}

void FNavigationDataHandler::UpdateNavOctreeElement(FNavigationElementHandle ElementHandle, const TSharedPtr<const FNavigationElement>& UpdatedElement, int32 UpdateFlags)
{
	if (OctreeController.IsValid() == false || !UpdatedElement)
	{
		return;
	}

	// 옛 자리는 아래 해제(RemoveFromNavOctree)가, 새 자리는 처리 때(AddElementToNavOctree) dirty로 표시한다.
	// UE는 옛 바운드를 요청의 PrevBounds에 남겨 처리 때 함께 표시한다.

	// don't invalidate pending requests
	UpdateFlags |= FNavigationOctreeController::OctreeUpdate_Refresh;

	// 옥트리에 있던 원소를 빼고, 새 정보로 다시 등록한다.
	// 대기 중인 요청이 있으면 RegisterElementWithNavOctree가 새 요소로 덮어쓴다.
	UnregisterElementWithNavOctree(ElementHandle, UpdateFlags);
	RegisterElementWithNavOctree(UpdatedElement);
}

void FNavigationDataHandler::ProcessPendingOctreeUpdates()
{
	if (OctreeController.NavOctree)
	{
		// 처리 중에 새 등록이 들어와도 지금 순회하는 배열이 바뀌지 않게 통째로 꺼내 온다.
		// 처리 중에 들어온 요청은 비워진 대기열에 쌓여 다음 Tick에 처리된다.
		TArray<FNavigationDirtyElement> Pending = std::move(OctreeController.PendingUpdates);
		OctreeController.PendingUpdates = TArray<FNavigationDirtyElement>();
		OctreeController.PendingUpdateIndices.Empty();

		for (const FNavigationDirtyElement& DirtyElement : Pending)
		{
			AddElementToNavOctree(DirtyElement);
		}
		return;
	}

	OctreeController.PendingUpdates.Empty();
	OctreeController.PendingUpdateIndices.Empty();
}

void FNavigationDataHandler::AddElementToNavOctree(const FNavigationDirtyElement& DirtyElement)
{
	// 처리 전에 등록 해제된 요청은 건너뛴다
	if (DirtyElement.bInvalidRequest)
	{
		return;
	}

	FNavigationOctreeElement OctreeElement(DirtyElement.NavigationElement);
	const FBox ElementBounds = DirtyElement.NavigationElement->GetBounds();

	OctreeController.NavOctree->AddNode(ElementBounds, OctreeElement);

	// 새로 들어온 자리의 타일을 다시 만들게 한다
	DirtyAreasController.AddArea(ElementBounds);
}
