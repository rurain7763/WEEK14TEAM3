#include "EnginePCH.h"
#include "Landscape.h"
#include "Asset/AssetManager.h"
#include "Engine/Scene.h"
#include "Render/GeometryGenerator.h"
#include "Render/StaticMeshData.h"
#include "Render/ImageLoader.h"
#include "Core/Misc/Paths.h"
#include "Physics/PhysScene.h"
#include "Physics/PhysicsFilter.h"
#include "Physics/PhysicsMath.h"
#include "Engine/World.h"
#include "Core/Misc/ScopeExit.h"
#include <float.h>

TMap<uint32, FLandscapeSharedBuffers> FLandscapeSceneProxy::SharedBuffersMap;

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

	Material = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial");

	if (Scene)
	{
		Scene->MarkDirty(this);
	}
}

int32 FLandscapeSceneProxy::CalcLODFromView(const FVector& ViewPosition)
{
	if (!SharedBuffers)
	{
		return -1;
	}

	const float LODDistanceInterval = 1000.f;

	const FAABB& Bounds = GetBounds();

	FVector NearestPoint = Bounds.ToBox().GetClosestPointTo(ViewPosition);
	FVector ToView = NearestPoint - ViewPosition;
	int32 LODLevel = ToView.SizeSquared() / (LODDistanceInterval * LODDistanceInterval);

	return FMath::Clamp(LODLevel, 0, SharedBuffers->MaxLODLevel);
}

