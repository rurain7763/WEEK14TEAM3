#pragma once

#include "GameFramework/Actor.h"
#include "Math/EngineMath.h"
#include "Render/ObjectConstants.h"
#include <PxPhysicsAPI.h>
#include "Landscape.generated.h"

constexpr float LandscapeDefaultQuadSize = 640.f * 2.f;
constexpr uint16 HalfUint16Max = 32768;

class ULandscapeComponent;
class UMaterial;
class UTexture2D;
class FTexture2D;
class FPhysScene;
struct FImageData;
struct FStaticMeshData;

struct FTriangle
{
	FVector Vertex0;
	FVector Vertex1;
	FVector Vertex2;

	inline void GetBarycentricCoordinates(const FVector& Point, float& OutU, float& OutV, float& OutW) const
	{
		FVector Edge0 = Vertex1 - Vertex0;
		FVector Edge1 = Vertex2 - Vertex0;
		FVector Edge2 = Point - Vertex0;

		float Dot00 = FVector::Dot(Edge0, Edge0);
		float Dot01 = FVector::Dot(Edge0, Edge1);
		float Dot02 = FVector::Dot(Edge0, Edge2);
		float Dot11 = FVector::Dot(Edge1, Edge1);
		float Dot12 = FVector::Dot(Edge1, Edge2);
		float Denom = Dot00 * Dot11 - Dot01 * Dot01;
		if (Denom == 0.f)
		{
			OutU = 0.f;
			OutV = 0.f;
			OutW = 0.f;
			return;
		}

		float InvDenom = 1.f / Denom;
		OutU = (Dot11 * Dot02 - Dot01 * Dot12) * InvDenom;
		OutV = (Dot00 * Dot12 - Dot01 * Dot02) * InvDenom;
		OutW = 1.f - OutU - OutV;
	}

	inline FVector GetNormal() const
	{
		FVector Edge0 = Vertex1 - Vertex0;
		FVector Edge1 = Vertex2 - Vertex1;
		FVector Normal = FVector::Cross(Edge0, Edge1);

		return Normal.Normalized();
	}

	inline bool IsInside(const FVector& Point) const
	{
		FVector Edge0 = Vertex1 - Vertex0;
		FVector Edge1 = Vertex2 - Vertex1;
		FVector Edge2 = Vertex0 - Vertex2;

		FVector C0 = Point - Vertex0;
		FVector C1 = Point - Vertex1;
		FVector C2 = Point - Vertex2;

		FVector Normal = FVector::Cross(Edge0, Edge1);

		float Dot0 = FVector::Dot(Normal, FVector::Cross(Edge0, C0));
		float Dot1 = FVector::Dot(Normal, FVector::Cross(Edge1, C1));
		float Dot2 = FVector::Dot(Normal, FVector::Cross(Edge2, C2));

		return (Dot0 >= 0.f) && (Dot1 >= 0.f) && (Dot2 >= 0.f);
	}
};

struct FLandscapeLayer
{
	FString Name;
	UTexture2D* AlbedoTexture = nullptr;
	UTexture2D* NormalTexture = nullptr;
	float TileScale = 1.0f;
};

struct FLandscapeSurface
{
	FVector Location;
	FVector Normal;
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
	~ALandscapeActor() override;

	void Serialize(FStructuredArchive::FRecord Record) override;
	void PostDuplicate(bool bDuplicateForPIE) override;
	void PostEditChangeProperty(const FProperty& Property) override;

	bool Import(const std::filesystem::path& InHeightMapPath);
	bool ImportHeightMapPng(const std::filesystem::path& InHeightMapPath);

	void SetSplatMap(int32 MapIndex, UTexture2D* InSplatMap);
	UTexture2D* GetRenderedSplatMap(int32 MapIndex) const;
	FImageData ReadSplatMapImage(int32 MapIndex) const;
	bool CanPaintLayer(int32 LayerIndex) const;
	void PaintLayer(int32 LayerIndex, const FVector2& StartUV, const FVector2& EndUV,
	                const FVector2& WorldSize, float Radius, float WeightDelta);
	void SetLayerName(int32 LayerIndex, FString InName);
	void SetLayerAlbedo(int32 LayerIndex, UTexture2D* InAlbedo);
	void SetLayerNormal(int32 LayerIndex, UTexture2D* InNormal);
	void SetLayerTileScale(int32 LayerIndex, float InTileScale);
	void SetWeightDebugLayerIndex(int32 LayerIndex);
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

	// 가중치 미리보기에서 선택한 레이어 슬롯을 반환한다.
	int32 GetWeightDebugLayerIndex() const
	{
		return WeightDebugLayerIndex;
	}

	bool TryGetSurfaceAtLocation(const FVector& WorldLocation, FLandscapeSurface& OutSurface) const;

	inline FVector2 GetLandscapeSize() const
	{
		return FVector2(LandscapeDefaultQuadSize * RowComponentCount, LandscapeDefaultQuadSize * ColumnComponentCount);
	}

	inline float GetHeightMapScale() const
	{
		return HeightMapScale;
	}

	// 높이맵의 인접 정점 사이 수평 거리를 월드 단위로 반환한다.
	inline float GetSampleSpacing() const
	{
		return ComponentSizeQuads > 0 ? LandscapeDefaultQuadSize / ComponentSizeQuads : 0.f;
	}

