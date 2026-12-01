#pragma once

#include "Core/Types.h"
#include "DetourNavMeshQuery.h"

// UE: NavigationSystem/Public/NavMesh/RecastQueryFilter.h
// Detour 질의 필터(dtQueryFilter)를 감싼다. 어떤 다각형을 지나갈 수 있는지(플래그)와 영역별 비용을 정한다.
// 지금은 생성기가 다는 플래그 1(걸을 수 있음) 하나만 통과시킨다.

class FRecastQueryFilter : public dtQueryFilter
{
public:
	FRecastQueryFilter();
};