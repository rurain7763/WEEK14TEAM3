#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Math/Box.h"
#include "NavigationSystem/NavigationRelevantData.h"
#include "NavigationSystem/NavDataGenerator.h"
#include "Recast.h"

class ARecastNavMesh;
class dtNavMesh;
class UNavigationSystemV1;

// UE: NavigationSystem/Public/NavMesh/RecastNavMeshGenerator.h
// FNavigationRelevantData::CollisionData 바이트 배열의 형식.
// [ FRecastGeometryCache | Verts (float * NumVerts * 3) | Indices (int32 * NumFaces * 3) ]
struct FRecastGeometryCache
{
	struct FHeader
	{
		FNavigationRelevantData::FCollisionDataHeader Validation;

		int32 NumVerts;
		int32 NumFaces;
		// UE: FWalkableSlopeOverride SlopeOverride; (BodySetup 경사 덮어쓰기, 아직 없음)
	};

	FHeader Header;

	/** recast coords of vertices (size: NumVerts * 3) */
	float* Verts;

	/** vert indices for triangles (size: NumFaces * 3) */
	int32* Indices;

	FRecastGeometryCache() {}
	FRecastGeometryCache(const uint8* Memory);
};

// UE: rcConfig에 에이전트 값(월드 단위)을 덧붙인 빌드 설정.
// rcConfig의 walkableHeight · walkableClimb · walkableRadius는 복셀 개수라서, Detour 타일 헤더에 넣을 월드 단위 값을 따로 들고 있다.
struct FRecastBuildConfig : public rcConfig
{
	float AgentHeight = 0.f;   // cm
	float AgentMaxClimb = 0.f; // cm
	float AgentRadius = 0.f;   // cm

	// 타일 하나에 담을 수 있는 최대 다각형 수 (dtNavMesh 폴리곤 ID 비트 수로 정해진다)
	int32 MaxPolysPerTile = 0;

	// 걸을 수 없는 턱 · 절벽 끝 · 낮은 천장을 걸러 낸다
	bool bPerformVoxelFiltering = true;

	FRecastBuildConfig() { Reset(); }

	void Reset()
	{
		std::memset(static_cast<rcConfig*>(this), 0, sizeof(rcConfig));
		AgentHeight = AgentMaxClimb = AgentRadius = 0.f;
		MaxPolysPerTile = 0;
		bPerformVoxelFiltering = true;
	}
};

// 타일 하나에 넣을 삼각형 덩어리 (옥트리 원소 하나 분량). 좌표는 Recast 좌표다.
struct FRecastRawGeometryElement
{
	TArray<float> GeomCoords;
	TArray<int32> GeomIndices;
};

// dtCreateNavMeshData가 만든 타일 바이너리. dtNavMesh::addTile(DT_TILE_FREE_DATA)로 넘기면 소유권도 넘어간다.
struct FNavMeshTileData
{
	uint8* RawNavData = nullptr;
	int32 DataSize = 0;
	int32 LayerIndex = 0;

	FNavMeshTileData() = default;
	FNavMeshTileData(uint8* InData, int32 InDataSize, int32 InLayerIndex)
	    : RawNavData(InData), DataSize(InDataSize), LayerIndex(InLayerIndex)
	{
	}
	~FNavMeshTileData();

	FNavMeshTileData(const FNavMeshTileData&) = delete;
	FNavMeshTileData& operator=(const FNavMeshTileData&) = delete;
	FNavMeshTileData(FNavMeshTileData&& Other) noexcept;
	FNavMeshTileData& operator=(FNavMeshTileData&& Other) noexcept;

	// 소유권을 넘기고 비운다
	uint8* Release();
};

class FRecastNavMeshGenerator;

// UE: FRecastTileGenerator. 타일 (TileX, TileY) 하나를 만든다.
// 1) Setup: 옥트리에서 타일과 겹치는 원소의 CollisionData를 모은다
// 2) GenerateTile: Recast 파이프라인을 돌려 Detour 타일 바이너리를 만든다
class FRecastTileGenerator
{
public:
	FRecastTileGenerator(FRecastNavMeshGenerator& ParentGenerator, int32 InTileX, int32 InTileY);

	// 옥트리에서 이 타일의 지오메트리를 모은다
	void Setup(const FRecastNavMeshGenerator& ParentGenerator);

	// 모은 지오메트리로 타일을 만든다. 걸을 곳이 없으면 NavigationData가 비어 있다
	bool GenerateTile();

	int32 GetTileX() const { return TileX; }
	int32 GetTileY() const { return TileY; }
	TArray<FNavMeshTileData>& GetNavigationData() { return NavigationData; }
	int32 GetNumRawTriangles() const;

protected:
	// RelevantData의 CollisionData(FRecastGeometryCache)를 RawGeometry에 복사한다
	void AppendGeometry(const FNavigationRelevantData& RelevantData);

