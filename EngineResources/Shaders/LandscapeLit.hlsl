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

cbuffer LandscapeMaterialParams : register(b2)
{
    float4 BaseColor;
    float4 SpecularColorShininess; // rgb: 정반사 색상, w: 광택 지수
    float4 LayerTileScales;        // x~w: 레이어 0~3 월드 타일 스케일
    float4 LayerNormalEncodings;   // x~w: Phase 2용 레이어 0~3 노멀맵 인코딩
    uint4 LandscapeFlags;          // x: SplatMap 유무, y: Albedo 유효 비트마스크, z: 노멀 Y 반전, w: 예약
};

Texture2D SplatMap : register(t0);
Texture2D LayerAlbedo0 : register(t1);
Texture2D LayerAlbedo1 : register(t2);
Texture2D LayerAlbedo2 : register(t3);
Texture2D LayerAlbedo3 : register(t4);
Texture2D LayerNormal0 : register(t16);
Texture2D LayerNormal1 : register(t17);
Texture2D LayerNormal2 : register(t18);
Texture2D LayerNormal3 : register(t19);

SamplerState LayerSampler : register(s0); // LinearWrap: 월드 타일링 재질용
SamplerState SplatSampler : register(s1); // LinearClamp: 전체 지형 SplatMap용

struct VS_OUT
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 SplatUV : TEXCOORD0;
    float3 WorldNormal : TEXCOORD4;
    float4 WorldTangent : TEXCOORD5;
#if LIGHTING_MODEL_GOURAUD
    float3 VertexDiffuse : TEXCOORD1;
    float3 VertexSpecular : TEXCOORD2;
    float3 WorldPosition : TEXCOORD3;
#elif !VIEW_MODE_WORLD_NORMAL
    float3 WorldPosition : TEXCOORD1;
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

// 정점 보간 법선을 안전하게 정규화한다.
float3 GetShadingNormal(VS_OUT Input)
{
    float LengthSquared = dot(Input.WorldNormal, Input.WorldNormal);
    return LengthSquared > 1.0e-8f
        ? Input.WorldNormal * rsqrt(LengthSquared)
        : float3(0.0f, 0.0f, 1.0f);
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

// SplatMap 가중치에 따라 4개 레이어의 Albedo를 선형 블렌딩한다.
float3 EvaluateLandscapeAlbedo(VS_OUT Input)
{
    float2 WorldXY = Input.WorldPosition.xy;
    float3 FallbackColor = Input.Color.rgb;

    if (LandscapeFlags.x == 0u)
    {
        return SampleLayerAlbedo(LayerAlbedo0, WorldXY, LayerTileScales.x, 1u, FallbackColor);
    }
    else
    {
        float4 Weights = SplatMap.Sample(SplatSampler, Input.SplatUV);
        float WeightSum = dot(Weights, 1.0f);
        // 가중치 합이 0인 픽셀에서 0 나누기를 막고 레이어 0으로 폴백한다.
        Weights = WeightSum > 1.0e-5f ? (Weights / WeightSum) : float4(1.0f, 0.0f, 0.0f, 0.0f);

        float3 Albedo0 = SampleLayerAlbedo(LayerAlbedo0, WorldXY, LayerTileScales.x, 1u, FallbackColor);
        float3 Albedo1 = SampleLayerAlbedo(LayerAlbedo1, WorldXY, LayerTileScales.y, 2u, FallbackColor);
        float3 Albedo2 = SampleLayerAlbedo(LayerAlbedo2, WorldXY, LayerTileScales.z, 4u, FallbackColor);
        float3 Albedo3 = SampleLayerAlbedo(LayerAlbedo3, WorldXY, LayerTileScales.w, 8u, FallbackColor);

        return Weights.r * Albedo0
             + Weights.g * Albedo1
             + Weights.b * Albedo2
             + Weights.a * Albedo3;
    }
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
    Output.WorldNormal = VF.WorldNormal;
    Output.WorldTangent = VF.WorldTangent;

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
    Output.WorldPosition = WorldPosition.xyz;
#elif !VIEW_MODE_WORLD_NORMAL
    Output.WorldPosition = WorldPosition.xyz;
    Output.ViewDepth = ViewPosition.x;
#endif
    return Output;
}

// 4레이어 Splat Albedo에 기존 Forward 조명과 그림자를 적용한다.
FLandscapeOutput Landscape_PS(VS_OUT Input)
{
    FLandscapeOutput Output;
    float3 ShadingNormal = GetShadingNormal(Input);

#if VIEW_MODE_WORLD_NORMAL
    Output.LitColor = float4(ShadingNormal * 0.5f + 0.5f, 1.0f);
#else
    float3 Albedo = EvaluateLandscapeAlbedo(Input) * BaseColor.rgb;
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
