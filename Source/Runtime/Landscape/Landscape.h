#pragma once

#include "Engine/EngineTypes.h"
#include "Engine/PrimitiveSceneProxy.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Landscape.generated.h"

struct FStaticMeshData;

struct FLandscapeSharedBuffers
{
	const static int32 MaxIndicesBufferCount = 5;
	const static uint32 MinComponentSizeQuads = 8;

	struct FIndexBufferEntry
	{
		TUniquePtr<FIndexBuffer> IndicesBuffers[4][4];
	};

	TUniquePtr<FIndexBuffer> LODIndicesBuffers[MaxIndicesBufferCount];
	int32 MaxLODLevel;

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

	UStaticMesh* LandscapeMesh;
	FLocalVertexFactory VertexFactory;

	TUniquePtr<FVertexBuffer> VertexBuffer;
	FBox LocalBounds;
	FLandscapeSharedBuffers* SharedBuffers;
	UMaterial* Material;
};

UCLASS()
class ULandscapeComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	ULandscapeComponent();

	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;

	void SetSectionBase(int32 X, int32 Y);

	FBox CalcLocalBounds() const override;
	
	inline int32 GetSectionBaseX() const
	{
		return SectionBaseX;
	}

	inline int32 GetSectionBaseY() const
	{
		return SectionBaseY;
	}

	void SetComponentSizeQuads(int32 InComponentSizeQuads);

	inline int32 GetComponentSizeQuads() const
	{
		return ComponentSizeQuads;
	}

private:
	UPROPERTY(EditAnywhere)
	int32 SectionBaseX = 0;

	UPROPERTY(EditAnywhere)
	int32 SectionBaseY = 0;

	UPROPERTY(EditAnywhere)
	int32 ComponentSizeQuads = 64;
};

UCLASS()
class ALandscapeActor : public AActor
{
	GENERATED_BODY()

public:
	ALandscapeActor();

	void Serialize(FStructuredArchive::FRecord Record) override;

	void Import(const std::filesystem::path& InHeightMapPath);

	inline float GetHeightMapScale() const
	{
		return HeightMapScale;
	}

	inline int32 GetHeightMapWidth() const
	{
		return HeightMapWidth;
	}

	inline int32 GetHeightMapHeight() const
	{
		return HeightMapHeight;
	}

	inline const TArray<uint16>& GetHeightMap() const
	{
		return HeightMap;
	}

	inline bool HasHeightMap() const
	{
		return HeightMap.Num();
	}

private:
	void Build();

private:
	UPROPERTY(EditAnywhere)
	float HeightMapScale = 0.01f;

	UPROPERTY()
	int32 HeightMapWidth = 0;

	UPROPERTY()
	int32 HeightMapHeight = 0;

	TArray<uint16> HeightMap;
};