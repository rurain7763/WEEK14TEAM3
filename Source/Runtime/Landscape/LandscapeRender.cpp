#include "EnginePCH.h"
#include "LandscapeRender.h"
#include "LandscapeComponent.h"
#include "Landscape.h"
#include "Asset/AssetManager.h"
#include "Collision/Ray.h"
#include "Engine/Scene.h"
#include "Render/Material.h"
#include "Render/RenderCommand.h"
#include "Render/StaticMeshData.h"

TMap<uint64, FLandscapeSharedBuffers> FLandscapeSceneProxy::SharedBuffersMap;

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

	// 높이맵 끝 청크의 실제 크기를 포함해 지형 그리드 범위를 구한다.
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

	// 청크 그리드 좌표를 렌더링과 피킹이 공유하는 정점 위치로 바꾼다.
	FVector GetChunkPosition(const ALandscapeActor& Landscape, const FLandscapeChunkGrid& Grid, int32 X, int32 Y)
	{
		const int32 Width = Landscape.GetHeightMapWidth();
		const int32 Column = FMath::Min(Grid.BaseX + X, Width - 1);
		const int32 Row = FMath::Min(Grid.BaseY + Y, Landscape.GetHeightMapHeight() - 1);
		const float Spacing = Landscape.GetSampleSpacing();
		return FVector((Grid.QuadsY * 0.5f - Y) * Spacing, (X - Grid.QuadsX * 0.5f) * Spacing,
		               FMath::Max(0.f, Landscape.GetHeightMap()[Row * Width + Column] * Landscape.GetHeightMapScale()));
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

// 주어진 직사각형 청크의 LOD 인덱스 버퍼를 만든다.
void FLandscapeSharedBuffers::CreateIndexBuffer(int32 QuadsX, int32 QuadsY, int32 LODLevel)
{
	const int32 RowStride = QuadsX + 1;
	const int32 Step = 1 << LODLevel;

	TArray<uint32> Indices;
	for (int32 Y = 0; Y < QuadsY; Y += Step)
	{
		// 청크 변의 길이가 LOD 간격의 배수가 아니어도 끝 정점을 포함해야 한다.
		const int32 NextY = FMath::Min(Y + Step, QuadsY);
		for (int32 X = 0; X < QuadsX; X += Step)
		{
			const int32 NextX = FMath::Min(X + Step, QuadsX);
			const uint32 LTIndex = Y * RowStride + X;
			const uint32 RTIndex = Y * RowStride + NextX;
			const uint32 LBIndex = NextY * RowStride + X;
			const uint32 RBIndex = NextY * RowStride + NextX;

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

// 모든 청크에 LOD 0을 만들고, 긴 변의 길이에 맞춰 낮은 해상도도 만든다.
void FLandscapeSharedBuffers::CreateIndexBuffers(int32 QuadsX, int32 QuadsY)
{
	const int32 MaxQuads = FMath::Max(QuadsX, QuadsY);
	CreateIndexBuffer(QuadsX, QuadsY, 0);
	for (int32 LODLevel = 1; LODLevel < MaxIndicesBufferCount && (MaxQuads >> LODLevel) >= MinComponentSizeQuads; ++LODLevel)
	{
		MaxLODLevel = LODLevel;
		CreateIndexBuffer(QuadsX, QuadsY, LODLevel);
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

// 가로·세로 쿼드 수가 같은 청크끼리 인덱스 버퍼를 공유한다.
FLandscapeSharedBuffers* FLandscapeSceneProxy::GetOrCreateSharedBuffers(int32 QuadsX, int32 QuadsY)
{
	const uint64 Key = (static_cast<uint64>(QuadsX) << 32) | static_cast<uint64>(QuadsY);
	if (FLandscapeSharedBuffers* Existing = SharedBuffersMap.Find(Key))
		return Existing;

	FLandscapeSharedBuffers& SharedBuffers = SharedBuffersMap.FindOrAdd(Key);
	SharedBuffers.CreateIndexBuffers(QuadsX, QuadsY);

	return &SharedBuffers;
}

void FLandscapeSceneProxy::MakePlane()
{
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);
	ALandscapeActor* LandscapeActor = Cast<ALandscapeActor>(Actual->GetOwner());
	if (!LandscapeActor || !LandscapeActor->HasHeightMap())
	{
		return;
	}

	const int32 SampleBaseX = Actual->GetSectionBaseX();
	const int32 SampleBaseY = Actual->GetSectionBaseY();
	const int32 HeightMapWidth = LandscapeActor->GetHeightMapWidth();
	const int32 HeightMapHeight = LandscapeActor->GetHeightMapHeight();
	const TArray<uint16>& HeightMap = LandscapeActor->GetHeightMap();
	const float HeightMapScale = LandscapeActor->GetHeightMapScale();
	const float SampleSpacing = LandscapeActor->GetSampleSpacing();

	const FLandscapeChunkGrid Grid = GetChunkGrid(*LandscapeActor, *Actual);
	const int32 QuadsX = Grid.QuadsX;
	const int32 QuadsY = Grid.QuadsY;
	if (HeightMapWidth < 1 || HeightMapHeight < 1 || static_cast<int64>(HeightMapWidth) * HeightMapHeight != HeightMap.Num() ||
	    SampleBaseX < 0 || SampleBaseY < 0 || QuadsX < 1 || QuadsY < 1)
	{
		VertexBuffer.reset();
		SharedBuffers = nullptr;
		LocalBounds = FBox{};
		return;
	}

	const int32 RowStride = QuadsX + 1;
	FStaticMeshData PlaneData;
	PlaneData.Vertices.SetNum(RowStride * (QuadsY + 1));
	for (int32 Y = 0; Y <= QuadsY; ++Y)
	{
		const int32 GridY = SampleBaseY + Y;
		const int32 Row = FMath::Min(GridY, HeightMapHeight - 1);
		const int32 UpRow = FMath::Max(0, Row - 1);
		const int32 DownRow = FMath::Min(Row + 1, HeightMapHeight - 1);
		for (int32 X = 0; X <= QuadsX; ++X)
		{
			const int32 GridX = SampleBaseX + X;
			// 한 픽셀뿐인 축은 같은 값을 재사용해야 평면을 만들 수 있다.
			const int32 Column = FMath::Min(GridX, HeightMapWidth - 1);
			const int32 LeftColumn = FMath::Max(0, Column - 1);
			const int32 RightColumn = FMath::Min(Column + 1, HeightMapWidth - 1);
			FVertex& Vertex = PlaneData.Vertices[Y * RowStride + X];
			Vertex.Position = GetChunkPosition(*LandscapeActor, Grid, X, Y);
			Vertex.UV = FVector2(static_cast<float>(GridX) / Grid.TotalQuadsX, static_cast<float>(GridY) / Grid.TotalQuadsY);

			// 청크 경계의 양쪽이 같은 노멀을 얻도록 원본 높이맵의 이웃을 사용한다.
			const float DeltaX = (HeightMap[Row * HeightMapWidth + RightColumn] - HeightMap[Row * HeightMapWidth + LeftColumn]) * HeightMapScale;
			const float DeltaY = (HeightMap[DownRow * HeightMapWidth + Column] - HeightMap[UpRow * HeightMapWidth + Column]) * HeightMapScale;
			const FVector LR(0.f, FMath::Max(1, RightColumn - LeftColumn) * SampleSpacing, DeltaX);
			const FVector UB(-FMath::Max(1, DownRow - UpRow) * SampleSpacing, 0.f, DeltaY);
			Vertex.Normal = FVector::Cross(LR, UB).Normalized();
		}
	}

	PlaneData.RecalculateAABB();
	VertexBuffer = RenderCommand::CreateStaticVertexBuffer(PlaneData.Vertices.GetData(), sizeof(FVertex) * PlaneData.Vertices.Num(), sizeof(FVertex));
	SharedBuffers = GetOrCreateSharedBuffers(QuadsX, QuadsY);
	LocalBounds = PlaneData.AABB;
}

void FLandscapeSceneProxy::GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View)
{
	if (!VertexBuffer || !SharedBuffers)
		return;

	const FAABB& Bounds = GetBounds();

	const auto* LandscapeActor = static_cast<const ALandscapeActor*>(Component->GetOwner());
	// 청크가 커져도 같은 비율의 거리에서 LOD가 바뀌도록 정점 간격을 사용한다.
	const float LODBaseDistance = 2.f * ALandscapeActor::QuadsPerChunk * LandscapeActor->GetSampleSpacing();
	const float DistanceInLODUnitsSquared =
	    (View.CameraPosition - Bounds.Center).SizeSquared() / (LODBaseDistance * LODBaseDistance);
	FVertexBuffer* TargetVertexBuffer = VertexBuffer.get();

	int32 LODLevel = static_cast<int32>(FMath::Min(DistanceInLODUnitsSquared, static_cast<float>(SharedBuffers->MaxLODLevel)));

	// NOTE: LOD 강제 테스트 코드
	#if 0
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);
	int32 XIndex = Actual->GetSectionBaseX() / Actual->GetComponentSizeQuads();
	if (XIndex % 2)
	{
		LODLevel = 0;
	}
	else
	{
		LODLevel = 3;
	}
	#endif

	LODLevel = FMath::Clamp(LODLevel, 0, SharedBuffers->MaxLODLevel);

	FIndexBuffer* TargetIndexBuffer = SharedBuffers->GetIndexBuffer(LODLevel);
	if (!TargetIndexBuffer)
		return;

	VertexFactory.Init(TargetVertexBuffer, TargetIndexBuffer);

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
