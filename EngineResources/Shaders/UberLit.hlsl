#pragma pack_matrix(row_major)

// 셰이더 스캐너는 매크로 정의 없이 이 파일을 컴파일하므로 기본 변형에는 Lambert를 쓴다.
#if !defined(LIGHTING_MODEL_GOURAUD) && !defined(LIGHTING_MODEL_LAMBERT) && !defined(LIGHTING_MODEL_PHONG) && !defined(LIGHTING_MODEL_UNLIT) && !defined(VIEW_MODE_WORLD_NORMAL)
    #define LIGHTING_MODEL_LAMBERT 1
#endif

#if (LIGHTING_MODEL_GOURAUD + LIGHTING_MODEL_LAMBERT + LIGHTING_MODEL_PHONG + LIGHTING_MODEL_UNLIT + VIEW_MODE_WORLD_NORMAL) != 1
    #error Exactly one lighting model or view mode must be enabled.
#endif

#include "ForwardLightingCommon.hlsli"
#include "VertexFactory.hlsli"

cbuffer MaterialParams : register(b2)
{
    float4 BaseColor;
    float4 Emissive;
    float4 SurfaceParams; // x: 노멀맵 Y 반전, y: 예약, z: 컬러 텍스처 사용, w: 노멀맵 인코딩
    float4 UVTransform; // xy: 이동량, zw: 배율
    float4 SpecularColorShininess; // rgb: 정반사 색상, w: 광택 지수
};

Texture2D ColorTexture : register(t0);
Texture2D NormalTexture : register(t1);

SamplerState ColorSampler : register(s0);

struct VS_OUT
{
    float4 Position : SV_POSITION;
    float4 Color : COLOR;
    float2 UV : TEXCOORD0;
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
    float BoneWeight : TEXCOORD6;
};

struct FUberOutput
{
    float4 LitColor : SV_Target0;
#if !VIEW_MODE_WORLD_NORMAL
    float4 NormalRoughness : SV_Target1;
#endif
};

// 조명과 World Normal 보기가 같은 노멀맵 해석 및 TBN 변환을 사용한다.
float3 GetShadingNormal(VS_OUT Input)
{
    float LengthSquared = dot(Input.WorldNormal, Input.WorldNormal);
    float3 N = LengthSquared > 1.0e-8f
        ? Input.WorldNormal * rsqrt(LengthSquared)
        : float3(0.0f, 0.0f, 1.0f);
    if (SurfaceParams.w > 0.5f)
    {
        float3 MapNormal = DecodeMapNormal(NormalTexture.Sample(ColorSampler, Input.UV).xyz, SurfaceParams.w);
        if (SurfaceParams.x > 0.5f) MapNormal.y = -MapNormal.y;
        float3 T = Input.WorldTangent.xyz - N * dot(N, Input.WorldTangent.xyz);
        float TangentLengthSquared = dot(T, T);
        if (TangentLengthSquared > 1.0e-8f)
        {
            T *= rsqrt(TangentLengthSquared);
            float3 B = cross(N, T) * Input.WorldTangent.w;
            float3 MappedNormal = T * MapNormal.x + B * MapNormal.y + N * MapNormal.z;
            float MappedLengthSquared = dot(MappedNormal, MappedNormal);
            if (MappedLengthSquared > 1.0e-8f)
                N = MappedNormal * rsqrt(MappedLengthSquared);
        }
    }
    return N;
}


// Week11 Unreal 스타일 본 가중치 히트맵 그라디언트 (0: 마젠타 -> 파랑 -> 하늘 -> 초록 -> 노랑 -> 빨강)
float3 CalculateBoneWeightHeatmap(float Weight)
{
    const float t = saturate(Weight);
    const float3 MagentaColor = float3(160.0f / 255.0f, 32.0f / 255.0f, 240.0f / 255.0f);
    const float3 BlueColor    = float3(0.0f, 0.05f, 0.95f);
    const float3 CyanColor    = float3(0.0f, 0.95f, 0.95f);
    const float3 GreenColor   = float3(0.1f, 0.95f, 0.1f);
    const float3 YellowColor  = float3(1.0f, 0.90f, 0.0f);
    const float3 RedColor     = float3(1.0f, 0.05f, 0.05f);

    if (t < 0.08f)
    {
        float u = t / 0.08f;
        u = u * u * (3.0f - 2.0f * u);
        return lerp(MagentaColor, BlueColor, u);
    }
    else if (t < 0.22f)
    {
        return lerp(BlueColor, CyanColor, (t - 0.08f) / (0.22f - 0.08f));
    }
    else if (t < 0.40f)
    {
        return lerp(CyanColor, GreenColor, (t - 0.22f) / (0.40f - 0.22f));
    }
    else if (t < 0.55f)
    {
        return lerp(GreenColor, YellowColor, (t - 0.40f) / (0.55f - 0.40f));
    }
    else if (t < 0.72f)
    {
        return lerp(YellowColor, RedColor, (t - 0.55f) / (0.72f - 0.55f));
    }
    return RedColor;
}

