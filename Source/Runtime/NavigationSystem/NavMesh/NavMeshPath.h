#pragma once

#include "NavigationSystem/NavigationData.h"

// UE: NavigationSystem/Public/NavMesh/NavMeshPath.h
// NavMesh 위에서 찾은 경로. FNavigationPath(꺾임점)에 다각형 통로(PathCorridor)를 더한다.
// 통로는 경로 무효화(바뀐 타일을 지나는가)와 디버그 그리기에 쓴다.

struct FNavMeshPath : public FNavigationPath
{
	TArray<NavNodeRef> PathCorridor; // findPath가 찾은 다각형 통로 (시작 다각형 → 끝 다각형)
	TArray<float> PathCorridorCosts; // 다각형별 비용. UE는 A* 노드 비용을 담는다. 지금은 채우지 않는다
	bool bStringPulled = false;      // PathPoints가 findStraightPath 결과인가

	// 꺾임점 사이 거리의 합 (cm)
	float GetTotalPathLength() const;

	// 다시 채우기 전에 비운다
	void ResetForRepath();
};
