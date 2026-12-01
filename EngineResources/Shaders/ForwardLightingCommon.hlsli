#ifndef FORWARD_LIGHTING_COMMON_INCLUDED
#define FORWARD_LIGHTING_COMMON_INCLUDED

#pragma pack_matrix(row_major)

#include "LightData.hlsli"
#include "LightEvaluation.hlsli"
#include "LightGridCommon.hlsli"

struct FAmbientLightInfo
{
    float4 ColorIntensity; // rgb: 선형 색상, a: 광도
};

cbuffer PerObject : register(b0)
{
    matrix World;
    matrix View;
    matrix Projection;
    matrix NormalMatrix; // World 행렬의 역행렬을 전치한 법선 변환 행렬
    float4 ShadowFlags;  // x: 그림자 수신, y: 웨이트 본, z: 히트맵 와이어, w: 에디터 아이콘 언릿
};

cbuffer Lighting : register(b1)
{
    FAmbientLightInfo Ambient;
    float4 CameraPosition;
    uint4 LightCounts;  // x: 포인트, y: 스포트, z: 방향광
    uint4 LightOffsets; // SceneLights에서 각 종류가 시작되는 위치
};

StructuredBuffer<FLightRenderParameters> SceneLights : register(t8);
StructuredBuffer<uint4> TileLightRanges : register(t9);
StructuredBuffer<uint> TilePointIndices : register(t10);
StructuredBuffer<uint> TileSpotIndices : register(t12);
Texture2D<float4> ScreenShadowMask : register(t13);

// 현재 픽셀에서 특정 광원의 그림자 계수(1 = 빛 받음)를 읽는다.
float GetLightShadow(FLightRenderParameters Light, float3 PixelPosition)
{
    if (Light.ShadowMapChannel == INVALID_SHADOW_CHANNEL || ShadowFlags.x < 0.5f)
        return 1.0f;
    return ScreenShadowMask.Load(int3(int2(PixelPosition.xy), 0))[Light.ShadowMapChannel];
}

// 인코딩 형식에 맞춰 노멀맵 텍셀을 탄젠트 공간 법선 벡터로 복원한다.
float3 DecodeMapNormal(float3 Sample, float Encoding)
{
    if (Encoding > 1.5f)
    {
        float2 XY = Encoding > 2.5f ? Sample.xy : Sample.xy * 2.0f - 1.0f;
        return float3(XY, sqrt(saturate(1.0f - dot(XY, XY))));
    }
    return Sample * 2.0f - 1.0f;
}

#if !VIEW_MODE_WORLD_NORMAL
// 환경광 색상과 광도를 곱해 기본 확산광을 구한다.
float3 CalculateAmbientLight(FAmbientLightInfo Info)
{
    return Info.ColorIntensity.rgb * max(Info.ColorIntensity.a, 0.0f);
}

// 머티리얼 정반사 설정을 적용해 광원 하나의 확산·정반사 기여를 누적한다.
void AddLight(inout FLightResult Result, float3 N, float3 V, float3 L,
    float3 Radiance, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    AccumulateLight(Result, N, V, L, Radiance, SpecularColorShininess.rgb,
        SpecularColorShininess.w, bIncludeSpecular);
}

// 방향광 하나의 조명을 누적한다.
void CalculateDirectionalLight(inout FLightResult Result, FLightRenderParameters Info,
    float3 N, float3 V, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    if (Info.Intensity <= 0.0f)
        return;

    float3 L = normalize(-Info.Direction);
    float3 Radiance = Info.Color * Info.Intensity;
    AddLight(Result, N, V, L, Radiance, SpecularColorShininess, bIncludeSpecular);
}

