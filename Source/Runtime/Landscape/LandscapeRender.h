#pragma once

#include "Engine/EngineTypes.h"
#include "Engine/PrimitiveSceneProxy.h"
#include "Render/ObjectConstants.h"
#include "Render/StaticMeshData.h"
#include "Render/VertexFactory.h"

class UMaterial;
class UPrimitiveComponent;
class UStaticMesh;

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

class FLandscapeSceneProxy : public FPrimitiveSceneProxy
{
public:
	FLandscapeSceneProxy(UPrimitiveComponent* InComponent) : FPrimitiveSceneProxy(InComponent) {}

	void UpdateRenderState() override;
	void UpdateMaterialState();

	int32 CalcLODFromView(const FVector& ViewPosition);
	int32 GetNeighborLODFromOffset(const FVector& ViewPosition, int32 OffsetH, int32 OffsetV);

	virtual void GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View) override;

	const FBox& GetLocalBounds() const
	{
		return LocalBounds;
	}

private:
	static FLandscapeSharedBuffers* GetOrCreateSharedBuffers(uint32 ComponentSizeQuads);

	void MakePlane();

private:
	static TMap<uint32, FLandscapeSharedBuffers> SharedBuffersMap;

	UStaticMesh* LandscapeMesh = nullptr;
	FLandscapeVertexFactory VertexFactory;

	FLandscapeSharedBuffers* SharedBuffers = nullptr;
	FBox LocalBounds;
	UMaterial* Material = nullptr;
	FLandscapeMaterialConstants MaterialParams{};
};
