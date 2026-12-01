#include "EnginePCH.h"
#include "RecastNavMeshGenerator.h"
#include "RecastNavMesh.h"
#include "RecastHelpers.h"
#include "PImplRecastNavMesh.h"
#include "NavigationSystem/NavigationSystem.h"
#include "NavigationSystem/NavigationOctree.h"
#include "Engine/World.h"
#include "UObject/Casts.h"
#include "Core/EngineLog.h"

#include "Recast.h"
#include "DetourAlloc.h"
#include "DetourCommon.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"

#include <cmath>
#include <cstring>

// ---------------------------------------------------------------------------
// FRecastGeometryCache
// ---------------------------------------------------------------------------

FRecastGeometryCache::FRecastGeometryCache(const uint8* Memory)
{
	Header = *((FHeader*)Memory);
	Verts = (float*)(Memory + sizeof(FRecastGeometryCache));
	Indices = (int32*)(Memory + sizeof(FRecastGeometryCache) + (sizeof(float) * Header.NumVerts * 3));
}

// ---------------------------------------------------------------------------
// FNavMeshTileData
// ---------------------------------------------------------------------------

FNavMeshTileData::~FNavMeshTileData()
{
	// addTile에 넘기지 못한 데이터만 남아 있다
	dtFree(RawNavData);
}

FNavMeshTileData::FNavMeshTileData(FNavMeshTileData&& Other) noexcept
    : RawNavData(Other.RawNavData), DataSize(Other.DataSize), LayerIndex(Other.LayerIndex)
{
	Other.RawNavData = nullptr;
	Other.DataSize = 0;
}

FNavMeshTileData& FNavMeshTileData::operator=(FNavMeshTileData&& Other) noexcept
{
	if (this != &Other)
	{
		dtFree(RawNavData);
		RawNavData = Other.RawNavData;
		DataSize = Other.DataSize;
		LayerIndex = Other.LayerIndex;
		Other.RawNavData = nullptr;
		Other.DataSize = 0;
	}
	return *this;
}

uint8* FNavMeshTileData::Release()
{
	uint8* Data = RawNavData;
	RawNavData = nullptr;
	DataSize = 0;
	return Data;
}

// ---------------------------------------------------------------------------
// 빌드 컨텍스트 · 중간 결과
// ---------------------------------------------------------------------------

// UE: FNavMeshBuildContext. Recast가 남기는 경고 · 에러를 엔진 로그로 보낸다.
class FNavMeshBuildContext : public rcContext
{
public:
	FNavMeshBuildContext()
	    : rcContext(true)
	{
	}

protected:
	virtual void doLog(const rcLogCategory Category, const char* Msg, const int Len) override
	{
		const std::string Text(Msg, Len);
		if (Category == RC_LOG_ERROR)
		{
			KRS_LOG(Error, "Recast: {}", Text);
		}
		else if (Category == RC_LOG_WARNING)
		{
			KRS_LOG(Warning, "Recast: {}", Text);
		}
	}
};

// UE: FTileRasterizationContext + FTileGenerationContext. 타일 하나를 만드는 동안만 사는 Recast 중간 결과들.
struct FTileRasterizationContext
{
	rcHeightfield* SolidHF = nullptr;          // 삼각형을 복셀 기둥으로 쌓은 높이장
	rcCompactHeightfield* CompactHF = nullptr; // 걸을 수 있는 면(위가 빈 span)만 남긴 높이장
	rcContourSet* ContourSet = nullptr;        // 영역 외곽선
	rcPolyMesh* PolyMesh = nullptr;            // 볼록 다각형 메시
	rcPolyMeshDetail* DetailMesh = nullptr;    // 다각형 안 높이를 맞춘 디테일 삼각형

	~FTileRasterizationContext()
	{
		rcFreeHeightField(SolidHF);
		rcFreeCompactHeightfield(CompactHF);
		rcFreeContourSet(ContourSet);
		rcFreePolyMesh(PolyMesh);
		rcFreePolyMeshDetail(DetailMesh);
	}
};

// ---------------------------------------------------------------------------
// FRecastTileGenerator
// ---------------------------------------------------------------------------

// 두 상자가 수평(X, Y)으로 겹치는지
static bool IntersectsXY(const FBox& A, const FBox& B)
{
	return A.Min.X <= B.Max.X && A.Max.X >= B.Min.X && A.Min.Y <= B.Max.Y && A.Max.Y >= B.Min.Y;
}