int32 FLandscapeSceneProxy::GetNeighborLODFromOffset(const FVector& ViewPosition, int32 OffsetH, int32 OffsetV)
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
	return Proxy->CalcLODFromView(ViewPosition);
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

	ALandscapeActor* LandscapeActor = Cast<ALandscapeActor>(Actual->GetOwner());
	if (!LandscapeActor)
	{
		return;
	}

	if (!SharedBuffers)
	{
		return;
	}

	int32 LOD = CalcLODFromView(View.CameraPosition);

	FVertexBuffer* TargetVertexBuffer = SharedBuffers->VertexBuffer.get();
	FIndexBuffer* TargetIndexBuffer = SharedBuffers->GetIndexBuffer(LOD);

	int32 LeftNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, -1, 0);
	LeftNeighborLOD = LeftNeighborLOD > 0 ? LeftNeighborLOD : LOD;

	int32 RightNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 1, 0);
	RightNeighborLOD = RightNeighborLOD > 0 ? RightNeighborLOD : LOD;

	int32 UpNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 0, -1);
	UpNeighborLOD = UpNeighborLOD > 0 ? UpNeighborLOD : LOD;

	int32 BotNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 0, 1);
	BotNeighborLOD = BotNeighborLOD > 0 ? BotNeighborLOD : LOD;

	#if 0
	const int32 LowLevel = 0;
	const int32 HightLevel = 3;
	if (YIndex % 2)
	{
		LODLevel = LowLevel;

		static TUniquePtr<FIndexBuffer> Test;
		if (!Test)
		{
			const uint32 ComponentSizeQuads = Actual->GetComponentSizeQuads();
			const uint32 VertexCount = ComponentSizeQuads + 1;
			const int32 LODLevelFactor = 1 << LODLevel;

			int32 CurrentComponentSizeQuads = ComponentSizeQuads / LODLevelFactor;

			TArray<uint32> Indices;

			// 경계 이전의 삼각형 인덱스를 모두 채운다.
			for (int32 VerticalIndex = 1; VerticalIndex < CurrentComponentSizeQuads - 1; VerticalIndex++)
			{
				for (int32 HorizontalIndex = 1; HorizontalIndex < CurrentComponentSizeQuads - 1; HorizontalIndex++)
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

			int32 LODLevelDiff = HightLevel - LowLevel;
			int32 LODStep = 1 << LODLevelDiff;
			int32 HalfLODStep = LODStep / 2;

			// 우상단 코너
			{
				int32 HorizontalIndex = CurrentComponentSizeQuads - LODStep;

				int32 OuterCornerIndex0 = HorizontalIndex * LODLevelFactor;
				int32 OuterCornerIndex1 = OuterCornerIndex0 + LODLevelFactor * LODStep;
				int32 OuterCornerIndex2 = OuterCornerIndex1 + (VertexCount * LODLevelFactor * LODStep);

				int32 InnerCornerIndex0 = OuterCornerIndex0 + (VertexCount * LODLevelFactor);
				int32 InnerCornerIndex1 = InnerCornerIndex0 + LODLevelFactor * HalfLODStep;
				int32 InnerCornerIndex2 = OuterCornerIndex2 - LODLevelFactor;

				Indices.Add(OuterCornerIndex1);
				Indices.Add(InnerCornerIndex0);
				Indices.Add(OuterCornerIndex0);

				Indices.Add(OuterCornerIndex1);
				Indices.Add(OuterCornerIndex2);
				Indices.Add(InnerCornerIndex2);

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex0 + (LODLevelFactor * i));
					Indices.Add(InnerCornerIndex0 + (LODLevelFactor * (i - 1)));
				}

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex2 - (VertexCount * LODLevelFactor * (i - 1)));
					Indices.Add(InnerCornerIndex2 - (VertexCount * LODLevelFactor * i));
				}
			}

			// 좌상단 코너
			{
				int32 HorizontalIndex = LODStep;

				int32 OuterCornerIndex0 = HorizontalIndex * LODLevelFactor;
				int32 OuterCornerIndex1 = OuterCornerIndex0 - LODLevelFactor * LODStep;
				int32 OuterCornerIndex2 = OuterCornerIndex1 + (VertexCount * LODLevelFactor * LODStep);

				int32 InnerCornerIndex0 = OuterCornerIndex0 + (VertexCount * LODLevelFactor);
				int32 InnerCornerIndex1 = InnerCornerIndex0 - LODLevelFactor * HalfLODStep;
				int32 InnerCornerIndex2 = OuterCornerIndex2 + LODLevelFactor;

				Indices.Add(OuterCornerIndex1);
				Indices.Add(OuterCornerIndex0);
				Indices.Add(InnerCornerIndex0);

				Indices.Add(OuterCornerIndex1);
				Indices.Add(InnerCornerIndex2);
				Indices.Add(OuterCornerIndex2);

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex0 - (LODLevelFactor * (i - 1)));
					Indices.Add(InnerCornerIndex0 - (LODLevelFactor * i));
				}

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex2 - (VertexCount * LODLevelFactor * i));
					Indices.Add(InnerCornerIndex2 - (VertexCount * LODLevelFactor * (i - 1)));
				}
			}

			// 좌하단 코너
			{
				const int32 RowStride = VertexCount * LODLevelFactor;
				const int32 OuterCornerIndex1 = CurrentComponentSizeQuads * RowStride;
				const int32 OuterCornerIndex0 = OuterCornerIndex1 + LODLevelFactor * LODStep;
				const int32 OuterCornerIndex2 = OuterCornerIndex1 - RowStride * LODStep;
				const int32 InnerCornerIndex0 = OuterCornerIndex0 - RowStride;
				const int32 InnerCornerIndex2 = OuterCornerIndex2 + LODLevelFactor;

				Indices.Add(OuterCornerIndex1);
				Indices.Add(InnerCornerIndex0);
				Indices.Add(OuterCornerIndex0);

				Indices.Add(OuterCornerIndex1);
				Indices.Add(OuterCornerIndex2);
				Indices.Add(InnerCornerIndex2);

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex0 - LODLevelFactor * i);
					Indices.Add(InnerCornerIndex0 - LODLevelFactor * (i - 1));
				}

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex2 + RowStride * (i - 1));
					Indices.Add(InnerCornerIndex2 + RowStride * i);
				}
			}

			// 우하단 코너
			{
				const int32 RowStride = VertexCount * LODLevelFactor;
				const int32 OuterCornerIndex1 = CurrentComponentSizeQuads * (RowStride + LODLevelFactor);
				const int32 OuterCornerIndex0 = OuterCornerIndex1 - LODLevelFactor * LODStep;
				const int32 OuterCornerIndex2 = OuterCornerIndex1 - RowStride * LODStep;
				const int32 InnerCornerIndex0 = OuterCornerIndex0 - RowStride;
				const int32 InnerCornerIndex2 = OuterCornerIndex2 - LODLevelFactor;

				Indices.Add(OuterCornerIndex1);
				Indices.Add(OuterCornerIndex0);
				Indices.Add(InnerCornerIndex0);

				Indices.Add(OuterCornerIndex1);
				Indices.Add(InnerCornerIndex2);
				Indices.Add(OuterCornerIndex2);

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex0 + LODLevelFactor * (i - 1));
					Indices.Add(InnerCornerIndex0 + LODLevelFactor * i);
				}

				for (int32 i = 1; i < LODStep; i++)
				{
					Indices.Add(OuterCornerIndex1);
					Indices.Add(InnerCornerIndex2 + RowStride * i);
					Indices.Add(InnerCornerIndex2 + RowStride * (i - 1));
				}
			}

			// 오른쪽
			for (int32 VerticalIndex = LODStep; VerticalIndex < CurrentComponentSizeQuads - LODStep; VerticalIndex += LODStep)
			{
				int32 HorizontalIndex = CurrentComponentSizeQuads - 1;

				int32 LTIndex = VerticalIndex * (VertexCount * LODLevelFactor) + (HorizontalIndex * LODLevelFactor);
				int32 RTIndex = LTIndex + LODLevelFactor;
				int32 LBIndex = LTIndex + (VertexCount * LODLevelFactor * LODStep);
				int32 RBIndex = LBIndex + LODLevelFactor;

				int32 MergePointIndex = LTIndex + (VertexCount * LODLevelFactor * HalfLODStep);
				if (MergePointIndex)
				{
					// 위 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(RTIndex);
						Indices.Add(LTIndex + (VertexCount * LODLevelFactor * i));
						Indices.Add(LTIndex + (VertexCount * LODLevelFactor * (i - 1)));
					}

					// 가운데 삼각형
					Indices.Add(MergePointIndex);
					Indices.Add(RTIndex);
					Indices.Add(RBIndex);

					// 아래 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(RBIndex);
						Indices.Add(LBIndex - (VertexCount * LODLevelFactor * (i - 1)));
						Indices.Add(LBIndex - (VertexCount * LODLevelFactor * i));
					}
				}
				else
				{
					Indices.Add(LTIndex);
					Indices.Add(RTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LBIndex);
				}
			}

			// 왼쪽
			for (int32 VerticalIndex = LODStep; VerticalIndex < CurrentComponentSizeQuads - LODStep; VerticalIndex += LODStep)
			{
				int32 HorizontalIndex = 0;

				int32 LTIndex = VerticalIndex * (VertexCount * LODLevelFactor) + (HorizontalIndex * LODLevelFactor);
				int32 RTIndex = LTIndex + LODLevelFactor;
				int32 LBIndex = LTIndex + (VertexCount * LODLevelFactor * LODStep);
				int32 RBIndex = LBIndex + LODLevelFactor;

				int32 MergePointIndex = RTIndex + (VertexCount * LODLevelFactor * HalfLODStep);
				if (MergePointIndex)
				{
					// 위 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(LTIndex);
						Indices.Add(RTIndex + (VertexCount * LODLevelFactor * (i - 1)));
						Indices.Add(RTIndex + (VertexCount * LODLevelFactor * i));
					}

					// 가운데 삼각형
					Indices.Add(MergePointIndex);
					Indices.Add(LBIndex);
					Indices.Add(LTIndex);

					// 아래 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(LBIndex);
						Indices.Add(RBIndex - (VertexCount * LODLevelFactor * i));
						Indices.Add(RBIndex - (VertexCount * LODLevelFactor * (i - 1)));
					}
				}
				else
				{
					Indices.Add(LTIndex);
					Indices.Add(RTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LBIndex);
				}
			}

			// 위쪽 
			for (int32 HorizontalIndex = LODStep; HorizontalIndex < CurrentComponentSizeQuads - LODStep; HorizontalIndex += LODStep)
			{
				int32 VerticalIndex = 0;

				int32 LTIndex = VerticalIndex * (VertexCount * LODLevelFactor) + (HorizontalIndex * LODLevelFactor);
				int32 RTIndex = LTIndex + LODLevelFactor * LODStep;
				int32 LBIndex = LTIndex + (VertexCount * LODLevelFactor);
				int32 RBIndex = LBIndex + LODLevelFactor * LODStep;

				int32 MergePointIndex = LBIndex + (LODLevelFactor * HalfLODStep);
				if (MergePointIndex)
				{
					// 왼족 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(LTIndex);
						Indices.Add(LBIndex + (LODLevelFactor * i));
						Indices.Add(LBIndex + (LODLevelFactor * (i - 1)));
					}

					// 가운데 삼각형
					Indices.Add(MergePointIndex);
					Indices.Add(LTIndex);
					Indices.Add(RTIndex);

					// 오른쪽 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(RTIndex);
						Indices.Add(RBIndex - (LODLevelFactor * (i - 1)));
						Indices.Add(RBIndex - (LODLevelFactor * i));
					}
				}
				else
				{
					Indices.Add(LTIndex);
					Indices.Add(RTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LBIndex);
				}
			}

			// 아래쪽
			for (int32 HorizontalIndex = LODStep; HorizontalIndex < CurrentComponentSizeQuads - LODStep; HorizontalIndex += LODStep)
			{
				int32 VerticalIndex = CurrentComponentSizeQuads - 1;

				int32 LTIndex = VerticalIndex * (VertexCount * LODLevelFactor) + (HorizontalIndex * LODLevelFactor);
				int32 RTIndex = LTIndex + LODLevelFactor * LODStep;
				int32 LBIndex = LTIndex + (VertexCount * LODLevelFactor);
				int32 RBIndex = LBIndex + LODLevelFactor * LODStep;

				int32 MergePointIndex = LTIndex + (LODLevelFactor * HalfLODStep);
				if (MergePointIndex)
				{
					// 왼족 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(LBIndex);
						Indices.Add(LTIndex + (LODLevelFactor * (i - 1)));
						Indices.Add(LTIndex + (LODLevelFactor * i));
					}

					// 가운데 삼각형
					Indices.Add(MergePointIndex);
					Indices.Add(RBIndex);
					Indices.Add(LBIndex);

					// 오른쪽 삼각형
					for (int32 i = 1; i <= HalfLODStep; i++)
					{
						Indices.Add(RBIndex);
						Indices.Add(RTIndex - (LODLevelFactor * i));
						Indices.Add(RTIndex - (LODLevelFactor * (i - 1)));
					}
				}
				else
				{
					Indices.Add(LTIndex);
					Indices.Add(RTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LTIndex);
					Indices.Add(RBIndex);
					Indices.Add(LBIndex);
				}
			}

			Test = RenderCommand::CreateStaticIndexBuffer(Indices.GetData(), Indices.Num());	
		}

		TargetIndexBuffer = Test.get();
	}
	else
	{
		LODLevel = HightLevel;

		TargetIndexBuffer = SharedBuffers->GetIndexBuffer(LODLevel);
	}
	#endif

	VertexFactory.LandscapeConstants.LOD = LOD;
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

	HeightMapTexture.reset();

	RegisterAllLandscapes();
}

