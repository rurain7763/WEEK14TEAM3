#include "EnginePCH.h"
#include "LandscapeRender.h"
#include "LandscapeComponent.h"
#include "Landscape.h"
#include "Asset/AssetManager.h"
#include "Collision/Ray.h"
#include "Engine/Scene.h"
#include "Render/GeometryGenerator.h"
#include "Render/Material.h"
#include "Render/RenderCommand.h"
#include "Render/StaticMeshData.h"
#include <float.h>

TMap<uint32, FLandscapeSharedBuffers> FLandscapeSceneProxy::SharedBuffersMap;

namespace
{
	struct FLandscapeChunkGrid
	{
		int32 BaseX;
		int32 BaseY;
		int32 TotalQuadsX;
		int32 TotalQuadsY;
		int32 QuadsX;
		int32 QuadsY;
	};

	// 청크의 섹션 기준 좌표와 전체 지형 쿼드 범위를 구한다.
	FLandscapeChunkGrid GetChunkGrid(const ALandscapeActor& Landscape, const ULandscapeComponent& Chunk)
	{
		const int32 BaseX = Chunk.GetSectionBaseX();
		const int32 BaseY = Chunk.GetSectionBaseY();
		const int32 TotalQuadsX = FMath::Max(1, Landscape.GetHeightMapWidth() - 1);
		const int32 TotalQuadsY = FMath::Max(1, Landscape.GetHeightMapHeight() - 1);
		return {BaseX, BaseY, TotalQuadsX, TotalQuadsY,
		        FMath::Min(Chunk.GetComponentSizeQuads(), TotalQuadsX - BaseX),
		        FMath::Min(Chunk.GetComponentSizeQuads(), TotalQuadsY - BaseY)};
	}

	// 청크 그리드 좌표를 GPU 변위와 동일한 로컬 정점 위치로 바꾼다.
	FVector GetChunkPosition(const ALandscapeActor& Landscape, const FLandscapeChunkGrid& Grid, int32 X, int32 Y)
	{
		const int32 Width = Landscape.GetHeightMapWidth();
		const int32 Column = FMath::Min(Grid.BaseX + X, Width - 1);
		const int32 Row = FMath::Min(Grid.BaseY + Y, Landscape.GetHeightMapHeight() - 1);
		const float Spacing = Landscape.GetSampleSpacing();
		return FVector((Grid.QuadsY * 0.5f - Y) * Spacing, (X - Grid.QuadsX * 0.5f) * Spacing,
		               Landscape.GetScaledHeight(Row * Width + Column));
	}
}

// 프록시 할당과 머티리얼 갱신이 같은 객체 크기로 컴파일되도록 여기서 생성한다.
FPrimitiveSceneProxy* ULandscapeComponent::CreateSceneProxy()
{
	return new FLandscapeSceneProxy(this);
}

// 에디터 피킹에서 청크의 LOD 0 삼각형 중 가장 가까운 교차점을 찾는다.
bool ULandscapeComponent::LineTraceComponentLocal(const FRay& LocalRay, float& OutT)
{
	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	if (!Landscape || !GetSceneProxy() || Landscape->GetHeightMapWidth() < 1 || Landscape->GetHeightMapHeight() < 1 ||
	    static_cast<int64>(Landscape->GetHeightMapWidth()) * Landscape->GetHeightMapHeight() != Landscape->GetHeightMap().Num())
		return false;

	const FLandscapeChunkGrid Grid = GetChunkGrid(*Landscape, *this);
	if (Grid.BaseX < 0 || Grid.BaseY < 0)
		return false;

	const float InitialT = OutT;
	for (int32 Y = 0; Y < Grid.QuadsY; ++Y)
	{
		FVector LT = GetChunkPosition(*Landscape, Grid, 0, Y);
		FVector LB = GetChunkPosition(*Landscape, Grid, 0, Y + 1);
		for (int32 X = 0; X < Grid.QuadsX; ++X)
		{
			const FVector RT = GetChunkPosition(*Landscape, Grid, X + 1, Y);
			const FVector RB = GetChunkPosition(*Landscape, Grid, X + 1, Y + 1);
			// 렌더링의 LOD 0 인덱스와 같은 대각선으로 쿼드를 나눈다.
			float T;
			if (RayIntersectsTriangle(LocalRay, LT, RT, RB, T) && T < OutT)
				OutT = T;
			if (RayIntersectsTriangle(LocalRay, LT, RB, LB, T) && T < OutT)
				OutT = T;
			LT = RT;
			LB = RB;
		}
	}
	return OutT < InitialT;
}

