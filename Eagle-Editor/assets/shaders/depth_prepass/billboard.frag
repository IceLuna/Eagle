#define EG_INHERIT_GBUFFER_NORMALS // They don't write the GBuffer normals
#include "depth_prepass/common.h"

#define EG_NO_MATERIALS
#include "pipeline_layout.h"

layout(location = 0) in vec2 i_TexCoords;
layout(location = 1) flat in uint i_TextureIndex;
layout(location = 2) flat in int  i_EntityID;

void main()
{
	AlphaTest(ReadTexture(i_TextureIndex, i_TexCoords).a, EG_BILLBOARD_OPACITY_THRESHOLD);

	OutputNormals();
}
