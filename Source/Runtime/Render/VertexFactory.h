#pragma once

#include "Core/Types.h"
#include "Render/Buffer.h"
#include "Render/Texture2D.h"
#include <d3d11.h>
#include <span>

inline constexpr uint32 BoneMatrixBufferSlot = 14; // GpuSkinCommon.hlsli의 t14
inline constexpr uint32 ClothVertexBufferSlot = 15;
inline constexpr uint32 LandscapeConstantBufferSlot = 4;
inline constexpr uint32 HeightMapTextureSlot = 16;

enum class EVertexFactoryType : uint8
{
	Local,
	GpuSkin,
	MeshParticle,
	SpriteParticle,
	Trail,
	Landscape,
	Count
};

struct FVertexFactoryTypeInfo
{
	const char* Name;
	const char* Define;

	// 비어 있으면 전용 셰이더가 입력을 직접 정의한다
	std::span<const D3D11_INPUT_ELEMENT_DESC> Elements;
};

const FVertexFactoryTypeInfo& GetVertexFactoryTypeInfo(EVertexFactoryType Type);

// 정점 스트림의 레이아웃과 바인딩을 맡는다. 패스는 정점 타입을 몰라도 된다
struct FVertexFactory
{
	virtual ~FVertexFactory() = default;

	virtual void Bind() const;

	virtual EVertexFactoryType GetType() const = 0;

	FIndexBuffer* GetIndexBuffer() const { return IndexBuffer; }
	bool IsValid() const { return VertexBuffer && IndexBuffer; }

	FVertexBuffer* VertexBuffer = nullptr;
	FIndexBuffer* IndexBuffer = nullptr;
};

class FLocalVertexFactory : public FVertexFactory
{
public:
	void Init(FVertexBuffer* VB, FIndexBuffer* IB)
	{
		VertexBuffer = VB;
		IndexBuffer = IB;
	}
	EVertexFactoryType GetType() const override { return EVertexFactoryType::Local; }
};

class FGpuSkinVertexFactory : public FVertexFactory
{
public:
	void Init(FVertexBuffer* VB, FIndexBuffer* IB, const FStructuredBuffer* Bones)
	{
		VertexBuffer = VB;
		IndexBuffer = IB;
		BoneBuffer = Bones;
	}

	EVertexFactoryType GetType() const override { return EVertexFactoryType::GpuSkin; }

	void Bind() const override;
	void SetClothBuffer(const FStructuredBuffer* Buffer) { ClothBuffer = Buffer; }

private:
	const FStructuredBuffer* BoneBuffer = nullptr;
	const FStructuredBuffer* ClothBuffer = nullptr;
};

class FInstancedVertexFactory : public FVertexFactory
{
public:
	void Init(FVertexBuffer* VB, FIndexBuffer* IB, FVertexBuffer* Instances)
	{
		VertexBuffer = VB;
		IndexBuffer = IB;
		InstanceBuffer = Instances;
	}
	void Bind() const override;

protected:
	FVertexBuffer* InstanceBuffer = nullptr;
};

class FMeshParticleVertexFactory : public FInstancedVertexFactory
{
public:
	EVertexFactoryType GetType() const override { return EVertexFactoryType::MeshParticle; }
};

class FSpriteParticleVertexFactory : public FInstancedVertexFactory
{
public:
	EVertexFactoryType GetType() const override { return EVertexFactoryType::SpriteParticle; }
};

// 빔, 리본 공용. 정점이 이미 월드 좌표이고 인스턴싱하지 않는다
class FTrailVertexFactory : public FVertexFactory
{
public:
	void Init(FVertexBuffer* VB, FIndexBuffer* IB)
	{
		VertexBuffer = VB;
		IndexBuffer = IB;
	}

	EVertexFactoryType GetType() const override { return EVertexFactoryType::Trail; }
};

struct FLandscapeConstants
{
	int32 LOD;
	float MorphAlpha;
	float LeftNeighborLOD;
	float RightNeighborLOD;

	float QuadSize;
	int32 ComponentSizeQuads;
	float HeightMapScale;
	int32 SectionBaseX;

	int32 SectionBaseY;
	int32 HeightMapWidth;
	int32 HeightMapHeight;
	float UpNeighborLOD;

	float BotNeighborLOD;
	int32 Padding[3];
};

struct FLandscapeVertexFactory : public FVertexFactory
{
public:
	FLandscapeConstants LandscapeConstants;
	FTexture2D* HeightMapTexture = nullptr;

	FLandscapeVertexFactory();
	~FLandscapeVertexFactory() override;

	void Bind() const override;

	EVertexFactoryType GetType() const override { return EVertexFactoryType::Landscape; }

private:
	inline static TUniquePtr<FConstantBuffer> ConstantBuffer;
	inline static int32 ConstantBufferRefCount = 0;
};
