#include "defines.h"

#define VERTEX_COUNT 36

vec3 positions[VERTEX_COUNT] = vec3[](
    // back face
    vec3(-1.0f, -1.0f, -1.0f), // bottom-left
    vec3( 1.0f, -1.0f, -1.0f), // bottom-right         
    vec3( 1.0f,  1.0f, -1.0f), // top-right
    vec3( 1.0f,  1.0f, -1.0f), // top-right
    vec3(-1.0f,  1.0f, -1.0f), // top-left
    vec3(-1.0f, -1.0f, -1.0f), // bottom-left
    // front face
    vec3(-1.0f, -1.0f,  1.0f), // bottom-left
    vec3( 1.0f,  1.0f,  1.0f), // top-right
    vec3( 1.0f, -1.0f,  1.0f), // bottom-right
    vec3( 1.0f,  1.0f,  1.0f), // top-right
    vec3(-1.0f, -1.0f,  1.0f), // bottom-left
    vec3(-1.0f,  1.0f,  1.0f), // top-left
    // left face
    vec3(-1.0f,  1.0f,  1.0f), // top-right
    vec3(-1.0f, -1.0f, -1.0f), // bottom-left
    vec3(-1.0f,  1.0f, -1.0f), // top-left
    vec3(-1.0f, -1.0f, -1.0f), // bottom-left
    vec3(-1.0f,  1.0f,  1.0f), // top-right
    vec3(-1.0f, -1.0f,  1.0f), // bottom-right
    // right face
    vec3(1.0f,  1.0f,  1.0f), // top-left
    vec3(1.0f,  1.0f, -1.0f), // top-right         
    vec3(1.0f, -1.0f, -1.0f), // bottom-right
    vec3(1.0f, -1.0f, -1.0f), // bottom-right
    vec3(1.0f, -1.0f,  1.0f), // bottom-left     
    vec3(1.0f,  1.0f,  1.0f), // top-left
    // bottom face
    vec3(-1.0f, -1.0f, -1.0f), // top-right
    vec3( 1.0f, -1.0f,  1.0f), // bottom-left
    vec3( 1.0f, -1.0f, -1.0f), // top-left
    vec3( 1.0f, -1.0f,  1.0f), // bottom-left
    vec3(-1.0f, -1.0f, -1.0f), // top-right
    vec3(-1.0f, -1.0f,  1.0f), // bottom-right
    // top face
    vec3(-1.0f,  1.0f, -1.0f), // top-left
    vec3( 1.0f,  1.0f, -1.0f), // top-right     
    vec3( 1.0f,  1.0f , 1.0f), // bottom-right
    vec3( 1.0f,  1.0f,  1.0f), // bottom-right
    vec3(-1.0f,  1.0f,  1.0f), // bottom-left      
    vec3(-1.0f,  1.0f, -1.0f)  // top-left
);

layout(location = 0) out vec3 o_Pos;
#ifdef EG_MOTION
layout(location = 1) out vec3 o_CurPos;
layout(location = 2) out vec3 o_PrevPos;

layout(set = 0, binding = 1) uniform CameraData
{
    mat4 View;
    mat4 InvViewProj;
    mat4 ViewProj;
    mat4 PrevViewProj;
    mat4 Proj;
    mat4 InvProj;
    mat4 PrevProj;
    mat4 PrevView;
    mat4 ViewProjUnjittered;
    mat4 PrevViewProjUnjittered;
} g_Camera;
#endif

layout(push_constant) uniform PushConstants
{
    mat4 g_ViewProj;
};

void main()
{
    const vec4 pos = vec4(positions[gl_VertexIndex], 1.0);
    const vec4 clipPos = g_ViewProj * pos;

    gl_Position = clipPos.xyww;
#ifdef EG_REVERSED_DEPTH
    gl_Position.z = EG_DEPTH_FAR;
#endif

    o_Pos = pos.xyz;

#ifdef EG_MOTION
    const vec4 curPos = g_Camera.ViewProjUnjittered * vec4(pos.xyz, 0.0);
    o_CurPos = curPos.xyw;

    const vec4 prevPos = g_Camera.PrevViewProjUnjittered * vec4(pos.xyz, 0.0);
    o_PrevPos = prevPos.xyw;
#endif
}