void ALandscapeActor::PostDuplicate(bool bDuplicateForPIE)
{
	RegisterAllLandscapes();
}

void ALandscapeActor::Import(const std::filesystem::path& InHeightMapPath)
{
	FImageData ImageData = ImageLoader::LoadHeightMap(InHeightMapPath.generic_string());
	if (ImageData.Width == 0 || ImageData.Height == 0)
	{
		return;
	}

	// NOTE: 일단 단순 구현
	if ((ImageData.Width - 1) % (int32)ComponentSizeQuads || (ImageData.Height - 1) % (int32)ComponentSizeQuads)
	{
		return;
	}

	// NOTE: Clear components
	TArray<UActorComponent*> CopiedComponents = GetComponents();
	for (UActorComponent* Component : CopiedComponents)
	{
		if (Component->IsA<ULandscapeComponent>() || Component->IsA<ULandscapeHeightfieldCollisionComponent>())
		{
			DestroyComponent(Component);
		}
	}

	ColumnComponentCount = (ImageData.Width - 1) / ComponentSizeQuads;
	RowComponentCount = (ImageData.Height - 1) / ComponentSizeQuads;

	HeightMap.SetNum(ImageData.Width * ImageData.Height);
	std::memcpy(HeightMap.GetData(), ImageData.Pixels.GetData(), ImageData.GetRowPitch() * ImageData.Height);

	HeightMapWidth = ImageData.Width;
	HeightMapHeight = ImageData.Height;
	HeightMapTexture.reset();

	Build();
	RegisterAllLandscapes();
}