// 포인트 라이트 하나의 거리 감쇠 조명을 누적한다.
void CalculatePointLight(inout FLightResult Result, FLightRenderParameters Info,
    float3 P, float3 N, float3 V, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    float3 ToLight = Info.Position - P;
    float DistanceSquared = dot(ToLight, ToLight);
    float RadiusSquared = Info.Radius * Info.Radius;
    if (RadiusSquared <= 0.0f || DistanceSquared >= RadiusSquared || DistanceSquared < 1.0e-8f)
        return;
    float Distance = sqrt(max(DistanceSquared, 1.0e-6f));
    float Fade = pow(saturate(1.0f - Distance / Info.Radius), max(Info.FalloffExponent, 0.0f));
    if (Fade <= 0.0f)
        return;
    float3 L = ToLight / Distance;
    float3 Radiance = Info.Color * max(Info.Intensity, 0.0f) * Fade;
    AddLight(Result, N, V, L, Radiance, SpecularColorShininess, bIncludeSpecular);
}

// 스포트 라이트 하나의 거리·원뿔 감쇠 조명을 누적한다.
void CalculateSpotLight(inout FLightResult Result, FLightRenderParameters Info,
    float3 P, float3 N, float3 V, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    float3 ToLight = Info.Position - P;
    float DistanceSquared = dot(ToLight, ToLight);
    float RadiusFade = CalculateDistanceAttenuation(DistanceSquared, Info.Radius * Info.Radius);
    if (RadiusFade <= 0.0f)
        return;
    float3 L = ToLight / sqrt(max(DistanceSquared, 1.0e-6f));
    float ConeCos = dot(-L, normalize(Info.Direction));
    float ConeFade = CalculateConeAttenuation(ConeCos, Info.InnerConeCos, Info.OuterConeCos);
    ConeFade = pow(ConeFade, max(Info.FalloffExponent, 0.0001f));

    float3 Radiance = Info.Color * max(Info.Intensity, 0.0f) * ConeFade * RadiusFade;
    AddLight(Result, N, V, L, Radiance, SpecularColorShininess, bIncludeSpecular);
}

// 환경광과 모든 방향광(그림자 포함)을 합산한다.
FLightResult CalculateBaseLighting(float3 PixelPosition, float3 P, float ViewDepth,
    float3 N, float3 V, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    FLightResult Result;
    Result.Diffuse = CalculateAmbientLight(Ambient);
    Result.Specular = 0.0f;

    [loop]
    for (uint DirectionalIndex = 0; DirectionalIndex < LightCounts.z; ++DirectionalIndex)
    {
        FLightRenderParameters Light = SceneLights[LightOffsets.z + DirectionalIndex];
        float Shadow = GetLightShadow(Light, PixelPosition);

        FLightResult DirectionalResult = (FLightResult)0;
        CalculateDirectionalLight(DirectionalResult, Light, N, V, SpecularColorShininess, bIncludeSpecular);
        Result.Diffuse += DirectionalResult.Diffuse * Shadow;
        Result.Specular += DirectionalResult.Specular * Shadow;
    }

    return Result;
}

// 업로드된 모든 포인트·스포트 라이트를 순회하며 조명을 누적한다.
void AddAllLocalLights(inout FLightResult Result, float3 PixelPosition, float3 P,
    float3 N, float3 V, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    [loop]
    for (uint PointIndex = 0; PointIndex < LightCounts.x; ++PointIndex)
    {
        FLightRenderParameters Light = SceneLights[LightOffsets.x + PointIndex];
        float Shadow = GetLightShadow(Light, PixelPosition);

        FLightResult PointResult = (FLightResult)0;
        CalculatePointLight(PointResult, Light, P, N, V, SpecularColorShininess, bIncludeSpecular);
        Result.Diffuse += PointResult.Diffuse * Shadow;
        Result.Specular += PointResult.Specular * Shadow;
    }

    [loop]
    for (uint SpotIndex = 0; SpotIndex < LightCounts.y; ++SpotIndex)
    {
        FLightRenderParameters Light = SceneLights[LightOffsets.y + SpotIndex];
        float Shadow = GetLightShadow(Light, PixelPosition);

        FLightResult SpotResult = (FLightResult)0;
        CalculateSpotLight(SpotResult, Light, P, N, V, SpecularColorShininess, bIncludeSpecular);
        Result.Diffuse += SpotResult.Diffuse * Shadow;
        Result.Specular += SpotResult.Specular * Shadow;
    }
}

