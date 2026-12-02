#pragma pack_matrix(row_major)

// 셰이더 스캐너가 매크로 없이 컴파일할 때 기본 변형으로 Lambert를 쓴다.
#if !defined(LIGHTING_MODEL_GOURAUD) && !defined(LIGHTING_MODEL_LAMBERT) && !defined(LIGHTING_MODEL_PHONG) && !defined(LIGHTING_MODEL_UNLIT) && !defined(VIEW_MODE_WORLD_NORMAL)
    #define LIGHTING_MODEL_LAMBERT 1
#endif

#if (LIGHTING_MODEL_GOURAUD + LIGHTING_MODEL_LAMBERT + LIGHTING_MODEL_PHONG + LIGHTING_MODEL_UNLIT + VIEW_MODE_WORLD_NORMAL) != 1
    #error Exactly one lighting model or view mode must be enabled.
#endif

#include "ForwardLightingCommon.hlsli"
#include "VertexFactory.hlsli"

#define LANDSCAPE_WEIGHTMAP_COUNT 2
#define LANDSCAPE_CHANNELS_PER_WEIGHTMAP 4
#define LANDSCAPE_LAYER_COUNT (LANDSCAPE_WEIGHTMAP_COUNT * LANDSCAPE_CHANNELS_PER_WEIGHTMAP)

cbuffer LandscapeMaterialParams : register(b2)
{
    float4 BaseColor;
    float4 SpecularColorShininess; // rgb: 정반사 색상, w: 광택 지수
    float4 LayerTileScales[LANDSCAPE_WEIGHTMAP_COUNT];
    float4 LayerNormalEncodings[LANDSCAPE_WEIGHTMAP_COUNT];
    uint4 LandscapeFlags;          // x: 유효 weightmap, y: 유효 Albedo, z: 노멀 Y 반전, w: 디버그 레이어 + 1
};

Texture2D Weightmaps[LANDSCAPE_WEIGHTMAP_COUNT] : register(t17);
Texture2D LayerAlbedos[LANDSCAPE_LAYER_COUNT] : register(t19);
Texture2D LayerNormals[LANDSCAPE_LAYER_COUNT] : register(t27);

SamplerState LayerSampler : register(s0); // LinearWrap: 월드 타일링 재질용
SamplerState SplatSampler : register(s1); // LinearClamp: 전체 지형 SplatMap용

struct VS_OUT
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 SplatUV : TEXCOORD0;
    float3 WorldPosition : TEXCOORD3;
    float3 WorldNormal : TEXCOORD4;
#if LIGHTING_MODEL_GOURAUD
    float3 VertexDiffuse : TEXCOORD1;
    float3 VertexSpecular : TEXCOORD2;
#elif !VIEW_MODE_WORLD_NORMAL
    float ViewDepth : TEXCOORD2;
#endif
};

struct FLandscapeOutput
{
    float4 LitColor : SV_Target0;
#if !VIEW_MODE_WORLD_NORMAL
    float4 NormalRoughness : SV_Target1;
#endif
};

struct FLandscapeWeights
{
    float4 Maps[LANDSCAPE_WEIGHTMAP_COUNT];
};

// 정점 보간 법선을 안전하게 정규화한다.
float3 GetLandscapeGeometryNormal(VS_OUT Input)
{
    float LengthSquared = dot(Input.WorldNormal, Input.WorldNormal);
    return LengthSquared > 1.0e-8f
        ? Input.WorldNormal * rsqrt(LengthSquared)
        : float3(0.0f, 0.0f, 1.0f);
}

// 단위 월드 법선 N과 타일링 축으로 지형의 T와 B를 만든다.
bool BuildLandscapeTangentBasis(float3 N, out float3 T, out float3 B)
{
    if (abs(N.z) < 1.0e-4f)
    {
        // XY 투영이 거의 선이 되면 타일링 방향을 안정적으로 정할 수 없다.
        T = 0.0f;
        B = 0.0f;
        return false;
    }

    // V를 고정하고 U가 증가하는 쪽으로 지형 표면을 따라간다.
    float AxisSign = sign(N.z);
    T = normalize(float3(N.z, 0.0f, -N.x)) * AxisSign;
    B = cross(N, T) * AxisSign;
    return true;
}