bool ALandscapeActor::TryGetSurfaceAtLocation(const FVector& WorldLocation, FLandscapeSurface& OutSurface) const
{
	FVector ActorLocation = GetActorLocation();
	FVector2 Size = GetLandscapeSize();

	FVector2 Min = FVector2(ActorLocation.X - Size.X * 0.5f, ActorLocation.Y - Size.Y * 0.5f);
	FVector2 Max = FVector2(ActorLocation.X + Size.X * 0.5f, ActorLocation.Y + Size.Y * 0.5f);
	if (WorldLocation.X < Min.X || WorldLocation.X > Max.X || WorldLocation.Y < Min.Y || WorldLocation.Y > Max.Y)
	{
		return false;
	}

	const float QuadSizePerComponent = LandscapeDefaultQuadSize / ComponentSizeQuads;

	int32 BaseSampleRow = (ComponentSizeQuads * RowComponentCount) / 2;
	int32 BaseSampleColumn = -(ComponentSizeQuads * ColumnComponentCount) / 2;

	FVector LocalLocation = FVector(WorldLocation.X - ActorLocation.X, WorldLocation.Y - ActorLocation.Y, 0.f) / QuadSizePerComponent;

	FVector LTLocation = FVector(FMath::Clamp(FMath::CeilToInt(LocalLocation.X), -BaseSampleRow + 1, BaseSampleRow), FMath::Clamp(FMath::FloorToInt(LocalLocation.Y), BaseSampleColumn, -BaseSampleColumn - 1), 0.f);
	FVector RTLocation = FVector(LTLocation.X, LTLocation.Y + 1, 0.f);
	FVector LBLocation = FVector(LTLocation.X - 1, LTLocation.Y, 0.f);
	FVector RBLocation = FVector(LTLocation.X - 1, LBLocation.Y + 1, 0.f);

	FTriangle TriangleA = FTriangle(LTLocation, RTLocation, RBLocation);
	FTriangle TriangleB = FTriangle(LTLocation, RBLocation, LBLocation);

	FTriangle* SurfaceTriangle = nullptr;
	if (TriangleA.IsInside(LocalLocation))
	{
		SurfaceTriangle = &TriangleA;
	}
	else if (TriangleB.IsInside(LocalLocation))
	{
		SurfaceTriangle = &TriangleB;
	}
	else
	{
		return false;
	}

	float U, V, W;
	SurfaceTriangle->GetBarycentricCoordinates(LocalLocation, U, V, W);

	int32 SampleHeightMapColumn0 = SurfaceTriangle->Vertex0.Y - BaseSampleColumn;
	int32 SampleHeightMapRow0 = BaseSampleRow - SurfaceTriangle->Vertex0.X;
	float Height0 = GetScaledHeight(SampleHeightMapRow0 * HeightMapWidth + SampleHeightMapColumn0);

	int32 SampleHeightMapColumn1 = SurfaceTriangle->Vertex1.Y - BaseSampleColumn;
	int32 SampleHeightMapRow1 = BaseSampleRow - SurfaceTriangle->Vertex1.X;
	float Height1 = GetScaledHeight(SampleHeightMapRow1 * HeightMapWidth + SampleHeightMapColumn1);

	int32 SampleHeightMapColumn2 = SurfaceTriangle->Vertex2.Y - BaseSampleColumn;
	int32 SampleHeightMapRow2 = BaseSampleRow - SurfaceTriangle->Vertex2.X;
	float Height2 = GetScaledHeight(SampleHeightMapRow2 * HeightMapWidth + SampleHeightMapColumn2);

	float Height = W * Height0 + U * Height1 + V * Height2;

	OutSurface.Location = FVector(WorldLocation.X, WorldLocation.Y, ActorLocation.Z + Height);

	SurfaceTriangle->Vertex0 = FVector(SurfaceTriangle->Vertex0.X * QuadSizePerComponent, SurfaceTriangle->Vertex0.Y * QuadSizePerComponent, Height0);
	SurfaceTriangle->Vertex1 = FVector(SurfaceTriangle->Vertex1.X * QuadSizePerComponent, SurfaceTriangle->Vertex1.Y * QuadSizePerComponent, Height1);
	SurfaceTriangle->Vertex2 = FVector(SurfaceTriangle->Vertex2.X * QuadSizePerComponent, SurfaceTriangle->Vertex2.Y * QuadSizePerComponent, Height2);

	OutSurface.Normal = SurfaceTriangle->GetNormal();

	return true;
}

