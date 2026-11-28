#include "EnginePCH.h"
#include "Render/PostProcess/PostProcessSettings.h"
#include "Math/EngineMath.h"

bool FPostProcessSettings::HasDOFEffect() const
{
	return DepthOfFieldFocalDistance > 0.f;
}

void FPostProcessSettings::Blend(const FPostProcessSettings& Other, float Alpha)
{
	if (Alpha >= 0.5f)
	{
		DepthOfFieldBladeCount = Other.DepthOfFieldBladeCount;
		DepthOfFieldMinFstop = Other.DepthOfFieldMinFstop;
		DepthOfFieldDepthBlurAmount = Other.DepthOfFieldDepthBlurAmount;
	}

	if (HasDOFEffect() && Other.HasDOFEffect())
	{
		DepthOfFieldFocalDistance = FMath::Lerp(DepthOfFieldFocalDistance, Other.DepthOfFieldFocalDistance, Alpha);
		DepthOfFieldFstop = FMath::Lerp(DepthOfFieldFstop, Other.DepthOfFieldFstop, Alpha);
		DepthOfFieldSensorWidth = FMath::Lerp(DepthOfFieldSensorWidth, Other.DepthOfFieldSensorWidth, Alpha);
		DepthOfFieldMaxBackgroundRadiusPixels = FMath::Lerp(DepthOfFieldMaxBackgroundRadiusPixels, Other.DepthOfFieldMaxBackgroundRadiusPixels, Alpha);
		DepthOfFieldDepthBlurRadius = FMath::Lerp(DepthOfFieldDepthBlurRadius, Other.DepthOfFieldDepthBlurRadius, Alpha);
	}
	else if (Alpha >= 0.5f)
	{
		DepthOfFieldFocalDistance = Other.DepthOfFieldFocalDistance;
		DepthOfFieldFstop = Other.DepthOfFieldFstop;
		DepthOfFieldSensorWidth = Other.DepthOfFieldSensorWidth;
		DepthOfFieldMaxBackgroundRadiusPixels = Other.DepthOfFieldMaxBackgroundRadiusPixels;
		DepthOfFieldDepthBlurRadius = Other.DepthOfFieldDepthBlurRadius;
	}
}
