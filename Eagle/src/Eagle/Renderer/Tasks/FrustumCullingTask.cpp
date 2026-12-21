#include "egpch.h"
#include "FrustumCullingTask.h"

#include "Eagle/Renderer/RenderManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

#include "../../Eagle-Editor/assets/shaders/common_structures.h"

// `ShadowCullingView` is defined in `common_structures.h`, so it must be in the global space
ShadowCullingView ShadowCullingView::FromViewProjection(const glm::mat4& viewProj)
{
	// Planes of Vulkan's clip volume (Gribb & Hartmann): -w <= x <= w, -w <= y <= w, 0 <= z <= w.
	const glm::mat4 rows = glm::transpose(viewProj);

	ShadowCullingView view{};
	view.Type = EG_SHADOW_CULLING_VIEW_FRUSTUM;
	view.Planes[0] = rows[3] + rows[0]; // x >= -w
	view.Planes[1] = rows[3] - rows[0]; // x <= w
	view.Planes[2] = rows[3] + rows[1]; // y >= -w
	view.Planes[3] = rows[3] - rows[1]; // y <= w
	view.Planes[4] = rows[2];           // z >= 0
	view.Planes[5] = rows[3] - rows[2]; // z <= w
	return view;
}

ShadowCullingView ShadowCullingView::FromPointLight(const glm::vec3& position, float radius)
{
	ShadowCullingView view{};
	view.Type = EG_SHADOW_CULLING_VIEW_POINT_LIGHT;
	view.Sphere = glm::vec4(position, radius);
	return view;
}

namespace Eagle
{
	// How many pixels an LOD's error can be on the screen
	static constexpr float s_LODPixelThreshold = 1.f;

	struct LODSelectionData
	{
		glm::vec3 CameraPosition = glm::vec3(0);
		float Scale = 0.f;
		uint32_t bPerspective = 1;
		int32_t ForcedLOD = -1;
	};

	static LODSelectionData GetLODSelectionData(const SceneRenderer& renderer)
	{
		// The projected size of an error `e` at a distance `d`: e * 0.5 * viewportHeight * |proj[1][1]| / d. Orthographic projection doesn't depend on `d`
		LODSelectionData data{};
		data.CameraPosition = renderer.GetViewPosition();
		data.Scale = 0.5f * float(renderer.GetViewportSize().y) * glm::abs(renderer.GetProjectionMatrix()[1][1]) * renderer.GetOptions_RT().LODDistanceScale / s_LODPixelThreshold;
		data.bPerspective = renderer.IsPerspectiveCamera() ? 1u : 0u;
		data.ForcedLOD = renderer.GetForcedLOD_RT();
		return data;
	}

	struct CullContext
	{
		const Ref<CommandBuffer>& Cmd;
		const Ref<PipelineCompute>& Pipeline;
		const Ref<PipelineCompute>& BuildDrawCallsPipeline;
		const CullingFrustumData& Frustum; // Camera frustum. Not used when culling shadow casters
		LODSelectionData LOD;
		RenderStats& Stats;

		const Ref<Buffer>& Transforms;
		const Ref<Buffer>& SourceInstances;
		const Ref<Buffer>& SkinnedAABBs; // Only used for skeletal meshes
		const MeshesDrawLists& DrawLists;
		bool bSkeletal;

		FrustumCulledMeshes& Output;

		// Occlusion culling
		uint32_t OcclusionCullingPass; // 0 - no occlusion culling, 1 - the first pass, 2 - the second pass
		const Ref<Buffer>& CameraBuffer;
		const Ref<Image>& HZB;
		glm::uvec2 ViewportSize;
	};

	struct CullTarget
	{
		const Ref<Buffer>& Instances;
		const Ref<Buffer>* ViewRegions = nullptr; // Only for shadow culling
		const Ref<Buffer>* Views = nullptr;       // Only for shadow culling
		uint32_t NumViews = 1;                    // Each view has its own region in the results & `Instances`
	};

	// A list of meshes to cull
	struct CullList
	{
		FrustumCulledMeshes::PerSideData::Data* Data = nullptr;
		FrustumCullingResult* Result = nullptr;
		uint32_t MaxDrawCalls = 0;
	};
	// Single & double sided lists of each blend mode
	static constexpr uint32_t s_MaxCullLists = 2u * s_MaxBlendModes;

	struct CameraCullingPushData
	{
		glm::mat4 View = glm::mat4(1);
		CullingFrustum Frustum;
		glm::vec3 LODCameraPosition = glm::vec3(0);
		float LODScale = 0.f;
		uint32_t NumItems = 0;
		uint32_t GroupOffset = 0;
		uint32_t MaxDrawCalls = 0;
		uint32_t bLODPerspective = 1;
		int32_t ForcedLOD = -1;
		uint32_t InstancesOffset = 0;
		glm::uvec2 ViewportSize = glm::uvec2(0);
	};
	static_assert(sizeof(CameraCullingPushData) <= 128);