float ALandscapeActor::GetScaledHeightAtLocation(const FVector& WorldLocation) const
{
	if (!HasHeightMap())
	{
		return 0.0f;
	}

	FVector ActorLocation = GetActorLocation();
	FVector2 Size = GetLandscapeSize();

	float LocalX = WorldLocation.X - (ActorLocation.X - Size.X * 0.5f);
	float LocalY = WorldLocation.Y - (ActorLocation.Y - Size.Y * 0.5f);
	int32 SampleX = FMath::Clamp(static_cast<int32>(LocalX / LandscapeDefaultQuadSize), 0, HeightMapWidth - 1);
	int32 SampleY = FMath::Clamp(static_cast<int32>(LocalY / LandscapeDefaultQuadSize), 0, HeightMapHeight - 1);
	int32 SampleIndex = SampleY * HeightMapWidth + SampleX;

	return GetHeight(SampleIndex) * HeightMapScale;
}

void ALandscapeActor::Build()
{
	FVector2 LTPivot = FVector2(LandscapeDefaultQuadSize * (RowComponentCount - 1) * 0.5f, -LandscapeDefaultQuadSize * (ColumnComponentCount - 1) * 0.5f);
	int32 CurrentSectionBaseX = 0, CurrentSectionBaseY = 0;

	for (int32 i = 0; i < RowComponentCount; i++)
	{
		for (int32 j = 0; j < ColumnComponentCount; j++)
		{
			ULandscapeComponent* Chunk = CreateDefaultSubobject<ULandscapeComponent>(std::format("Chunk_{}_{}", i, j));
			Chunk->SetSectionBase(CurrentSectionBaseX, CurrentSectionBaseY);
			Chunk->SetComponentSizeQuads(ComponentSizeQuads);

			ULandscapeHeightfieldCollisionComponent* Collision = CreateDefaultSubobject<ULandscapeHeightfieldCollisionComponent>(std::format("Collision_{}_{}", i, j));
			Collision->SetSectionBase(CurrentSectionBaseX, CurrentSectionBaseY);
			Collision->SetCollisionSizeQuads(ComponentSizeQuads);
			Collision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

			FVector2 Pivot = LTPivot + FVector2(-LandscapeDefaultQuadSize * i, LandscapeDefaultQuadSize * j);
			Chunk->SetWorldLocation(FVector(Pivot.X, Pivot.Y, 0.f), false);
			Collision->SetWorldLocation(FVector(Pivot.X, Pivot.Y, 0.f), false);

			CurrentSectionBaseX += ComponentSizeQuads;
		}

		CurrentSectionBaseX = 0;
		CurrentSectionBaseY += ComponentSizeQuads;
	}
}

