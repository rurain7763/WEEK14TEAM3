#pragma once

#include "NavigationSystem/NavigationData.h"
#include "RecastNavMesh.generated.h"

class FPImplRecastNavMesh;
class dtNavMesh;

// UE: NavigationSystem/Public/NavMesh/RecastNavMesh.h
// Recast/Detour NavMesh를 담는 내비 데이터 액터. 에이전트 · 셀 설정을 들고, 실제 Detour 객체는 FPImplRecastNavMesh가 소유한다.
// 헤더에 Detour 타입을 노출하지 않으려고 PImpl로 나눴다.
UCLASS()
class ARecastNavMesh : public ANavigationData
{
	GENERATED_BODY()

public:
	ARecastNavMesh();
	virtual ~ARecastNavMesh() override;

	FPImplRecastNavMesh* GetRecastNavMeshImpl() { return RecastNavMeshImpl; }
	const FPImplRecastNavMesh* GetRecastNavMeshImpl() const { return RecastNavMeshImpl; }

	// 생성기가 만든 Detour NavMesh. 아직 빌드 전이면 nullptr
	dtNavMesh* GetRecastMesh();
	const dtNavMesh* GetRecastMesh() const;

	int32 GetNavMeshTilesCount() const;

	// ---- 타일 · 셀 (UE 5.x는 해상도별 NavMeshResolutionParams로 나뉜다. Kurisu는 한 벌만 둔다) ----

	// 타일 한 변의 길이 (cm). 타일 단위로 따로 만들고 갈아 끼운다
	UPROPERTY(EditAnywhere)
	float TileSizeUU = 1000.f;

	// 복셀 가로 · 세로 크기 (cm). 작을수록 정밀하고 느리다
	UPROPERTY(EditAnywhere)
	float CellSize = 19.f;

	// 복셀 높이 (cm)
	UPROPERTY(EditAnywhere)
	float CellHeight = 10.f;

	// ---- 에이전트 ----

	// 벽에서 깎아 낼 거리 (cm)
	UPROPERTY(EditAnywhere)
	float AgentRadius = 34.f;

	// 지나갈 수 있는 최소 천장 높이 (cm)
	UPROPERTY(EditAnywhere)
	float AgentHeight = 144.f;

	// 걸을 수 있는 최대 경사 (도)
	UPROPERTY(EditAnywhere)
	float AgentMaxSlope = 44.f;

	// 올라갈 수 있는 턱 높이 (cm). UE 기본값은 35지만 Kurisu 캐릭터 이동의 MaxStepHeight(45)에 맞춘다
	UPROPERTY(EditAnywhere)
	float AgentMaxStepHeight = 45.f;

	// ---- 영역 · 외곽선 ----

	// 이보다 작은 섬 영역은 버린다 (cm, 한 변 길이)
	UPROPERTY(EditAnywhere)
	float MinRegionArea = 0.f;

	// 이보다 작은 영역은 이웃과 합친다 (cm, 한 변 길이)
	UPROPERTY(EditAnywhere)
	float MergeRegionSize = 400.f;

	// 외곽선 단순화 허용 오차 (복셀)
	UPROPERTY(EditAnywhere)
	float MaxSimplificationError = 1.3f;

	// 다각형당 최대 정점 수 (Detour 한계 6)
	static constexpr int32 MaxVertsPerPoly = 6;

protected:
	// FRecastNavMeshGenerator를 만든다
	virtual void ConstructGenerator() override;

	FPImplRecastNavMesh* RecastNavMeshImpl = nullptr;
};
