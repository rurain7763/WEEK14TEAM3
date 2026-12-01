#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Math/Box.h"
#include "Math/MathUtility.h" // INDEX_NONE
#include <algorithm>
#include <cmath>
#include <utility>

// UE: Core/Public/Math/GenericOctree.h (TOctree2)
// 원소를 바운드 기준으로 공간에 나눠 담는 루스(loose) 옥트리.
// "이 상자와 겹치는 원소"를 전부 훑지 않고 겹치는 노드만 내려가며 찾는다.

// 중심 + 반 크기로 표현한 박스. 옥트리 계산은 이 형태가 편하다.
struct FBoxCenterAndExtent
{
	FVector Center;
	FVector Extent;

	FBoxCenterAndExtent() = default;
	FBoxCenterAndExtent(const FVector& InCenter, const FVector& InExtent)
	    : Center(InCenter), Extent(InExtent)
	{
	}
	explicit FBoxCenterAndExtent(const FBox& Box)
	    : Center((Box.Min + Box.Max) * 0.5f), Extent((Box.Max - Box.Min) * 0.5f)
	{
	}

	FBox GetBox() const { return FBox(Center - Extent, Center + Extent); }
};

// 두 박스가 겹치는지. 한 축이라도 중심 거리가 반 크기 합보다 크면 떨어져 있다.
inline bool Intersect(const FBoxCenterAndExtent& A, const FBoxCenterAndExtent& B)
{
	return std::abs(A.Center.X - B.Center.X) <= A.Extent.X + B.Extent.X &&
	       std::abs(A.Center.Y - B.Center.Y) <= A.Extent.Y + B.Extent.Y &&
	       std::abs(A.Center.Z - B.Center.Z) <= A.Extent.Z + B.Extent.Z;
}

// 자식 노드 8개 중 하나. Index의 비트 0/1/2가 X/Y/Z 축에서 +쪽인지를 뜻한다. 8이면 없음.
class FOctreeChildNodeRef
{
public:
	int8 Index;

	FOctreeChildNodeRef(int8 InIndex = 0) : Index(InIndex) {}

	bool IsNULL() const { return Index >= 8; }
	void SetNULL() { Index = 8; }
};

// 질의 상자와 겹치는 자식들의 집합. 축마다 +쪽 / -쪽과 겹치는지를 비트로 들고 있다.
class FOctreeChildNodeSubset
{
public:
	uint32 PositiveChildBits = 0; // 비트 i: 축 i의 +쪽 자식과 겹침
	uint32 NegativeChildBits = 0; // 비트 i: 축 i의 -쪽 자식과 겹침

	// 자식 i는 각 축에서 자기가 있는 쪽(+/-)과 모두 겹쳐야 포함된다
	bool Contains(FOctreeChildNodeRef ChildRef) const
	{
		const uint32 ChildPositive = static_cast<uint32>(ChildRef.Index) & 0x7;
		const uint32 ChildNegative = ~static_cast<uint32>(ChildRef.Index) & 0x7;
		return (PositiveChildBits & ChildPositive) == ChildPositive && (NegativeChildBits & ChildNegative) == ChildNegative;
	}
};

// 노드 하나의 바운드와, 자식 노드의 크기 · 중심 오프셋
class FOctreeNodeContext
{
public:
	// 자식 노드의 바운드는 부모 반 크기의 1/2에서 1/LoosenessDenominator만큼 더 크다 (루스 옥트리)
	enum { LoosenessDenominator = 16 };

	FBoxCenterAndExtent Bounds;
	float ChildExtent = 0.f;       // 자식 노드의 반 크기
	float ChildCenterOffset = 0.f; // 자식 중심이 이 노드 중심에서 떨어진 거리 (축마다 ±)

	FOctreeNodeContext() = default;

	explicit FOctreeNodeContext(const FBoxCenterAndExtent& InBounds)
	    : Bounds(InBounds)
	{
		const float TightChildExtent = Bounds.Extent.X * 0.5f;
		const float LooseChildExtent = TightChildExtent * (1.0f + 1.0f / static_cast<float>(LoosenessDenominator));
		ChildExtent = LooseChildExtent;
		ChildCenterOffset = Bounds.Extent.X - LooseChildExtent;
	}

