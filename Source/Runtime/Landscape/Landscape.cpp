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

	MaxLODLevel = 0;
	while (CurrentComponentSizeQuads >= MinComponentSizeQuads)
	{
		MaxLODLevel++;
		CurrentComponentSizeQuads >>= 1;
	}

	for (int32 i = 0; i < MaxLODLevel; i++)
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
	const float LODDistanceInterval = 200.f;

	const FAABB& Bounds = GetBounds();

	FVector ToView = ViewPosition - Bounds.Center;

	int32 LODLevel = ToView.SizeSquared() / (LODDistanceInterval * LODDistanceInterval);
	return FMath::Clamp(LODLevel, 0, SharedBuffers->MaxLODLevel);
}

int32 FLandscapeSceneProxy::GetNeighborLODFromOffset(const FVector& ViewPosition, int32 OffsetH, int32 OffsetV)
{
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);

	ALandscapeActor* LandscapeActor = Cast<ALandscapeActor>(Actual->GetOwner());
	if (!LandscapeActor)
	{
		return 0;
	}

	int32 SectionIndexX = Actual->GetSectionBaseX() / Actual->GetComponentSizeQuads();
	int32 SectionIndexY = Actual->GetSectionBaseY() / Actual->GetComponentSizeQuads();

	ULandscapeComponent* Landscape = LandscapeActor->GetLandscape(SectionIndexX + OffsetH, SectionIndexY + OffsetV);
	if (!Landscape)
	{
		return 0;
	}

	FLandscapeSceneProxy* Proxy = static_cast<FLandscapeSceneProxy*>(Landscape->GetSceneProxy());
	return Proxy->CalcLODFromView(ViewPosition);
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

void FLandscapeSceneProxy::GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View)
{
	FVertexBuffer* TargetVertexBuffer = VertexBuffer.get();

	int32 LODLevel = CalcLODFromView(View.CameraPosition);
	FIndexBuffer* TargetIndexBuffer = SharedBuffers->GetIndexBuffer(LODLevel);

	#if 1
	int32 LeftNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, -1, 0);
	int32 RightNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 1, 0);
	int32 UpNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 0, -1);
	int32 BotNeighborLOD = GetNeighborLODFromOffset(View.CameraPosition, 0, 1);

	// NOTE: LOD 강제 테스트 코드
	ULandscapeComponent* Actual = Cast<ULandscapeComponent>(Component);
	int32 XIndex = Actual->GetSectionBaseX() / Actual->GetComponentSizeQuads();
	int32 YIndex = Actual->GetSectionBaseY() / Actual->GetComponentSizeQuads();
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

	RegisterAllLandscapes();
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
	RegisterAllLandscapes();
}

void ALandscapeActor::Build()
{
	FVector2 LTPivot = FVector2(HalfSizePerChunk * (RowComponentCount - 1), -HalfSizePerChunk * (ColumnComponentCount - 1));
	int32 CurrentSectionBaseX = 0, CurrentSectionBaseY = 0;
	for (int32 i = 0; i < RowComponentCount; i++)
	{
		for (int32 j = 0; j < ColumnComponentCount; j++)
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

