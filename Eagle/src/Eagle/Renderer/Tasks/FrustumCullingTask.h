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
		uint32_t MaxDrawCalls = 0;

		// For lights
		size_t GetIndirectArgsOffset(uint32_t viewIndex) const { return size_t(viewIndex) * MaxDrawCalls * sizeof(DrawIndexedIndirectCommand); }
		size_t GetDrawCountOffset(uint32_t viewIndex) const { return size_t(viewIndex) * sizeof(uint32_t); }

		void Init();
	};

	struct MeshData
	{
		glm::vec3 MinAABB = glm::vec3(0);
		uint32_t MaterialsCount = 0;
		glm::vec3 MaxAABB = glm::vec3(0);
		uint32_t MaterialsOffset = 0;
		uint32_t VertexOffset = 0;
	};

	struct SkeletalPushData
	{
		uint32_t VertexCount = 0;
		uint32_t InstanceOffset = 0;
		uint32_t VerticesOffset = 0;
	};

	struct FrustumCulledMeshes
	{
		struct PerSideData
		{
			struct Data
			{
				FrustumCullingResult Result; // Culled against the camera frustum
				FrustumCullingResult ShadowResult; // Shadow casters culled against the views passed to `FrustumCullingTask::CullShadowCasters`

				// These hold input data that's required for the frustum culling pass.
				// They're prepared by `FrustumCulling` pass once at the start of the frame, no need to modify them.
				// Just pass them to the frustum culling and get results into the "Result"
				Ref<Buffer> MeshDatasBuffer;
				Ref<Buffer> MeshMaterialsDatasBuffer;
				Ref<Buffer> SkeletalPushDatasBuffer;
				std::vector<MeshData> MeshDatas;
				std::vector<MeshDrawData::MaterialData> MeshMaterialData;
				std::vector<SkeletalPushData> SkeletalPushDatas;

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

		// Instances of shadow casters culled for each view. Draw calls of `ShadowResult` already point at their view's region.
		// Note: for point lights, an instance is stored once per cube face it's visible in, and its object ID is replaced with the face index
		Ref<Buffer> ShadowInstanceBuffer;

		void Init(bool bSkeletalMeshes)
		{
			SingleSided.Init(bSkeletalMeshes);
			DoubleSided.Init(bSkeletalMeshes);
		}
	};

	// Performs frustum culling of static/skeletal meshes against the main camera's frustum.
	// Shadow casters can be culled against lights by calling `CullShadowCasters()`
	class FrustumCullingTask : public RendererTask
	{
	public:
		FrustumCullingTask(SceneRenderer& renderer);
		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;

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
		Ref<Buffer> m_ShadowCullingViewsBuffer;
		Ref<Buffer> m_ShadowCullingViewRegionsBuffer;
		std::vector<uint32_t> m_ShadowCullingViewFirstRegions; // Index of the first instance region of each view
		uint64_t m_PreparedFrame = UINT64_MAX;
	};
}
