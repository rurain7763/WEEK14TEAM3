#include "EnginePCH.h"
#include "PImplRecastNavMesh.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshQuery.h"
#include "NavMeshPath.h"
#include "RecastNavMesh.h"
#include "RecastHelpers.h"
#include "RecastQueryFilter.h"

namespace
{
	// UE: RECAST_MAX_SEARCH_NODES. A*가 한 번에 열 수 있는 노드 수
	constexpr int32 MaxSearchNodes = 2048;
	// 통로 다각형 · 꺾임점 최대 개수 (UE는 동적 배열이지만 Detour 버퍼는 고정 크기다)
	constexpr int32 MaxPathPolys = 256;
	constexpr int32 MaxStraightPoints = 256;
	// UE DefaultQueryExtent (50, 50, 250)를 Recast 축으로 (x, y=높이, z). 점에서 이 반 크기 상자 안의 다각형을 찾는다
	constexpr float QueryExtent[3] = {50.f, 250.f, 50.f};
}

FPImplRecastNavMesh::FPImplRecastNavMesh(ARecastNavMesh* Owner)
    : NavMeshOwner(Owner)
{
	SharedNavQuery = dtAllocNavMeshQuery();
}

FPImplRecastNavMesh::~FPImplRecastNavMesh()
{
	dtFreeNavMeshQuery(SharedNavQuery);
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

	// 질의 객체는 NavMesh 포인터를 들고 있다. 새 메시로 다시 묶지 않으면 지운 메시를 읽는다.
	if (DetourNavMesh && SharedNavQuery)
	{
		SharedNavQuery->init(DetourNavMesh, MaxSearchNodes);
	}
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

ENavigationQueryResult::Type FPImplRecastNavMesh::FindPath(const FVector& StartLoc, const FVector& EndLoc, float CostLimit, FNavMeshPath& Path, const FRecastQueryFilter& Filter) const
{
	(void)CostLimit;
	Path.ResetForRepath();

	if (DetourNavMesh == nullptr || SharedNavQuery == nullptr)
	{
		return ENavigationQueryResult::Error;
	}

	// 1) Unreal → Recast 좌표
	const FVector RecastStart = Unreal2RecastPoint(StartLoc);
	const FVector RecastEnd = Unreal2RecastPoint(EndLoc);
	const float StartPos[3] = {RecastStart.X, RecastStart.Y, RecastStart.Z};
	const float EndPos[3] = {RecastEnd.X, RecastEnd.Y, RecastEnd.Z};

	// 2) 시작 · 끝점을 NavMesh 위 다각형으로 투영한다. 탐색 상자 안에 다각형이 없으면 NavMesh 밖이다.
	dtPolyRef StartPoly = 0;
	dtPolyRef EndPoly = 0;
	float StartOnMesh[3];
	float EndOnMesh[3];
	if (dtStatusFailed(SharedNavQuery->findNearestPoly(StartPos, QueryExtent, &Filter, &StartPoly, StartOnMesh)) || StartPoly == 0 ||
	    dtStatusFailed(SharedNavQuery->findNearestPoly(EndPos, QueryExtent, &Filter, &EndPoly, EndOnMesh)) || EndPoly == 0)
	{
		return ENavigationQueryResult::Fail;
	}

	// 3) A*로 다각형 통로를 찾는다
	dtPolyRef Polys[MaxPathPolys];
	int32 NumPolys = 0;
	const dtStatus PathStatus = SharedNavQuery->findPath(StartPoly, EndPoly, StartOnMesh, EndOnMesh, &Filter, Polys, &NumPolys, MaxPathPolys);
	if (dtStatusFailed(PathStatus) || NumPolys == 0)
	{
		return ENavigationQueryResult::Fail;
	}

	// 끝 다각형에 못 닿았으면(막혔거나 노드 · 버퍼가 모자람) 가장 가까운 다각형까지 가는 부분 경로다.
	// 끝점을 그 다각형 위의 가장 가까운 점으로 당겨야 꺾임점이 통로 밖으로 나가지 않는다.
	if (Polys[NumPolys - 1] != EndPoly)
	{
		Path.bIsPartial = true;
		SharedNavQuery->closestPointOnPoly(Polys[NumPolys - 1], EndOnMesh, EndOnMesh, nullptr);
	}

	// 4) 통로 안에서 실제로 걸을 꺾임점을 뽑는다 (Funnel)
	float StraightPoints[MaxStraightPoints * 3];
	unsigned char StraightFlags[MaxStraightPoints];
	dtPolyRef StraightRefs[MaxStraightPoints];
	int32 NumStraight = 0;
	const dtStatus StraightStatus = SharedNavQuery->findStraightPath(StartOnMesh, EndOnMesh, Polys, NumPolys,
	                                                                 StraightPoints, StraightFlags, StraightRefs, &NumStraight, MaxStraightPoints);
	if (dtStatusFailed(StraightStatus) || NumStraight == 0)
	{
		return ENavigationQueryResult::Error;
	}

	// 5) Recast → Unreal로 되돌려 경로를 채운다
	Path.PathPoints.Reserve(NumStraight);
	for (int32 i = 0; i < NumStraight; ++i)
	{
		FNavPathPoint Point;
		Point.Location = Recast2UnrealPoint(&StraightPoints[i * 3]);
		Point.NodeRef = StraightRefs[i];
		Path.PathPoints.Add(Point);
	}

	Path.PathCorridor.Reserve(NumPolys);
	for (int32 i = 0; i < NumPolys; ++i)
	{
		Path.PathCorridor.Add(Polys[i]);
	}
	Path.bStringPulled = true;

	return ENavigationQueryResult::Success;
}