FRecastTileGenerator::FRecastTileGenerator(FRecastNavMeshGenerator& ParentGenerator, const int32 InTileX, const int32 InTileY)
    : TileX(InTileX), TileY(InTileY)
{
	TileConfig = ParentGenerator.GetConfig();

	// 타일 격자는 Recast 좌표 원점(0,0,0)에서 시작한다. Recast의 x, z가 수평이다.
	const float TileWorldSize = TileConfig.tileSize * TileConfig.cs;
	const FBox RcNavBounds = Unreal2RecastBox(ParentGenerator.GetTotalNavBounds());

	TileConfig.bmin[0] = TileX * TileWorldSize;
	TileConfig.bmin[1] = RcNavBounds.Min.Y;
	TileConfig.bmin[2] = TileY * TileWorldSize;
	TileConfig.bmax[0] = (TileX + 1) * TileWorldSize;
	TileConfig.bmax[1] = RcNavBounds.Max.Y;
	TileConfig.bmax[2] = (TileY + 1) * TileWorldSize;

	TileBB = Recast2UnrealBox(TileConfig.bmin, TileConfig.bmax);

	// 테두리(borderSize 복셀)만큼 넓혀서 래스터화한다. 이웃 타일의 벽도 Erosion에 반영돼 경계가 맞물린다.
	const float BorderWorld = TileConfig.borderSize * TileConfig.cs;
	TileConfig.bmin[0] -= BorderWorld;
	TileConfig.bmin[2] -= BorderWorld;
	TileConfig.bmax[0] += BorderWorld;
	TileConfig.bmax[2] += BorderWorld;
	TileConfig.width = TileConfig.tileSize + TileConfig.borderSize * 2;
	TileConfig.height = TileConfig.tileSize + TileConfig.borderSize * 2;

	TileBBExpandedForAgent = Recast2UnrealBox(TileConfig.bmin, TileConfig.bmax);

	// 이 타일과 겹치는 볼륨만 남긴다
	for (const FBox& Bounds : ParentGenerator.GetInclusionBounds())
	{
		if (IntersectsXY(Bounds, TileBBExpandedForAgent))
		{
			InclusionBounds.Add(Bounds);
		}
	}
}

void FRecastTileGenerator::Setup(const FRecastNavMeshGenerator& ParentGenerator)
{
	UNavigationSystemV1* NavSys = ParentGenerator.GetNavigationSystem();
	if (NavSys == nullptr)
	{
		return;
	}

	// UE: PrepareGeometrySources → 옥트리에서 타일 영역과 겹치는 원소를 찾는다
	TArray<FNavigationOctreeElement> Elements;
	NavSys->FindElementsInNavOctree(TileBBExpandedForAgent, Elements);

	for (const FNavigationOctreeElement& Element : Elements)
	{
		if (Element.Data && Element.Data->HasGeometry())
		{
			AppendGeometry(*Element.Data);
		}
	}
}

void FRecastTileGenerator::AppendGeometry(const FNavigationRelevantData& RelevantData)
{
	const TArray<uint8>& RawCollisionCache = RelevantData.CollisionData;
	if (RawCollisionCache.Num() == 0)
	{
		return;
	}

	// 등록 때 만들어 둔 바이트를 그대로 읽는다. 정점은 이미 Recast 좌표다.
	const FRecastGeometryCache CollisionCache(RawCollisionCache.GetData());
	if (CollisionCache.Header.NumFaces <= 0 || CollisionCache.Header.NumVerts <= 0)
	{
		return;
	}

	FRecastRawGeometryElement& GeometryElement = RawGeometry.AddDefaulted_GetRef();
	const int32 NumCoords = CollisionCache.Header.NumVerts * 3;
	const int32 NumIndices = CollisionCache.Header.NumFaces * 3;
	GeometryElement.GeomCoords.SetNum(NumCoords);
	GeometryElement.GeomIndices.SetNum(NumIndices);
	std::memcpy(GeometryElement.GeomCoords.GetData(), CollisionCache.Verts, sizeof(float) * NumCoords);
	std::memcpy(GeometryElement.GeomIndices.GetData(), CollisionCache.Indices, sizeof(int32) * NumIndices);
}

int32 FRecastTileGenerator::GetNumRawTriangles() const
{
	int32 NumTriangles = 0;
	for (const FRecastRawGeometryElement& Element : RawGeometry)
	{
		NumTriangles += Element.GeomIndices.Num() / 3;
	}
	return NumTriangles;
}