// 청크에 닿은 월드 좌표를 전체 지형의 Splat UV와 평면 크기로 바꾼다.
bool ULandscapeComponent::GetSplatCoordinates(const FVector& WorldPoint, FVector2& OutUV, FVector2& OutWorldSize) const
{
	const ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());
	if (!Landscape || Landscape->GetSampleSpacing() <= 0.f)
		return false;

	const FLandscapeChunkGrid Grid = GetChunkGrid(*Landscape, *this);
	const float Spacing = Landscape->GetSampleSpacing();
	const FMatrix ToWorld = GetWorldMatrix();
	const FVector LocalPoint = ToWorld.Inverse().TransformPosition(WorldPoint);
	const float GridX = Grid.BaseX + Grid.QuadsX * 0.5f + LocalPoint.Y / Spacing;
	const float GridY = Grid.BaseY + Grid.QuadsY * 0.5f - LocalPoint.X / Spacing;
	OutUV = FVector2(FMath::Clamp(GridX / Grid.TotalQuadsX, 0.f, 1.f),
	                 FMath::Clamp(GridY / Grid.TotalQuadsY, 0.f, 1.f));
	OutWorldSize = FVector2(ToWorld.TransformVector(FVector(0.f, Grid.TotalQuadsX * Spacing, 0.f)).Size(),
	                        ToWorld.TransformVector(FVector(Grid.TotalQuadsY * Spacing, 0.f, 0.f)).Size());
	return true;
}

void FLandscapeSharedBuffers::SetMaxLODLevel(uint32 ComponentSizeQuads)
{
	uint32 CurrentComponentSizeQuads = ComponentSizeQuads;

	MaxLODLevel = -1;
	while (CurrentComponentSizeQuads >= MinComponentSizeQuads)
	{
		MaxLODLevel++;
		CurrentComponentSizeQuads >>= 1;
	}
}

void FLandscapeSharedBuffers::CreateVertexBuffer(uint32 ComponentSizeQuads)
{
	MeshData = FGeometryGenerator::CreatePlane(LandscapeDefaultQuadSize, ComponentSizeQuads, ComponentSizeQuads, FVector4(1.0f, 1.0f, 1.0f, 1.0f));
	VertexBuffer = RenderCommand::CreateStaticVertexBuffer(MeshData->Vertices.GetData(), sizeof(FVertex) * static_cast<uint32>(MeshData->Vertices.size()), sizeof(FVertex));
}

void FLandscapeSharedBuffers::CreateIndexBuffer(uint32 ComponentSizeQuads, int32 LODLevel)
{
	const uint32 VertexCount = ComponentSizeQuads + 1;
	const int32 LODLevelFactor = 1 << LODLevel;

	int32 CurrentComponentSizeQuads = ComponentSizeQuads / LODLevelFactor;

	TArray<uint32> Indices;
	for (int32 VerticalIndex = 0; VerticalIndex < CurrentComponentSizeQuads; VerticalIndex++)
	{
		for (int32 HorizontalIndex = 0; HorizontalIndex < CurrentComponentSizeQuads; HorizontalIndex++)
		{
			int32 LTIndex = VerticalIndex * (VertexCount * LODLevelFactor) + (HorizontalIndex * LODLevelFactor);
			int32 RTIndex = LTIndex + LODLevelFactor;
			int32 LBIndex = LTIndex + (VertexCount * LODLevelFactor);
			int32 RBIndex = LBIndex + LODLevelFactor;

			Indices.Add(LTIndex);
			Indices.Add(RTIndex);
			Indices.Add(RBIndex);
			Indices.Add(LTIndex);
			Indices.Add(RBIndex);
			Indices.Add(LBIndex);
		}
	}

	LODIndicesBuffers[LODLevel] = RenderCommand::CreateStaticIndexBuffer(Indices.GetData(), Indices.Num());
}

void FLandscapeSharedBuffers::CreateIndexBuffers(uint32 ComponentSizeQuads)
{
	for (int32 i = 0; i <= MaxLODLevel; i++)
	{
		CreateIndexBuffer(ComponentSizeQuads, i);
	}
}

