#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineCompute.h"

#include "GeometryManagerTask.h"

struct ShadowCullingView;

namespace Eagle
{
	// Used for camera & lights frustum culling.
	// When used for culling lights, each light/view has its own region in the buffers.
	// For example, draw calls of view `v` start at `v * MaxDrawCalls`, and its draw count is the `v`-th uint32_t.
	struct FrustumCullingResult
	{
		Ref<Buffer> IndirectArgsBuffer;
		Ref<Buffer> DrawCountBuffer;
		Ref<Buffer> InstanceCountsBuffer;
		uint32_t MaxDrawCalls = 0;

		// For lights
		size_t GetIndirectArgsOffset(uint32_t viewIndex) const { return size_t(viewIndex) * MaxDrawCalls * sizeof(DrawIndexedIndirectCommand); }
		size_t GetDrawCountOffset(uint32_t viewIndex) const { return size_t(viewIndex) * sizeof(uint32_t); }

		void Init();
	};

	// Matches `MeshData` in `frustum_culling/utils.h`
	struct MeshData
	{
		glm::vec3 MinAABB = glm::vec3(0);
		uint32_t VertexOffset = 0;
		glm::vec3 MaxAABB = glm::vec3(0);
		uint32_t LODsCount = 1;
	};

	// Matches `MaterialData` in `frustum_culling/utils.h`
	// Each LOD of a material has its own entry. The entries of the LODs of a material are next to each other, starting with LOD0
	struct CullingMaterialData
	{
		uint32_t FirstIndex = 0;
		uint32_t IndexCount = 0;
		uint32_t FirstInstance = 0;
		uint32_t MeshIndex = 0; // Index of its mesh in `MeshDatas`
		uint32_t FirstItem = 0;
		uint32_t FirstCulledInstance = 0; // Where the visible instances that use this LOD are written to
		float LODError = 0.f;
	};

	struct SkeletalPushData
	{
		uint32_t VertexCount = 0;
		uint32_t InstanceOffset = 0;
		uint32_t VerticesOffset = 0;
	};

	// With occlusion culling, the meshes are culled for the camera in two passes.
	// The first pass culls the meshes that were visible in the last frame.
	// The HZB is built from them, and the second pass culls the rest against it
	enum class CullingPass : uint32_t
	{
		First  = 1 << 0,
		Second = 1 << 1,

		All = First | Second
	};
	DECLARE_FLAGS(CullingPass);

	struct FrustumCulledMeshes
	{
		struct PerSideData
		{
			struct Data
			{
				FrustumCullingResult Result; // Culled against the camera frustum. With occlusion culling, it's the first pass
				FrustumCullingResult SecondPassResult; // Occlusion culling only. Draw calls for the second pass
				FrustumCullingResult ShadowResult; // Shadow casters culled against the views passed to `FrustumCullingTask::CullShadowCasters`
				Ref<Buffer> VisibilityBuffer; // Occlusion culling only. Whether each item was visible in the last frame

				// These hold input data that's required for the frustum culling pass.
				// They're prepared by `FrustumCulling` pass once at the start of the frame, no need to modify them.
				// Just pass them to the frustum culling and get results into the "Result"
				Ref<Buffer> MeshDatasBuffer;
				Ref<Buffer> MeshMaterialsDatasBuffer;
				Ref<Buffer> SkeletalPushDatasBuffer;
				std::vector<MeshData> MeshDatas;
				Ref<Buffer> ItemMaterialsBuffer;
				std::vector<CullingMaterialData> MeshMaterialData;
				std::vector<SkeletalPushData> SkeletalPushDatas;
				std::vector<uint32_t> ItemMaterials; // Index of the material of each item

				void Init(bool bSkeletalMeshes);
				uint32_t GetNumMeshes() const { return (uint32_t)MeshDatas.size(); }
			};
			std::array<Data, s_MaxBlendModes> BlendModes;