	struct ShadowCullingPushData
	{
		glm::vec3 LODCameraPosition = glm::vec3(0);
		float LODScale = 0.f;
		uint32_t NumItems = 0;
		uint32_t GroupOffset = 0;
		uint32_t MaxDrawCalls = 0;
		uint32_t bLODPerspective = 1;
		int32_t ForcedLOD = -1;
		uint32_t InstancesPerView = 0;
		uint32_t ViewOffset = 0;
	};
	static_assert(sizeof(ShadowCullingPushData) <= 128);

	template<typename PushDataType>
	static void SetLODSelectionData(PushDataType& pushData, const LODSelectionData& lod)
	{
		pushData.LODCameraPosition = lod.CameraPosition;
		pushData.LODScale = lod.Scale;
		pushData.bLODPerspective = lod.bPerspective;
		pushData.ForcedLOD = lod.ForcedLOD;
	}

	struct BuildDrawCallsPushData
	{
		uint32_t NumMaterials = 0;
		uint32_t GroupOffset = 0;
		uint32_t MaxDrawCalls = 0;
		union
		{
			uint32_t InstancesPerView = 0; // Shadow culling
			uint32_t InstancesOffset;      // Camera culling
		};
		uint32_t ViewOffset = 0;
	};
	static_assert(sizeof(BuildDrawCallsPushData) <= 128);

	// Returns true if `buffer` was resized
	static bool EnsureSize(const Ref<Buffer>& buffer, size_t required)
	{
		if (buffer->GetSize() >= required)
			return false;

		buffer->Resize((required * 12) / 10);
		return true;
	}

	template<typename T>
	static void Upload(const Ref<CommandBuffer>& cmd, const Ref<Buffer>& buffer, const std::vector<T>& data)
	{
		const size_t size = data.size() * sizeof(T);
		EnsureSize(buffer, size);
		if (size > 0)
			cmd->Write(buffer, data.data(), size, 0, buffer->GetLayout(), BufferLayoutType::StorageBuffer);
	}

	// @meshes. Meshes that should be used to gather the input data from. The data will be stored on the GPU in the buffers of `data`.
	// @data. Where to store the gather data
	// @numCulledInstances. Used to allocate the regions of culled instances. Incremented by the size of the allocated regions
	static void Prepare(const Ref<CommandBuffer>& cmd, const MeshDrawDataInfo& meshes, bool bSkeletalMeshes, FrustumCulledMeshes::PerSideData::Data& data, uint32_t* numCulledInstances)
	{
		data.MeshDatas.clear();
		data.MeshMaterialData.clear();
		data.SkeletalPushDatas.clear();
		data.ItemMaterials.clear();

		SkeletalPushData pushData{};
		for (const auto& mesh : meshes.DrawData)
		{
			const uint32_t materialsOffset = (uint32_t)data.MeshMaterialData.size();
			const uint32_t meshIndex = (uint32_t)data.MeshDatas.size();

			pushData.VertexCount = mesh.VerticesCount;
			pushData.VerticesOffset = mesh.SkinnedVertexOffset;

			for (const auto& matRenderData : mesh.PerMaterialData)
			{
				const uint32_t instanceCount = matRenderData.InstanceCount;
				if (instanceCount > 0)
				{
					// Items reference the entry of LOD0. The culling shader selects the LOD
					const uint32_t lod0Entry = (uint32_t)data.MeshMaterialData.size();
					const uint32_t firstItem = (uint32_t)data.ItemMaterials.size();
					for (uint32_t lod = 0; lod < mesh.LODsCount; ++lod)
					{
						const MeshIndicesData& indices = matRenderData.Indices[lod];

						CullingMaterialData& material = data.MeshMaterialData.emplace_back();
						material.FirstIndex = indices.FirstIndex;
						material.IndexCount = indices.IndicesCount;
						material.FirstInstance = matRenderData.FirstInstance;
						material.MeshIndex = meshIndex;
						material.FirstItem = firstItem;
						material.FirstCulledInstance = *numCulledInstances;
						material.LODError = mesh.LODErrors[lod];
						*numCulledInstances += instanceCount;

						if (bSkeletalMeshes)
						{
							pushData.InstanceOffset = matRenderData.FirstInstance;
							data.SkeletalPushDatas.emplace_back(pushData);
						}
					}
					data.ItemMaterials.insert(data.ItemMaterials.end(), instanceCount, lod0Entry);
				}
			}

			const uint32_t materialsCount = (uint32_t)data.MeshMaterialData.size() - materialsOffset;
			if (materialsCount > 0)
			{
				MeshData& meshData = data.MeshDatas.emplace_back();
				meshData.VertexOffset = mesh.VertexOffset;
				meshData.MinAABB = mesh.MeshAABB.Min;
				meshData.MaxAABB = mesh.MeshAABB.Max;
				meshData.LODsCount = mesh.LODsCount;
			}
		}

		Upload(cmd, data.MeshDatasBuffer, data.MeshDatas);
		Upload(cmd, data.MeshMaterialsDatasBuffer, data.MeshMaterialData);
		Upload(cmd, data.ItemMaterialsBuffer, data.ItemMaterials);
		if (bSkeletalMeshes)
			Upload(cmd, data.SkeletalPushDatasBuffer, data.SkeletalPushDatas);
	}

