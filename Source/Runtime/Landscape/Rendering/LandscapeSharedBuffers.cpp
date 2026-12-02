#include "EnginePCH.h"
#include "LandscapeSharedBuffers.h"
#include "Landscape/Landscape.h"
#include "Render/GeometryGenerator.h"
#include "Render/RenderCommand.h"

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
