#include "EnginePCH.h"
#include "NavigationOctree.h"
#include "NavigationElement.h"
#include "Core/EngineLog.h"

FNavigationOctree::FNavigationOctree(const FVector& Origin, float Radius)
    : TOctree2<FNavigationOctreeElement, FNavigationOctreeSemantics>(Origin, Radius)
{
}

void FNavigationOctree::AddNode(const FBox& Bounds, FNavigationOctreeElement& OctreeElement)
{
	const FNavigationElement& SourceElement = *OctreeElement.Data->SourceElement;

	const FVector Size = Bounds.Max - Bounds.Min;
	if (!Bounds.IsValid() || (Size.X <= 0.f && Size.Y <= 0.f && Size.Z <= 0.f))
	{
		KRS_LOG(Warning, "FNavigationOctree::AddNode: {} bounds, ignoring {}.", !Bounds.IsValid() ? "Invalid" : "Empty", SourceElement.GetName());
		return;
	}

	OctreeElement.Bounds = Bounds;

	// Only gather geometry and navigation data if not already provided.
	if (OctreeElement.Data->IsEmpty())
	{
		// UE는 지연 수집(lazy)이면 표시만 하고 타일 빌드 때 모은다. 여기서는 즉시 수집만 한다.
		GeometryExportDelegate.Broadcast(SourceElement, *OctreeElement.Data);
	}

	AddElement(OctreeElement);
}

void FNavigationOctree::UpdateNode(const FOctreeElementId2& Id, const FBox& NewBounds)
{
	FNavigationOctreeElement ElementCopy = GetElementById(Id);
	RemoveElement(Id);
	ElementCopy.Bounds = NewBounds;
	AddElement(ElementCopy);
}

void FNavigationOctree::RemoveNode(const FOctreeElementId2& Id)
{
	RemoveElement(Id);
}

const FNavigationRelevantData* FNavigationOctree::GetDataForID(const FOctreeElementId2& Id) const
{
	return Id.IsValidId() ? GetElementById(Id).Data.get() : nullptr;
}

void FNavigationOctree::SetElementIdImpl(const FNavigationElementHandle ElementHandle, const FOctreeElementId2 Id)
{
	// 같은 키가 있으면 덮어쓴다 (원소가 다른 노드 · 인덱스로 옮겨진 경우)
	ElementToOctreeId.Add(ElementHandle, Id);
}

void FNavigationOctreeSemantics::SetElementId(FOctree& OctreeOwner, const FNavigationOctreeElement& Element, const FOctreeElementId2 Id)
{
	static_cast<FNavigationOctree&>(OctreeOwner).SetElementIdImpl(Element.Data->SourceElement->GetHandle(), Id);
}