	FOctreeNodeContext GetChildContext(FOctreeChildNodeRef ChildRef) const
	{
		const FVector Offset(
		    (ChildRef.Index & 1) ? ChildCenterOffset : -ChildCenterOffset,
		    (ChildRef.Index & 2) ? ChildCenterOffset : -ChildCenterOffset,
		    (ChildRef.Index & 4) ? ChildCenterOffset : -ChildCenterOffset);
		return FOctreeNodeContext(FBoxCenterAndExtent(Bounds.Center + Offset, FVector(ChildExtent, ChildExtent, ChildExtent)));
	}

	// 질의 상자를 통째로 담을 수 있는 자식. 어느 자식에도 다 안 들어가면 NULL (이 노드에 그대로 둔다)
	FOctreeChildNodeRef GetContainingChild(const FBoxCenterAndExtent& QueryBounds) const
	{
		FOctreeChildNodeRef Result;
		const float Q[3] = {QueryBounds.Center.X, QueryBounds.Center.Y, QueryBounds.Center.Z};
		const float E[3] = {QueryBounds.Extent.X, QueryBounds.Extent.Y, QueryBounds.Extent.Z};
		const float C[3] = {Bounds.Center.X, Bounds.Center.Y, Bounds.Center.Z};

		int8 Index = 0;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			// 가까운 쪽 자식 중심까지의 거리 + 질의 반 크기가 자식 반 크기를 넘으면 담을 수 없다
			const float NegativeDifference = Q[Axis] - (C[Axis] - ChildCenterOffset);
			const float PositiveDifference = (C[Axis] + ChildCenterOffset) - Q[Axis];
			const float MinDifference = std::min(PositiveDifference, NegativeDifference);
			if (E[Axis] + MinDifference > ChildExtent)
			{
				Result.SetNULL();
				return Result;
			}
			if (Q[Axis] > C[Axis])
			{
				Index |= static_cast<int8>(1 << Axis);
			}
		}
		Result.Index = Index;
		return Result;
	}

	// 질의 상자와 겹치는 자식들
	FOctreeChildNodeSubset GetIntersectingChildren(const FBoxCenterAndExtent& QueryBounds) const
	{
		FOctreeChildNodeSubset Result;
		const FVector QueryMax = QueryBounds.Center + QueryBounds.Extent;
		const FVector QueryMin = QueryBounds.Center - QueryBounds.Extent;
		const float Qmax[3] = {QueryMax.X, QueryMax.Y, QueryMax.Z};
		const float Qmin[3] = {QueryMin.X, QueryMin.Y, QueryMin.Z};
		const float C[3] = {Bounds.Center.X, Bounds.Center.Y, Bounds.Center.Z};

		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const float PositiveChildMin = C[Axis] + ChildCenterOffset - ChildExtent;
			const float NegativeChildMax = C[Axis] - ChildCenterOffset + ChildExtent;
			if (Qmax[Axis] > PositiveChildMin)
			{
				Result.PositiveChildBits |= (1u << Axis);
			}
			if (Qmin[Axis] <= NegativeChildMax)
			{
				Result.NegativeChildBits |= (1u << Axis);
			}
		}
		return Result;
	}
};

// 옥트리 안 원소의 위치 (노드 번호 + 그 노드의 원소 배열 인덱스).
// 원소가 추가 · 제거 · 노드 분할/병합으로 옮겨질 때마다 Semantics::SetElementId로 바깥에 알려 준다.
class FOctreeElementId2
{
public:
	FOctreeElementId2() = default;
	FOctreeElementId2(uint32 InNodeIndex, int32 InElementIndex)
	    : NodeIndex(InNodeIndex), ElementIndex(InElementIndex)
	{
	}

	bool IsValidId() const { return NodeIndex != static_cast<uint32>(INDEX_NONE); }

	uint32 NodeIndex = static_cast<uint32>(INDEX_NONE);
	int32 ElementIndex = INDEX_NONE;
};

/**
 * OctreeSemantics가 정해야 하는 것 (UE와 같다):
 *   enum { MaxElementsPerLeaf, MinInclusiveElementsPerNode, MaxNodeDepth };
 *   static FBoxCenterAndExtent GetBoundingBox(const ElementType&);
 *   static void SetElementId(TOctree2& Owner, const ElementType&, FOctreeElementId2 Id);
 */
template <typename ElementType, typename OctreeSemantics>
class TOctree2
{
	using ElementArrayType = TArray<ElementType>;

public:
	using FNodeIndex = uint32;