// 타일 컬링 없이 전체 광원을 평가한다(Gouraud 정점 조명용).
FLightResult CalculateLighting(float3 PixelPosition, float3 P, float ViewDepth,
    float3 Normal, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    float3 N = normalize(Normal);
    float3 ToCamera = CameraPosition.xyz - P;
    float3 V = ToCamera * rsqrt(max(dot(ToCamera, ToCamera), 1.0e-8f));
    FLightResult Result = CalculateBaseLighting(PixelPosition, P, ViewDepth, N, V, SpecularColorShininess, bIncludeSpecular);
    AddAllLocalLights(Result, PixelPosition, P, N, V, SpecularColorShininess, bIncludeSpecular);
    return Result;
}

// 타일 라이트 목록을 사용해 현재 픽셀에 영향을 주는 광원만 평가한다.
FLightResult CalculateTiledLighting(float3 PixelPosition, float3 P, float ViewDepth,
    float3 Normal, float4 SpecularColorShininess, bool bIncludeSpecular)
{
    float3 N = normalize(Normal);
    float3 ToCamera = CameraPosition.xyz - P;
    float3 V = ToCamera * rsqrt(max(dot(ToCamera, ToCamera), 1.0e-8f));
    FLightResult Result = CalculateBaseLighting(PixelPosition, P, ViewDepth, N, V, SpecularColorShininess, bIncludeSpecular);

    if (GridMode == LIGHT_GRID_MODE_OFF)
    {
        AddAllLocalLights(Result, PixelPosition, P, N, V, SpecularColorShininess, bIncludeSpecular);
    }
    else
    {
        uint CellIndex = GetLightGridCellIndex(uint2(PixelPosition.xy), PixelPosition.z);
        uint4 Range = TileLightRanges[CellIndex];
        bool UsePointList = Range.x != 0xffffffffu;
        bool UseSpotList = Range.z != 0xffffffffu;
        uint PointCount = UsePointList ? Range.y : LightCounts.x;
        uint SpotCount = UseSpotList ? Range.w : LightCounts.y;

        [loop]
        for (uint PointListIndex = 0; PointListIndex < PointCount; ++PointListIndex)
        {
            uint LightIndex = UsePointList ? TilePointIndices[Range.x + PointListIndex] : PointListIndex;
            FLightRenderParameters Light = SceneLights[LightOffsets.x + LightIndex];
            float Shadow = GetLightShadow(Light, PixelPosition);

            FLightResult PointResult = (FLightResult)0;
            CalculatePointLight(PointResult, Light, P, N, V, SpecularColorShininess, bIncludeSpecular);
            Result.Diffuse += PointResult.Diffuse * Shadow;
            Result.Specular += PointResult.Specular * Shadow;
        }

        [loop]
        for (uint SpotListIndex = 0; SpotListIndex < SpotCount; ++SpotListIndex)
        {
            uint LightIndex = UseSpotList ? TileSpotIndices[Range.z + SpotListIndex] : SpotListIndex;
            FLightRenderParameters Light = SceneLights[LightOffsets.y + LightIndex];
            float Shadow = GetLightShadow(Light, PixelPosition);

            FLightResult SpotResult = (FLightResult)0;
            CalculateSpotLight(SpotResult, Light, P, N, V, SpecularColorShininess, bIncludeSpecular);
            Result.Diffuse += SpotResult.Diffuse * Shadow;
            Result.Specular += SpotResult.Specular * Shadow;
        }
    }
    return Result;
}
#endif

#endif