void ALandscapeActor::RegisterAllLandscapes()
{
	LandscapeComponents.Reset();
	for (UActorComponent* Component : GetComponents())
	{
		if (ULandscapeComponent* Landscape = Cast<ULandscapeComponent>(Component))
		{
			int32 IndexX = Landscape->GetSectionBaseX() / Landscape->GetComponentSizeQuads();
			int32 IndexY = Landscape->GetSectionBaseY() / Landscape->GetComponentSizeQuads();
			int32 Index1D = IndexY * ColumnComponentCount + IndexX;

			if (LandscapeComponents.Num() <= Index1D)
			{
				LandscapeComponents.SetNum(Index1D + 1);
			}

			LandscapeComponents[Index1D] = Landscape;
		}
	}
}

void ALandscapeActor::EnsureHeightMapTexture()
{
	if (HeightMapTexture || !HasHeightMap())
	{
		return;
	}

	FTextureDesc TexDesc;
	TexDesc.Width = HeightMapWidth;
	TexDesc.Height = HeightMapHeight;
	TexDesc.Format = ETextureFormat::R16_UInt;
	TexDesc.Usage = ETextureUsage::Immutable;
	TexDesc.BindFlags = ETextureBindFlags::ShaderResource;

	HeightMapTexture = RenderCommand::CreateTexture2D(TexDesc, HeightMap.GetData());
}