// Albedo와 노멀 블렌딩에 공통으로 쓸 레이어 가중치를 읽는다.
FLandscapeWeights GetLandscapeLayerWeights(float2 SplatUV)
{
    FLandscapeWeights Weights;
    float WeightSum = 0.0f;
    [unroll]
    for (uint MapIndex = 0; MapIndex < LANDSCAPE_WEIGHTMAP_COUNT; ++MapIndex)
    {
        Weights.Maps[MapIndex] = 0.0f;
        if ((LandscapeFlags.x & (1u << MapIndex)) != 0u)
            Weights.Maps[MapIndex] = Weightmaps[MapIndex].Sample(SplatSampler, SplatUV);
        WeightSum += dot(Weights.Maps[MapIndex], 1.0f);
    }

    // 두 맵의 상대적인 비율을 유지하려면 합계 하나로 나눠야 한다.
    if (WeightSum > 1.0e-5f)
    {
        [unroll]
        for (uint MapIndex = 0; MapIndex < LANDSCAPE_WEIGHTMAP_COUNT; ++MapIndex)
            Weights.Maps[MapIndex] /= WeightSum;
    }
    else
    {
        [unroll]
        for (uint MapIndex = 0; MapIndex < LANDSCAPE_WEIGHTMAP_COUNT; ++MapIndex)
            Weights.Maps[MapIndex] = 0.0f;
        Weights.Maps[0].r = 1.0f;
    }
    return Weights;
}

// 레이어 노멀맵을 공통 탄젠트 공간의 방향으로 복원한다.
float3 SampleLandscapeLayerNormal(Texture2D LayerTexture, float2 WorldXY, float TileScale, float Encoding)
{
    if (Encoding == 0.0f || TileScale == 0.0f)
        return float3(0.0f, 0.0f, 1.0f);

    float3 MapNormal = DecodeMapNormal(LayerTexture.Sample(LayerSampler, WorldXY * TileScale).rgb, Encoding);
    if (LandscapeFlags.z != 0u)
        MapNormal.y = -MapNormal.y;
    // 음수 타일 스케일은 U와 V 방향을 모두 뒤집는다.
    MapNormal.xy *= sign(TileScale);
    return MapNormal;
}

// 레이어 노멀의 가중합을 월드 공간 조명 법선으로 변환한다.
float3 EvaluateLandscapeNormal(VS_OUT Input, FLandscapeWeights Weights)
{
    float3 N = GetLandscapeGeometryNormal(Input);
    if (dot(LayerNormalEncodings[0] + LayerNormalEncodings[1], 1.0f) == 0.0f)
        return N;

    float3 T, B;
    if (!BuildLandscapeTangentBasis(N, T, B))
        return N;

    float2 WorldXY = Input.WorldPosition.xy;
    float3 Blended = 0.0f;
    [unroll]
    for (uint LayerIndex = 0; LayerIndex < LANDSCAPE_LAYER_COUNT; ++LayerIndex)
    {
        const uint MapIndex = LayerIndex / LANDSCAPE_CHANNELS_PER_WEIGHTMAP;
        const uint Channel = LayerIndex % LANDSCAPE_CHANNELS_PER_WEIGHTMAP;
        if (LayerIndex == 0u || (LandscapeFlags.x & (1u << MapIndex)) != 0u)
        {
            Blended += SampleLandscapeLayerNormal(LayerNormals[LayerIndex], WorldXY,
                LayerTileScales[MapIndex][Channel], LayerNormalEncodings[MapIndex][Channel]) * Weights.Maps[MapIndex][Channel];
        }
    }

    float3 WorldNormal = T * Blended.x + B * Blended.y + N * Blended.z;
    float LengthSquared = dot(WorldNormal, WorldNormal);
    return LengthSquared > 1.0e-8f ? WorldNormal * rsqrt(LengthSquared) : N;
}

#if !VIEW_MODE_WORLD_NORMAL
// 지정한 레이어의 Albedo 텍스처를 월드 수평 좌표(xy)로 타일링 샘플링한다.
float3 SampleLayerAlbedo(Texture2D LayerTexture, float2 WorldXY, float TileScale, uint LayerBit, float3 FallbackColor)
{
    float3 Result = FallbackColor;
    if ((LandscapeFlags.y & LayerBit) != 0u)
    {
        // Z-up 엔진이므로 수평면 좌표는 xy를 사용한다.
        float3 SampleColor = LayerTexture.Sample(LayerSampler, WorldXY * TileScale).rgb;
        Result = pow(max(SampleColor, 0.0f), 2.2f);
    }
    return Result;
}

// 두 SplatMap의 가중치에 따라 레이어 Albedo를 선형 블렌딩한다.
float3 EvaluateLandscapeAlbedo(VS_OUT Input, FLandscapeWeights Weights)
{
    float2 WorldXY = Input.WorldPosition.xy;
    float3 FallbackColor = Input.Color.rgb;
    float3 Blended = 0.0f;
    [unroll]
    for (uint LayerIndex = 0; LayerIndex < LANDSCAPE_LAYER_COUNT; ++LayerIndex)
    {
        const uint MapIndex = LayerIndex / LANDSCAPE_CHANNELS_PER_WEIGHTMAP;
        const uint Channel = LayerIndex % LANDSCAPE_CHANNELS_PER_WEIGHTMAP;
        if (LayerIndex == 0u || (LandscapeFlags.x & (1u << MapIndex)) != 0u)
        {
            Blended += SampleLayerAlbedo(LayerAlbedos[LayerIndex], WorldXY,
                LayerTileScales[MapIndex][Channel], 1u << LayerIndex, FallbackColor) * Weights.Maps[MapIndex][Channel];
        }
    }
    return Blended;
}
#endif

