#ifndef EG_FRUSTUM_CULLING_UTILS
#define EG_FRUSTUM_CULLING_UTILS

#define EG_FRUSTUM_CULLING_GROUP_SIZE 64

// Matches `MeshData` in `FrustumCullingTask.h`
struct MeshData
{
	vec3 MinAABB;
	uint VertexOffset;
	vec3 MaxAABB;
	uint Padding0;
};

// Matches `CullingMaterialData` in `FrustumCullingTask.h`
struct MaterialData
{
	uint FirstIndex;
	uint IndexCount;
	uint FirstInstance;
	uint MeshIndex;
	uint FirstItem; // Instances of all materials are numbered one after another (items). Index of the first instance of this material in that numbering
};

#endif