	static CullContext MakeStaticMeshesContext(const Ref<CommandBuffer>& cmd, const Ref<PipelineCompute>& pipeline, const Ref<PipelineCompute>& buildDrawCallsPipeline,
		SceneRenderer& renderer, FrustumCulledMeshes& output, uint32_t occlusionCullingPass = 0)
	{
		static Ref<Buffer> s_NullBuffer;
		const auto& meshes = renderer.GetStaticMeshesBuffers();

		return CullContext{
			.Cmd = cmd,
			.Pipeline = pipeline,
			.BuildDrawCallsPipeline = buildDrawCallsPipeline,
			.Frustum = renderer.GetCullingFrustumData(),
			.LOD = GetLODSelectionData(renderer),
			.Stats = renderer.GetStats(),
			.Transforms = renderer.GetMeshTransformsBuffer(),
			.SourceInstances = meshes.InstanceBuffer,
			.SkinnedAABBs = s_NullBuffer,
			.DrawLists = renderer.GetStaticMeshesDrawData(),
			.bSkeletal = false,
			.Output = output,
			.OcclusionCullingPass = occlusionCullingPass,
			.CameraBuffer = renderer.GetCameraMatricesBuffer(),
			.HZB = renderer.GetGBuffer().HZBMin,
			.ViewportSize = renderer.GetViewportSize(),
		};
	}

	static CullContext MakeSkeletalMeshesContext(const Ref<CommandBuffer>& cmd, const Ref<PipelineCompute>& pipeline, const Ref<PipelineCompute>& buildDrawCallsPipeline,
		SceneRenderer& renderer, FrustumCulledMeshes& output, uint32_t occlusionCullingPass = 0)
	{
		const auto& meshes = renderer.GetSkeletalMeshesBuffers();

		return CullContext{
			.Cmd = cmd,
			.Pipeline = pipeline,
			.BuildDrawCallsPipeline = buildDrawCallsPipeline,
			.Frustum = renderer.GetCullingFrustumData(),
			.LOD = GetLODSelectionData(renderer),
			.Stats = renderer.GetStats(),
			.Transforms = renderer.GetSkeletalMeshTransformsBuffer(),
			.SourceInstances = meshes.InstanceBuffer,
			.SkinnedAABBs = renderer.GetSkinnedAABBs(),
			.DrawLists = renderer.GetSkeletalMeshesDrawData(),
			.bSkeletal = true,
			.Output = output,
			.OcclusionCullingPass = occlusionCullingPass,
			.CameraBuffer = renderer.GetCameraMatricesBuffer(),
			.HZB = renderer.GetGBuffer().HZBMin,
			.ViewportSize = renderer.GetViewportSize(),
		};
	}

	template<typename PushDataType>
	static void DispatchCulling(const CullContext& ctx, const Ref<PipelineCompute>& pipeline, uint32_t numThreads, uint32_t numViews, PushDataType& pushData)
	{
		constexpr uint32_t maxGroupsPerDispatch = 65535u; // The minimum `maxComputeWorkGroupCount` guaranteed by Vulkan

		// Only shadow culling has multiple views. The camera culling shader doesn't have a view offset
		constexpr bool bHasViewOffset = requires(PushDataType data) { data.ViewOffset; };
		EG_CORE_ASSERT(bHasViewOffset || numViews == 1);

		const uint32_t groupSize = pipeline->GetWorkGroupSize().x;
		const uint32_t numGroups = CalcNumGroups(numThreads, groupSize);
		for (uint32_t viewOffset = 0; viewOffset < numViews; viewOffset += maxGroupsPerDispatch)
		{
			const uint32_t viewsPerBatch = glm::min(numViews - viewOffset, maxGroupsPerDispatch);
			if constexpr (bHasViewOffset)
				pushData.ViewOffset = viewOffset;

			for (uint32_t groupOffset = 0; groupOffset < numGroups; groupOffset += maxGroupsPerDispatch)
			{
				pushData.GroupOffset = groupOffset;
				const uint32_t groupsPerBatch = glm::min(numGroups - groupOffset, maxGroupsPerDispatch);
				ctx.Cmd->Dispatch(pipeline, glm::uvec3(groupsPerBatch, viewsPerBatch, 1), &pushData);
				ctx.Stats.Dispatches++;
			}
		}
	}

