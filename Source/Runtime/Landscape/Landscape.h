#pragma once

#include "GameFramework/Actor.h"
#include "Math/EngineMath.h"
#include "Render/ObjectConstants.h"
#include "Landscape.generated.h"

class UMaterial;
class UTexture2D;

struct FLandscapeLayer
{
	UTexture2D* AlbedoTexture = nullptr;
	UTexture2D* NormalTexture = nullptr;
	float TileScale = 0.05f;
};

UCLASS()
class ALandscapeActor : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 WeightmapCount = FLandscapeMaterialConstants::WeightmapCount;
	static constexpr int32 ChannelsPerWeightmap = FLandscapeMaterialConstants::ChannelsPerWeightmap;
	static constexpr int32 MaxLayerCount = FLandscapeMaterialConstants::LayerCount;
	static constexpr int32 QuadsPerChunk = 64;

	ALandscapeActor();

	void Serialize(FStructuredArchive::FRecord Record) override;

	bool Import(const std::filesystem::path& InHeightMapPath);
	bool ImportHeightMapPng(const std::filesystem::path& InHeightMapPath);

	void SetSplatMap(int32 MapIndex, UTexture2D* InSplatMap);
	void SetLayerAlbedo(int32 LayerIndex, UTexture2D* InAlbedo);
	void SetLayerNormal(int32 LayerIndex, UTexture2D* InNormal);
	void SetLayerTileScale(int32 LayerIndex, float InTileScale);
	UMaterial* GetOrCreateLandscapeMaterial();
	FLandscapeMaterialConstants BuildMaterialConstants() const;
	void SyncLandscapeMaterial();

	// 지정한 슬롯의 SplatMap 텍스처를 반환한다.
	inline UTexture2D* GetSplatMap(int32 MapIndex) const
	{
		return SplatMaps[MapIndex];
	}

	// 지정 인덱스의 지형 레이어 설정을 반환한다.
	inline const FLandscapeLayer& GetLayer(int32 LayerIndex) const
	{
		return Layers[LayerIndex];
	}

	inline float GetHeightMapScale() const
	{
		return HeightMapScale;
	}

	// 높이맵의 인접 정점 사이 수평 거리를 월드 단위로 반환한다.
	inline float GetSampleSpacing() const
	{
		return SampleSpacing;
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
	void ApplyHeightMap(TArray<uint16>&& Samples, int32 Width, int32 Height);
	void Build();
	void LoadDefaultSplatTexturesIfAvailable();
	void UpdateLandscapeMaterialTextures(UMaterial& Material) const;

private:
	UPROPERTY(EditAnywhere)
	float HeightMapScale = 1.f;

	UPROPERTY()
	float SampleSpacing = MetersToWorld;

	UPROPERTY()
	int32 HeightMapWidth = 0;

	UPROPERTY()
	int32 HeightMapHeight = 0;

	TArray<uint16> HeightMap;

	UTexture2D* SplatMaps[WeightmapCount]{};
	FLandscapeLayer Layers[MaxLayerCount];
	UMaterial* LandscapeMaterial = nullptr;
};