	TOctree2(const FVector& InOrigin, float InExtent)
	    : RootNodeContext(FBoxCenterAndExtent(InOrigin, FVector(InExtent, InExtent, InExtent)))
	    , MinLeafExtent(InExtent * std::pow((1.0f + 1.0f / static_cast<float>(FOctreeNodeContext::LoosenessDenominator)) / 2.0f, static_cast<float>(OctreeSemantics::MaxNodeDepth)))
	{
		TreeNodes.Add(FNode());
		TreeElements.Add(ElementArrayType());
	}

	virtual ~TOctree2() = default;

	// 원소를 넣는다. 들어갈 수 있는 가장 깊은 노드까지 내려가고, 리프가 꽉 차면 8개로 나눈다.
	void AddElement(const ElementType& Element)
	{
		ElementArrayType TempElementStorage;
		const FBoxCenterAndExtent ElementBounds(OctreeSemantics::GetBoundingBox(Element));
		AddElementInternal(0, RootNodeContext, ElementBounds, Element, TempElementStorage);
	}

	// 원소를 뺀다. 원소 수가 줄어든 노드는 자식들을 하나로 합친다.
	void RemoveElement(FOctreeElementId2 ElementId)
	{
		ElementArrayType& NodeElements = TreeElements[ElementId.NodeIndex];

		// 빈 자리는 마지막 원소로 채운다. 옮겨진 원소의 ID를 바깥에 다시 알린다.
		NodeElements.RemoveAtSwap(static_cast<uint32>(ElementId.ElementIndex));
		if (ElementId.ElementIndex < NodeElements.Num())
		{
			SetElementId(NodeElements[ElementId.ElementIndex], ElementId);
		}

		// 루트까지 올라가며 원소 수를 줄이고, 합칠 만큼 작아진 가장 큰 노드를 찾는다
		FNodeIndex CollapseNodeIndex = static_cast<FNodeIndex>(INDEX_NONE);
		FNodeIndex NodeIndex = ElementId.NodeIndex;
		while (true)
		{
			TreeNodes[NodeIndex].InclusiveNumElements--;
			if (TreeNodes[NodeIndex].InclusiveNumElements < static_cast<uint32>(OctreeSemantics::MinInclusiveElementsPerNode))
			{
				CollapseNodeIndex = NodeIndex;
			}

			if (NodeIndex == 0)
			{
				break;
			}

			NodeIndex = ParentLinks[(NodeIndex - 1) / 8];
		}

		if (CollapseNodeIndex != static_cast<FNodeIndex>(INDEX_NONE) && !TreeNodes[CollapseNodeIndex].IsLeaf())
		{
			if (TreeElements[CollapseNodeIndex].Num() < static_cast<int32>(TreeNodes[CollapseNodeIndex].InclusiveNumElements))
			{
				ElementArrayType TempElementStorage;
				TempElementStorage.Reserve(TreeNodes[CollapseNodeIndex].InclusiveNumElements);
				CollapseNodesInternal(CollapseNodeIndex, TempElementStorage);
				TreeElements[CollapseNodeIndex] = std::move(TempElementStorage);

				for (int32 ElementIndex = 0; ElementIndex < TreeElements[CollapseNodeIndex].Num(); ElementIndex++)
				{
					SetElementId(TreeElements[CollapseNodeIndex][ElementIndex], FOctreeElementId2(CollapseNodeIndex, ElementIndex));
				}
			}
		}
	}

	// 상자와 겹치는 원소마다 Func(const ElementType&)를 부른다
	template <typename IterateBoundsFunc>
	void FindElementsWithBoundsTest(const FBoxCenterAndExtent& BoxBounds, const IterateBoundsFunc& Func) const
	{
		FindElementsWithBoundsTestInternal(0, RootNodeContext, BoxBounds, Func);
	}

	// 모든 원소를 버리고 빈 루트만 남긴다
	void Destroy()
	{
		TreeNodes.Empty();
		TreeElements.Empty();
		FreeList.Empty();
		ParentLinks.Empty();
		TreeNodes.Add(FNode());
		TreeElements.Add(ElementArrayType());
	}

	ElementType& GetElementById(FOctreeElementId2 ElementId) { return TreeElements[ElementId.NodeIndex][ElementId.ElementIndex]; }
	const ElementType& GetElementById(FOctreeElementId2 ElementId) const { return TreeElements[ElementId.NodeIndex][ElementId.ElementIndex]; }

