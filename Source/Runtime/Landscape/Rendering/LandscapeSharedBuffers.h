#pragma once

#include "Render/StaticMeshData.h"
#include "Render/VertexFactory.h"

struct FLandscapeSharedBuffers
{
	const static int32 MaxIndicesBufferCount = 5;
	const static uint32 MinComponentSizeQuads = 8;

	TUniquePtr<FStaticMeshData> MeshData;
	TUniquePtr<FVertexBuffer> VertexBuffer;

	TUniquePtr<FIndexBuffer> LODIndicesBuffers[MaxIndicesBufferCount];
	int32 MaxLODLevel = -1;

	void SetMaxLODLevel(uint32 ComponentSizeQuads);
	void CreateVertexBuffer(uint32 ComponentSizeQuads);
	void CreateIndexBuffer(uint32 ComponentSizeQuads, int32 LODLevel);
	void CreateIndexBuffers(uint32 ComponentSizeQuads);

	inline FIndexBuffer* GetIndexBuffer(uint32 LODLevel) const
	{
		return LODIndicesBuffers[LODLevel].get();
	}
};
