#include "EnginePCH.h"
#include "PImplRecastNavMesh.h"
#include "DetourNavMesh.h"
#include "RecastNavMesh.h"
#include "RecastHelpers.h"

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

void FPImplRecastNavMesh::GetDebugGeometry(FRecastDebugGeometry& OutGeometry, const float DrawOffset) const
{
	if (DetourNavMesh == nullptr)
	{
		return;
	}

	const dtNavMesh* ConstNavMesh = DetourNavMesh;
	const FVector Offset(0.f, 0.f, DrawOffset);

	for (int32 TileIndex = 0; TileIndex < ConstNavMesh->getMaxTiles(); ++TileIndex)
	{
		const dtMeshTile* Tile = ConstNavMesh->getTile(TileIndex);
		if (Tile == nullptr || Tile->header == nullptr)
		{
			continue;
		}

		for (int32 PolyIndex = 0; PolyIndex < Tile->header->polyCount; ++PolyIndex)
		{
			const dtPoly& Poly = Tile->polys[PolyIndex];
			if (Poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION)
			{
				continue;
			}

			// 1) 면: 디테일 메시 삼각형. 정점 번호가 다각형 정점 수보다 작으면 다각형 정점, 크면 디테일 정점이다.
			const dtPolyDetail& Detail = Tile->detailMeshes[PolyIndex];
			for (int32 TriIndex = 0; TriIndex < Detail.triCount; ++TriIndex)
			{
				const unsigned char* Tri = &Tile->detailTris[(Detail.triBase + TriIndex) * 4];
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					const unsigned char VertIndex = Tri[Corner];
					const float* RecastVert = VertIndex < Poly.vertCount
					                              ? &Tile->verts[Poly.verts[VertIndex] * 3]
					                              : &Tile->detailVerts[(Detail.vertBase + VertIndex - Poly.vertCount) * 3];
					OutGeometry.MeshIndices.Add(OutGeometry.MeshVerts.Num());
					OutGeometry.MeshVerts.Add(Recast2UnrealPoint(RecastVert) + Offset);
				}
			}

			// 2) 변: 이웃이 없으면 바깥 경계, 같은 타일 이웃이면 한 번만(번호가 큰 쪽에서), 다른 타일 이웃(포털)이면 다각형 변으로 그린다
			for (int32 EdgeIndex = 0; EdgeIndex < Poly.vertCount; ++EdgeIndex)
			{
				const FVector A = Recast2UnrealPoint(&Tile->verts[Poly.verts[EdgeIndex] * 3]) + Offset;
				const FVector B = Recast2UnrealPoint(&Tile->verts[Poly.verts[(EdgeIndex + 1) % Poly.vertCount] * 3]) + Offset;
				const unsigned short Neighbor = Poly.neis[EdgeIndex];

				if (Neighbor == 0)
				{
					OutGeometry.NavMeshEdges.Add(A);
					OutGeometry.NavMeshEdges.Add(B);
				}
				else if ((Neighbor & DT_EXT_LINK) != 0 || (Neighbor - 1) > PolyIndex)
				{
					OutGeometry.PolyEdges.Add(A);
					OutGeometry.PolyEdges.Add(B);
				}
			}
		}
	}
}