bool FRecastTileGenerator::GenerateTile()
{
	NavigationData.Empty();

	// 이 타일에 지오메트리가 없으면 만들 것도 없다 (UE도 빈 타일은 건너뛴다)
	if (RawGeometry.Num() == 0)
	{
		return true;
	}

	FNavMeshBuildContext BuildContext;
	return GenerateNavigationData(BuildContext);
}

void FRecastTileGenerator::MarkOutsideInclusionBounds(rcCompactHeightfield& CompactHF) const
{
	const float* BMin = CompactHF.bmin;
	for (int32 Z = 0; Z < CompactHF.height; ++Z)
	{
		for (int32 X = 0; X < CompactHF.width; ++X)
		{
			const rcCompactCell& Cell = CompactHF.cells[X + Z * CompactHF.width];
			for (int32 i = static_cast<int32>(Cell.index), End = static_cast<int32>(Cell.index + Cell.count); i < End; ++i)
			{
				if (CompactHF.areas[i] == RC_NULL_AREA)
				{
					continue;
				}

				// 칸 가운데 · 바닥 높이를 Unreal 좌표로 바꿔 볼륨 안인지 본다
				const float RecastPoint[3] = {BMin[0] + (X + 0.5f) * CompactHF.cs, BMin[1] + CompactHF.spans[i].y * CompactHF.ch, BMin[2] + (Z + 0.5f) * CompactHF.cs};
				const FVector Point = Recast2UnrealPoint(RecastPoint);

				bool bInside = false;
				for (const FBox& Bounds : InclusionBounds)
				{
					if (Point.X >= Bounds.Min.X && Point.X <= Bounds.Max.X && Point.Y >= Bounds.Min.Y && Point.Y <= Bounds.Max.Y &&
					    Point.Z >= Bounds.Min.Z && Point.Z <= Bounds.Max.Z)
					{
						bInside = true;
						break;
					}
				}

				if (!bInside)
				{
					CompactHF.areas[i] = RC_NULL_AREA;
				}
			}
		}
	}
}

