#include "EnginePCH.h"
#include "Render/PostProcess/FinalPostProcessSettings.h"
#include "Math/EngineMath.h"

void FFinalPostProcessSettings::OverridePostProcessSettings(const FPostProcessSettings& InSettings)
{
	DepthOfFieldFocalDistance = InSettings.DepthOfFieldFocalDistance;
	DepthOfFieldFstop = InSettings.DepthOfFieldFstop;
	DepthOfFieldBladeCount = InSettings.DepthOfFieldBladeCount;
	DepthOfFieldSensorWidth = InSettings.DepthOfFieldSensorWidth;
	DepthOfFieldMaxBackgroundRadiusPixels = InSettings.DepthOfFieldMaxBackgroundRadiusPixels;
	DepthOfFieldMinFstop = InSettings.DepthOfFieldMinFstop;
	DepthOfFieldDepthBlurRadius = InSettings.DepthOfFieldDepthBlurRadius;
	DepthOfFieldDepthBlurAmount = InSettings.DepthOfFieldDepthBlurAmount;
}

float FFinalPostProcessSettings::BokehRoundness() const
{
	return 1.f - FMath::Clamp((DepthOfFieldFstop - DepthOfFieldMinFstop) / DepthOfFieldFstop, 0.f, 1.f);
}

float FFinalPostProcessSettings::GetDOFDepthBlurRadiusRatio(float Width) const
{
	return Width / 1920.f;
}