void FLandscapeSceneProxy::UpdateRenderState()
{
	UpdateCommonFlags();
	MakePlane();
	UpdateMaterialState();

	if (Scene)
	{
		Scene->MarkDirty(this);
	}
}

// 액터의 지형 머티리얼과 타일 스케일 상수를 프록시 내부 캐시에 반영한다.
void FLandscapeSceneProxy::UpdateMaterialState()
{
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);
	ALandscapeActor* LandscapeActor = Actual ? Cast<ALandscapeActor>(Actual->GetOwner()) : nullptr;
	if (LandscapeActor)
	{
		Material = LandscapeActor->GetOrCreateLandscapeMaterial();
		MaterialParams = LandscapeActor->BuildMaterialConstants();
	}
	else
	{
		// ALandscapeActor 소속이 아닌 단독 테스트 컴포넌트는 기본 머티리얼로 폴백한다.
		Material = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial");
		MaterialParams = FLandscapeMaterialConstants{};
	}
}

float FLandscapeSceneProxy::CalcLODFromView(const FVector& ViewPosition)
{
	if (!SharedBuffers)
	{
		return -1;
	}

	const float LODDistanceInterval = 10000.f * Component->GetWorldScale3D().MaxComponent();

	const FAABB& Bounds = GetBounds();

	FVector NearestPoint = Bounds.ToBox().GetClosestPointTo(ViewPosition);
	FVector ToView = NearestPoint - ViewPosition;
	float LODLevel = ToView.SizeSquared() / (LODDistanceInterval * LODDistanceInterval);

	return FMath::Clamp(LODLevel, 0.f, static_cast<float>(SharedBuffers->MaxLODLevel));
}

float FLandscapeSceneProxy::GetNeighborLODFromOffset(const FVector& ViewPosition, int32 OffsetH, int32 OffsetV)
{
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);

	ALandscapeActor* LandscapeActor = Cast<ALandscapeActor>(Actual->GetOwner());
	if (!LandscapeActor)
	{
		return -1;
	}

	int32 SectionIndexX = Actual->GetSectionBaseX() / Actual->GetComponentSizeQuads();
	int32 SectionIndexY = Actual->GetSectionBaseY() / Actual->GetComponentSizeQuads();

	ULandscapeComponent* Landscape = LandscapeActor->GetLandscape(SectionIndexX + OffsetH, SectionIndexY + OffsetV);
	if (!Landscape)
	{
		return -1;
	}

	FLandscapeSceneProxy* Proxy = static_cast<FLandscapeSceneProxy*>(Landscape->GetSceneProxy());
	return Proxy ? Proxy->CalcLODFromView(ViewPosition) : -1;
}

void FLandscapeSceneProxy::MakePlane()
{
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);

	ALandscapeActor* Landscape = Cast<ALandscapeActor>(Actual->GetOwner());
	if (!Landscape || !Landscape->HasHeightMap())
	{
		return;
	}

	const int32 SampleBaseX = Actual->GetSectionBaseX();
	const int32 SampleBaseY = Actual->GetSectionBaseY();
	const int32 ComponentSizeQuads = Actual->GetComponentSizeQuads();
	const int32 HeightMapWidth = Landscape->GetHeightMapWidth();
	const TArray<uint16>& HeightMap = Landscape->GetHeightMap();
	const int32 VertexCount = ComponentSizeQuads + 1;

	SharedBuffers = GetOrCreateSharedBuffers(ComponentSizeQuads);

	LocalBounds.Min = FVector(FLT_MAX);
	LocalBounds.Max = FVector(-FLT_MAX);
	for (int32 i = 0; i < VertexCount; i++)
	{
		for (int32 j = 0; j < VertexCount; j++)
		{
			int32 VertexIndex = i * VertexCount + j;
			const FVertex& Vertex = SharedBuffers->MeshData->Vertices[VertexIndex];

			const int32 SampleRow = SampleBaseY + i;
			const int32 SampleColumn = SampleBaseX + j;
			const int32 HeightMapIndex = SampleRow * HeightMapWidth + SampleColumn;

			float Height = 0.f;
			if (HeightMapIndex < HeightMap.Num())
			{
				Height = Landscape->GetScaledHeight(HeightMapIndex);
			}

			FVector HeightedPosition = FVector(Vertex.Position.X, Vertex.Position.Y, Height);

			LocalBounds.Expand(HeightedPosition);
		}
	}
}