	inline int32 GetHeightMapWidth() const
	{
		return HeightMapWidth;
	}

	inline int32 GetHeightMapHeight() const
	{
		return HeightMapHeight;
	}

	inline int32 GetComponentSizeQuads() const
	{
		return ComponentSizeQuads;
	}

	inline const TArray<uint16>& GetHeightMap() const
	{
		return HeightMap;
	}

	inline bool HasHeightMap() const
	{
		return HeightMapWidth > 0 && HeightMapHeight > 0 &&
		       static_cast<int64>(HeightMapWidth) * HeightMapHeight == HeightMap.Num();
	}

	float GetScaledHeightAtLocation(const FVector& WorldLocation) const;

	inline int16 GetHeight(int32 TargetIndex) const
	{
		if (!HeightMap.IsValidIndex(TargetIndex))
		{
			throw std::runtime_error("Invalid index!");
		}

		return static_cast<int16>(static_cast<int32>(HeightMap[TargetIndex]) - HalfUint16Max);
	}

	inline float GetScaledHeight(int32 TargetIndex) const
	{
		return GetHeight(TargetIndex) * HeightMapScale;
	}

	inline ULandscapeComponent* GetLandscape(int32 IndexX, int32 IndexY)
	{
		if (IndexX < 0 || IndexX >= ColumnComponentCount || IndexY < 0 || IndexY >= RowComponentCount)
		{
			return nullptr;
		}

		int32 TargetIndex = IndexY * ColumnComponentCount + IndexX;
		return LandscapeComponents.IsValidIndex(TargetIndex) ? LandscapeComponents[TargetIndex] : nullptr;
	}

	inline FTexture2D* GetHeightMapTexture()
	{
		EnsureHeightMapTexture();
		return HeightMapTexture.get();
	}

private:
	struct FPaintedWeightmap
	{
		int32 Width = 0;
		int32 Height = 0;
		TArray<uint8> Pixels;
		TUniquePtr<UTexture2D> Texture;
	};

	void ApplyHeightMap(TArray<uint16>&& Samples, int32 Width, int32 Height);
	void SerializePaintedWeightmaps(FStructuredArchive::FRecord Record);
	bool LoadPaintedWeightmapPixels(int32 MapIndex);
	bool PreparePaintedWeightmaps(int32 SelectedMapIndex);
	bool InitPaintedWeightmap(int32 MapIndex, int32 Width, int32 Height, TArray<uint8> Pixels);
	void Build();
	void RegisterAllLandscapes();
	void EnsureHeightMapTexture();
	void UpdateLandscapeMaterialTextures(UMaterial& Material) const;

private:
	UPROPERTY()
	int32 RowComponentCount = 4;

	UPROPERTY()
	int32 ColumnComponentCount = 4;

	UPROPERTY()
	int32 ComponentSizeQuads = 64;

	UPROPERTY(EditAnywhere)
	float HeightMapScale = 0.1f;

	UPROPERTY()
	int32 HeightMapWidth = 0;

	UPROPERTY()
	int32 HeightMapHeight = 0;

	FString HeightMapPngPath;
	TArray<uint16> HeightMap;
	TArray<ULandscapeComponent*> LandscapeComponents;
	TUniquePtr<FTexture2D> HeightMapTexture;

	UTexture2D* SplatMaps[WeightmapCount]{};
	FPaintedWeightmap PaintedWeightmaps[WeightmapCount];
	FLandscapeLayer Layers[MaxLayerCount];
	int32 WeightDebugLayerIndex = INDEX_NONE;
	UMaterial* LandscapeMaterial = nullptr;
};

struct FLandscapePhysicsSetup
{
	physx::PxFilterData FilterData;
	TArray<physx::PxHeightFieldSample> Samples;
	float HeightScale = 0.01f;
	float RowSampleScale = 1.f;
	float ColumnSampleScale = 1.f;
	uint32 RowCount = 0;
	uint32 ColumnCount = 0;
	FVector GeometryPosition = FVector::ZeroVector;
};

struct FLandscapePhysicsInstance
{
	physx::PxRigidStatic* Actor = nullptr;

	bool Init(const FLandscapePhysicsSetup& Setup, FPhysScene& Scene);
	void Term();
};

UCLASS()
class ULandscapeHeightfieldCollisionComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	ULandscapeHeightfieldCollisionComponent();


	void SetSectionBase(int32 X, int32 Y);

	inline int32 GetSectionBaseX() const
	{
		return SectionBaseX;
	}

	inline int32 GetSectionBaseY() const
	{
		return SectionBaseY;
	}

	void SetCollisionSizeQuads(int32 InComponentSizeQuads);

	inline int32 GetCollisionSizeQuads() const
	{
		return CollisionSizeQuads;
	}

	// NavMesh를 위한 Geometry Export
	virtual FBox CalcLocalBounds() const override;
	bool DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const override;

protected:
	bool ShouldCreatePhysicsState() const override;
	bool OnCreatePhysicsState() override;
	void OnDestroyPhysicsState() override;

private:
	UPROPERTY()
	int32 SectionBaseX = 0;

	UPROPERTY()
	int32 SectionBaseY = 0;

	UPROPERTY()
	int32 CollisionSizeQuads = 0;
};
