#pragma once

#include "Math/EngineMath.h"
#include "Math/Matrix.h"
#include "Math/Vector4.h"

constexpr uint32 ObjectSlotBytes = 256;

struct FPerObjectConstants
{
	FMatrix World;
	FMatrix NormalMatrix;
	FVector4 ShadowFlags; // x: bReceiveShadow
};

inline FPerObjectConstants MakePerObjectConstants(const FMatrix& World, bool bReceiveShadow = true)
{
	FPerObjectConstants Result{};
	Result.World = World;
	Result.NormalMatrix = World.Inverse().GetTransposed();
	Result.ShadowFlags.X = bReceiveShadow ? 1.0f : 0.0f;
	return Result;
}

static_assert(sizeof(FPerObjectConstants) == sizeof(FMatrix) * 2 + sizeof(FVector4));
static_assert(sizeof(FPerObjectConstants) <= ObjectSlotBytes);

// UberLit.hlsl의 PerObject(b0)와 MaterialParams(b2)에 대응한다.
struct FForwardObjectConstants
{
	FMatrix World;
	FMatrix View;
	FMatrix Projection;
	FMatrix NormalMatrix;
	FVector4 ShadowFlags; // x: 그림자 수신, y: 디버그 웨이트 본 번호 + 1 (0이면 끔), z: 히트맵 와이어프레임 오버레이 (0: 솔리드, 1: 틴트, 2: 흰색), w: 에디터 아이콘 언릿
};

struct FForwardMaterialConstants
{
	FVector4 BaseColor;
	FVector4 Emissive;
	FVector4 SurfaceParams;
	FVector4 UVTransform;
	FVector4 SpecularColorShininess;
};

static_assert(sizeof(FForwardObjectConstants) == 272);
static_assert(sizeof(FForwardMaterialConstants) == 80);
static_assert(offsetof(FForwardMaterialConstants, SpecularColorShininess) == 64);

// LandscapeLit.hlsl의 LandscapeMaterialParams(b2)와 머티리얼 텍스처 배열의 배치에 대응한다.
struct FLandscapeMaterialConstants
{
	static constexpr int32 WeightmapCount = 2;
	static constexpr int32 ChannelsPerWeightmap = 4;
	static constexpr int32 LayerCount = WeightmapCount * ChannelsPerWeightmap;
	static constexpr int32 AlbedoOffset = WeightmapCount;
	static constexpr int32 NormalOffset = AlbedoOffset + LayerCount;
	static constexpr int32 TextureCount = NormalOffset + LayerCount;
	static constexpr float DefaultTileFrequency = 1.0f / (10.0f * MetersToWorld);

	FVector4 BaseColor = FVector4(1.0f, 1.0f, 1.0f, 1.0f);
	FVector4 SpecularColorShininess = FVector4(1.0f, 1.0f, 1.0f, 32.0f);
	FVector4 LayerTileScales[WeightmapCount] = {
		FVector4(DefaultTileFrequency, DefaultTileFrequency, DefaultTileFrequency, DefaultTileFrequency),
		FVector4(DefaultTileFrequency, DefaultTileFrequency, DefaultTileFrequency, DefaultTileFrequency)};
	FVector4 LayerNormalEncodings[WeightmapCount]{};
	uint32 WeightmapValidMask = 0;
	uint32 AlbedoValidMask = 0;
	uint32 FlipNormalY = 0;
	uint32 WeightDebugLayerPlusOne = 0;
};

static_assert(sizeof(FLandscapeMaterialConstants) == 112);
static_assert(offsetof(FLandscapeMaterialConstants, WeightmapValidMask) == 96);
