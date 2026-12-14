#ifndef EG_FRUSTUM_CULLING_UTILS
#define EG_FRUSTUM_CULLING_UTILS

#define EG_FRUSTUM_CULLING_GROUP_SIZE 64

// Matches `MeshData` in `FrustumCullingTask.h`
struct MeshData
{
	vec3 MinAABB;
	uint VertexOffset;
	vec3 MaxAABB;
	uint LODsCount;
};

// Matches `CullingMaterialData` in `FrustumCullingTask.h`
struct MaterialData
{
	uint FirstIndex;
	uint IndexCount;
	uint FirstInstance;
	uint MeshIndex;
	uint FirstItem; // Instances of all materials are numbered one after another (items). Index of the first instance of this material in that numbering
	uint FirstCulledInstance; // Where the visible instances that use this LOD are written to
	float LODError; // The deviation of this LOD from LOD0 in the units of the mesh
};

#endif
