#include "defines.h"
#include "skeletal_mesh_vertex_input_layout.h"

layout(scalar, binding = 0)
readonly buffer SkinnedPositions
{
    vec3 g_SkinnedPositions[];
};

layout(scalar, binding = 1)
readonly buffer PerInstanceDataBuffer
{
    InstanceData g_InstanceData[];
};

layout(binding = 2)
uniform CameraMatrices
{
    mat4 g_View;
    mat4 g_InvViewProj;
    mat4 g_ViewProjection;
    mat4 g_PrevViewProjection;
};

layout(location = 0) flat out int o_ObjectID;

void main()
{
    const InstanceData instanceData = g_InstanceData[gl_InstanceIndex];
    const uint vertexIndex = GetVertexOffset(instanceData) + gl_VertexIndex;
    gl_Position = g_ViewProjection * vec4(g_SkinnedPositions[vertexIndex], 1.0);
 
    o_ObjectID = int(GetObjectID(instanceData));
}