bool FRecastTileGenerator::GenerateNavigationData(rcContext& BuildContext)
{
	FTileRasterizationContext RasterContext;
	const FRecastBuildConfig& Cfg = TileConfig;

	// 1. 빈 높이장을 만든다 (타일 + 테두리 크기)
	RasterContext.SolidHF = rcAllocHeightfield();
	if (!rcCreateHeightfield(&BuildContext, *RasterContext.SolidHF, Cfg.width, Cfg.height, Cfg.bmin, Cfg.bmax, Cfg.cs, Cfg.ch))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcCreateHeightfield failed", TileX, TileY);
		return false;
	}

	// 2. 삼각형마다 경사를 보고 걸을 수 있음/없음을 표시한 뒤 복셀 기둥으로 쌓는다
	TArray<uint8> TriAreas;
	for (const FRecastRawGeometryElement& Element : RawGeometry)
	{
		const int32 NumVerts = Element.GeomCoords.Num() / 3;
		const int32 NumTris = Element.GeomIndices.Num() / 3;

		TriAreas.SetNum(NumTris);
		std::memset(TriAreas.GetData(), RC_NULL_AREA, NumTris);
		rcMarkWalkableTriangles(&BuildContext, Cfg.walkableSlopeAngle, Element.GeomCoords.GetData(), NumVerts, Element.GeomIndices.GetData(), NumTris, TriAreas.GetData());

		if (!rcRasterizeTriangles(&BuildContext, Element.GeomCoords.GetData(), NumVerts, Element.GeomIndices.GetData(), TriAreas.GetData(), NumTris, *RasterContext.SolidHF, Cfg.walkableClimb))
		{
			KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcRasterizeTriangles failed", TileX, TileY);
			return false;
		}
	}

	// 3. 필터링: 오를 수 있는 낮은 턱은 살리고, 절벽 끝 · 머리가 닿는 낮은 천장은 걸을 수 없음으로 바꾼다
	if (Cfg.bPerformVoxelFiltering)
	{
		rcFilterLowHangingWalkableObstacles(&BuildContext, Cfg.walkableClimb, *RasterContext.SolidHF);
		rcFilterLedgeSpans(&BuildContext, Cfg.walkableHeight, Cfg.walkableClimb, *RasterContext.SolidHF);
		rcFilterWalkableLowHeightSpans(&BuildContext, Cfg.walkableHeight, *RasterContext.SolidHF);
	}

	// 4. 걸을 수 있는 면만 남긴 압축 높이장으로 바꾸고, 에이전트 반경만큼 벽에서 깎는다 (Erosion)
	RasterContext.CompactHF = rcAllocCompactHeightfield();
	if (!rcBuildCompactHeightfield(&BuildContext, Cfg.walkableHeight, Cfg.walkableClimb, *RasterContext.SolidHF, *RasterContext.CompactHF))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcBuildCompactHeightfield failed", TileX, TileY);
		return false;
	}
	rcFreeHeightField(RasterContext.SolidHF);
	RasterContext.SolidHF = nullptr;

	if (!rcErodeWalkableArea(&BuildContext, Cfg.walkableRadius, *RasterContext.CompactHF))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcErodeWalkableArea failed", TileX, TileY);
		return false;
	}

	// 볼륨 밖은 잘라 낸다. Erosion 뒤에 하므로 볼륨 경계에서는 반경만큼 깎이지 않고 그대로 잘린다.
	MarkOutsideInclusionBounds(*RasterContext.CompactHF);

	// 5. 벽까지 거리장을 만들고 Watershed로 영역(Region)을 나눈다 (UE 기본 RegionPartitioning = Watershed)
	if (!rcBuildDistanceField(&BuildContext, *RasterContext.CompactHF))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcBuildDistanceField failed", TileX, TileY);
		return false;
	}
	if (!rcBuildRegions(&BuildContext, *RasterContext.CompactHF, Cfg.borderSize, Cfg.minRegionArea, Cfg.mergeRegionArea))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcBuildRegions failed", TileX, TileY);
		return false;
	}

	// 6. 영역마다 외곽선을 따고 단순화한다
	RasterContext.ContourSet = rcAllocContourSet();
	if (!rcBuildContours(&BuildContext, *RasterContext.CompactHF, Cfg.maxSimplificationError, Cfg.maxEdgeLen, *RasterContext.ContourSet))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcBuildContours failed", TileX, TileY);
		return false;
	}
	if (RasterContext.ContourSet->nconts == 0)
	{
		// 걸을 곳이 없는 타일 (벽 속, 경사면만 있음 등)
		return true;
	}

	// 7. 외곽선을 볼록 다각형으로 쪼개고, 다각형 안 높이를 맞출 디테일 메시를 만든다
	RasterContext.PolyMesh = rcAllocPolyMesh();
	if (!rcBuildPolyMesh(&BuildContext, *RasterContext.ContourSet, Cfg.maxVertsPerPoly, *RasterContext.PolyMesh))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcBuildPolyMesh failed", TileX, TileY);
		return false;
	}

	RasterContext.DetailMesh = rcAllocPolyMeshDetail();
	if (!rcBuildPolyMeshDetail(&BuildContext, *RasterContext.PolyMesh, *RasterContext.CompactHF, Cfg.detailSampleDist, Cfg.detailSampleMaxError, *RasterContext.DetailMesh))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) rcBuildPolyMeshDetail failed", TileX, TileY);
		return false;
	}

	rcPolyMesh& PolyMesh = *RasterContext.PolyMesh;
	if (PolyMesh.npolys == 0)
	{
		return true;
	}
	if (PolyMesh.nverts >= 0xffff)
	{
		// Detour 타일은 정점 인덱스를 unsigned short로 저장한다
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) has too many vertices ({})", TileX, TileY, PolyMesh.nverts);
		return false;
	}
	if (PolyMesh.npolys > Cfg.MaxPolysPerTile)
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) has too many polys ({} > {})", TileX, TileY, PolyMesh.npolys, Cfg.MaxPolysPerTile);
		return false;
	}

	// 다각형 플래그: 0이면 Detour 질의 필터가 지나갈 수 없는 곳으로 본다.
	// UE는 영역 클래스(UNavArea)마다 플래그를 정한다. 지금은 걸을 수 있는 영역 하나뿐이다.
	for (int32 i = 0; i < PolyMesh.npolys; ++i)
	{
		if (PolyMesh.areas[i] == RC_WALKABLE_AREA)
		{
			PolyMesh.flags[i] = 1;
		}
	}

	// 8. Detour 타일 바이너리로 묶는다
	dtNavMeshCreateParams Params;
	std::memset(&Params, 0, sizeof(Params));
	Params.verts = PolyMesh.verts;
	Params.vertCount = PolyMesh.nverts;
	Params.polys = PolyMesh.polys;
	Params.polyAreas = PolyMesh.areas;
	Params.polyFlags = PolyMesh.flags;
	Params.polyCount = PolyMesh.npolys;
	Params.nvp = PolyMesh.nvp;
	Params.detailMeshes = RasterContext.DetailMesh->meshes;
	Params.detailVerts = RasterContext.DetailMesh->verts;
	Params.detailVertsCount = RasterContext.DetailMesh->nverts;
	Params.detailTris = RasterContext.DetailMesh->tris;
	Params.detailTriCount = RasterContext.DetailMesh->ntris;
	Params.walkableHeight = Cfg.AgentHeight; // 타일 헤더에는 월드 단위로 넣는다
	Params.walkableRadius = Cfg.AgentRadius;
	Params.walkableClimb = Cfg.AgentMaxClimb;
	Params.tileX = TileX;
	Params.tileY = TileY;
	Params.tileLayer = 0;
	rcVcopy(Params.bmin, PolyMesh.bmin);
	rcVcopy(Params.bmax, PolyMesh.bmax);
	Params.cs = Cfg.cs;
	Params.ch = Cfg.ch;
	Params.buildBvTree = true;

	unsigned char* NavData = nullptr;
	int NavDataSize = 0;
	if (!dtCreateNavMeshData(&Params, &NavData, &NavDataSize))
	{
		KRS_LOG(Error, "GenerateNavigationData: tile ({},{}) dtCreateNavMeshData failed", TileX, TileY);
		return false;
	}

	NavigationData.Add(FNavMeshTileData(NavData, NavDataSize, 0));
	return true;
}

