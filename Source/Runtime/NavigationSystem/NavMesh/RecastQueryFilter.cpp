#include "EnginePCH.h"
#include "RecastQueryFilter.h"

FRecastQueryFilter::FRecastQueryFilter()
{
	// 생성기는 걸을 수 있는 다각형에 플래그 1을 단다 (RecastNavMeshGenerator: PolyMesh.flags[i] = 1).
	// 플래그가 0인 다각형은 include 검사에서 걸러진다.
	setIncludeFlags(1);
	setExcludeFlags(0);
}