// 지형 정점을 월드·클립 공간으로 변환하고 Splat UV와 월드 위치를 전달한다.
VS_OUT Landscape_VS(FVertexFactoryInput Input)
{
    VS_OUT Output;
    const FVFIntermediates VF = VF_GetIntermediates(Input, World, NormalMatrix);
    float4 WorldPosition = float4(VF.WorldPosition, 1.0f);
    float4 ViewPosition = mul(WorldPosition, View);
    Output.Position = mul(ViewPosition, Projection);
    Output.Color = VF.Color;
    Output.SplatUV = VF.UV;
    Output.WorldPosition = WorldPosition.xyz;
    Output.WorldNormal = VF.WorldNormal;

#if LIGHTING_MODEL_GOURAUD
    Output.VertexDiffuse = 1.0f;
    Output.VertexSpecular = 0.0f;
    if (ShadowFlags.w < 0.5f)
    {
        FLightResult Lit = CalculateLighting(float3(0.0f, 0.0f, 0.0f), WorldPosition.xyz,
            ViewPosition.x, VF.WorldNormal, SpecularColorShininess, true);
        Output.VertexDiffuse = Lit.Diffuse;
        Output.VertexSpecular = Lit.Specular;
    }
#elif !VIEW_MODE_WORLD_NORMAL
    Output.ViewDepth = ViewPosition.x;
#endif
    return Output;
}

// 지형의 조명 색, World Normal 또는 선택 레이어의 가중치를 출력한다.
FLandscapeOutput Landscape_PS(VS_OUT Input)
{
    FLandscapeOutput Output;
    FLandscapeWeights Weights = GetLandscapeLayerWeights(Input.SplatUV);
#if !VIEW_MODE_WORLD_NORMAL
    if (LandscapeFlags.w != 0u && LandscapeFlags.w <= LANDSCAPE_LAYER_COUNT)
    {
        const uint LayerIndex = LandscapeFlags.w - 1u;
        const uint MapIndex = LayerIndex / LANDSCAPE_CHANNELS_PER_WEIGHTMAP;
        const uint Channel = LayerIndex % LANDSCAPE_CHANNELS_PER_WEIGHTMAP;
        // FXC의 가변 인덱스 경고를 피하도록 맵을 고른 뒤 마스크로 채널을 고른다.
        const float4 MapWeights = MapIndex == 0u ? Weights.Maps[0] : Weights.Maps[1];
        const float4 ChannelMask = float4(uint4(0u, 1u, 2u, 3u) == Channel);
        const float Weight = dot(MapWeights, ChannelMask);
        Output.LitColor = float4(Weight, Weight, Weight, 1.0f);
        Output.NormalRoughness = float4(GetLandscapeGeometryNormal(Input), 0.8f);
        return Output;
    }
#endif
    float3 ShadingNormal = EvaluateLandscapeNormal(Input, Weights);

#if VIEW_MODE_WORLD_NORMAL
    Output.LitColor = float4(ShadingNormal * 0.5f + 0.5f, 1.0f);
#else
    float3 Albedo = EvaluateLandscapeAlbedo(Input, Weights) * BaseColor.rgb;
    float3 Diffuse = 1.0f;
    float3 Specular = 0.0f;

    if (ShadowFlags.w < 0.5f)
    {
#if LIGHTING_MODEL_GOURAUD
        Diffuse = Input.VertexDiffuse;
        Specular = Input.VertexSpecular;
#elif LIGHTING_MODEL_LAMBERT
        Diffuse = CalculateTiledLighting(Input.Position.xyz, Input.WorldPosition, Input.ViewDepth,
            ShadingNormal, SpecularColorShininess, false).Diffuse;
#elif LIGHTING_MODEL_PHONG
        FLightResult Lit = CalculateTiledLighting(Input.Position.xyz, Input.WorldPosition, Input.ViewDepth,
            ShadingNormal, SpecularColorShininess, true);
        Diffuse = Lit.Diffuse;
        Specular = Lit.Specular;
#elif LIGHTING_MODEL_UNLIT
        Diffuse = 1.0f;
#endif
    }

    Output.LitColor = float4(Albedo * Diffuse + Specular, BaseColor.a);
    Output.NormalRoughness = float4(ShadingNormal, 0.8f);
#endif
    return Output;
}

// 리소스 매니저 스캔 규약에 맞춰 mainVS/mainPS 진입점을 노출한다.
VS_OUT mainVS(FVertexFactoryInput Input) { return Landscape_VS(Input); }
FLandscapeOutput mainPS(VS_OUT Input) { return Landscape_PS(Input); }