// ---------------------------------------------------------------------------
// FRecastNavMeshGenerator
// ---------------------------------------------------------------------------

FRecastNavMeshGenerator::FRecastNavMeshGenerator(ARecastNavMesh& InDestNavMesh)
    : DestNavMesh(&InDestNavMesh)
{
}

void FRecastNavMeshGenerator::Init()
{
	ConfigureBuildProperties(Config);
}

UNavigationSystemV1* FRecastNavMeshGenerator::GetNavigationSystem() const
{
	UWorld* World = DestNavMesh ? DestNavMesh->GetWorld() : nullptr;
	return World ? Cast<UNavigationSystemV1>(World->GetNavigationSystem()) : nullptr;
}

void FRecastNavMeshGenerator::ConfigureBuildProperties(FRecastBuildConfig& OutConfig)
{
	const ARecastNavMesh& NavMesh = *DestNavMesh;
	const float CellSize = NavMesh.CellSize;
	const float CellHeight = NavMesh.CellHeight;

	OutConfig.Reset();

	OutConfig.cs = CellSize;
	OutConfig.ch = CellHeight;
	OutConfig.walkableSlopeAngle = NavMesh.AgentMaxSlope;

	// 에이전트 값을 복셀 개수로 바꾼다. 높이 · 반경은 올림(모자라면 끼인다), 턱은 내림(넘치면 못 오른다)
	OutConfig.walkableHeight = static_cast<int>(std::ceil(NavMesh.AgentHeight / CellHeight));
	OutConfig.walkableClimb = static_cast<int>(std::floor(NavMesh.AgentMaxStepHeight / CellHeight));
	OutConfig.walkableRadius = static_cast<int>(std::ceil(NavMesh.AgentRadius / CellSize));

	OutConfig.AgentHeight = NavMesh.AgentHeight;
	OutConfig.AgentMaxClimb = NavMesh.AgentMaxStepHeight;
	OutConfig.AgentRadius = NavMesh.AgentRadius;

	// 타일 한 변 (복셀). 실제 타일 폭은 tileSize * cs라 TileSizeUU보다 조금 작을 수 있다 (UE와 같다)
	OutConfig.tileSize = std::max(1, static_cast<int>(NavMesh.TileSizeUU / CellSize));
	// 테두리: 반경만큼 + 여유 3칸 (RecastDemo · UE 같은 값)
	OutConfig.borderSize = OutConfig.walkableRadius + 3;

	OutConfig.maxEdgeLen = static_cast<int>(1200.f / CellSize);
	OutConfig.maxSimplificationError = NavMesh.MaxSimplificationError;
	OutConfig.minRegionArea = static_cast<int>(rcSqr(NavMesh.MinRegionArea / CellSize));
	OutConfig.mergeRegionArea = static_cast<int>(rcSqr(NavMesh.MergeRegionSize / CellSize));
	OutConfig.maxVertsPerPoly = ARecastNavMesh::MaxVertsPerPoly;

	// 디테일 메시: RecastDemo 기본값 (샘플 간격 6셀, 높이 오차 1셀)
	OutConfig.detailSampleDist = CellSize * 6.f;
	OutConfig.detailSampleMaxError = CellHeight * 1.f;
}

