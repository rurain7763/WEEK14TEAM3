#pragma once

#include "Core/EngineString.h"
#include "Core/Types.h"
#include "Core/Delegate/Delegate.h"
#include "Math/Box.h"
#include "Math/Transform.h"
#include "Math/MathUtility.h" // INDEX_NONE
#include "NavRelevantInterface.h"
#include <functional>

class UObject;
struct FNavigableGeometryExport;
struct FNavigationElement;

// UE: FNavigationElementHandle (Engine/Classes/AI/Navigation/NavigationElement.h)
// 내비 시스템에 등록된 요소 하나를 구분하는 키다. 등록 대기열과 옥트리 원소 ID 맵의 키로 쓴다.
// 객체를 부르는 데 쓰지 않고, 같은 요소인지 비교 · 해시하는 데만 쓴다.
//  1. UObject 하나 = 요소 하나: SubElementId = INDEX_NONE
//  2. UObject 하나가 UObject가 아닌 요소 여러 개를 관리: SubElementId로 구분
struct FNavigationElementHandle
{
	FNavigationElementHandle() = default;
	explicit FNavigationElementHandle(const UObject* Object, uint64 InSubElementId = static_cast<uint64>(INDEX_NONE));

	bool operator==(const FNavigationElementHandle& Other) const
	{
		return OwnerUObject == Other.OwnerUObject && OwnerUUID == Other.OwnerUUID && SubElementId == Other.SubElementId;
	}
	bool operator!=(const FNavigationElementHandle& Other) const { return !(*this == Other); }

	/** @return true if the handle has been properly assigned. */
	bool IsValid() const { return OwnerUObject != nullptr; }
	explicit operator bool() const { return IsValid(); }

	/** Invalidates the current handle so further calls to IsValid will return false. */
	void Invalidate() { *this = FNavigationElementHandle(); }

	// UE: TWeakObjectPtr::Get(). 객체가 아직 살아 있고, 같은 주소에 다른 객체가 새로 생긴 게 아니면 돌려준다.
	const UObject* GetLiveUObject() const;

	uint64 GetSubElementId() const { return SubElementId; }

	friend struct std::hash<FNavigationElementHandle>;

private:
	// UE는 TWeakObjectPtr<const UObject>(객체 배열 인덱스 + 일련번호)다.
	// Kurisu에는 약한 포인터가 없으므로 주소 + UUID로 같은 객체인지 판단한다.
	// 주소만 쓰면 객체가 지워진 뒤 같은 주소에 새 객체가 생겼을 때 다른 컴포넌트를 같은 요소로 본다.
	const UObject* OwnerUObject = nullptr;
	uint32 OwnerUUID = 0;

	/** Second optional part of the handle used when the associated UObject manages multiple navigation elements. */
	uint64 SubElementId = static_cast<uint64>(INDEX_NONE);
};

template <>
struct std::hash<FNavigationElementHandle>
{
	size_t operator()(const FNavigationElementHandle& Handle) const noexcept
	{
		size_t Hash = std::hash<const void*>()(Handle.OwnerUObject);
		Hash ^= std::hash<uint64>()((static_cast<uint64>(Handle.OwnerUUID) << 32) ^ Handle.SubElementId) + 0x9e3779b97f4a7c15ull + (Hash << 6) + (Hash >> 2);
		return Hash;
	}
};

DECLARE_DELEGATE(FCustomGeometryExport, const FNavigationElement&, FNavigableGeometryExport&, bool&);

// UE: Engine/Classes/AI/Navigation/NavigationElement.h
// 내비 시스템이 컴포넌트 대신 들고 다니는 핸들. 생성 시점에 INavRelevantInterface 값을 복사해 둔다.
struct FNavigationElement
{
	explicit FNavigationElement(const INavRelevantInterface& NavRelevant, uint64 InSubElementId = static_cast<uint64>(INDEX_NONE));

	static TSharedPtr<const FNavigationElement> CreateFromNavRelevantInterface(const INavRelevantInterface& NavRelevantInterface);

	/** @return Name describing the element based on the associated UObject name. */
	FString GetName() const;

	const UObject* GetWeakUObject() const { return OwnerUObject; }
	FNavigationElementHandle GetHandle() const { return FNavigationElementHandle(OwnerUObject, SubElementId); }
	uint64 GetSubElementId() const { return SubElementId; }
	const FBox& GetBounds() const { return Bounds; }
	const FTransform& GetTransform() const { return GeometryTransform; }
	EHasCustomNavigableGeometry::Type GetGeometryExportType() const { return GeometryExportType; }

	/** Delegate used during the geometry export based on the specified GeometryExportType */
	// UE는 const 요소에서 ExecuteIfBound()를 부른다. Kurisu TDelegate::Broadcast()는 non-const라 mutable로 둔다.
	mutable FCustomGeometryExport CustomGeometryExportDelegate;

private:
	void InitializeFromInterface(const INavRelevantInterface* NavRelevantInterface);

	/**
	 * The associated UObject provided to create the element.
	 * UE는 TWeakObjectPtr이다. 컴포넌트가 해제될 때 요소도 옥트리에서 빠져야 한다 (등록 해제 알림).
	 */
	const UObject* OwnerUObject = nullptr;

	/** Optional Id used to identify an element when multiple elements are owned by a single UObject. */
	uint64 SubElementId = static_cast<uint64>(INDEX_NONE);

	/** 지오메트리 로컬 → 월드 변환 */
	FTransform GeometryTransform = FTransform::Identity;

	/** Bounds used to register the element in the navigation octree. */
	FBox Bounds = FBox(0);

	EHasCustomNavigableGeometry::Type GeometryExportType = EHasCustomNavigableGeometry::No;
};
