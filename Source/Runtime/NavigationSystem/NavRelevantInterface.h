#pragma once

#include "Math/Box.h"
#include "Math/Transform.h"

struct FNavigableGeometryExport;

// UE: Engine/Classes/AI/Navigation/NavRelevantInterface.h
namespace EHasCustomNavigableGeometry
{
	enum Type : int
	{
		// 기본 지오메트리(UE: BodySetup 충돌)만 내보낸다
		No,
		// DoCustomNavigableGeometryExport()로 직접 내보낸다
		Yes,
		// 충돌이 꺼져 있어도 직접 내보낸다
		EvenIfNotCollidable,
		// 아무것도 내보내지 않는다
		DontExport,
	};
}

// 내비게이션에 영향을 주는 객체가 구현한다 (UPrimitiveComponent 등)
// FNavigationElement가 생성될 때 이 값들을 한 번 읽어 간다.
class INavRelevantInterface
{
public:
	virtual ~INavRelevantInterface() = default;

	// 옥트리에 등록할 월드 바운드
	virtual FBox GetNavigationBounds() const { return FBox(0); }

	// 내보낼 지오메트리의 로컬 → 월드 변환
	virtual FTransform GetNavigableGeometryTransform() const { return FTransform::Identity; }

	virtual EHasCustomNavigableGeometry::Type HasCustomNavigableGeometry() const { return EHasCustomNavigableGeometry::No; }

	// 지오메트리를 GeomExport에 직접 넣는다. true를 돌려주면 기본 지오메트리도 이어서 내보낸다.
	virtual bool DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const { return true; }

	virtual bool IsNavigationRelevant() const { return true; }
};