	// Each step is recorded for all lists at once, so that the GPU waits for the previous step once rather than once per list
	template<typename PushDataType>
	static void Cull_Internal(const CullContext& ctx, std::span<const CullList> lists, const CullTarget& target, PushDataType pushData)
	{
		const auto& cmd = ctx.Cmd;
		const auto& pipeline = ctx.Pipeline;
		const auto& buildPipeline = ctx.BuildDrawCallsPipeline;

		for (const CullList& list : lists)
		{
			FrustumCullingResult& result = *list.Result;

			EnsureSize(result.IndirectArgsBuffer, size_t(target.NumViews) * list.MaxDrawCalls * sizeof(DrawIndexedIndirectCommand));
			EnsureSize(result.DrawCountBuffer, size_t(target.NumViews) * sizeof(uint32_t));
			result.MaxDrawCalls = list.MaxDrawCalls;

			// A view has a counter per material, so its materials must fit into its `MaxDrawCalls` counters
			EG_CORE_ASSERT(list.Data->MeshMaterialData.size() <= list.MaxDrawCalls);

			if (EnsureSize(result.InstanceCountsBuffer, size_t(target.NumViews) * list.MaxDrawCalls * sizeof(uint32_t)))
				cmd->FillBuffer(result.InstanceCountsBuffer, 0);

			cmd->TransitionLayout(result.IndirectArgsBuffer, result.IndirectArgsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
			cmd->TransitionLayout(result.DrawCountBuffer, result.DrawCountBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
			cmd->Barrier(result.InstanceCountsBuffer);
			if (ctx.OcclusionCullingPass != 0)
				cmd->Barrier(list.Data->VisibilityBuffer);
		}

		// Cull the instances & count the visible ones
		for (const CullList& list : lists)
		{
			const auto& data = *list.Data;

			pipeline->SetBuffer(data.MeshDatasBuffer, 0, 0);
			pipeline->SetBuffer(data.MeshMaterialsDatasBuffer, 0, 1);
			pipeline->SetBuffer(ctx.SourceInstances, 0, 2);
			pipeline->SetBuffer(ctx.Transforms, 0, 3);
			pipeline->SetBuffer(target.Instances, 0, 4);
			pipeline->SetBuffer(list.Result->InstanceCountsBuffer, 0, 5);
			pipeline->SetBuffer(list.Result->DrawCountBuffer, 0, 6);
			pipeline->SetBuffer(data.ItemMaterialsBuffer, 0, 11);

			if (ctx.bSkeletal)
			{
				pipeline->SetBuffer(data.SkeletalPushDatasBuffer, 0, 7);
				pipeline->SetBuffer(ctx.SkinnedAABBs, 0, 8);
			}
			if (target.Views)
			{
				pipeline->SetBuffer(*target.Views, 0, 9);
				pipeline->SetBuffer(*target.ViewRegions, 0, 10);
			}
			if (ctx.OcclusionCullingPass != 0)
				pipeline->SetBuffer(data.VisibilityBuffer, 0, 12);
			if (ctx.OcclusionCullingPass == 2)
			{
				pipeline->SetBuffer(ctx.CameraBuffer, 0, 9);
				pipeline->SetImageSampler(ctx.HZB, Sampler::PointSamplerClamp, 0, 10);
			}

			const uint32_t numItems = (uint32_t)data.ItemMaterials.size();
			pushData.NumItems = numItems;
			pushData.MaxDrawCalls = list.MaxDrawCalls;
			DispatchCulling(ctx, pipeline, numItems, target.NumViews, pushData);

			// Required, otherwise we won't be able to cull again with different buffers
			// Because it would cause old descriptors to be overwritten while in use. So we reset them.
			// TODO: Fix when manual descriptors system is implemented
			pipeline->ResetDescriptors();
		}

		for (const CullList& list : lists)
		{
			cmd->Barrier(list.Result->InstanceCountsBuffer);
			cmd->Barrier(list.Result->DrawCountBuffer);
		}

		BuildDrawCallsPushData buildPushData{};
		if constexpr (requires(PushDataType push) { push.InstancesPerView; })
			buildPushData.InstancesPerView = pushData.InstancesPerView;
		if constexpr (requires(PushDataType push) { push.InstancesOffset; })
			buildPushData.InstancesOffset = pushData.InstancesOffset;

		for (const CullList& list : lists)
		{
			const auto& data = *list.Data;
			FrustumCullingResult& result = *list.Result;

			buildPipeline->SetBuffer(data.MeshDatasBuffer, 0, 0);
			buildPipeline->SetBuffer(data.MeshMaterialsDatasBuffer, 0, 1);
			buildPipeline->SetBuffer(result.InstanceCountsBuffer, 0, 2);
			buildPipeline->SetBuffer(result.IndirectArgsBuffer, 0, 3);
			buildPipeline->SetBuffer(result.DrawCountBuffer, 0, 4);
			if (target.Views)
			{
				buildPipeline->SetBuffer(*target.Views, 0, 5);
				buildPipeline->SetBuffer(*target.ViewRegions, 0, 6);
			}

			const uint32_t numMaterials = (uint32_t)data.MeshMaterialData.size();
			buildPushData.NumMaterials = numMaterials;
			buildPushData.MaxDrawCalls = list.MaxDrawCalls;
			DispatchCulling(ctx, buildPipeline, numMaterials, target.NumViews, buildPushData);

			// TODO: Fix when manual descriptors system is implemented
			buildPipeline->ResetDescriptors();
		}

		for (const CullList& list : lists)
		{
			FrustumCullingResult& result = *list.Result;
			cmd->TransitionLayout(result.IndirectArgsBuffer, result.IndirectArgsBuffer->GetLayout(), BufferReadAccess::IndirectArgument);
			cmd->TransitionLayout(result.DrawCountBuffer, result.DrawCountBuffer->GetLayout(), BufferReadAccess::IndirectArgument);
		}
	}

	static void HandleInstanceBufferAllocation(Ref<Buffer>& buffer, size_t requiredSize)
	{
		if (!buffer)
		{
			BufferSpecifications specs{};
			specs.Usage = BufferUsage::StorageBuffer | BufferUsage::VertexBuffer;
			specs.Size = requiredSize;
			specs.Layout = BufferLayoutType::StorageBuffer;
			buffer = Buffer::Create(specs, "Culling/Frustum/Culled Instances");
		}
		else
		{
			EnsureSize(buffer, requiredSize);
		}
	}

	static void CullMeshes(const CullContext& ctx)
	{
		const auto& cmd = ctx.Cmd;
		const auto& origInstanceBuffer = ctx.SourceInstances;
		const auto& drawData = ctx.DrawLists;
		FrustumCulledMeshes* output = &ctx.Output;

		const std::pair<const MeshesDrawLists::SideDrawLists*, FrustumCulledMeshes::PerSideData*> sides[] = {
			{ &drawData.SingleSided, &output->SingleSided },
			{ &drawData.DoubleSided, &output->DoubleSided },
		};

		const bool bSecondPass = (ctx.OcclusionCullingPass == 2);

		CameraCullingPushData pushData{};
		pushData.View = ctx.Frustum.View;
		pushData.Frustum = ctx.Frustum.Frustum;
		pushData.ViewportSize = ctx.ViewportSize;
		SetLODSelectionData(pushData, ctx.LOD);

		std::array<CullList, s_MaxCullLists> lists;
		uint32_t numLists = 0;
		uint32_t numCulledInstances = 0;
		for (auto [src, dst] : sides)
		{
			for (auto blendMode : magic_enum::enum_values<MaterialBlendMode>())
			{
				const auto& meshes = src->Get(blendMode);
				auto& datas = dst->BlendModes[uint32_t(blendMode)];

				if (!bSecondPass) // The second pass reuses the data of the first one
					Prepare(cmd, meshes, ctx.bSkeletal, datas, &numCulledInstances);
				if (datas.GetNumMeshes() > 0)
				{
					lists[numLists++] = CullList{ .Data = &datas, .Result = bSecondPass ? &datas.SecondPassResult : &datas.Result, .MaxDrawCalls = meshes.DrawCallsCount };

					// Any visibility is fine for the correctness. The first pass not drawing a visible item only means the second pass draws it
					if (ctx.OcclusionCullingPass == 1 && EnsureSize(datas.VisibilityBuffer, datas.ItemMaterials.size() * sizeof(uint32_t)))
						cmd->FillBuffer(datas.VisibilityBuffer, 0);
				}
			}
		}

		if (bSecondPass)
		{
			pushData.InstancesOffset = output->NumCulledInstances;
		}
		else
		{
			output->NumCulledInstances = numCulledInstances;

			// The second pass of occlusion culling has its own regions
			const uint32_t numRegions = (ctx.OcclusionCullingPass == 1) ? 2u : 1u;
			const size_t instanceSize = ctx.bSkeletal ? sizeof(SkeletalPerInstanceData) : sizeof(PerInstanceData);
			HandleInstanceBufferAllocation(output->InstanceBuffer, size_t(glm::max(numCulledInstances * numRegions, 1u)) * instanceSize);
		}

		const BufferLayout origIvbLayout = origInstanceBuffer->GetLayout();
		const BufferLayout ivbLayout = output->InstanceBuffer->GetLayout();
		cmd->TransitionLayout(origInstanceBuffer, origIvbLayout, BufferLayoutType::StorageBuffer);
		cmd->TransitionLayout(output->InstanceBuffer, ivbLayout, BufferLayoutType::StorageBuffer);

		Cull_Internal(ctx, { lists.data(), numLists }, CullTarget{ .Instances = output->InstanceBuffer }, pushData);

		cmd->TransitionLayout(origInstanceBuffer, BufferLayoutType::StorageBuffer, origIvbLayout);
		// Static meshes read instances as per-instance vertex attributes. Skeletal meshes read them from a storage buffer in the vertex shader
		cmd->TransitionLayout(output->InstanceBuffer, BufferLayoutType::StorageBuffer, BufferReadAccess::Vertex | BufferReadAccess::NonPixelShaderRead);

		output->bSecondPassCulled = bSecondPass;
	}

	// @numRegions. Total number of instance regions that `views` use
	static void CullShadowCasterMeshes(const CullContext& ctx, const Ref<Buffer>& viewsBuffer, const Ref<Buffer>& viewRegionsBuffer, uint32_t numViews, uint32_t numRegions, bool bTranslucentCasters)
	{
		const auto& cmd = ctx.Cmd;
		FrustumCulledMeshes& output = ctx.Output;

		// The region of each view has to be able to hold the regions of all LODs of all materials
		const uint32_t instancesPerView = output.NumCulledInstances;
		if (numViews == 0 || instancesPerView == 0)
			return;

		const size_t totalInstances = size_t(numRegions) * instancesPerView;
		EG_CORE_ASSERT(totalInstances <= UINT32_MAX); // Most likely this is never gonna be hit but still, instances are indexed with uint in the shader

		const size_t instanceSize = ctx.bSkeletal ? sizeof(SkeletalPerInstanceData) : sizeof(PerInstanceData);
		HandleInstanceBufferAllocation(output.ShadowInstanceBuffer, totalInstances * instanceSize);

		const BufferLayout origIvbLayout = ctx.SourceInstances->GetLayout();
		cmd->TransitionLayout(ctx.SourceInstances, origIvbLayout, BufferLayoutType::StorageBuffer);
		cmd->TransitionLayout(output.ShadowInstanceBuffer, output.ShadowInstanceBuffer->GetLayout(), BufferLayoutType::StorageBuffer);

		ShadowCullingPushData pushData{};
		pushData.InstancesPerView = instancesPerView;
		SetLODSelectionData(pushData, ctx.LOD);

		std::array<CullList, s_MaxCullLists> lists;
		uint32_t numLists = 0;
		for (FrustumCulledMeshes::PerSideData* side : { &output.SingleSided, &output.DoubleSided })
		{
			for (uint32_t blendMode = 0; blendMode < (uint32_t)side->BlendModes.size(); ++blendMode)
			{
				if (!bTranslucentCasters && blendMode == uint32_t(MaterialBlendMode::Translucent))
					continue;

				auto& data = side->BlendModes[blendMode];
				if (data.GetNumMeshes() > 0)
					lists[numLists++] = CullList{ .Data = &data, .Result = &data.ShadowResult, .MaxDrawCalls = data.Result.MaxDrawCalls };
			}
		}

		const CullTarget target{ .Instances = output.ShadowInstanceBuffer, .ViewRegions = &viewRegionsBuffer, .Views = &viewsBuffer, .NumViews = numViews };
		Cull_Internal(ctx, { lists.data(), numLists }, target, pushData);

		cmd->TransitionLayout(ctx.SourceInstances, BufferLayoutType::StorageBuffer, origIvbLayout);
		// Static meshes read instances as per-instance vertex attributes. Skeletal meshes read them from a storage buffer in the vertex shader
		cmd->TransitionLayout(output.ShadowInstanceBuffer, BufferLayoutType::StorageBuffer, BufferReadAccess::Vertex | BufferReadAccess::NonPixelShaderRead);
	}

	FrustumCullingTask::FrustumCullingTask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		PipelineComputeState state{};
		state.ComputeShader = Shader::Create("frustum_culling/cull.comp", ShaderType::Compute);
		m_StaticFrustumCulling = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling/cull.comp", ShaderType::Compute, { {"EG_SKELETAL", {}} });
		m_SkeletalFrustumCulling = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling/cull.comp", ShaderType::Compute, { {"EG_SHADOW_CULLING", {}} });
		m_StaticShadowCulling = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling/cull.comp", ShaderType::Compute, { {"EG_SKELETAL", {}}, {"EG_SHADOW_CULLING", {}} });
		m_SkeletalShadowCulling = PipelineCompute::Create(state);

		const char* occlusionCullingPasses[] = { "EG_OCCLUSION_CULLING_FIRST_PASS", "EG_OCCLUSION_CULLING_SECOND_PASS" };
		for (uint32_t i = 0; i < 2; ++i)
		{
			state.ComputeShader = Shader::Create("frustum_culling/cull.comp", ShaderType::Compute, { {occlusionCullingPasses[i], {}} });
			m_StaticOcclusionCulling[i] = PipelineCompute::Create(state);

			state.ComputeShader = Shader::Create("frustum_culling/cull.comp", ShaderType::Compute, { {"EG_SKELETAL", {}}, {occlusionCullingPasses[i], {}} });
			m_SkeletalOcclusionCulling[i] = PipelineCompute::Create(state);
		}

		state.ComputeShader = Shader::Create("frustum_culling/prepare_draw_calls.comp", ShaderType::Compute);
		m_StaticBuildDrawCalls = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling/prepare_draw_calls.comp", ShaderType::Compute, { {"EG_SKELETAL", {}} });
		m_SkeletalBuildDrawCalls = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling/prepare_draw_calls.comp", ShaderType::Compute, { {"EG_SHADOW_CULLING", {}} });
		m_StaticShadowBuildDrawCalls = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling/prepare_draw_calls.comp", ShaderType::Compute, { {"EG_SKELETAL", {}}, {"EG_SHADOW_CULLING", {}} });
		m_SkeletalShadowBuildDrawCalls = PipelineCompute::Create(state);

		BufferSpecifications viewsSpecs{};
		viewsSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;
		viewsSpecs.Size = 16 * sizeof(ShadowCullingView);
		viewsSpecs.Layout = BufferLayoutType::StorageBuffer;
		m_ShadowCullingViewsBuffer = Buffer::Create(viewsSpecs, "Culling/Frustum/Shadow Views");

		viewsSpecs.Size = 16 * sizeof(uint32_t);
		m_ShadowCullingViewRegionsBuffer = Buffer::Create(viewsSpecs, "Culling/Frustum/Shadow View Regions");

		m_CulledStaticMeshes.Init(false);
		m_CulledSkeletalMeshes.Init(true);
	}

	void FrustumCullingTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Meshes");
		EG_CPU_TIMING_SCOPED("Frustum Culling Meshes");

		m_bOcclusionCulling = m_Renderer.GetOptions_RT().bOcclusionCulling;
		const uint32_t occlusionCullingPass = m_bOcclusionCulling ? 1u : 0u;
		{
			EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Meshes. Static Meshes");
			EG_CPU_TIMING_SCOPED("Frustum Culling Meshes. Static Meshes");
			const auto& pipeline = m_bOcclusionCulling ? m_StaticOcclusionCulling[0] : m_StaticFrustumCulling;
			CullMeshes(MakeStaticMeshesContext(cmd, pipeline, m_StaticBuildDrawCalls, m_Renderer, m_CulledStaticMeshes, occlusionCullingPass));
		}
		{
			EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Meshes. Skeletal Meshes");
			EG_CPU_TIMING_SCOPED("Frustum Culling Meshes. Skeletal Meshes");
			const auto& pipeline = m_bOcclusionCulling ? m_SkeletalOcclusionCulling[0] : m_SkeletalFrustumCulling;
			CullMeshes(MakeSkeletalMeshesContext(cmd, pipeline, m_SkeletalBuildDrawCalls, m_Renderer, m_CulledSkeletalMeshes, occlusionCullingPass));
		}

		m_PreparedFrame = RenderManager::GetFrameNumber_RT();
	}

