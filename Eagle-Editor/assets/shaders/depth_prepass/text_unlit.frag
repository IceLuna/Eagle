#define EG_INHERIT_GBUFFER_NORMALS // They don't write the GBuffer normals
#include "depth_prepass/common.h"

#include "text/msdf.h"

layout(set = 1, binding = 0) uniform sampler2D g_FontAtlases[];

layout(location = 0) in vec3 i_Color;
layout(location = 1) in vec2 i_TexCoords;
layout(location = 2) flat in int i_EntityID;
layout(location = 3) flat in uint i_AtlasIndex;
layout(location = 6) in float i_Opacity;

void main()
{
	AlphaTest(MSDF_COVERAGE(g_FontAtlases[nonuniformEXT(i_AtlasIndex)], i_TexCoords), EG_TEXT_COVERAGE_THRESHOLD);

	OutputNormals();
}