	// 볼륨(InclusionBounds) 밖의 걸을 수 있는 칸을 걸을 수 없음으로 바꿔, NavMesh가 볼륨 경계에서 잘리게 한다
	void MarkOutsideInclusionBounds(rcCompactHeightfield& CompactHF) const;

	// Heightfield → CompactHeightfield → Region → Contour → PolyMesh → Detour 타일
	// UE는 압축 레이어(dtTileCache)를 거쳐 GenerateCompressedLayers → GenerateNavigationData로 나눈다.
	// Kurisu는 레이어 없이 타일 하나에 한 장을 바로 만든다.
	bool GenerateNavigationData(rcContext& BuildContext);

	int32 TileX = 0;
	int32 TileY = 0;

	// 타일 영역 (Unreal 좌표)
	FBox TileBB = FBox(0);
	// 에이전트 반경만큼 넓힌 영역 (Unreal 좌표). 이웃 타일 경계에서 Erosion이 잘리지 않게 바깥 지오메트리도 모은다
	FBox TileBBExpandedForAgent = FBox(0);

	// 부모 설정에 이 타일의 bmin/bmax · width/height를 채운 복사본
	FRecastBuildConfig TileConfig;

	// 이 타일과 겹치는 볼륨 영역 (Unreal 좌표)
	TArray<FBox> InclusionBounds;

	TArray<FRecastRawGeometryElement> RawGeometry;
	TArray<FNavMeshTileData> NavigationData;
};

// UE: FRecastNavMeshGenerator. ARecastNavMesh(DestNavMesh) 하나를 위한 생성기.
// 설정을 rcConfig로 바꾸고, 빌드 영역을 타일 격자로 나눠 타일마다 FRecastTileGenerator를 돌린 뒤 dtNavMesh에 붙인다.
class FRecastNavMeshGenerator : public FNavDataGenerator
{
public:
	explicit FRecastNavMeshGenerator(ARecastNavMesh& InDestNavMesh);
	virtual ~FRecastNavMeshGenerator() override = default;

	// 설정을 읽어 Config를 채운다
	void Init();

	// 빌드 영역을 다시 구하고, dtNavMesh를 새로 만들어 모든 타일을 생성한다
	virtual bool RebuildAll() override;

	// dirty 영역과 겹치는 타일만 다시 만들어 갈아 끼운다
	virtual void RebuildDirtyAreas(const TArray<FNavigationDirtyArea>& DirtyAreas) override;

	const FRecastBuildConfig& GetConfig() const { return Config; }
	ARecastNavMesh* GetOwner() const { return DestNavMesh; }
	const FBox& GetTotalNavBounds() const { return TotalNavBounds; }
	const TArray<FBox>& GetInclusionBounds() const { return InclusionBounds; }

	// 타일과 겹치는 옥트리 원소를 찾을 때 쓴다
	UNavigationSystemV1* GetNavigationSystem() const;

	// 옥트리 원소들을 포함하는 타일 좌표 범위 (Recast 좌표 기준 격자)
	void GetTileRange(int32& OutMinX, int32& OutMinY, int32& OutMaxX, int32& OutMaxY) const;

protected:
	// ARecastNavMesh의 cm 값을 rcConfig 필드(복셀 단위)로 옮긴다
	void ConfigureBuildProperties(FRecastBuildConfig& OutConfig);

	// 빌드 영역에 맞는 빈 dtNavMesh를 만들어 DestNavMesh에 넘긴다
	bool ConstructTiledNavMesh();

	// 내비 시스템에 등록된 NavMeshBoundsVolume 영역을 읽어 InclusionBounds와 TotalNavBounds를 채운다
	void UpdateNavigationBounds();

	// 타일 하나를 만들어 갈아 끼운다. 걸을 곳이 없으면 기존 타일만 뺀다
	bool GenerateAndReplaceTile(int32 TileX, int32 TileY, int32& OutNumInputTriangles);

	// 타일 바이너리를 dtNavMesh에 붙인다 (같은 자리에 기존 타일이 있으면 먼저 뺀다)
	void AddGeneratedTiles(FRecastTileGenerator& TileGenerator);

	// (TileX, TileY) 자리의 타일을 모두 뺀다
	void RemoveTileLayers(int32 TileX, int32 TileY);

	// 타일 영역(Unreal 좌표)이 볼륨과 겹치는지
	bool IsTileInsideNavBounds(int32 TileX, int32 TileY) const;

	ARecastNavMesh* DestNavMesh = nullptr;

	FRecastBuildConfig Config;

	// 빌드할 영역 = 볼륨들의 합 (Unreal 좌표)
	FBox TotalNavBounds = FBox(0);

	// 볼륨 하나하나 (Unreal 좌표)
	TArray<FBox> InclusionBounds;
};
