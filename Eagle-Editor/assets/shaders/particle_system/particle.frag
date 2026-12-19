#extension GL_EXT_nonuniform_qualifier : enable
#include "particle_system/common.h"

#define EG_NO_MATERIALS
#include "pipeline_layout.h"
#include "particle_system/particle_texture.h"

// Inputs
layout(location = 0) in vec4 i_Color;
layout(location = 1) in vec4 i_UVs;
layout(location = 2) flat in uint i_TextureIndex;
layout(location = 3) flat in uint i_Flags;
layout(location = 4) in float i_AnimationLerp;

#ifdef EG_BLEND
layout(location = 5) in float i_ViewDistance;
layout(location = 6) flat in vec3 i_FadeParams; // x - depth fade distance (0 - off), y/z - camera fade from/to distance (y >= z - off)
layout(location = 7) flat in vec2 i_DepthParams;

layout(binding = 3) uniform sampler2D g_Depth;

// Perspective projections give `clip.z = A * z + B` and `clip.w = -z`,
// so `depth = -A - B / z`, and the distance `-z = B / (depth + A)`
float DepthToViewDistance(float depth)
{
	return i_DepthParams.y / (depth + i_DepthParams.x);
}
#endif

#ifdef EG_MOTION
layout(location = 8) in vec3 i_CurPos;
layout(location = 9) in vec3 i_PrevPos;
#endif

#ifdef EG_FOG
#include "postprocessing/utils.h"

layout(location = 10) in vec3 i_ViewPos;

layout(binding = 6) uniform FogData
{
    vec3  g_FogColor;
    float g_FogMin;
    float g_FogMax;
    float g_FogDensity;
    uint  g_FogEquation;
};
#endif

// Outputs
layout(location = 0) out vec4 o_Color;
#ifdef EG_MOTION
layout(location = 1) out vec2 outMotion;
#endif

void main()
{
	vec4 color = i_Color;
	if (i_TextureIndex != EG_INVALID_INDEX)
	{
		const vec4 texColor = Particle_ReadTexture(i_TextureIndex, i_Flags, i_UVs, i_AnimationLerp);

#ifndef EG_BLEND
		// Alpha-mask the texture so that sprites aren't rendered as solid quads.
		// Note: only the texture's alpha is tested, so the emitter's color alpha has no effect on it
		if (texColor.a < EG_OPACITY_MASK_THRESHOLD)
			discard;
#endif
		color *= texColor;
	}
#ifdef EG_BLEND
	// Depth fade. Fade out as the particle gets close to the geometry behind it
	if (i_FadeParams.x > 0.f)
	{
		const float sceneDistance = DepthToViewDistance(texelFetch(g_Depth, ivec2(gl_FragCoord.xy), 0).r);
		color.a *= clamp((sceneDistance - i_ViewDistance) / i_FadeParams.x, 0.f, 1.f);
	}

	// Camera fade. Fully faded at `y` from the camera, fully visible from `z`
	if (i_FadeParams.y < i_FadeParams.z)
		color.a *= clamp((i_ViewDistance - i_FadeParams.y) / (i_FadeParams.z - i_FadeParams.y), 0.f, 1.f);

#ifdef EG_FOG
	// The fog pass runs before particles, so they're fogged here.
	// Additive particles only add light, so the fog fades them out instead of tinting them
	const float fogAlpha = GetFogFactor(g_FogEquation, length(i_ViewPos), g_FogDensity, g_FogMin, g_FogMax);
	color.rgb = HasFlag(i_Flags, Particle_Additive_Mask) ? color.rgb * (1.f - fogAlpha) : mix(color.rgb, g_FogColor, fogAlpha);
#endif

	color.rgb *= color.a;
	if (HasFlag(i_Flags, Particle_Additive_Mask))
		color.a = 0.f; // To not dim Dst Color
#endif
	o_Color = color;
#ifdef EG_MOTION
	outMotion = ((i_CurPos.xy / i_CurPos.z) - (i_PrevPos.xy / i_PrevPos.z)) * 0.5f; // The + 0.5 part is unnecessary, since it cancels out in a-b anyway
#endif
}