	void FrustumCullingTask::CullSecondPass(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Occlusion Culling Meshes");
		EG_CPU_TIMING_SCOPED("Occlusion Culling Meshes");

		EG_CORE_ASSERT(m_PreparedFrame == RenderManager::GetFrameNumber_RT() && m_bOcclusionCulling);

		{
			EG_GPU_TIMING_SCOPED(cmd, "Occlusion Culling Meshes. Static Meshes");
			EG_CPU_TIMING_SCOPED("Occlusion Culling Meshes. Static Meshes");
			CullMeshes(MakeStaticMeshesContext(cmd, m_StaticOcclusionCulling[1], m_StaticBuildDrawCalls, m_Renderer, m_CulledStaticMeshes, 2u));
		}
		{
			EG_GPU_TIMING_SCOPED(cmd, "Occlusion Culling Meshes. Skeletal Meshes");
			EG_CPU_TIMING_SCOPED("Occlusion Culling Meshes. Skeletal Meshes");
			CullMeshes(MakeSkeletalMeshesContext(cmd, m_SkeletalOcclusionCulling[1], m_SkeletalBuildDrawCalls, m_Renderer, m_CulledSkeletalMeshes, 2u));
		}
	}

	void FrustumCullingTask::CullShadowCasters(const Ref<CommandBuffer>& cmd, std::span<const ShadowCullingView> views, bool bTranslucentCasters)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Shadow Casters");
		EG_CPU_TIMING_SCOPED("Frustum Culling Shadow Casters");

