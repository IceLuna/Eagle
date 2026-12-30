#ifndef EG_PCSS_LIGHT_DIRECTIONAL
#define EG_PCSS_LIGHT_DIRECTIONAL

#include "pcss/pcss_utils.h"

vec2 GetDirLightCascadeSize(mat4 lightVP)
{
	return vec2(2.0 / length(vec3(lightVP[0][0], lightVP[1][0], lightVP[2][0])), 1.0 / length(vec3(lightVP[0][2], lightVP[1][2], lightVP[2][2])));
}

float GetDirLightPCSSSearchRadius(DirectionalLight light, mat4 lightVP, float receiverDepth, float shadowMapSize)
{
	const vec2 cascadeSize = GetDirLightCascadeSize(lightVP);

	const float blockerDepth = 1.0;
	const float blockerHeight = (blockerDepth - receiverDepth) * cascadeSize.y;
	const float searchRadius = blockerHeight * light.TanHalfSourceAngle;
	return ClampPCSSRadius(searchRadius / cascadeSize.x, 1.0 / shadowMapSize, s_PCSSMaxSearchRadiusTexels);
}

float GetDirLightPCSSFilterRadius(DirectionalLight light, mat4 lightVP, float receiverDepth, float blockersDepth, float shadowMapSize)
{
	const vec2 cascadeSize = GetDirLightCascadeSize(lightVP);

	const float blockerHeight = (blockersDepth - receiverDepth) * cascadeSize.y;
	const float penumbraRadius = blockerHeight * light.TanHalfSourceAngle;
	return ClampPCSSRadius(penumbraRadius / cascadeSize.x, 1.0 / shadowMapSize, s_PCSSMaxFilterRadiusTexels);
}

// The depth of the receiver's plane per unit of UV
vec2 GetDirLightPCSSDepthGradient(DirectionalLight light, mat4 lightVP, vec3 geomNormal)
{
	const vec2 cascadeSize = GetDirLightCascadeSize(lightVP);
	const vec3 axisX = normalize(vec3(lightVP[0][0], lightVP[1][0], lightVP[2][0]));
	const vec3 axisY = normalize(vec3(lightVP[0][1], lightVP[1][1], lightVP[2][1]));
	const float NdotL = max(dot(geomNormal, normalize(-light.Direction)), s_PCSSMinReceiverCos);

	const vec2 heightPerUV = -vec2(dot(geomNormal, axisX), dot(geomNormal, axisY)) * cascadeSize.x / NdotL;
	return heightPerUV / cascadeSize.y;
}

float DirLight_ShadowCalculation_PCSS(sampler2DShadow shadowMap, DirectionalLight light, mat4 lightVP, vec3 fragPosLightSpace, vec3 geomNormal, int cascade)
{
	if (dot(geomNormal, light.Direction) >= 0.0)
		return DirLight_ShadowCalculation_Hard(shadowMap, fragPosLightSpace);

	const float shadowMapSize = float(textureSize(shadowMap, 0).x);
	const vec2 uv = fragPosLightSpace.xy * 0.5 + 0.5;
	const float receiverDepth = fragPosLightSpace.z + s_BaseBias;
	const vec2 depthGradient = GetDirLightPCSSDepthGradient(light, lightVP, geomNormal);

	// Blocker search
	const float searchRadius = GetDirLightPCSSSearchRadius(light, lightVP, receiverDepth, shadowMapSize);
	const float blockersDepth = FindPCSSBlockers(g_DirShadowMapsDepth[nonuniformEXT(cascade)], uv, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return 1.0; // Nothing in the way

	// Penumbra & Filter
	const float filterRadius = GetDirLightPCSSFilterRadius(light, lightVP, receiverDepth, blockersDepth, shadowMapSize);
	return FilterPCSSShadow(shadowMap, uv, receiverDepth, depthGradient, filterRadius);
}

#ifdef EG_TRANSLUCENT_SHADOWS
vec3 DirLight_ColoredShadowCalculation_PCSS(sampler2D coloredMap, DirectionalLight light, mat4 lightVP, vec3 fragPosLightSpace, vec3 geomNormal, int cascade)
{
	if (dot(geomNormal, light.Direction) >= 0.0)
		return DirLight_ColoredShadowCalculation_Hard(coloredMap, fragPosLightSpace);

	const float shadowMapSize = float(textureSize(coloredMap, 0).x);
	const vec2 uv = fragPosLightSpace.xy * 0.5 + 0.5;
	const float receiverDepth = fragPosLightSpace.z + s_BaseBias;
	const vec2 depthGradient = GetDirLightPCSSDepthGradient(light, lightVP, geomNormal);

	const float searchRadius = GetDirLightPCSSSearchRadius(light, lightVP, receiverDepth, shadowMapSize);
	const float blockersDepth = FindPCSSBlockers(g_DirShadowMapsColoredDepth[nonuniformEXT(cascade)], uv, receiverDepth, depthGradient, searchRadius);
	if (blockersDepth < 0.0)
		return vec3(1.0);

	const float filterRadius = GetDirLightPCSSFilterRadius(light, lightVP, receiverDepth, blockersDepth, shadowMapSize);
	return FilterPCSSColoredShadow(coloredMap, uv, filterRadius);
}
#endif

#endif
