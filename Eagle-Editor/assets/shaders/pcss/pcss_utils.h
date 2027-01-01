#ifndef EG_PCSS_UTILS
#define EG_PCSS_UTILS

#include "utils.h"
#include "shadow_maps/shadows_utils.h"

// Percentage-Closer Soft Shadows:
// 1. Blocker search. The average depth of the casters around the receiver, that are closer to the light than it
// 2. The radius of the penumbra
// 3. PCF over that radius

// Max radii in shadow-map texels
const float s_PCSSMaxSearchRadiusTexels = 32.0;
const float s_PCSSMaxFilterRadiusTexels = 24.0;

// The receiver's plane gets steeper as it gets parallel to the light. Its slope is limited to the one at this cosine
const float s_PCSSMinReceiverCos = 0.01;

// The colors of the colored filter's first taps agree within this
const float s_PCSSColorTolerance = 1.0 / 255.0;

const int s_PCSSTexelsPerRing = EG_SM_DISTRIBUTION_FILTER_SIZE / 2;
const int s_PCSSFirstTexels = EG_SM_DISTRIBUTION_FILTER_SIZE;
const int s_PCSSTexels = EG_SM_DISTRIBUTION_FILTER_SIZE * s_PCSSTexelsPerRing;

vec4 GetPCSSOffsets(int i)
{
	int ring = i;
	int texel = i % s_PCSSTexelsPerRing;
	if (i >= s_PCSSFirstTexels)
	{
		// The other texels of every ring
		const int j = i - s_PCSSFirstTexels;
		ring = j / (s_PCSSTexelsPerRing - 1);
		texel = j % (s_PCSSTexelsPerRing - 1);
		if (texel >= ring % s_PCSSTexelsPerRing)
			++texel;
	}

	const ivec2 pixel = ivec2(mod(EG_PIXEL_COORDS, vec2(EG_SM_DISTRIBUTION_TEXTURE_SIZE)));
	return texelFetch(g_SmDistribution, ivec3(ring * s_PCSSTexelsPerRing + texel, pixel), 0);
}

float ClampPCSSRadius(float radius, float texelSize, float maxTexels)
{
	return clamp(radius, s_SoftShadowRadiusTexels * texelSize, maxTexels * texelSize);
}

// The taps are compared to the depth of the receiver's plane under them (`depthGradient` per unit of offset), so that a sloped receiver doesn't shadow itself.
// Clamped, so that where nothing was rendered (depth 0) isn't a blocker
float GetPCSSReceiverDepth(float receiverDepth, vec2 depthGradient, vec2 offset)
{
	return clamp(receiverDepth + dot(depthGradient, offset), 0.0, 1.0);
}

// The depth of the receiver's plane per unit of offset along `tangent` & `bitangent`
vec2 GetCubePCSSDepthGradient(float nearPlane, float farPlane, vec3 lightToReceiver, float dReceiver, vec3 geomNormal, vec3 tangent, vec3 bitangent)
{
	const float K = nearPlane * farPlane / (farPlane - nearPlane);
	const float NdotReceiver = min(dot(geomNormal, lightToReceiver), -s_PCSSMinReceiverCos * length(lightToReceiver));
	return K * vec2(dot(geomNormal, tangent), dot(geomNormal, bitangent)) / (dReceiver * NdotReceiver);
}

const vec3 s_PCSSNoHorizon = vec3(0.0, 0.0, 1.0);

// 0 for the taps whose point of the light's source is below the horizon of the receiver. Otherwise, 1.
// @horizon. Height of the source above the receiver's plane. xy - per unit of offset, z - of the source's center
vec2 GetPCSSTapWeights(vec3 horizon, vec4 offsets)
{
	return vec2(dot(horizon, vec3(offsets.xy, 1.0)) > 0.0 ? 1.0 : 0.0,
				dot(horizon, vec3(offsets.zw, 1.0)) > 0.0 ? 1.0 : 0.0);
}

void AddPCSSBlocker(float depth, float receiverDepth, inout float depthSum, inout int count)
{
	if (depth > receiverDepth)
	{
		depthSum += depth;
		++count;
	}
}

// Returns the average depth of the blockers, or -1 if there are none
float FindPCSSBlockers(sampler2D depthMap, vec2 uv, float receiverDepth, vec2 depthGradient, float radius)
{
	float depthSum = 0.0;
	int count = 0;
	for (int i = 0; i < s_PCSSFirstTexels; ++i)
	{
		const vec4 offsets = GetPCSSOffsets(i) * radius;
		AddPCSSBlocker(textureLod(depthMap, uv + offsets.xy, 0).r, GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.xy), depthSum, count);
		AddPCSSBlocker(textureLod(depthMap, uv + offsets.zw, 0).r, GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.zw), depthSum, count);
	}

	return count > 0 ? depthSum / float(count) : -1.0;
}

