#include "EnginePCH.h"
#include "PImplRecastNavMesh.h"
#include "DetourNavMesh.h"

FPImplRecastNavMesh::FPImplRecastNavMesh(ARecastNavMesh* Owner)
    : NavMeshOwner(Owner)
{
}

FPImplRecastNavMesh::~FPImplRecastNavMesh()
{
	ReleaseDetourNavMesh();
}

void FPImplRecastNavMesh::SetRecastMesh(dtNavMesh* NavMesh)
{
	if (NavMesh == DetourNavMesh)
	{
		return;
	}

	ReleaseDetourNavMesh();
	DetourNavMesh = NavMesh;
}

void FPImplRecastNavMesh::ReleaseDetourNavMesh()
{
	// 타일 데이터는 addTile(DT_TILE_FREE_DATA)로 넘겼으므로 dtNavMesh가 함께 해제한다
	dtFreeNavMesh(DetourNavMesh);
	DetourNavMesh = nullptr;
}

int32 FPImplRecastNavMesh::GetNavMeshTilesCount() const
{
	if (DetourNavMesh == nullptr)
	{
		return 0;
	}

	const dtNavMesh* ConstNavMesh = DetourNavMesh;
	int32 NumTiles = 0;
	for (int32 i = 0; i < ConstNavMesh->getMaxTiles(); ++i)
	{
		const dtMeshTile* Tile = ConstNavMesh->getTile(i);
		if (Tile && Tile->header && Tile->dataSize > 0)
		{
			++NumTiles;
		}
	}
	return NumTiles;
}

int32 FPImplRecastNavMesh::GetNavMeshPolyCount() const
{
	if (DetourNavMesh == nullptr)
	{
		return 0;
	}

	const dtNavMesh* ConstNavMesh = DetourNavMesh;
	int32 NumPolys = 0;
	for (int32 i = 0; i < ConstNavMesh->getMaxTiles(); ++i)
	{
		const dtMeshTile* Tile = ConstNavMesh->getTile(i);
		if (Tile && Tile->header)
		{
			NumPolys += Tile->header->polyCount;
		}
	}
	return NumPolys;
}
