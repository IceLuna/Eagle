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

// The depth of the receiver's plane per world unit along `tangent` & `bitangent`
vec2 GetPointLightPCSSDepthGradient(PointLight light, vec3 lightToReceiver, float dReceiver, vec3 geomNormal, vec3 tangent, vec3 bitangent)
{
	const float K = light.ShadowNearPlane * light.Radius / (light.Radius - light.ShadowNearPlane);
	const float NdotReceiver = min(dot(geomNormal, lightToReceiver), -s_PCSSMinReceiverCos * length(lightToReceiver));
	return K * vec2(dot(geomNormal, tangent), dot(geomNormal, bitangent)) / (dReceiver * NdotReceiver);
}

float PointLight_ShadowCalculation_PCSS(samplerCubeShadow shadowMap, PointLight light, vec3 samplePos, vec3 geomNormal)
{
	if (dot(geomNormal, samplePos) >= 0.0)
		return PointLight_ShadowCalculation_Hard(shadowMap, samplePos, light.ShadowNearPlane, light.Radius);

	vec3 axis;
	const float texelSize = GetCubeShadowMapTexelWorldSize(shadowMap, samplePos, axis);
	const float dReceiver = dot(samplePos, axis);
	vec3 tangent, bitangent;
	GetPointLightPCSSTangents(samplePos, axis, dReceiver, tangent, bitangent);
	const float receiverDepth = VectorToDepth(samplePos, light.Radius, light.ShadowNearPlane) + s_BaseBias;
	const vec2 depthGradient = GetPointLightPCSSDepthGradient(light, samplePos, dReceiver, geomNormal, tangent, bitangent);

	// Blocker search
	const float searchRadius = GetPointLightPCSSSearchRadius(light, dReceiver, texelSize);
	const float blockersDepth = FindPCSSBlockers(g_PointShadowMapsDepth[nonuniformEXT(light.ShadowMapIndex)], samplePos, tangent, bitangent, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return 1.0; // Nothing in the way

	// Penumbra & Filter
	const float filterRadius = GetPointLightPCSSFilterRadius(light, dReceiver, blockersDepth, texelSize);
	return FilterPCSSShadow(shadowMap, samplePos, tangent, bitangent, receiverDepth, depthGradient, filterRadius);
}

#ifdef EG_TRANSLUCENT_SHADOWS
vec3 PointLight_ColoredShadowCalculation_PCSS(samplerCube coloredMap, PointLight light, vec3 lightToFrag, vec3 geomNormal)
{
	if (dot(geomNormal, lightToFrag) >= 0.0)
		return PointLight_ColoredShadowCalculation_Hard(coloredMap, lightToFrag);

	vec3 axis;
	const float texelSize = GetCubeShadowMapTexelWorldSize(g_PointShadowMaps[nonuniformEXT(light.ShadowMapIndex)], lightToFrag, axis);
	const float dReceiver = dot(lightToFrag, axis);
	vec3 tangent, bitangent;
	GetPointLightPCSSTangents(lightToFrag, axis, dReceiver, tangent, bitangent);
	const float receiverDepth = VectorToDepth(lightToFrag, light.Radius, light.ShadowNearPlane) + s_BaseBias;
	const vec2 depthGradient = GetPointLightPCSSDepthGradient(light, lightToFrag, dReceiver, geomNormal, tangent, bitangent);

	const float searchRadius = GetPointLightPCSSSearchRadius(light, dReceiver, texelSize);
	const float blockersDepth = FindPCSSBlockers(g_PointShadowMapsColoredDepth[nonuniformEXT(light.ShadowMapIndex)], lightToFrag, tangent, bitangent, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return vec3(1.0);

	const float filterRadius = GetPointLightPCSSFilterRadius(light, dReceiver, blockersDepth, texelSize);
	return FilterPCSSColoredShadow(coloredMap, lightToFrag, tangent, bitangent, filterRadius);
}
#endif

#endif
