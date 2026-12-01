#pragma once

enum class ERasterizerState : uint8
{
	SolidBack,
	SolidNone,
	SolidFront,
	Wireframe,
	LightShadow,
	DirectionalLightShadow,
	SolidBackDepthBias, // 바닥 바로 위에 겹쳐 그리는 디버그 면(NavMesh 등). 깊이를 카메라 쪽으로 당겨 z-fighting을 막는다
	Count
};
enum class EDepthStencilState : uint8
{
	Default,
	ReadOnly,
	Disabled,
	StencilMask,
	StencilOutline,
	PrepassReadOnly,
	AlwaysWrite,
	Count
};
// ShadowMask*: 그림자 마스크의 한 채널만 쓴다 (R, G, B, A 순서 유지). Fade는 알파로 섞는다 (CSM 캐스케이드 경계).
// ParticleAdditive: 알파를 곱해서 더한다 (Src * SrcAlpha + Dest). Additive는 알파를 무시한다 (라이트 누적용).
enum class EBlendState : uint8
{
	Opaque,
	AlphaBlend,
	NoColorWrite,
	Additive,
	ShadowMaskR,
	ShadowMaskG,
	ShadowMaskB,
	ShadowMaskA,
	ShadowMaskFadeR,
	ShadowMaskFadeG,
	ShadowMaskFadeB,
	ShadowMaskFadeA,
	ParticleAdditive,
	Count
};
enum class ESamplerState : uint8
{
	LinearClamp,
	LinearWrap,
	PointClamp,
	ShadowComparison,
	LinearWrapUClampV,
	Count
};