void ULandscapeHeightfieldCollisionComponent::SetSectionBase(int32 X, int32 Y)
{
	if (SectionBaseX == X && SectionBaseY == Y)
	{
		return;
	}

	SectionBaseX = X;
	SectionBaseY = Y;
}

bool ULandscapeHeightfieldCollisionComponent::ShouldCreatePhysicsState() const
{
	const UWorld* World = GetWorld();
	if (GetCollisionEnabled() == ECollisionEnabled::NoCollision || !World || !World->IsPhysicsActive())
	{
		return false;
	}

	AActor* Owner = GetOwner();
	if (!Owner || !Owner->IsA<ALandscapeActor>())
	{
		return false;
	}

	return true;
}

bool ULandscapeHeightfieldCollisionComponent::OnCreatePhysicsState()
{
	SetSimulatePhysics(false);
	SetMobility(EComponentMobility::Static);
	SetCollisionResponseToChannel(ECollisionChannel::ECC_Visibility, ECollisionResponse::ECR_Block);

	ALandscapeActor* Landscape = Cast<ALandscapeActor>(GetOwner());

	FPhysScene* Scene = GetWorld()->GetPhysicsScene();

	const TArray<uint16>& HeightMap = Landscape->GetHeightMap();

	int32 VertexCount = CollisionSizeQuads + 1;

	FLandscapePhysicsSetup Setup;
	Setup.FilterData = PhysicsFilter::MakeFilterData(GetBodyInstance());
	Setup.Samples.SetNum(VertexCount * VertexCount);
	for (int32 RowIndex = 0; RowIndex < VertexCount; RowIndex++)
	{
		for (int32 ColumnIndex = 0; ColumnIndex < VertexCount; ColumnIndex++)
		{
			int32 SampleIndex = RowIndex * VertexCount + ColumnIndex;
			int32 HeightMapIndex = (SectionBaseY + RowIndex) * Landscape->GetHeightMapWidth() + (SectionBaseX + ColumnIndex);

			auto& Sample = Setup.Samples[SampleIndex];
			Sample.height = Landscape->GetHeight(HeightMapIndex);
			Sample.materialIndex0 = 0;
			Sample.materialIndex1 = 0;
			Sample.setTessFlag(); // 삼각형 분할 플래그를 설정 (우리 엔진에서는 좌상단에서 우하단 대각선으로 그어서 Quad를 만듬)
		}
	}

	Setup.RowCount = VertexCount;
	Setup.ColumnCount = VertexCount;
	Setup.HeightScale = Landscape->GetHeightMapScale();
	Setup.RowSampleScale = LandscapeDefaultQuadSize / CollisionSizeQuads;
	Setup.ColumnSampleScale = LandscapeDefaultQuadSize / CollisionSizeQuads;
	Setup.GeometryPosition = GetWorldLocation();
	
	FLandscapePhysicsInstance PhysicsInstance;

	bool bSuccess = PhysicsInstance.Init(Setup, *Scene) && BodyInstance.InitBodyFromExisting(PhysicsInstance.Actor, this, *Scene);
	if (!bSuccess)
	{
		PhysicsInstance.Term();
	}

	return bSuccess;
}

