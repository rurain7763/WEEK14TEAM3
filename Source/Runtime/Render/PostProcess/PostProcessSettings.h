#pragma once

#include "UObject/ObjectMacros.h"
#include "PostProcessSettings.generated.h"

USTRUCT()
struct FPostProcessSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	float DepthOfFieldFocalDistance = 0.f; // 초점을 맞춘 거리

	UPROPERTY(EditAnywhere)
	float DepthOfFieldFstop = 4.0f;

	UPROPERTY(EditAnywhere)
	int32 DepthOfFieldBladeCount = 4;

	UPROPERTY(EditAnywhere)
	float DepthOfFieldSensorWidth = 36.f; // mm 단위

	UPROPERTY(EditAnywhere)
	float DepthOfFieldMaxBackgroundRadiusPixels = 16.0f;

	UPROPERTY(EditAnywhere)
	float DepthOfFieldMinFstop = 1.2f;

	UPROPERTY(EditAnywhere)
	float DepthOfFieldDepthBlurRadius = 0.f; // 최대 반경, 1920px 기준

	UPROPERTY(EditAnywhere)
	float DepthOfFieldDepthBlurAmount = 1.f; // 반경이 절반에 도달하는 거리, 단위 : km

	bool HasDOFEffect() const;

	void Blend(const FPostProcessSettings& Other, float Alpha);
};
