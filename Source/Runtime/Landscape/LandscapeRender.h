#pragma once

#include "Engine/EngineTypes.h"
#include "Engine/PrimitiveSceneProxy.h"
#include "Render/ObjectConstants.h"

class UMaterial;
class UPrimitiveComponent;
class UStaticMesh;

struct FLandscapeSharedBuffers
{
	const static int32 MaxIndicesBufferCount = 5;
	const static int32 MinComponentSizeQuads = 8;

	struct FIndexBufferEntry
	{
		TUniquePtr<FIndexBuffer> IndicesBuffers[4][4];
	};

	TUniquePtr<FIndexBuffer> LODIndicesBuffers[MaxIndicesBufferCount];
	int32 MaxLODLevel = 0;

	void CreateIndexBuffer(int32 QuadsX, int32 QuadsY, int32 LODLevel);
	void CreateIndexBuffers(int32 QuadsX, int32 QuadsY);

	inline FIndexBuffer* GetIndexBuffer(uint32 LODLevel) const
	{
		return LODIndicesBuffers[LODLevel].get();
	}
};

class FLandscapeSceneProxy : public FPrimitiveSceneProxy
{
public:
	FLandscapeSceneProxy(UPrimitiveComponent* InComponent) : FPrimitiveSceneProxy(InComponent) {}

	void UpdateRenderState() override;
	void UpdateMaterialState();

	virtual void GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View) override;

	const FBox& GetLocalBounds() const
	{
		return LocalBounds;
	}

private:
	static FLandscapeSharedBuffers* GetOrCreateSharedBuffers(int32 QuadsX, int32 QuadsY);

	void MakePlane();

private:
	static TMap<uint64, FLandscapeSharedBuffers> SharedBuffersMap;

	UStaticMesh* LandscapeMesh = nullptr;
	FLocalVertexFactory VertexFactory;

	TUniquePtr<FVertexBuffer> VertexBuffer;
	FBox LocalBounds;
	FLandscapeSharedBuffers* SharedBuffers = nullptr;
	UMaterial* Material = nullptr;
	FLandscapeMaterialConstants MaterialParams{};
};
