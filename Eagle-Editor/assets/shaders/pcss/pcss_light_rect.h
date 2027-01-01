#ifndef EG_PCSS_LIGHT_RECT
#define EG_PCSS_LIGHT_RECT

#include "pcss/pcss_utils.h"

// Scale of the blocker search. It covers the blockers up to 2/3 of the way to the light
const float s_RectLightPCSSSearchScale = 2.0;

// The taps are in a disk, so they cover an ellipse with the proportions & the area of the source. 2 / sqrt(PI)
const float s_RectLightPCSSEllipseScale = 1.1283792;

// Returns the average depth of the blockers between the receiver & the source.
// The search is wider than the source as seen from the receiver, so it also finds the ones that aren't between them (for example, a wall next to the light)
float FindRectLightPCSSBlockers(samplerCube depthMap, RectLight light, vec3 lightToReceiver, float dReceiver, vec3 tangent, vec3 bitangent, float receiverDepth, vec2 depthGradient, vec3 horizon, vec2 searchScale)
{
	float depthSum = 0.0;
	int count = 0;
	float closestDepth = 2.0;
	for (int i = 0; i < s_PCSSFirstTexels; ++i)
	{
		const vec4 offsets = GetPCSSOffsets(i);
		const vec2 weights = GetPCSSTapWeights(horizon, offsets);
		for (int tap = 0; tap < 2; ++tap)
		{
			if (weights[tap] == 0.0)
				continue;

			// Denser at the center, not to miss the blockers that are close to the receiver
			vec2 offset = tap == 0 ? offsets.xy : offsets.zw;
			offset *= length(offset) * searchScale;

			// Blockers can't be farther from the light than the receiver
			const float depth = textureLod(depthMap, lightToReceiver + tangent * offset.x + bitangent * offset.y, 0).r;
			if (depth <= max(GetPCSSReceiverDepth(receiverDepth, depthGradient, offset), receiverDepth))
				continue;

			closestDepth = min(closestDepth, depth);
			const float sourceScale = dReceiver / ToLinear(depth, light.ShadowNearPlane, light.BoundingRadius) - 1.0;
			if (length(offset) <= sourceScale)
			{
				depthSum += depth;
				++count;
			}
		}
	}

	if (count > 0)
		return depthSum / float(count);
	return closestDepth <= 1.0 ? closestDepth : -1.0;
}

bool GetRectLightPCSSPenumbra(samplerCube depthMap, RectLight light, vec3 lightToReceiver, vec3 geomNormal, float receiverDepth,
	out vec3 tangent, out vec3 bitangent, out vec2 depthGradient, out vec3 horizon)
{
	vec3 axis;
	const float texelSize = GetCubeShadowMapTexelWorldSize(g_CubeShadowMaps[nonuniformEXT(light.ShadowMapIndex)], lightToReceiver, axis);
	const float dReceiver = dot(lightToReceiver, axis);
	const vec3 halfWidth = light.HalfWidth * s_RectLightPCSSEllipseScale;
	const vec3 halfHeight = light.HalfHeight * s_RectLightPCSSEllipseScale;

	// Project the source along the direction to the receiver, so that the taps stay at the receiver's depth
	tangent = halfWidth - lightToReceiver * (dot(halfWidth, axis) / dReceiver);
	bitangent = halfHeight - lightToReceiver * (dot(halfHeight, axis) / dReceiver);

	// If the source's center is below the horizon, the receiver's plane isn't in the way of the taps
	horizon = vec3(dot(geomNormal, halfWidth), dot(geomNormal, halfHeight), -dot(geomNormal, lightToReceiver));
	depthGradient = horizon.z > 0.0 ? GetCubePCSSDepthGradient(light.ShadowNearPlane, light.BoundingRadius, lightToReceiver, dReceiver, geomNormal, tangent, bitangent) : vec2(0.0);

	const vec2 minScale = s_SoftShadowRadiusTexels * texelSize / max(vec2(length(tangent), length(bitangent)), vec2(EG_FLT_SMALL));
	const vec2 searchScale = max(vec2(s_RectLightPCSSSearchScale), minScale);
	const float blockersDepth = FindRectLightPCSSBlockers(depthMap, light, lightToReceiver, dReceiver, tangent, bitangent, receiverDepth, depthGradient, horizon, searchScale);
	if (blockersDepth < 0.0)
		return false;

	const float dBlocker = ToLinear(blockersDepth, light.ShadowNearPlane, light.BoundingRadius);
	const vec2 penumbraScale = max(vec2(dReceiver / dBlocker - 1.0), minScale);
	tangent *= penumbraScale.x;
	bitangent *= penumbraScale.y;
	depthGradient *= penumbraScale;
	return true;
}

float RectLight_ShadowCalculation_PCSS(samplerCubeShadow shadowMap, RectLight light, vec3 samplePos, vec3 geomNormal)
{
	vec3 tangent, bitangent, horizon;
	vec2 depthGradient;
	const float receiverDepth = VectorToDepth(samplePos, light.BoundingRadius, light.ShadowNearPlane) + s_BaseBias;
	if (!GetRectLightPCSSPenumbra(g_CubeShadowMapsDepth[nonuniformEXT(light.ShadowMapIndex)], light, samplePos, geomNormal, receiverDepth, tangent, bitangent, depthGradient, horizon))
		return 1.0;

	return FilterPCSSShadow(shadowMap, samplePos, tangent, bitangent, receiverDepth, receiverDepth, depthGradient, horizon, 1.0);
}

#ifdef EG_TRANSLUCENT_SHADOWS
vec3 RectLight_ColoredShadowCalculation_PCSS(samplerCube coloredMap, RectLight light, vec3 lightToFrag, vec3 geomNormal)
{
	vec3 tangent, bitangent, horizon;
	vec2 depthGradient;
	const float receiverDepth = VectorToDepth(lightToFrag, light.BoundingRadius, light.ShadowNearPlane) + s_BaseBias;
	if (!GetRectLightPCSSPenumbra(g_CubeShadowMapsColoredDepth[nonuniformEXT(light.ShadowMapIndex)], light, lightToFrag, geomNormal, receiverDepth, tangent, bitangent, depthGradient, horizon))
		return vec3(1.0);

	return FilterPCSSColoredShadow(coloredMap, lightToFrag, tangent, bitangent, horizon, 1.0);
}
#endif

#endif