VS_OUT Uber_VS(FVertexFactoryInput Input)
{
    VS_OUT Output;
    const FVFIntermediates VF = VF_GetIntermediates(Input, World, NormalMatrix);
    float4 WorldPosition = float4(VF.WorldPosition, 1.0f);
    float4 ViewPosition = mul(WorldPosition, View);
    Output.Position = mul(ViewPosition, Projection);
    Output.Color = VF.Color;
    Output.BoneWeight = 0.0f;
    if (ShadowFlags.y > 0.5f)
    {
#if VF_GPU_SKIN
        const uint Bone = (uint)(ShadowFlags.y - 0.5f);   // 본 번호 + 1로 실은 값을 되돌린다
        Output.BoneWeight = GpuSkinWeightForBone(Input.BlendIndices, Input.BlendWeights, Bone);
#else
        Output.BoneWeight = Input.Color.r;
#endif
    }
    Output.UV = VF.UV * UVTransform.zw + UVTransform.xy;

    float3 N = VF.WorldNormal;
    Output.WorldNormal = N;
    Output.WorldTangent = VF.WorldTangent;
#if LIGHTING_MODEL_GOURAUD
    Output.VertexDiffuse = 1.0f;
    Output.VertexSpecular = 0.0f;
    if (ShadowFlags.w < 0.5f)
    {
        FLightResult Lit = CalculateLighting(float3(0.0f, 0.0f, 0.0f), WorldPosition.xyz, ViewPosition.x, N, SpecularColorShininess, true);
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

FUberOutput Uber_PS(VS_OUT Input)
{
    FUberOutput Output;
    float3 ShadingNormal = GetShadingNormal(Input);
#if VIEW_MODE_WORLD_NORMAL
    Output.LitColor = float4(ShadingNormal * 0.5f + 0.5f, 1.0f);
#else
    if (ShadowFlags.y > 0.5f)
    {
        const float3 HeatColor = CalculateBoneWeightHeatmap(Input.BoneWeight);
        if (ShadowFlags.z > 0.5f)
        {
            const float3 WireColor = (ShadowFlags.z > 1.5f)
                ? float3(1.0f, 1.0f, 1.0f)
                : saturate(HeatColor * 1.35f + float3(0.08f, 0.08f, 0.08f));
            Output.LitColor = float4(WireColor, 1.0f);
            Output.NormalRoughness = float4(ShadingNormal, 0.8f); // SV_Target1도 반드시 채운다
            return Output;
        }

        const float3 HeatmapL = normalize(CameraPosition.xyz - Input.WorldPosition);
        const float HalfLambert = dot(ShadingNormal, HeatmapL) * 0.5f + 0.5f;
        const float LightingFactor = HalfLambert * 0.7f + 0.3f;
        Output.LitColor = float4(HeatColor * LightingFactor, 1.0f);
        Output.NormalRoughness = float4(ShadingNormal, 0.8f); // SV_Target1도 반드시 채운다
        return Output;
    }
    float4 SurfaceColor;
    if (SurfaceParams.z > 0.5f)
    {
        float4 TextureColor = ColorTexture.Sample(ColorSampler, Input.UV);
        SurfaceColor = float4(pow(max(TextureColor.rgb, 0.0f), 2.2f), TextureColor.a);
#if VF_MESH_PARTICLE
        // 텍스처가 있으면 정점 색을 쓰지 않으므로 파티클 색(Color/ColorOverLife 모듈)을 여기서 곱한다
        SurfaceColor *= Input.Color;
#endif
    }
    else
    {
        SurfaceColor = Input.Color;
    }
    float3 Albedo = SurfaceColor.rgb * BaseColor.rgb;
    float3 Diffuse = 1.0f;
    float3 Specular = 0.0f;

    // 에디터 표시용 메시도 같은 배치에 섞일 수 있으므로 오브젝트별로 조명을 건너뛴다.
    if (ShadowFlags.w < 0.5f)
    {
#if LIGHTING_MODEL_GOURAUD
    Diffuse = Input.VertexDiffuse;
    Specular = Input.VertexSpecular;
#elif LIGHTING_MODEL_LAMBERT
    // 픽셀 위치와 깊이를 함께 전달한다.
    Diffuse = CalculateTiledLighting(Input.Position.xyz, Input.WorldPosition, Input.ViewDepth, ShadingNormal, SpecularColorShininess, false).Diffuse;
#elif LIGHTING_MODEL_PHONG
    // 같은 목록 선택 경로에서 기존 Blinn-Phong 조명을 계산한다.
    FLightResult Lit = CalculateTiledLighting(Input.Position.xyz, Input.WorldPosition, Input.ViewDepth, ShadingNormal, SpecularColorShininess, true);
    Diffuse = Lit.Diffuse;
    Specular = Lit.Specular;
#elif LIGHTING_MODEL_UNLIT
    // 조명·그림자를 계산하지 않고 표면 색을 그대로 낸다.
    Diffuse = 1.0f;
#endif
    }

    Output.LitColor = float4(Albedo * Diffuse + Specular + Emissive.rgb,
        SurfaceColor.a * BaseColor.a);
    Output.NormalRoughness = float4(ShadingNormal, 0.8f);
#endif
    return Output;
}

// 현재 리소스 매니저는 .hlsl 파일을 스캔할 때 mainVS/mainPS 진입점을 찾는다.
VS_OUT mainVS(FVertexFactoryInput Input) { return Uber_VS(Input); }
FUberOutput mainPS(VS_OUT Input) { return Uber_PS(Input); }