	bool IsValidElementId(FOctreeElementId2 ElementId) const
	{
		return ElementId.IsValidId() && ElementId.NodeIndex < static_cast<FNodeIndex>(TreeElements.Num()) && ElementId.ElementIndex >= 0 && ElementId.ElementIndex < TreeElements[ElementId.NodeIndex].Num();
	}

	// 디버그용: 전체 원소 수 · 사용 중인 노드 수 · 리프 수
	uint32 GetNumElements() const { return TreeNodes[0].InclusiveNumElements; }
	void GetNodeStats(int32& OutNumNodes, int32& OutNumLeaves, int32& OutMaxDepth) const
	{
		OutNumNodes = OutNumLeaves = OutMaxDepth = 0;
		CountNodesInternal(0, 0, OutNumNodes, OutNumLeaves, OutMaxDepth);
	}

	FBoxCenterAndExtent GetRootBounds() const { return RootNodeContext.Bounds; }

private:
	struct FNode
	{
		FNodeIndex ChildNodes = static_cast<FNodeIndex>(INDEX_NONE); // 자식 8개 중 첫 번째 노드 번호
		uint32 InclusiveNumElements = 0;                             // 이 노드와 모든 자손의 원소 수

		bool IsLeaf() const { return ChildNodes == static_cast<FNodeIndex>(INDEX_NONE); }
	};

	FOctreeNodeContext RootNodeContext;
	TArray<FNode> TreeNodes;              // 0 = 루트. 자식은 항상 8개씩 연속으로 할당한다
	TArray<FNodeIndex> ParentLinks;       // 8개 묶음마다 부모 노드 번호
	TArray<ElementArrayType> TreeElements; // 노드마다 직접 담고 있는 원소
	TArray<FNodeIndex> FreeList;          // 병합으로 비워진 8개 묶음 (재사용)
	float MinLeafExtent;                  // 최대 깊이에서의 리프 크기. 이보다 작은 노드는 더 나누지 않는다

	void SetElementId(const ElementType& Element, FOctreeElementId2 Id)
	{
		OctreeSemantics::SetElementId(*this, Element, Id);
	}

	FNodeIndex AllocateEightNodes()
	{
		FNodeIndex Index;
		if (FreeList.Num() > 0)
		{
			Index = (FreeList.Last() * 8) + 1;
			FreeList.Pop();
		}
		else
		{
			Index = static_cast<FNodeIndex>(TreeNodes.Num());
			for (int32 i = 0; i < 8; ++i)
			{
				TreeNodes.Add(FNode());
				TreeElements.Add(ElementArrayType());
			}
			ParentLinks.Add(static_cast<FNodeIndex>(INDEX_NONE));
		}
		return Index;
	}

	void FreeEightNodes(FNodeIndex Index)
	{
		for (int8 i = 0; i < 8; i++)
		{
			TreeNodes[Index + i] = FNode();
		}
		ParentLinks[(Index - 1) / 8] = static_cast<FNodeIndex>(INDEX_NONE);
		FreeList.Add((Index - 1) / 8);
	}

