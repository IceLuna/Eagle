#include "defines.h"

layout(location = 0) in vec3 i_Pos;
#ifdef EG_MOTION
layout(location = 1) in vec3 i_CurPos;
layout(location = 2) in vec3 i_PrevPos;
#endif

layout(location = 0) out vec4 outColor;
#ifdef EG_MOTION
layout(location = 1) out vec2 outMotion;
#endif

layout(set = 0, binding = 0) uniform samplerCube u_CubeMap;

layout(push_constant) uniform PushData
{
    layout(offset = 64) float g_Intensity;
};

void main()
{
    const vec3 color = texture(u_CubeMap, i_Pos).rgb * g_Intensity;
    outColor = vec4(color, 1.0);

#ifdef EG_MOTION
    outMotion = ((i_CurPos.xy / i_CurPos.z) - (i_PrevPos.xy / i_PrevPos.z)) * 0.5f; // The + 0.5 part is unnecessary, since it cancels out in a-b anyway
#endif
}