void FRecastNavMeshGenerator::UpdateNavigationBounds()
{
	TotalNavBounds = FBox(0);
	InclusionBounds.Empty();

	UNavigationSystemV1* NavSys = GetNavigationSystem();
	if (NavSys == nullptr)
	{
		return;
	}

	// UE: 볼륨이 하나도 없으면 아무것도 만들지 않는다
	for (const FNavigationBounds& Bounds : NavSys->GetNavigationBounds())
	{
		if (Bounds.AreaBox.IsValid())
		{
			InclusionBounds.Add(Bounds.AreaBox);
			TotalNavBounds += Bounds.AreaBox;
		}
	}
}

void FRecastNavMeshGenerator::GetTileRange(int32& OutMinX, int32& OutMinY, int32& OutMaxX, int32& OutMaxY) const
{
	const float TileWorldSize = Config.tileSize * Config.cs;
	const FBox RcBounds = Unreal2RecastBox(TotalNavBounds);

	OutMinX = static_cast<int32>(std::floor(RcBounds.Min.X / TileWorldSize));
	OutMinY = static_cast<int32>(std::floor(RcBounds.Min.Z / TileWorldSize));
	OutMaxX = static_cast<int32>(std::floor(RcBounds.Max.X / TileWorldSize));
	OutMaxY = static_cast<int32>(std::floor(RcBounds.Max.Z / TileWorldSize));
}

bool FRecastNavMeshGenerator::ConstructTiledNavMesh()
{
	int32 MinX, MinY, MaxX, MaxY;
	GetTileRange(MinX, MinY, MaxX, MaxY);
	const int32 NumTiles = (MaxX - MinX + 1) * (MaxY - MinY + 1);

	// dtPolyRef(32비트) = salt | tile | poly. salt에 최소 10비트가 필요하므로 tile + poly는 22비트 이하다.
	// 타일 수를 담을 비트를 먼저 정하고, 남는 비트를 타일당 다각형 수에 준다 (UE도 같은 방식으로 MaxPolysPerTile을 정한다)
	const int32 TileBits = std::max(1, static_cast<int32>(dtIlog2(dtNextPow2(static_cast<unsigned int>(NumTiles)))));
	const int32 PolyBits = std::min(16, 22 - TileBits);
	if (PolyBits < 4)
	{
		KRS_LOG(Error, "ConstructTiledNavMesh: too many tiles ({}). Increase TileSizeUU.", NumTiles);
		return false;
	}
	Config.MaxPolysPerTile = 1 << PolyBits;

	dtNavMeshParams TiledMeshParams;
	std::memset(&TiledMeshParams, 0, sizeof(TiledMeshParams));
	TiledMeshParams.orig[0] = TiledMeshParams.orig[1] = TiledMeshParams.orig[2] = 0.f; // UE: NavMeshOriginOffset (기본 0)
	TiledMeshParams.tileWidth = Config.tileSize * Config.cs;
	TiledMeshParams.tileHeight = Config.tileSize * Config.cs;
	TiledMeshParams.maxTiles = 1 << TileBits;
	TiledMeshParams.maxPolys = Config.MaxPolysPerTile;

	dtNavMesh* DetourMesh = dtAllocNavMesh();
	if (DetourMesh == nullptr || dtStatusFailed(DetourMesh->init(&TiledMeshParams)))
	{
		KRS_LOG(Error, "ConstructTiledNavMesh: dtNavMesh::init failed (maxTiles={}, maxPolys={})", TiledMeshParams.maxTiles, TiledMeshParams.maxPolys);
		dtFreeNavMesh(DetourMesh);
		return false;
	}

	// 소유권은 ARecastNavMesh의 속 구현으로 넘어간다 (기존 NavMesh는 해제된다)
	DestNavMesh->GetRecastNavMeshImpl()->SetRecastMesh(DetourMesh);
	return true;
}

bool FRecastNavMeshGenerator::IsTileInsideNavBounds(const int32 TileX, const int32 TileY) const
{
	const float TileWorldSize = Config.tileSize * Config.cs;
	const float RecastMin[3] = {TileX * TileWorldSize, 0.f, TileY * TileWorldSize};
	const float RecastMax[3] = {(TileX + 1) * TileWorldSize, 0.f, (TileY + 1) * TileWorldSize};
	const FBox TileBB = Recast2UnrealBox(RecastMin, RecastMax);

	for (const FBox& Bounds : InclusionBounds)
	{
		if (IntersectsXY(Bounds, TileBB))
		{
			return true;
		}
	}
	return false;
}

