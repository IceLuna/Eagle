#ifndef EG_PARTICLE_TEXTURE
#define EG_PARTICLE_TEXTURE

// These two need to be included before this one.
//#include "particle_system/common.h"
//#include "pipeline_layout.h" // (with textures)

vec4 Particle_ReadTexture(uint textureIndex, uint flags, vec4 uvs, float animationLerp)
{
	if (HasFlag(flags, Particle_BlendAnimation_Mask))
	{
		const vec4 color0 = ReadTexture_sRGB(textureIndex, uvs.xy);
		const vec4 color1 = ReadTexture_sRGB(textureIndex, uvs.zw);
		return mix(color0, color1, animationLerp);
	}

	return ReadTexture_sRGB(textureIndex, uvs.xy);
}

#endif
