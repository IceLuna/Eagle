#include "skeletal_mesh_vertex_input_layout.h"
#include "outline/outline_common.h"

layout(scalar, set = EG_OUTLINE_GEOMETRY_SET, binding = 0)
readonly buffer SkinnedPositions
{
    vec3 g_SkinnedPositions[];
};

#ifdef EG_MATERIALS_REQUIRED
layout(scalar, set = EG_OUTLINE_GEOMETRY_SET, binding = 1)
readonly buffer PerInstanceDataBuffer
{
    InstanceData g_InstanceData[];
};

layout(scalar, set = EG_OUTLINE_GEOMETRY_SET, binding = 2)
readonly buffer SkinnedVertexAttributes
{
    VertexAttributes g_SkinnedAttributes[];
};
#endif

layout(location = 0) flat out uint o_StyleID;
#ifdef EG_MATERIALS_REQUIRED
layout(location = 1) out vec2 o_TexCoords;
layout(location = 2) flat out uint o_MaterialIndex;
#endif

void main()
{
    const uint vertexIndex = g_PushData.VertexOffset + gl_VertexIndex;
    gl_Position = g_PushData.ViewProj * vec4(g_SkinnedPositions[vertexIndex], 1.0);

    o_StyleID = g_PushData.StyleID;
#ifdef EG_MATERIALS_REQUIRED
    o_TexCoords = g_SkinnedAttributes[vertexIndex].TexCoords;
    o_MaterialIndex = GetMaterialIndex(g_InstanceData[gl_InstanceIndex]);
#endif
}