void FRecastNavMeshGenerator::RemoveTileLayers(const int32 TileX, const int32 TileY)
{
	dtNavMesh* DetourMesh = DestNavMesh->GetRecastMesh();
	if (DetourMesh == nullptr)
	{
		return;
	}

	// 한 자리에 층(layer)이 여러 장일 수 있다. Kurisu는 지금 한 장(layer 0)만 만든다.
	constexpr int32 MaxLayers = 8;
	const dtMeshTile* Tiles[MaxLayers];
	const int32 NumLayers = DetourMesh->getTilesAt(TileX, TileY, Tiles, MaxLayers);

	// 지우면 타일 칸이 재사용되므로 참조를 먼저 다 모아 둔다
	dtTileRef TileRefs[MaxLayers];
	for (int32 Layer = 0; Layer < NumLayers; ++Layer)
	{
		TileRefs[Layer] = DetourMesh->getTileRef(Tiles[Layer]);
	}
	for (int32 Layer = 0; Layer < NumLayers; ++Layer)
	{
		DetourMesh->removeTile(TileRefs[Layer], nullptr, nullptr);
	}
}

bool FRecastNavMeshGenerator::GenerateAndReplaceTile(const int32 TileX, const int32 TileY, int32& OutNumInputTriangles)
{
	FRecastTileGenerator TileGenerator(*this, TileX, TileY);
	TileGenerator.Setup(*this);
	OutNumInputTriangles += TileGenerator.GetNumRawTriangles();

	if (!TileGenerator.GenerateTile())
	{
		return false;
	}

	// 새 결과가 비어 있어도 옛 타일은 빼야 한다 (물체가 치워져 걸을 곳이 사라진 경우)
	RemoveTileLayers(TileX, TileY);
	if (TileGenerator.GetNavigationData().Num() > 0)
	{
		AddGeneratedTiles(TileGenerator);
	}
	return true;
}

void FRecastNavMeshGenerator::AddGeneratedTiles(FRecastTileGenerator& TileGenerator)
{
	dtNavMesh* DetourMesh = DestNavMesh->GetRecastMesh();
	if (DetourMesh == nullptr)
	{
		return;
	}

	const int32 TileX = TileGenerator.GetTileX();
	const int32 TileY = TileGenerator.GetTileY();

	for (FNavMeshTileData& LayerData : TileGenerator.GetNavigationData())
	{
		// 같은 자리의 옛 타일을 먼저 뺀다 (RebuildAll은 새 NavMesh라 없지만, 부분 재빌드에서 필요하다)
		const dtTileRef OldTileRef = DetourMesh->getTileRefAt(TileX, TileY, LayerData.LayerIndex);
		if (OldTileRef)
		{
			DetourMesh->removeTile(OldTileRef, nullptr, nullptr);
		}

		const int32 DataSize = LayerData.DataSize;
		uint8* RawData = LayerData.Release();
		dtTileRef ResultTileRef = 0;
		const dtStatus Status = DetourMesh->addTile(RawData, DataSize, DT_TILE_FREE_DATA, 0, &ResultTileRef);
		if (dtStatusFailed(Status))
		{
			KRS_LOG(Error, "AddGeneratedTiles: addTile ({},{}) failed (status 0x{:x})", TileX, TileY, Status);
			dtFree(RawData);
		}
	}
}

bool FRecastNavMeshGenerator::RebuildAll()
{
	if (DestNavMesh == nullptr)
	{
		return false;
	}

	// 설정이 바뀌었을 수 있으므로 다시 읽는다
	ConfigureBuildProperties(Config);
	UpdateNavigationBounds();

	if (!TotalNavBounds.IsValid())
	{
		// 볼륨이 없다: 빈 NavMesh로 둔다
		DestNavMesh->GetRecastNavMeshImpl()->SetRecastMesh(nullptr);
		DestNavMesh->OnNavMeshGenerationFinished();
		KRS_LOG(Info, "RecastNavMesh RebuildAll: no NavMeshBoundsVolume");
		return true;
	}

	if (!ConstructTiledNavMesh())
	{
		return false;
	}

	// UE: MarkNavBoundsDirty → 타일마다 FRecastTileGeneratorTask를 작업 스레드에 띄운다.
	// Kurisu는 같은 스레드에서 타일을 순서대로 만든다.
	int32 MinX, MinY, MaxX, MaxY;
	GetTileRange(MinX, MinY, MaxX, MaxY);

	int32 NumGeneratedTiles = 0;
	int32 NumFailedTiles = 0;
	int32 NumInputTriangles = 0;
	for (int32 TileY = MinY; TileY <= MaxY; ++TileY)
	{
		for (int32 TileX = MinX; TileX <= MaxX; ++TileX)
		{
			// 여러 볼륨의 합 상자 안이라도 어느 볼륨과도 겹치지 않는 타일은 건너뛴다
			if (!IsTileInsideNavBounds(TileX, TileY))
			{
				continue;
			}

			if (GenerateAndReplaceTile(TileX, TileY, NumInputTriangles))
			{
				++NumGeneratedTiles;
			}
			else
			{
				++NumFailedTiles;
			}
		}
	}

	DestNavMesh->OnNavMeshGenerationFinished();

	const FPImplRecastNavMesh* Impl = DestNavMesh->GetRecastNavMeshImpl();
	KRS_LOG(Info, "RecastNavMesh RebuildAll: tiles {}x{} (built {}, failed {}), input tris {}, navmesh tiles {}, polys {}",
	        MaxX - MinX + 1, MaxY - MinY + 1, NumGeneratedTiles, NumFailedTiles, NumInputTriangles,
	        Impl->GetNavMeshTilesCount(), Impl->GetNavMeshPolyCount());
	return true;
}

