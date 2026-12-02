#pragma once

#include "Render/RenderEnums.h"

// 뷰 하나의 씬 렌더링 옵션. 에디터와 게임 뷰포트가 같은 설정을 전달한다.
struct FSceneRenderOptions
{
	bool bDrawPrimitives = true;
	EPcfMode PcfMode = EPcfMode::Sample8;
	float ShadowDepthBias = 0.0001f;
	bool bCacheShadows = true; // r.Shadow.CacheWholeSceneShadows: 바뀌지 않은 그림자 타일은 다시 그리지 않는다
	bool bEnableFog = true;
	bool bEnableFXAA = false;
	bool bEnableDOF = true;
	ELightCullingMode LightCullingMode = ELightCullingMode::Tiled;
	bool bShowSceneDepth = false;
	bool bShowCascade = false;
	bool bShowWorldNormal = false;
	bool bShowLightCulling = false;
	bool bDrawDecals = true;
	bool bDecalCulling = true;
	bool bDecalNarrowCulling = true;
	bool bDecalBVHCulling = true;
	bool bDecalOBBTree = true;
	float SceneDepthRange = 1.0f;
	uint32 DirectionalShadowMapSize = 0;
	uint32 PointShadowMapSize = 0;
	uint32 SpotShadowMapSize = 0;

	bool bGammaCorrection = true;
	float DisplayGamma = 2.2f;
	float ExposureCompensation = 0.0f; // +1 EV마다 HDR 밝기가 두 배가 된다.
	bool bShowVignette = true;
	bool bShowCameraOverlay = true;
	bool bShowSkeletalMesh = true;
	bool bShowParticles = true;
	bool bShowNavigation = false;
	bool bShowLandscapeLOD = false;
	bool bUsePreviewSkybox = false;

	ELightingModel LightingModel = ELightingModel::Gouraud;
};
