#include "EnginePCH.h"
#include "RecastNavMesh.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMeshGenerator.h"
#include "NavMeshRenderingComponent.h"
#include "NavigationSystem/NavigationSystem.h"
#include "Engine/World.h"
#include "UObject/Casts.h"
#include <algorithm>

ARecastNavMesh::ARecastNavMesh()
{
	RecastNavMeshImpl = new FPImplRecastNavMesh(this);

	// UE: ANavigationData::ConstructRenderingComponent()를 ARecastNavMesh가 UNavMeshRenderingComponent로 덮어쓴다
	UNavMeshRenderingComponent* NavMeshRenderingComp = CreateDefaultSubobject<UNavMeshRenderingComponent>("NavMeshRenderingComponent");
	NavMeshRenderingComp->SetupAttachment(GetRootComponent());
	RenderingComp = NavMeshRenderingComp;
}

ARecastNavMesh::~ARecastNavMesh()
{
	// 생성기가 RecastNavMeshImpl을 건드리지 않게 먼저 버린다
	if (NavDataGeneratorPtr)
	{
		NavDataGeneratorPtr->CancelBuild();
		NavDataGeneratorPtr.reset();
	}

	delete RecastNavMeshImpl;
	RecastNavMeshImpl = nullptr;
}

dtNavMesh* ARecastNavMesh::GetRecastMesh()
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->GetRecastMesh() : nullptr;
}

const dtNavMesh* ARecastNavMesh::GetRecastMesh() const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->GetRecastMesh() : nullptr;
}

int32 ARecastNavMesh::GetNavMeshTilesCount() const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->GetNavMeshTilesCount() : 0;
}

void ARecastNavMesh::GetDebugGeometry(FRecastDebugGeometry& OutGeometry) const
{
	OutGeometry.Clear();
	if (RecastNavMeshImpl)
	{
		RecastNavMeshImpl->GetDebugGeometry(OutGeometry, DrawOffset);
	}
}

void ARecastNavMesh::PostEditChangeProperty(const FProperty& Property)
{
	Super::PostEditChangeProperty(Property);

	// 그리기 높이는 빌드 결과와 상관없다. 지오메트리만 다시 모은다.
	if (Property.Name == "DrawOffset")
	{
		RequestDrawingUpdate();
		return;
	}

	// 0이나 음수면 Recast 칸 수 계산이 0으로 나누거나 타일이 0칸이 된다 (UE는 ClampMin 메타로 막는다)
	CellSize = std::max(CellSize, 1.f);
	CellHeight = std::max(CellHeight, 1.f);
	TileSizeUU = std::max(TileSizeUU, CellSize);
	AgentRadius = std::max(AgentRadius, 0.f);
	AgentHeight = std::max(AgentHeight, CellHeight);
	AgentMaxSlope = std::clamp(AgentMaxSlope, 0.f, 89.f);
	AgentMaxStepHeight = std::max(AgentMaxStepHeight, 0.f);
	MinRegionArea = std::max(MinRegionArea, 0.f);
	MergeRegionSize = std::max(MergeRegionSize, 0.f);
	MaxSimplificationError = std::max(MaxSimplificationError, 0.f);

	// 나머지는 모두 생성 설정이다. 셀 · 타일 크기가 바뀌면 타일 격자 자체가 달라지므로 일부 타일만 고칠 수 없다.
	// 플래그만 세우므로 한 프레임에 여러 번 바뀌어도 빌드는 다음 Tick에 한 번이다.
	if (UWorld* World = GetWorld())
	{
		if (UNavigationSystemV1* NavSys = Cast<UNavigationSystemV1>(World->GetNavigationSystem()))
		{
			NavSys->RequestFullRebuild();
		}
	}
}

void ARecastNavMesh::ConstructGenerator()
{
	// UE: 런타임 생성 모드가 Static이 아니거나 에디터일 때만 만든다
	TSharedPtr<FRecastNavMeshGenerator> Generator = MakeShared<FRecastNavMeshGenerator>(*this);
	Generator->Init();
	NavDataGeneratorPtr = Generator;
}
