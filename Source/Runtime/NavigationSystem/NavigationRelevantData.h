#pragma once

#include "Math/Box.h"
#include "Core/Types.h"
#include "Containers/Array.h"

struct FNavigationElement;

// UE: Engine/Classes/AI/Navigation/NavigationRelevantData.h
// 옥트리 원소 하나가 들고 있는 내비 데이터. 생성기는 컴포넌트 대신 이것만 읽는다.
struct FNavigationRelevantData
{
	/** CollisionData should always start with this struct for validation purposes */
	struct FCollisionDataHeader
	{
		int32 DataSize;

		static bool IsValid(const uint8* RawData, int32 RawDataSize)
		{
			const int32 HeaderSize = sizeof(FCollisionDataHeader);
			return (RawDataSize == 0) || ((RawDataSize >= HeaderSize) && (reinterpret_cast<const FCollisionDataHeader*>(RawData)->DataSize == RawDataSize));
		}
	};

	/** exported geometry (used by recast navmesh as FRecastGeometryCache) */
	TArray<uint8> CollisionData;

	/** bounds of geometry (unreal coords) */
	FBox Bounds = FBox(0);

	/** Navigation element this data represents */
	TSharedPtr<const FNavigationElement> SourceElement;

	FNavigationRelevantData() = delete;

	explicit FNavigationRelevantData(const TSharedPtr<const FNavigationElement>& Source)
	    : SourceElement(Source)
	{
	}

	bool HasGeometry() const { return CollisionData.Num() > 0; }

	// UE는 내비 모디파이어까지 비어 있어야 비어 있다 (모디파이어는 아직 없다)
	bool IsEmpty() const { return !HasGeometry(); }
};
