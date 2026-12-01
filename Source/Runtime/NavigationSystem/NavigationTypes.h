#pragma once

#include "Core/Types.h"
#include "Math/Vector.h"

// UE: Engine/Public/AI/Navigation/NavigationTypes.h
// 경로 질의에서 공통으로 쓰는 작은 타입들.
//  - NavNodeRef            : 다각형 ref (Detour dtPolyRef와 같은 크기)
//  - ENavigationQueryResult: 질의 결과 (Invalid / Error / Fail / Success)
//  - FNavPathPoint         : 경로 점 하나 (위치 + 그 점이 속한 다각형 ref)

// 다각형 ref. Kurisu의 dtPolyRef는 32비트지만 UE처럼 64비트로 담는다
using NavNodeRef = uint64;

namespace ENavigationQueryResult
{
	enum Type : uint8
	{
		Invalid, // 질의를 하지 않았다
		Error,   // 질의 자체가 잘못됐다 (NavMesh 없음, 잘못된 NavData)
		Fail,    // 질의는 했지만 경로가 없다 (NavMesh 밖, 막힘)
		Success  // 경로를 찾았다 (부분 경로 포함)
	};
}

struct FNavPathPoint
{
	FVector Location;       // 꺾임점 위치 (Unreal 좌표)
	NavNodeRef NodeRef = 0; // 이 점이 속한 다각형
};
