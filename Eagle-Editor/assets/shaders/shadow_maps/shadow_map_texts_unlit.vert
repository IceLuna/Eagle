#include "defines.h"
#include "text/text_unlit_vertex_input_layout.h"

layout(binding = 0) readonly buffer SpriteTransformsBuffer
{
    mat4 g_Transforms[];
};

// For point lights & layered rendering
#ifdef EG_POINT_LIGHT_PASS
#extension GL_ARB_shader_viewport_layer_array : require
layout(binding = 1) readonly buffer ViewProjectionsBuffer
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

layout(location = 0) out vec2 o_TexCoords;
layout(location = 1) flat out uint o_AtlasIndex;
#ifdef EG_TRANSLUCENT
layout(location = 2) flat out vec3  o_Albedo;
layout(location = 3) flat out float o_Opacity;
#endif

void main()
{
    const uint vertexID = gl_VertexIndex % 4u;
    const mat4 model = g_Transforms[a_TransformIndex];
    const vec4 worldPos = model * vec4(a_Position, 0.f, 1.f);

    o_TexCoords  = a_TexCoords;
    o_AtlasIndex = a_AtlasIndex;

#ifdef EG_POINT_LIGHT_PASS
    // Drawn with an instance per cube face
    const uint face = uint(gl_InstanceIndex);
    gl_Layer = int(face);
    gl_Position = g_ViewProjections[g_LightIndex * EG_POINT_LIGHT_FACES + face] * worldPos;
#elif defined(EG_SPOT_LIGHT_PASS)
    gl_Position = g_ViewProj * worldPos;
#else
    gl_Position = g_ViewProj * worldPos;
#endif

#ifdef EG_TRANSLUCENT
    o_Albedo = a_Color;
    o_Opacity = a_Opacity;
#endif
}