FLandscapeSharedBuffers* FLandscapeSceneProxy::GetOrCreateSharedBuffers(uint32 ComponentSizeQuads)
{
	if (SharedBuffersMap.Contains(ComponentSizeQuads))
	{
		return &SharedBuffersMap[ComponentSizeQuads];
	}

	FLandscapeSharedBuffers& SharedBuffers = SharedBuffersMap.FindOrAdd(ComponentSizeQuads);
	SharedBuffers.SetMaxLODLevel(ComponentSizeQuads);
	SharedBuffers.CreateVertexBuffer(ComponentSizeQuads);
	SharedBuffers.CreateIndexBuffers(ComponentSizeQuads);

	return &SharedBuffers;
}

void FLandscapeSceneProxy::GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View)
{
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);

	ALandscapeActor* LandscapeActor = Actual ? Cast<ALandscapeActor>(Actual->GetOwner()) : nullptr;
	if (!LandscapeActor || !SharedBuffers)
	{
		return;
	}

	float ContinuousLOD = CalcLODFromView(View.CameraPosition);
	if (ContinuousLOD < 0.f)
	{
		return;
	}

	int32 LOD = static_cast<int32>(ContinuousLOD);
	float MorphAlpha = ContinuousLOD - LOD;

	FVertexBuffer* TargetVertexBuffer = SharedBuffers->VertexBuffer.get();
	FIndexBuffer* TargetIndexBuffer = SharedBuffers->GetIndexBuffer(LOD);
	if (!TargetVertexBuffer || !TargetIndexBuffer)
	{
		return;
	}

	float LeftNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, -1, 0);
	LeftNeighborLOD = LeftNeighborLOD >= 0 ? LeftNeighborLOD : LOD;

	float RightNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 1, 0);
	RightNeighborLOD = RightNeighborLOD >= 0 ? RightNeighborLOD : LOD;

	float UpNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 0, -1);
	UpNeighborLOD = UpNeighborLOD >= 0 ? UpNeighborLOD : LOD;

	float BotNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 0, 1);
	BotNeighborLOD = BotNeighborLOD >= 0 ? BotNeighborLOD : LOD;

	VertexFactory.LandscapeConstants.LOD = LOD;
	VertexFactory.LandscapeConstants.MorphAlpha = MorphAlpha;
	VertexFactory.LandscapeConstants.LeftNeighborLOD = LeftNeighborLOD;
	VertexFactory.LandscapeConstants.RightNeighborLOD = RightNeighborLOD;
	VertexFactory.LandscapeConstants.UpNeighborLOD = UpNeighborLOD;
	VertexFactory.LandscapeConstants.BotNeighborLOD = BotNeighborLOD;
	VertexFactory.LandscapeConstants.QuadSize = LandscapeDefaultQuadSize;
	VertexFactory.LandscapeConstants.ComponentSizeQuads = Actual->GetComponentSizeQuads();
	VertexFactory.LandscapeConstants.HeightMapScale = LandscapeActor->GetHeightMapScale();
	VertexFactory.LandscapeConstants.SectionBaseX = Actual->GetSectionBaseX();
	VertexFactory.LandscapeConstants.SectionBaseY = Actual->GetSectionBaseY();
	VertexFactory.LandscapeConstants.HeightMapWidth = LandscapeActor->GetHeightMapWidth();
	VertexFactory.LandscapeConstants.HeightMapHeight = LandscapeActor->GetHeightMapHeight();

	VertexFactory.VertexBuffer = TargetVertexBuffer;
	VertexFactory.IndexBuffer = TargetIndexBuffer;
	VertexFactory.HeightMapTexture = LandscapeActor->GetHeightMapTexture();

	FRenderPacket& Packet = Queue.AddDefaulted_GetRef();
	Packet.Proxy = this;
	Packet.VertexFactory = &VertexFactory;
	Packet.Material = Material;
	if (Material && Material->PSOType == EPSOType::Landscape)
	{
		Packet.MaterialParamData = &MaterialParams;
		Packet.MaterialParamDataSize = sizeof(FLandscapeMaterialConstants);
	}
	Packet.StartIndex = 0;
	Packet.IndexCount = TargetIndexBuffer->GetIndexCount();
}
