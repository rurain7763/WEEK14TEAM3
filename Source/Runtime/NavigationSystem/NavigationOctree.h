#pragma once

#include "Math/Box.h"
#include "Math/GenericOctree.h"
#include "Core/Types.h"
#include "Core/Delegate/Delegate.h"
#include "Containers/Map.h"
#include "NavigationRelevantData.h"
#include "NavigationElement.h"

// UE: NavigationSystem/Public/NavigationOctree.h
// 옥트리 원소 = 바운드 + 내비 데이터. 원소는 배열 안에서 복사 · 이동되므로 데이터는 공유 포인터로 들고 있다.
struct FNavigationOctreeElement
{
	FBox Bounds = FBox(0); // UE: FBoxSphereBounds
	TSharedPtr<FNavigationRelevantData> Data;

	explicit FNavigationOctreeElement(const TSharedPtr<const FNavigationElement>& InElement)
	    : Data(MakeShared<FNavigationRelevantData>(InElement))
	{
	}

	const TSharedPtr<const FNavigationElement>& GetSourceElement() const { return Data->SourceElement; }
};

class FNavigationOctree;

// UE: FNavigationOctreeSemantics. TOctree2가 원소를 어떻게 다룰지 정한다.
struct FNavigationOctreeSemantics
{
	using FOctree = TOctree2<FNavigationOctreeElement, FNavigationOctreeSemantics>;

	enum { MaxElementsPerLeaf = 16 };         // 리프에 이보다 많아지면 8개로 나눈다
	enum { MinInclusiveElementsPerNode = 7 }; // 노드(자손 포함)가 이보다 적어지면 자식을 합친다
	enum { MaxNodeDepth = 12 };               // 최대 깊이

	static FBoxCenterAndExtent GetBoundingBox(const FNavigationOctreeElement& NavData)
	{
		return FBoxCenterAndExtent(NavData.Bounds);
	}

	// 원소가 들어가거나 옮겨질 때마다 불린다 → 요소 핸들 → 원소 ID 맵을 갱신한다
	static void SetElementId(FOctree& OctreeOwner, const FNavigationOctreeElement& Element, FOctreeElementId2 Id);
};

// UE: class FNavigationOctree : public TOctree2<FNavigationOctreeElement, FNavigationOctreeSemantics>
class FNavigationOctree : public TOctree2<FNavigationOctreeElement, FNavigationOctreeSemantics>
{
public:
	// UE: DECLARE_DELEGATE_TwoParams(FGeometryExportDelegate, const FNavigationElement&, FNavigationRelevantData&)
	DECLARE_DELEGATE(FGeometryExportDelegate, const FNavigationElement&, FNavigationRelevantData&);

	// UNavigationSystemV1::ConditionalPopulateNavOctree()가 FRecastGeometryExport::ExportElementGeometry를 연결한다
	FGeometryExportDelegate GeometryExportDelegate;

	// Origin을 중심으로 한 변이 2 * Radius인 정육면체가 루트 노드다. 루트 밖 원소는 루트에 그대로 담긴다.
	FNavigationOctree(const FVector& Origin, float Radius);

	// 바운드 검사 → 데이터가 비어 있으면 export → 트리에 넣는다
	void AddNode(const FBox& Bounds, FNavigationOctreeElement& OctreeElement);

	// 원소의 바운드만 바꾼다: 빼고 새 바운드로 다시 넣는다 (다시 export하지 않는다)
	void UpdateNode(const FOctreeElementId2& Id, const FBox& NewBounds);

	void RemoveNode(const FOctreeElementId2& Id);

	const FNavigationRelevantData* GetDataForID(const FOctreeElementId2& Id) const;

protected:
	friend struct FNavigationOctreeController;
	friend struct FNavigationOctreeSemantics;

	void SetElementIdImpl(FNavigationElementHandle ElementHandle, FOctreeElementId2 Id);

	// 요소 핸들 → 옥트리 안 위치. 해제 · 갱신 때 원소를 찾는 데 쓴다.
	TMap<FNavigationElementHandle, FOctreeElementId2> ElementToOctreeId;
};
