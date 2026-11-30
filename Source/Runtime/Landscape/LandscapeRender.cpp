#include "EnginePCH.h"
#include "LandscapeRender.h"
#include "LandscapeComponent.h"
#include "Landscape.h"
#include "Asset/AssetManager.h"
#include "Engine/Scene.h"
#include "Render/GeometryGenerator.h"
#include "Render/Material.h"
#include "Render/StaticMeshData.h"

TMap<uint32, FLandscapeSharedBuffers> FLandscapeSceneProxy::SharedBuffersMap;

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
	uint32 CurrentComponentSizeQuads = ComponentSizeQuads;
	uint32 LODLevel = 0;
	while (CurrentComponentSizeQuads >= MinComponentSizeQuads)
	{
		MaxLODLevel = LODLevel;

		CreateIndexBuffer(ComponentSizeQuads, LODLevel);
		CurrentComponentSizeQuads >>= 1;
		LODLevel++;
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

FLandscapeSharedBuffers* FLandscapeSceneProxy::GetOrCreateSharedBuffers(uint32 ComponentSizeQuads)
{
	if (SharedBuffersMap.Contains(ComponentSizeQuads))
	{
		return &SharedBuffersMap[ComponentSizeQuads];
	}

	FLandscapeSharedBuffers& SharedBuffers = SharedBuffersMap.FindOrAdd(ComponentSizeQuads);
	SharedBuffers.CreateIndexBuffers(ComponentSizeQuads);

	return &SharedBuffers;
}

void FLandscapeSceneProxy::MakePlane()
{
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);

	ALandscapeActor* LandscapeActor = Cast<ALandscapeActor>(Actual->GetOwner());
	if (!LandscapeActor)
	{
		return;
	}

	if (!LandscapeActor->HasHeightMap())
	{
		return;
	}

	float SizePerChunk = 100.f;

	const int32 SampleBaseX = Actual->GetSectionBaseX();
	const int32 SampleBaseY = Actual->GetSectionBaseY();
	const int32 HorizontalSplits = Actual->GetComponentSizeQuads();
	const int32 VerticalSplits = Actual->GetComponentSizeQuads();
	const int32 HeightMapWidth = LandscapeActor->GetHeightMapWidth();
	const int32 HeightMapHeight = LandscapeActor->GetHeightMapHeight();
	const TArray<uint16>& HeightMap = LandscapeActor->GetHeightMap();
	const float HeightMapScale = LandscapeActor->GetHeightMapScale();

	FVector2 SampleSize = FVector2(SizePerChunk / VerticalSplits, SizePerChunk / HorizontalSplits);

	auto PlaneData = FGeometryGenerator::CreatePlane(SizePerChunk, HorizontalSplits, VerticalSplits, FVector4(1.0f, 1.0f, 1.0f, 1.0f));

	int32 VerticalPoints = VerticalSplits + 1;
	int32 HorizontalPoints = HorizontalSplits + 1;
	const float InvMaxCol = HeightMapWidth > 1 ? 1.0f / static_cast<float>(HeightMapWidth - 1) : 0.0f;
	const float InvMaxRow = HeightMapHeight > 1 ? 1.0f / static_cast<float>(HeightMapHeight - 1) : 0.0f;
	for (int32 i = 0; i < VerticalPoints; i++)
	{
		for (int32 j = 0; j < HorizontalPoints; j++)
		{
			int32 VertexIndex = i * HorizontalPoints + j;
			FVertex& Vertex = PlaneData->Vertices[VertexIndex];

			const int32 SampleRow = SampleBaseY + i;
			const int32 SampleColumn = SampleBaseX + j;
			const int32 HeightMapIndex = SampleRow * HeightMapWidth + SampleColumn;

			// SplatMap은 지형 전체를 한 장으로 덮으므로 청크 로컬 UV 대신 전체 0..1 Splat UV를 쓴다.
			Vertex.UV = FVector2(static_cast<float>(SampleColumn) * InvMaxCol,
			                     static_cast<float>(SampleRow) * InvMaxRow);

			if (HeightMapIndex < HeightMap.Num())
			{
				const float TargetHeight = HeightMap[HeightMapIndex] * HeightMapScale;
				Vertex.Position.Z = FMath::Max(TargetHeight, Vertex.Position.Z);
			}
		}
	}

	// NOTE: 중앙차분 (이웃 점들로 부터 노말을 구한다)
	for (int32 i = 0; i < VerticalPoints; i++)
	{
		for (int32 j = 0; j < HorizontalPoints; j++)
		{
			int32 VertexIndex = i * HorizontalPoints + j;
			FVertex& Vertex = PlaneData->Vertices[VertexIndex];

			const int32 SampleRow = SampleBaseY + i;
			const int32 SampleColumn = SampleBaseX + j;

			int32 LeftHeightIndex = SampleColumn - 1 < 0 ? SampleRow * HeightMapWidth : SampleRow * HeightMapWidth + SampleColumn - 1;
			int32 RightHeightIndex = SampleColumn + 1 >= HeightMapWidth ? SampleRow * HeightMapWidth + SampleColumn : SampleRow * HeightMapWidth + SampleColumn + 1;
			FVector LR = FVector(0.f, SampleSize.Y * (RightHeightIndex - LeftHeightIndex), HeightMap[RightHeightIndex] - HeightMap[LeftHeightIndex]);
			LR.Z *= HeightMapScale;

			int32 UpVertexIndex = SampleRow - 1 < 0 ? SampleColumn : (SampleRow - 1) * HeightMapWidth + SampleColumn;
			int32 BotVertexIndx = SampleRow + 1 >= HeightMapHeight ? SampleRow * HeightMapWidth + SampleColumn : (SampleRow + 1) * HeightMapWidth + SampleColumn;
			FVector UB = FVector(SampleSize.X * (UpVertexIndex - BotVertexIndx) / HeightMapWidth, 0.f, HeightMap[BotVertexIndx] - HeightMap[UpVertexIndex]);
			UB.Z *= HeightMapScale;

			Vertex.Normal = FVector::Cross(LR, UB).Normalized();
		}
	}

	PlaneData->RecalculateAABB();

	VertexBuffer = RenderCommand::CreateStaticVertexBuffer(PlaneData->Vertices.GetData(), sizeof(FVertex) * static_cast<uint32>(PlaneData->Vertices.size()), sizeof(FVertex));
	SharedBuffers = GetOrCreateSharedBuffers(Actual->GetComponentSizeQuads());

	LocalBounds = PlaneData->AABB;
}

void FLandscapeSceneProxy::GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View)
{
	const FAABB& Bounds = GetBounds();

	FVertexBuffer* TargetVertexBuffer = VertexBuffer.get();

	FVector ToView = View.CameraPosition - Bounds.Center;

	int32 LODLevel = ToView.SizeSquared() / (200.f * 200.f);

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
