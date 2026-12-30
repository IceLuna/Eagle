#ifndef EG_PCSS_LIGHT_SPOT
#define EG_PCSS_LIGHT_SPOT

#include "pcss/pcss_utils.h"

float GetSpotLightPCSSSearchRadius(SpotLight light, float dReceiver, float shadowMapSize)
{
	const float uvPerUnit = 1.0 / (2.0 * dReceiver * tan(light.OuterCutOffRadians));
	const float dBlocker = light.ShadowNearPlane;
	const float searchRadius = light.SourceRadius * (dReceiver / dBlocker - 1.0);
	return ClampPCSSRadius(searchRadius * uvPerUnit, 1.0 / shadowMapSize, s_PCSSMaxSearchRadiusTexels);
}

float GetSpotLightPCSSFilterRadius(SpotLight light, float dReceiver, float blockersDepth, float shadowMapSize)
{
	const float uvPerUnit = 1.0 / (2.0 * dReceiver * tan(light.OuterCutOffRadians));
	const float dBlocker = ToLinear(blockersDepth, light.ShadowNearPlane, light.Distance);
	const float penumbraRadius = light.SourceRadius * (dReceiver / dBlocker - 1.0);
	return ClampPCSSRadius(penumbraRadius * uvPerUnit, 1.0 / shadowMapSize, s_PCSSMaxFilterRadiusTexels);
}

// From the light to the receiver
vec3 GetSpotLightToReceiver(SpotLight light, mat4 lightVP, vec3 fragPosLightSpace, float dReceiver)
{
	const vec3 axisX = normalize(vec3(lightVP[0][0], lightVP[1][0], lightVP[2][0]));
	const vec3 axisY = normalize(vec3(lightVP[0][1], lightVP[1][1], lightVP[2][1]));
	return dReceiver * (light.Direction + tan(light.OuterCutOffRadians) * (fragPosLightSpace.x * axisX + fragPosLightSpace.y * axisY));
}

// The depth of the receiver's plane per unit of UV
vec2 GetSpotLightPCSSDepthGradient(SpotLight light, mat4 lightVP, vec3 lightToReceiver, float dReceiver, vec3 geomNormal)
{
	const float uvPerUnit = 1.0 / (2.0 * dReceiver * tan(light.OuterCutOffRadians));
	const vec3 axisX = normalize(vec3(lightVP[0][0], lightVP[1][0], lightVP[2][0]));
	const vec3 axisY = normalize(vec3(lightVP[0][1], lightVP[1][1], lightVP[2][1]));
	const float K = light.ShadowNearPlane * light.Distance / (light.Distance - light.ShadowNearPlane);
	const float NdotReceiver = min(dot(geomNormal, lightToReceiver), -s_PCSSMinReceiverCos * length(lightToReceiver));
	return K * vec2(dot(geomNormal, axisX), dot(geomNormal, axisY)) / (dReceiver * NdotReceiver) / uvPerUnit;
}

float SpotLight_ShadowCalculation_PCSS(sampler2DShadow shadowMap, SpotLight light, mat4 lightVP, vec3 fragPosLightSpace, vec3 geomNormal)
{
	const float dReceiver = ToLinear(fragPosLightSpace.z, light.ShadowNearPlane, light.Distance);
	const vec3 lightToReceiver = GetSpotLightToReceiver(light, lightVP, fragPosLightSpace, dReceiver);

	// A receiver that doesn't face the light is in its own shadow
	if (dot(geomNormal, lightToReceiver) >= 0.0)
		return SpotLight_ShadowCalculation_Hard(shadowMap, fragPosLightSpace);

	const float shadowMapSize = float(textureSize(shadowMap, 0).x);
	const vec2 uv = fragPosLightSpace.xy * 0.5 + 0.5;
	const float receiverDepth = fragPosLightSpace.z + s_BaseBias;
	const vec2 depthGradient = GetSpotLightPCSSDepthGradient(light, lightVP, lightToReceiver, dReceiver, geomNormal);

	// Blocker search
	const float searchRadius = GetSpotLightPCSSSearchRadius(light, dReceiver, shadowMapSize);
	const float blockersDepth = FindPCSSBlockers(g_SpotShadowMapsDepth[nonuniformEXT(light.ShadowMapIndex)], uv, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return 1.0; // Nothing in the way

	// Penumbra & Filter
	const float filterRadius = GetSpotLightPCSSFilterRadius(light, dReceiver, blockersDepth, shadowMapSize);
	return FilterPCSSShadow(shadowMap, uv, receiverDepth, depthGradient, filterRadius);
}

#ifdef EG_TRANSLUCENT_SHADOWS
vec3 SpotLight_ColoredShadowCalculation_PCSS(sampler2D coloredMap, SpotLight light, mat4 lightVP, vec3 fragPosLightSpace, vec3 geomNormal)
{
	const float dReceiver = ToLinear(fragPosLightSpace.z, light.ShadowNearPlane, light.Distance);
	const vec3 lightToReceiver = GetSpotLightToReceiver(light, lightVP, fragPosLightSpace, dReceiver);
	if (dot(geomNormal, lightToReceiver) >= 0.0)
		return SpotLight_ColoredShadowCalculation_Hard(coloredMap, fragPosLightSpace);

	const float shadowMapSize = float(textureSize(coloredMap, 0).x);
	const vec2 uv = fragPosLightSpace.xy * 0.5 + 0.5;
	const float receiverDepth = fragPosLightSpace.z + s_BaseBias;
	const vec2 depthGradient = GetSpotLightPCSSDepthGradient(light, lightVP, lightToReceiver, dReceiver, geomNormal);

	const float searchRadius = GetSpotLightPCSSSearchRadius(light, dReceiver, shadowMapSize);
	const float blockersDepth = FindPCSSBlockers(g_SpotShadowMapsColoredDepth[nonuniformEXT(light.ShadowMapIndex)], uv, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return vec3(1.0);

	const float filterRadius = GetSpotLightPCSSFilterRadius(light, dReceiver, blockersDepth, shadowMapSize);
	return FilterPCSSColoredShadow(coloredMap, uv, filterRadius);
}
#endif

#endif
