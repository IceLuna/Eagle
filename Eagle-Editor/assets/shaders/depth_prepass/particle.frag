#define EG_INHERIT_GBUFFER_NORMALS // They don't write the GBuffer normals
#include "depth_prepass/common.h"

#define EG_NO_MATERIALS
#include "pipeline_layout.h"
#include "particle_system/common.h"
#include "particle_system/particle_texture.h"

layout(location = 0) in vec4 i_Color;
layout(location = 1) in vec4 i_UVs;
layout(location = 2) flat in uint i_TextureIndex;
layout(location = 3) flat in uint i_Flags;
layout(location = 4) in float i_AnimationLerp;

void main()
{
	if (i_TextureIndex != EG_INVALID_INDEX)
		AlphaTest(Particle_ReadTexture(i_TextureIndex, i_Flags, i_UVs, i_AnimationLerp).a, EG_OPACITY_MASK_THRESHOLD);

	OutputNormals();
}
