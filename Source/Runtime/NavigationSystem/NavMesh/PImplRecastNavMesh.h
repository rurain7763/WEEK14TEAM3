#pragma once

#include "Core/Types.h"

class ARecastNavMesh;
class dtNavMesh;
struct FRecastDebugGeometry;

// UE: NavigationSystem/Private/NavMesh/PImplRecastNavMesh.h
// ARecastNavMesh의 속 구현. Detour 객체(dtNavMesh)를 소유한다.
// 경로 질의(dtNavMeshQuery, FindPath)는 2단계에서 추가한다.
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
};