	void AddElementInternal(FNodeIndex CurrentNodeIndex, const FOctreeNodeContext& NodeContext, const FBoxCenterAndExtent& ElementBounds, const ElementType& Element, ElementArrayType& TempElementStorage)
	{
		TreeNodes[CurrentNodeIndex].InclusiveNumElements++;
		if (TreeNodes[CurrentNodeIndex].IsLeaf())
		{
			// 리프가 꽉 찼고 아직 나눌 수 있는 크기면 자식 8개로 나눠 원소를 다시 넣는다
			if (TreeElements[CurrentNodeIndex].Num() + 1 > OctreeSemantics::MaxElementsPerLeaf && NodeContext.Bounds.Extent.X > MinLeafExtent)
			{
				TempElementStorage = std::move(TreeElements[CurrentNodeIndex]);
				TreeElements[CurrentNodeIndex] = ElementArrayType();

				const FNodeIndex ChildStartIndex = AllocateEightNodes();
				ParentLinks[(ChildStartIndex - 1) / 8] = CurrentNodeIndex;
				TreeNodes[CurrentNodeIndex].ChildNodes = ChildStartIndex;
				TreeNodes[CurrentNodeIndex].InclusiveNumElements = 0;

				ElementArrayType ElementsToReinsert = std::move(TempElementStorage);
				TempElementStorage = ElementArrayType();
				for (const ElementType& ChildElement : ElementsToReinsert)
				{
					const FBoxCenterAndExtent ChildElementBounds(OctreeSemantics::GetBoundingBox(ChildElement));
					AddElementInternal(CurrentNodeIndex, NodeContext, ChildElementBounds, ChildElement, TempElementStorage);
				}

				AddElementInternal(CurrentNodeIndex, NodeContext, ElementBounds, Element, TempElementStorage);
				return;
			}

			const int32 ElementIndex = static_cast<int32>(TreeElements[CurrentNodeIndex].Add(Element));
			SetElementId(Element, FOctreeElementId2(CurrentNodeIndex, ElementIndex));
			return;
		}

		// 내부 노드: 원소를 통째로 담는 자식이 있으면 내려가고, 없으면(경계에 걸침) 이 노드에 둔다
		const FOctreeChildNodeRef ChildRef = NodeContext.GetContainingChild(ElementBounds);
		if (ChildRef.IsNULL())
		{
			const int32 ElementIndex = static_cast<int32>(TreeElements[CurrentNodeIndex].Add(Element));
			SetElementId(Element, FOctreeElementId2(CurrentNodeIndex, ElementIndex));
			return;
		}

		const FNodeIndex ChildNodeIndex = TreeNodes[CurrentNodeIndex].ChildNodes + ChildRef.Index;
		const FOctreeNodeContext ChildNodeContext = NodeContext.GetChildContext(ChildRef);
		AddElementInternal(ChildNodeIndex, ChildNodeContext, ElementBounds, Element, TempElementStorage);
	}

	void CollapseNodesInternal(FNodeIndex CurrentNodeIndex, ElementArrayType& CollapsedNodeElements)
	{
		for (const ElementType& Element : TreeElements[CurrentNodeIndex])
		{
			CollapsedNodeElements.Add(Element);
		}
		TreeElements[CurrentNodeIndex].Reset();

		if (!TreeNodes[CurrentNodeIndex].IsLeaf())
		{
			const FNodeIndex ChildStartIndex = TreeNodes[CurrentNodeIndex].ChildNodes;
			for (int8 i = 0; i < 8; i++)
			{
				CollapseNodesInternal(ChildStartIndex + i, CollapsedNodeElements);
			}

			TreeNodes[CurrentNodeIndex].ChildNodes = static_cast<FNodeIndex>(INDEX_NONE);
			FreeEightNodes(ChildStartIndex);
		}
	}

	template <typename IterateFunc>
	void FindElementsWithBoundsTestInternal(FNodeIndex CurrentNodeIndex, const FOctreeNodeContext& NodeContext, const FBoxCenterAndExtent& BoxBounds, const IterateFunc& Func) const
	{
		if (TreeNodes[CurrentNodeIndex].InclusiveNumElements == 0)
		{
			return;
		}

		for (const ElementType& Element : TreeElements[CurrentNodeIndex])
		{
			if (Intersect(OctreeSemantics::GetBoundingBox(Element), BoxBounds))
			{
				Func(Element);
			}
		}

		if (!TreeNodes[CurrentNodeIndex].IsLeaf())
		{
			// 질의 상자와 겹치는 자식만 내려간다
			const FOctreeChildNodeSubset IntersectingChildSubset = NodeContext.GetIntersectingChildren(BoxBounds);
			const FNodeIndex ChildStartIndex = TreeNodes[CurrentNodeIndex].ChildNodes;
			for (int8 i = 0; i < 8; i++)
			{
				if (IntersectingChildSubset.Contains(FOctreeChildNodeRef(i)))
				{
					FindElementsWithBoundsTestInternal(ChildStartIndex + i, NodeContext.GetChildContext(FOctreeChildNodeRef(i)), BoxBounds, Func);
				}
			}
		}
	}

	void CountNodesInternal(FNodeIndex CurrentNodeIndex, int32 Depth, int32& OutNumNodes, int32& OutNumLeaves, int32& OutMaxDepth) const
	{
		++OutNumNodes;
		OutMaxDepth = std::max(OutMaxDepth, Depth);
		if (TreeNodes[CurrentNodeIndex].IsLeaf())
		{
			++OutNumLeaves;
			return;
		}
		for (int8 i = 0; i < 8; i++)
		{
			CountNodesInternal(TreeNodes[CurrentNodeIndex].ChildNodes + i, Depth + 1, OutNumNodes, OutNumLeaves, OutMaxDepth);
		}
	}
};
