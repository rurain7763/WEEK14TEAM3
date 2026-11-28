#include "EnginePCH.h"
#include "Landscape.h"
#include "Asset/AssetManager.h"
#include "Engine/Scene.h"
#include "Render/GeometryGenerator.h"
#include "Render/StaticMeshData.h"
#include "Core/Misc/Paths.h"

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

	Material = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial");

	if (Scene)
	{
		Scene->MarkDirty(this);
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
	for (int32 i = 0; i < VerticalPoints; i++)
	{
		for (int32 j = 0; j < HorizontalPoints; j++)
		{
			int32 VertexIndex = i * HorizontalPoints + j;
			FVertex& Vertex = PlaneData->Vertices[VertexIndex];

			const int32 SampleRow = SampleBaseY + i;
			const int32 SampleColumn = SampleBaseX + j;
			const int32 HeightMapIndex = SampleRow * HeightMapWidth + SampleColumn;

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
	Packet.StartIndex = 0;
	Packet.IndexCount = TargetIndexBuffer->GetIndexCount();
}

FPrimitiveSceneProxy* ULandscapeComponent::CreateSceneProxy()
{
	return new FLandscapeSceneProxy(this);
}

void ULandscapeComponent::SetSectionBase(int32 X, int32 Y)
{
	if (SectionBaseX == X && SectionBaseY == Y)
	{
		return;
	}

	SectionBaseX = X;
	SectionBaseY = Y;
	
	FPrimitiveSceneProxy* Proxy = GetSceneProxy();
	if (Proxy)
	{
		Proxy->UpdateRenderState();
	}
}

FBox ULandscapeComponent::CalcLocalBounds() const
{
	FLandscapeSceneProxy* Proxy = static_cast<FLandscapeSceneProxy*>(GetSceneProxy());
	return Proxy ? Proxy->GetLocalBounds() : Super::CalcLocalBounds();
}

void ULandscapeComponent::SetComponentSizeQuads(int32 InComponentSizeQuads)
{
	if (ComponentSizeQuads == InComponentSizeQuads)
	{
		return;
	}

	ComponentSizeQuads = InComponentSizeQuads;

	FPrimitiveSceneProxy* Proxy = GetSceneProxy();
	if (Proxy)
	{
		Proxy->UpdateRenderState();
	}
}

ULandscapeComponent::ULandscapeComponent()
{
}

ALandscapeActor::ALandscapeActor()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>("RootComponent");
	SetRootComponent(Root);
}

void ALandscapeActor::Serialize(FStructuredArchive::FRecord Record)
{
	Super::Serialize(Record);

	FArchive& Ar = Record.GetUnderlyingArchive();

	if (auto HeightMapSlot = Record.TryEnterField("HeightMap", true))
	{
		int32 HeightMapNum = HeightMap.Num();
		
		auto HeightMapRecord = HeightMapSlot->EnterArray(HeightMapNum);
		if (Ar.IsLoading())
		{
			HeightMap.SetNum(HeightMapNum);
		}

		for (int32 i = 0; i < HeightMapNum; i++)
		{
			HeightMapRecord << HeightMap[i];
		}
	}
}

void ALandscapeActor::Import(const std::filesystem::path& InHeightMapPath)
{
	std::ifstream File(FPaths::EngineDir() / InHeightMapPath, std::ios::binary);
	if (!File.is_open())
	{
		return;
	}

	// NOTE: Clear components
	for (UActorComponent* Component : GetComponents())
	{
		if (ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component))
		{
			DestroyComponent(Component);
		}
	}

	File.seekg(0, std::ios::end);
	std::streamsize FileSize = File.tellg();
	File.seekg(0, std::ios::beg);

	int32 Size = FileSize / sizeof(int16);

	HeightMap.SetNum(Size);
	File.read(reinterpret_cast<char*>(HeightMap.GetData()), sizeof(int16) * Size);

	HeightMapWidth = 257;
	HeightMapHeight = 257;

	Build();
}

void ALandscapeActor::Build()
{
	int32 RowChunkCount = 4;
	int32 ColumnticChunkCount = 4;
	float SizePerChunk = 100.f;
	float HalfSizePerChunk = SizePerChunk * 0.5f;
	int32 ComponentSizeQuads = 64;

	FVector2 LTPivot = FVector2(HalfSizePerChunk * (RowChunkCount - 1), -HalfSizePerChunk * (ColumnticChunkCount - 1));
	int32 CurrentSectionBaseX = 0, CurrentSectionBaseY = 0;
	for (int32 i = 0; i < RowChunkCount; i++)
	{
		for (int32 j = 0; j < ColumnticChunkCount; j++)
		{
			ULandscapeComponent* Chunk = CreateDefaultSubobject<ULandscapeComponent>(std::format("Chunk_{}_{}", i, j));
			Chunk->SetSectionBase(CurrentSectionBaseX, CurrentSectionBaseY);
			Chunk->SetComponentSizeQuads(ComponentSizeQuads);

			// NOTE: Calc pivot location
			FVector2 Pivot = LTPivot + FVector2(-SizePerChunk * i, SizePerChunk * j);

			Chunk->SetWorldLocation(FVector(Pivot.X, Pivot.Y, 0.f), false);

			CurrentSectionBaseX += ComponentSizeQuads;
		}

		CurrentSectionBaseX = 0;
		CurrentSectionBaseY += ComponentSizeQuads;
	}
}