			void Init(bool bSkeletalMeshes)
			{
				for (auto& type : BlendModes)
					type.Init(bSkeletalMeshes);
			}
		} SingleSided, DoubleSided;

		Ref<Buffer> InstanceBuffer;

		// Each LOD of a material has its own region of instances
		uint32_t NumCulledInstances = 0;

		// Instances of shadow casters culled for each view. Draw calls of `ShadowResult` already point at their view's region.
		// Note: for point lights, an instance is stored once per cube face it's visible in, and its object ID is replaced with the face index
		Ref<Buffer> ShadowInstanceBuffer;

		bool bSecondPassCulled = false;

		void Init(bool bSkeletalMeshes)
		{
			SingleSided.Init(bSkeletalMeshes);
			DoubleSided.Init(bSkeletalMeshes);
		}

		template<typename Func>
		void ForEachResult(const PerSideData::Data& data, CullingPass pass, Func&& func) const
		{
			if (HasFlags(pass, CullingPass::First))
				func(data.Result);
			if (HasFlags(pass, CullingPass::Second) && bSecondPassCulled)
				func(data.SecondPassResult);
		}
	};

	// Performs frustum & occlusion culling of static/skeletal meshes against the main camera's frustum.
	// Shadow casters can be culled against lights by calling `CullShadowCasters()`
	class FrustumCullingTask : public RendererTask
	{
	public:
		FrustumCullingTask(SceneRenderer& renderer);

		// Note: with occlusion culling, it's the first pass
		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;

		// Occlusion culling only. Culls the meshes that weren't visible in the last frame against the HZB (built from the meshes of the first pass)
		void CullSecondPass(const Ref<CommandBuffer>& cmd);

		// Culls shadow casting static/skeletal meshes against each of `views`. Results are stored in `ShadowResult` & `ShadowInstanceBuffer` of the culled meshes,
		// where the index of a view in `views` is its index in the results.
		// It reuses the data prepared by `RecordCommandBuffer()`, so it must be called after it within the same frame.
		// @bTranslucentCasters. If false, translucent meshes aren't culled. Used when translucent shadows are disabled
		void CullShadowCasters(const Ref<CommandBuffer>& cmd, std::span<const ShadowCullingView> views, bool bTranslucentCasters);

		// `Result` is culled for the main camera. `ShadowResult` is culled for the views passed to `CullShadowCasters()`
		const FrustumCulledMeshes& GetCulledStaticMeshes() const { return m_CulledStaticMeshes; }
		const FrustumCulledMeshes& GetCulledSkeletalMeshes() const { return m_CulledSkeletalMeshes; }

	private:
		FrustumCulledMeshes m_CulledStaticMeshes;
		FrustumCulledMeshes m_CulledSkeletalMeshes;

		Ref<PipelineCompute> m_StaticFrustumCulling;
		Ref<PipelineCompute> m_SkeletalFrustumCulling;
		Ref<PipelineCompute> m_StaticShadowCulling;
		Ref<PipelineCompute> m_SkeletalShadowCulling;

		Ref<PipelineCompute> m_StaticBuildDrawCalls;
		Ref<PipelineCompute> m_SkeletalBuildDrawCalls;
		Ref<PipelineCompute> m_StaticShadowBuildDrawCalls;
		Ref<PipelineCompute> m_SkeletalShadowBuildDrawCalls;

		// [0] - the first pass, [1] - the second pass
		std::array<Ref<PipelineCompute>, 2> m_StaticOcclusionCulling;
		std::array<Ref<PipelineCompute>, 2> m_SkeletalOcclusionCulling;

		Ref<Buffer> m_ShadowCullingViewsBuffer;
		Ref<Buffer> m_ShadowCullingViewRegionsBuffer;
		std::vector<uint32_t> m_ShadowCullingViewFirstRegions; // Index of the first instance region of each view
		uint64_t m_PreparedFrame = UINT64_MAX;
		bool m_bOcclusionCulling = false;
	};
}
