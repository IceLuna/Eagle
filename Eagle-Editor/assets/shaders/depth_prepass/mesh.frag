#include "depth_prepass/common.h"

#ifdef EG_MASKED
#include "pipeline_layout.h"
#endif

layout(location = 0) in mat3 i_TBN;
layout(location = 3) in vec3 i_Normal;
layout(location = 4) in vec2 i_TexCoords;
layout(location = 5) flat in uint i_MaterialIndex;
layout(location = 6) flat in int  i_EntityID;
layout(location = 7) flat in uint i_ReceivesDecals;

void main()
{
#ifdef EG_MASKED
	vec2 uv = i_TexCoords;
	const ShaderMaterial material = FetchMaterial(i_MaterialIndex, uv);
	AlphaTest(material.OpacityMask, EG_OPACITY_MASK_THRESHOLD);
#endif

	OutputNormals(i_Normal);
}
