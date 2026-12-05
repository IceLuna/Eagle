#ifndef EG_MATERIALS_REQUIRED
#define EG_POSITION_ONLY
#endif
#include "mesh_vertex_input_layout.h"

#ifdef EG_MATERIALS_REQUIRED
const uint s_Set = 1;
#else
const uint s_Set = 0;
#endif

layout(set = s_Set, binding = 0) readonly buffer MeshTransformsBuffer
{
    mat4 g_Transforms[];
};

// For point lights & layered rendering
#ifdef EG_POINT_LIGHT_PASS
#extension GL_ARB_shader_viewport_layer_array : require
layout(set = s_Set, binding = 1) readonly buffer ViewProjectionsBuffer
{
    mat4 g_ViewProjections[];
};

layout(push_constant) uniform PushData
{
    uint g_LightIndex;
};
#endif

#ifndef EG_POINT_LIGHT_PASS
layout(push_constant) uniform PushData
{
    mat4 g_ViewProj;
};
#endif

#ifdef EG_MATERIALS_REQUIRED
layout(location = 0) out vec2 o_TexCoords;
layout(location = 1) flat out uint o_MaterialIndex;
#endif

void main()
{
    const uint transformIndex = GetTransformIndex();
    const vec4 worldPos = g_Transforms[transformIndex] * vec4(a_Position, 1.0);
#ifdef EG_POINT_LIGHT_PASS
    // Point light shadow casters are culled per cube face. The culling stores the face in the object ID
    const uint face = GetObjectID();
    gl_Layer = int(face);
    gl_Position = g_ViewProjections[g_LightIndex * EG_POINT_LIGHT_FACES + face] * worldPos;
#elif defined(EG_SPOT_LIGHT_PASS)
    gl_Position = g_ViewProj * worldPos;
#else
    gl_Position = g_ViewProj * worldPos;
#endif

#ifdef EG_MATERIALS_REQUIRED
    o_TexCoords = a_TexCoords;
    o_MaterialIndex = GetMaterialIndex();
#endif
}