		EG_CORE_ASSERT(m_PreparedFrame == RenderManager::GetFrameNumber_RT());

		const uint32_t numViews = (uint32_t)views.size();

		// Each view writes its culled instances into its own instance region. A point light needs one per cube face
		m_ShadowCullingViewFirstRegions.clear();
		uint32_t numRegions = 0u;
		for (const ShadowCullingView& view : views)
		{
			m_ShadowCullingViewFirstRegions.push_back(numRegions);
			numRegions += (view.Type == EG_SHADOW_CULLING_VIEW_POINT_LIGHT) ? EG_POINT_LIGHT_FACES : 1u;
		}

		if (numViews > 0)
		{
			const size_t viewsSize = views.size_bytes();
			EnsureSize(m_ShadowCullingViewsBuffer, viewsSize);
			cmd->Write(m_ShadowCullingViewsBuffer, views.data(), viewsSize, 0, m_ShadowCullingViewsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
			Upload(cmd, m_ShadowCullingViewRegionsBuffer, m_ShadowCullingViewFirstRegions);
		}

		{
			EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Shadow Casters. Static Meshes");
			EG_CPU_TIMING_SCOPED("Frustum Culling Shadow Casters. Static Meshes");
			CullShadowCasterMeshes(MakeStaticMeshesContext(cmd, m_StaticShadowCulling, m_StaticShadowBuildDrawCalls, m_Renderer, m_CulledStaticMeshes), m_ShadowCullingViewsBuffer, m_ShadowCullingViewRegionsBuffer, numViews, numRegions, bTranslucentCasters);
		}
		{
			EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Shadow Casters. Skeletal Meshes");
			EG_CPU_TIMING_SCOPED("Frustum Culling Shadow Casters. Skeletal Meshes");
			CullShadowCasterMeshes(MakeSkeletalMeshesContext(cmd, m_SkeletalShadowCulling, m_SkeletalShadowBuildDrawCalls, m_Renderer, m_CulledSkeletalMeshes), m_ShadowCullingViewsBuffer, m_ShadowCullingViewRegionsBuffer, numViews, numRegions, bTranslucentCasters);
		}
	}