void ULandscapeHeightfieldCollisionComponent::OnDestroyPhysicsState()
{
	BodyInstance.TermBody();
}

void ULandscapeHeightfieldCollisionComponent::SetCollisionSizeQuads(int32 InComponentSizeQuads)
{
	if (CollisionSizeQuads == InComponentSizeQuads)
	{
		return;
	}

	CollisionSizeQuads = InComponentSizeQuads;
}

bool FLandscapePhysicsInstance::Init(const FLandscapePhysicsSetup& Setup, FPhysScene& Scene)
{
	using namespace physx;

	PxPhysics* CorePhysics = Scene.GetPhysics();
	PxScene* CoreScene = Scene.GetPhysXScene();

	PxCookingParams Parameters(CorePhysics->getTolerancesScale());
	PxCooking* Cooking = PxCreateCooking(PX_PHYSICS_VERSION, CorePhysics->getFoundation(), Parameters);
	if (!Cooking)
	{
		return false;
	}
	
	ON_SCOPE_EXIT
	{
		Cooking->release();
	};

	PxHeightFieldDesc Desc;
	Desc.nbRows = Setup.RowCount;
	Desc.nbColumns = Setup.ColumnCount;
	Desc.samples.data = Setup.Samples.GetData();
	Desc.samples.stride = sizeof(physx::PxHeightFieldSample);

	PxHeightField* Field = Cooking->createHeightField(Desc, CorePhysics->getPhysicsInsertionCallback());
	if (!Field)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Field->release();
	};

	PxMaterial* DefaultMaterial = Scene.AcquireMaterial(nullptr);

	const PxHeightFieldGeometry Geometry(Field, PxMeshGeometryFlags(), Setup.HeightScale, Setup.RowSampleScale, Setup.ColumnSampleScale);

	const PxQuat Rotation = PxQuat(PxPi, PxVec3(0.f, 0.f, 1.f)) * PxQuat(PxHalfPi, PxVec3(1.f, 0.f, 0.f));
	Actor = CorePhysics->createRigidStatic(PxTransform(PhysicsMath::ToPx(Setup.GeometryPosition + FVector(LandscapeDefaultQuadSize * 0.5f, -LandscapeDefaultQuadSize * 0.5f, 0.f)), Rotation));
	if (!Actor)
	{
		return false;
	}

	PxShape* Shape = CorePhysics->createShape(Geometry, *DefaultMaterial);
	if (!Shape)
	{
		return false;
	}

	ON_SCOPE_EXIT
	{
		Shape->release();
	};

	Shape->setSimulationFilterData(Setup.FilterData);

	if (!Actor->attachShape(*Shape))
	{
		return false;
	}

	return true;
}

void FLandscapePhysicsInstance::Term()
{
	if (!Actor)
	{
		return;
	}

	if (Actor->getScene())
	{
		Actor->getScene()->removeActor(*Actor);
	}

	Actor->release();
	Actor = nullptr;
}
