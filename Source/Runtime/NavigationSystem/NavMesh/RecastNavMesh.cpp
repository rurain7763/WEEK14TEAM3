#include "EnginePCH.h"
#include "RecastNavMesh.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMeshGenerator.h"

ARecastNavMesh::ARecastNavMesh()
{
	RecastNavMeshImpl = new FPImplRecastNavMesh(this);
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

void ARecastNavMesh::ConstructGenerator()
{
	// UE: 런타임 생성 모드가 Static이 아니거나 에디터일 때만 만든다
	TSharedPtr<FRecastNavMeshGenerator> Generator = MakeShared<FRecastNavMeshGenerator>(*this);
	Generator->Init();
	NavDataGeneratorPtr = Generator;
}