	void FrustumCulledMeshes::PerSideData::Data::Init(bool bSkeletalMeshes)
	{
		Result.Init();
		SecondPassResult.Init();
		ShadowResult.Init();

		constexpr uint32_t reserveCount = 100;

		BufferSpecifications specs{};
		specs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;
		specs.Size = reserveCount * sizeof(MeshData);
		specs.Layout = BufferLayoutType::StorageBuffer;
		MeshDatasBuffer = Buffer::Create(specs, "Culling/Frustum/Meshes Data");

		specs.Size = reserveCount * sizeof(CullingMaterialData);
		MeshMaterialsDatasBuffer = Buffer::Create(specs, "Culling/Frustum/Materials Data");

		specs.Size = reserveCount * sizeof(uint32_t);
		ItemMaterialsBuffer = Buffer::Create(specs, "Culling/Frustum/Item Materials");

		VisibilityBuffer = Buffer::Create(specs, "Culling/Frustum/Visibility");
		RenderManager::Submit([buffer = VisibilityBuffer](const Ref<CommandBuffer>& cmd)
		{
			cmd->FillBuffer(buffer, 0);
		});

		MeshDatas.reserve(reserveCount);
		MeshMaterialData.reserve(reserveCount);
		ItemMaterials.reserve(reserveCount);

		if (bSkeletalMeshes)
		{
			specs.Size = reserveCount * sizeof(SkeletalPushData);
			SkeletalPushDatasBuffer = Buffer::Create(specs, "Culling/Frustum/Skeletal Push Data");

			SkeletalPushDatas.reserve(reserveCount);
		}
	}

	void FrustumCullingResult::Init()
	{
		BufferSpecifications specs{};
		specs.Usage = BufferUsage::StorageBuffer | BufferUsage::IndirectBuffer | BufferUsage::TransferDst;
		specs.Size = sizeof(uint32_t);
		specs.Layout = BufferLayoutType::StorageBuffer;
		DrawCountBuffer = Buffer::Create(specs, "Culling/Frustum/Draw Count");

		specs.Size = 100 * sizeof(DrawIndexedIndirectCommand);
		IndirectArgsBuffer = Buffer::Create(specs, "Culling/Frustum/Indirect Args");

		specs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;
		specs.Size = 100 * sizeof(uint32_t);
		InstanceCountsBuffer = Buffer::Create(specs, "Culling/Frustum/Instance Counts");

		RenderManager::Submit([buffer = InstanceCountsBuffer](const Ref<CommandBuffer>& cmd)
		{
			cmd->FillBuffer(buffer, 0);
		});
	}
}