float FindPCSSBlockers(samplerCube depthMap, vec3 lightToReceiver, vec3 tangent, vec3 bitangent, float receiverDepth, vec2 depthGradient, float radius)
{
	float depthSum = 0.0;
	int count = 0;
	for (int i = 0; i < s_PCSSFirstTexels; ++i)
	{
		const vec4 offsets = GetPCSSOffsets(i) * radius;
		AddPCSSBlocker(textureLod(depthMap, lightToReceiver + tangent * offsets.x + bitangent * offsets.y, 0).r, GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.xy), depthSum, count);
		AddPCSSBlocker(textureLod(depthMap, lightToReceiver + tangent * offsets.z + bitangent * offsets.w, 0).r, GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.zw), depthSum, count);
	}
	return count > 0 ? depthSum / float(count) : -1.0;
}

float FilterPCSSShadow(sampler2DShadow shadowMap, vec2 uv, float receiverDepth, vec2 depthGradient, float radius)
{
	float visibilitySum = 0.0;
	int taps = 0;
	for (int pass = 0; pass < 2; ++pass)
	{
		const int end = pass == 0 ? s_PCSSFirstTexels : s_PCSSTexels;
		for (int i = pass * s_PCSSFirstTexels; i < end; ++i)
		{
			const vec4 offsets = GetPCSSOffsets(i) * radius;
			visibilitySum += texture(shadowMap, vec3(uv + offsets.xy, GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.xy)))
						   + texture(shadowMap, vec3(uv + offsets.zw, GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.zw)));
			taps += 2;
		}

		if (visibilitySum == 0.0 || visibilitySum == float(taps))
			break;
	}
	return visibilitySum / float(taps);
}

// @minDepth. The taps aren't compared to a depth farther than it
float FilterPCSSShadow(samplerCubeShadow shadowMap, vec3 lightToReceiver, vec3 tangent, vec3 bitangent, float receiverDepth, float minDepth, vec2 depthGradient, vec3 horizon, float radius)
{
	float visibilitySum = 0.0;
	float taps = 0.0;
	for (int pass = 0; pass < 2; ++pass)
	{
		const int end = pass == 0 ? s_PCSSFirstTexels : s_PCSSTexels;
		for (int i = pass * s_PCSSFirstTexels; i < end; ++i)
		{
			const vec4 offsets = GetPCSSOffsets(i) * radius;
			const vec2 weights = GetPCSSTapWeights(horizon, offsets);
			visibilitySum += weights.x * texture(shadowMap, vec4(lightToReceiver + tangent * offsets.x + bitangent * offsets.y, max(GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.xy), minDepth)))
						   + weights.y * texture(shadowMap, vec4(lightToReceiver + tangent * offsets.z + bitangent * offsets.w, max(GetPCSSReceiverDepth(receiverDepth, depthGradient, offsets.zw), minDepth)));
			taps += weights.x + weights.y;
		}

		if (visibilitySum == 0.0 || visibilitySum == taps)
			break;
	}
	return visibilitySum / taps;
}

#ifdef EG_TRANSLUCENT_SHADOWS
vec3 FilterPCSSColoredShadow(sampler2D coloredMap, vec2 uv, float radius)
{
	vec3 colorSum = vec3(0.0);
	vec3 minColor = vec3(1.0);
	vec3 maxColor = vec3(0.0);
	int taps = 0;
	for (int pass = 0; pass < 2; ++pass)
	{
		const int end = pass == 0 ? s_PCSSFirstTexels : s_PCSSTexels;
		for (int i = pass * s_PCSSFirstTexels; i < end; ++i)
		{
			const vec4 offsets = GetPCSSOffsets(i) * radius;
			const vec3 color0 = texture(coloredMap, uv + offsets.xy).rgb;
			const vec3 color1 = texture(coloredMap, uv + offsets.zw).rgb;
			colorSum += color0 + color1;
			minColor = min(minColor, min(color0, color1));
			maxColor = max(maxColor, max(color0, color1));
			taps += 2;
		}

		if (all(lessThanEqual(maxColor - minColor, vec3(s_PCSSColorTolerance))))
			break;
	}
	return colorSum / float(taps);
}

vec3 FilterPCSSColoredShadow(samplerCube coloredMap, vec3 lightToReceiver, vec3 tangent, vec3 bitangent, vec3 horizon, float radius)
{
	vec3 colorSum = vec3(0.0);
	vec3 minColor = vec3(1.0);
	vec3 maxColor = vec3(0.0);
	float taps = 0.0;
	for (int pass = 0; pass < 2; ++pass)
	{
		const int end = pass == 0 ? s_PCSSFirstTexels : s_PCSSTexels;
		for (int i = pass * s_PCSSFirstTexels; i < end; ++i)
		{
			const vec4 offsets = GetPCSSOffsets(i) * radius;
			const vec2 weights = GetPCSSTapWeights(horizon, offsets);
			const vec3 color0 = texture(coloredMap, lightToReceiver + tangent * offsets.x + bitangent * offsets.y).rgb;
			const vec3 color1 = texture(coloredMap, lightToReceiver + tangent * offsets.z + bitangent * offsets.w).rgb;
			colorSum += weights.x * color0 + weights.y * color1;
			minColor = min(minColor, min(color0, color1));
			maxColor = max(maxColor, max(color0, color1));
			taps += weights.x + weights.y;
		}

		if (all(lessThanEqual(maxColor - minColor, vec3(s_PCSSColorTolerance))))
			break;
	}
	return colorSum / taps;
}
#endif

#endif
