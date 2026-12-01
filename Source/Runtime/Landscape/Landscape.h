#pragma once

#include "Engine/EngineTypes.h"
#include "Engine/PrimitiveSceneProxy.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include <PxPhysicsAPI.h>
#include "Landscape.generated.h"

constexpr float LandscapeDefaultQuadSize = 640.f * 2.f;
constexpr uint16 HalfUint16Max = 32768;

struct FStaticMeshData;
class FPhysScene;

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

	UStaticMesh* LandscapeMesh;
	FLandscapeVertexFactory VertexFactory;

	FLandscapeSharedBuffers* SharedBuffers = nullptr;
	FBox LocalBounds;
	UMaterial* Material;
};

UCLASS()
class ULandscapeComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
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
	UPROPERTY()
	int32 SectionBaseX = 0;

	UPROPERTY()
	int32 SectionBaseY = 0;

	UPROPERTY()
	int32 ComponentSizeQuads = 64;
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
	ALandscapeActor();

	void Serialize(FStructuredArchive::FRecord Record) override;

	void PostDuplicate(bool bDuplicateForPIE) override;

	void Import(const std::filesystem::path& InHeightMapPath);

	bool TryGetSurfaceAtLocation(const FVector& WorldLocation, FLandscapeSurface& OutSurface) const;

	inline FVector2 GetLandscapeSize() const
	{
		return FVector2(LandscapeDefaultQuadSize * RowComponentCount, LandscapeDefaultQuadSize * ColumnComponentCount);
	}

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
		return HeightMapWidth != 0 && HeightMapHeight != 0;
	}

	float GetScaledHeightAtLocation(const FVector& WorldLocation) const;

	inline int16 GetHeight(int32 TargetIndex) const
	{
		if (!HeightMap.IsValidIndex(TargetIndex))
		{
			throw std::runtime_error("Invalid index!");
		}

		return float(HeightMap[TargetIndex]) - HalfUint16Max;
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
	void Build();
	void RegisterAllLandscapes();
	void EnsureHeightMapTexture();

private:
	UPROPERTY()
	int32 RowComponentCount = 4;

	UPROPERTY()
	int32 ColumnComponentCount = 4;

	UPROPERTY()
	int32 ComponentSizeQuads = 64;

	UPROPERTY()
	float HeightMapScale = 0.01f;

	UPROPERTY()
	int32 HeightMapWidth = 0;

	UPROPERTY()
	int32 HeightMapHeight = 0;

	TArray<uint16> HeightMap;
	TArray<ULandscapeComponent*> LandscapeComponents;

	TUniquePtr<FTexture2D> HeightMapTexture;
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
