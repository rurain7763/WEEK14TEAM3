#pragma once

#include "Core/Types.h"
#include "NavigationSystem/NavigationTypes.h"

class ARecastNavMesh;
class dtNavMesh;
class dtNavMeshQuery;
class FRecastQueryFilter;
struct FNavMeshPath;
struct FRecastDebugGeometry;

// UE: NavigationSystem/Private/NavMesh/PImplRecastNavMesh.h
// ARecastNavMesh의 속 구현. Detour 객체(dtNavMesh, dtNavMeshQuery)를 소유하고, 경로 질의를 실제로 계산한다.
class FPImplRecastNavMesh
{
public:
	explicit FPImplRecastNavMesh(ARecastNavMesh* Owner);
	~FPImplRecastNavMesh();

	FPImplRecastNavMesh(const FPImplRecastNavMesh&) = delete;
	FPImplRecastNavMesh& operator=(const FPImplRecastNavMesh&) = delete;

	// 생성기가 새로 만든 NavMesh로 갈아 끼운다. 기존 것은 해제한다
	void SetRecastMesh(dtNavMesh* NavMesh);

	dtNavMesh* GetRecastMesh() { return DetourNavMesh; }
	const dtNavMesh* GetRecastMesh() const { return DetourNavMesh; }

	// 데이터가 들어 있는 타일 수
	int32 GetNavMeshTilesCount() const;

	// 모든 타일의 다각형 수 합
	int32 GetNavMeshPolyCount() const;

	void ReleaseDetourNavMesh();

	// 타일마다 디테일 삼각형과 다각형 변을 Unreal 좌표로 모은다. DrawOffset만큼 위로 띄운다.
	void GetDebugGeometry(FRecastDebugGeometry& OutGeometry, float DrawOffset) const;

	ARecastNavMesh* NavMeshOwner = nullptr;

	// Recast 생성 결과를 담은 런타임 NavMesh
	dtNavMesh* DetourNavMesh = nullptr;

	// 게임 스레드에서 쓰는 질의 객체 (UE: SharedNavQuery). 생성자에서 할당, 소멸자에서 해제.
	// dtNavMesh 포인터를 들고 있으므로 SetRecastMesh에서 NavMesh가 바뀔 때마다 다시 init한다.
	dtNavMeshQuery* SharedNavQuery = nullptr;

	// 시작점 → 끝점 경로를 찾아 Path를 채운다. 부분 경로도 Success이고 Path.bIsPartial로 구분한다.
	// CostLimit은 UE 수정판 Detour 전용이라 지금은 쓰지 않는다.
	ENavigationQueryResult::Type FindPath(const FVector& StartLoc, const FVector& EndLoc, float CostLimit, FNavMeshPath& Path, const FRecastQueryFilter& Filter) const;
};
