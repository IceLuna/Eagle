#define EG_BACKFACE_FLIP_NORMAL
#include "depth_prepass/common.h"

#ifdef EG_MASKED
#include "pipeline_layout.h"
#endif

#include "text/msdf.h"

layout(set = 1, binding = 0) uniform sampler2D g_FontAtlases[];

layout(location = 0) in mat3 i_TBN;
layout(location = 3) in vec3 i_Normal;
layout(location = 4) flat in int i_EntityID;
layout(location = 5) in vec2 i_TexCoords;
layout(location = 6) flat in uint i_AtlasIndex;
layout(location = 7) flat in uint i_MaterialIndex;
layout(location = 8) flat in uint i_ReceivesDecals;
layout(location = 11) in vec2 i_MaterialUV;

void main()
{
#ifdef EG_MASKED
	vec2 uv = i_MaterialUV;
	const ShaderMaterial material = FetchMaterial(i_MaterialIndex, uv);
	AlphaTest(material.OpacityMask, EG_OPACITY_MASK_THRESHOLD);
#endif

	AlphaTest(MSDF_COVERAGE(g_FontAtlases[nonuniformEXT(i_AtlasIndex)], i_TexCoords), EG_TEXT_COVERAGE_THRESHOLD);

	OutputNormals(i_Normal);
}
