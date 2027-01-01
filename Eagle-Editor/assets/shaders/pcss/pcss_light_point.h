#ifndef EG_PCSS_LIGHT_POINT
#define EG_PCSS_LIGHT_POINT

#include "pcss/pcss_utils.h"

float GetPointLightPCSSSearchRadius(PointLight light, float dReceiver, float texelSize)
{
	const float dBlocker = light.ShadowNearPlane;
	const float searchRadius = light.SourceRadius * (dReceiver / dBlocker - 1.0);
	return ClampPCSSRadius(searchRadius, texelSize, s_PCSSMaxSearchRadiusTexels);
}

float GetPointLightPCSSFilterRadius(PointLight light, float dReceiver, float blockersDepth, float texelSize)
{
	const float dBlocker = ToLinear(blockersDepth, light.ShadowNearPlane, light.Radius);
	const float penumbraRadius = light.SourceRadius * (dReceiver / dBlocker - 1.0);
	return ClampPCSSRadius(penumbraRadius, texelSize, s_PCSSMaxFilterRadiusTexels);
}

void GetPointLightPCSSTangents(vec3 lightToReceiver, vec3 axis, float dReceiver, out vec3 tangent, out vec3 bitangent)
{
	const vec3 tilt = lightToReceiver - dReceiver * axis;
	const float stretch = 1.0 / (dReceiver * (length(lightToReceiver) + dReceiver));
	tangent = axis.yzx + tilt * (dot(tilt, axis.yzx) * stretch);
	bitangent = axis.zxy + tilt * (dot(tilt, axis.zxy) * stretch);
}

float PointLight_ShadowCalculation_PCSS(samplerCubeShadow shadowMap, PointLight light, vec3 samplePos, vec3 geomNormal)
{
	if (dot(geomNormal, samplePos) >= 0.0)
		return CubeMap_ShadowCalculation_Hard(shadowMap, samplePos, light.ShadowNearPlane, light.Radius);

	vec3 axis;
	const float texelSize = GetCubeShadowMapTexelWorldSize(shadowMap, samplePos, axis);
	const float dReceiver = dot(samplePos, axis);
	vec3 tangent, bitangent;
	GetPointLightPCSSTangents(samplePos, axis, dReceiver, tangent, bitangent);
	const float receiverDepth = VectorToDepth(samplePos, light.Radius, light.ShadowNearPlane) + s_BaseBias;
	const vec2 depthGradient = GetCubePCSSDepthGradient(light.ShadowNearPlane, light.Radius, samplePos, dReceiver, geomNormal, tangent, bitangent);

	// Blocker search
	const float searchRadius = GetPointLightPCSSSearchRadius(light, dReceiver, texelSize);
	const float blockersDepth = FindPCSSBlockers(g_CubeShadowMapsDepth[nonuniformEXT(light.ShadowMapIndex)], samplePos, tangent, bitangent, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return 1.0; // Nothing in the way

	// Penumbra & Filter
	const float filterRadius = GetPointLightPCSSFilterRadius(light, dReceiver, blockersDepth, texelSize);
	return FilterPCSSShadow(shadowMap, samplePos, tangent, bitangent, receiverDepth, 0.0, depthGradient, s_PCSSNoHorizon, filterRadius);
}

#ifdef EG_TRANSLUCENT_SHADOWS
vec3 PointLight_ColoredShadowCalculation_PCSS(samplerCube coloredMap, PointLight light, vec3 lightToFrag, vec3 geomNormal)
{
	if (dot(geomNormal, lightToFrag) >= 0.0)
		return CubeMap_ColoredShadowCalculation_Hard(coloredMap, lightToFrag);

	vec3 axis;
	const float texelSize = GetCubeShadowMapTexelWorldSize(g_CubeShadowMaps[nonuniformEXT(light.ShadowMapIndex)], lightToFrag, axis);
	const float dReceiver = dot(lightToFrag, axis);
	vec3 tangent, bitangent;
	GetPointLightPCSSTangents(lightToFrag, axis, dReceiver, tangent, bitangent);
	const float receiverDepth = VectorToDepth(lightToFrag, light.Radius, light.ShadowNearPlane) + s_BaseBias;
	const vec2 depthGradient = GetCubePCSSDepthGradient(light.ShadowNearPlane, light.Radius, lightToFrag, dReceiver, geomNormal, tangent, bitangent);

	const float searchRadius = GetPointLightPCSSSearchRadius(light, dReceiver, texelSize);
	const float blockersDepth = FindPCSSBlockers(g_CubeShadowMapsColoredDepth[nonuniformEXT(light.ShadowMapIndex)], lightToFrag, tangent, bitangent, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return vec3(1.0);

	const float filterRadius = GetPointLightPCSSFilterRadius(light, dReceiver, blockersDepth, texelSize);
	return FilterPCSSColoredShadow(coloredMap, lightToFrag, tangent, bitangent, s_PCSSNoHorizon, filterRadius);
}
#endif

#endif
