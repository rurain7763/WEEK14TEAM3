#pragma once

#include "Engine/EngineTypes.h"
#include "Engine/PrimitiveSceneProxy.h"
#include "Render/ObjectConstants.h"
#include "LandscapeSharedBuffers.h"
#include "Render/VertexFactory.h"

class UMaterial;
class UPrimitiveComponent;
class UStaticMesh;

class FLandscapeSceneProxy : public FPrimitiveSceneProxy
{
public:
	FLandscapeSceneProxy(UPrimitiveComponent* InComponent) : FPrimitiveSceneProxy(InComponent) {}

	void UpdateRenderState() override;
	void UpdateMaterialState();

	float CalcLODFromView(const FVector& ViewPosition);
	float GetNeighborLODFromOffset(const FVector& ViewPosition, int32 OffsetH, int32 OffsetV);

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