void FRecastNavMeshGenerator::RebuildDirtyAreas(const TArray<FNavigationDirtyArea>& DirtyAreas)
{
	if (DestNavMesh == nullptr || DirtyAreas.Num() == 0)
	{
		return;
	}

	// 아직 한 번도 만들지 않았으면 전체를 만든다
	if (DestNavMesh->GetRecastMesh() == nullptr || !TotalNavBounds.IsValid())
	{
		UpdateNavigationBounds();
		if (TotalNavBounds.IsValid())
		{
			RebuildAll();
		}
		return;
	}

	// UE: MarkDirtyTiles. 영역과 겹치는 타일을 모은다.
	// 테두리만큼 넓혀서 본다: 이웃 타일도 테두리 안의 지오메트리로 Erosion을 하기 때문이다.
	const float TileWorldSize = Config.tileSize * Config.cs;
	const float BorderWorld = Config.borderSize * Config.cs;

	TArray<std::pair<int32, int32>> DirtyTiles;
	for (const FNavigationDirtyArea& Area : DirtyAreas)
	{
		FBox Expanded = Area.Bounds;
		Expanded.Min.X -= BorderWorld;
		Expanded.Min.Y -= BorderWorld;
		Expanded.Max.X += BorderWorld;
		Expanded.Max.Y += BorderWorld;

		if (!IntersectsXY(Expanded, TotalNavBounds))
		{
			continue;
		}

		const FBox RcArea = Unreal2RecastBox(Expanded);
		const int32 MinX = static_cast<int32>(std::floor(RcArea.Min.X / TileWorldSize));
		const int32 MinY = static_cast<int32>(std::floor(RcArea.Min.Z / TileWorldSize));
		const int32 MaxX = static_cast<int32>(std::floor(RcArea.Max.X / TileWorldSize));
		const int32 MaxY = static_cast<int32>(std::floor(RcArea.Max.Z / TileWorldSize));

		for (int32 TileY = MinY; TileY <= MaxY; ++TileY)
		{
			for (int32 TileX = MinX; TileX <= MaxX; ++TileX)
			{
				const std::pair<int32, int32> Tile(TileX, TileY);
				if (IsTileInsideNavBounds(TileX, TileY) && std::find(DirtyTiles.begin(), DirtyTiles.end(), Tile) == DirtyTiles.end())
				{
					DirtyTiles.Add(Tile);
				}
			}
		}
	}

	if (DirtyTiles.Num() == 0)
	{
		return;
	}

	// UE: 타일마다 FRecastTileGeneratorTask를 띄우고 끝난 것부터 AddGeneratedTiles. Kurisu는 바로 만든다.
	int32 NumInputTriangles = 0;
	for (const std::pair<int32, int32>& Tile : DirtyTiles)
	{
		GenerateAndReplaceTile(Tile.first, Tile.second, NumInputTriangles);
	}

	DestNavMesh->OnNavMeshGenerationFinished();

	const FPImplRecastNavMesh* Impl = DestNavMesh->GetRecastNavMeshImpl();
	KRS_LOG(Info, "RecastNavMesh RebuildDirtyAreas: {} areas -> {} tiles rebuilt, navmesh tiles {}, polys {}",
	        DirtyAreas.Num(), DirtyTiles.Num(), Impl->GetNavMeshTilesCount(), Impl->GetNavMeshPolyCount());
}
