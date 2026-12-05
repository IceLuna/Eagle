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
	struct CullContext
	{
		const Ref<CommandBuffer>& Cmd;
		const Ref<PipelineCompute>& Pipeline;
		const CullingFrustumData& Frustum; // Camera frustum. Not used when culling shadow casters
		RenderStats& Stats;

		const Ref<Buffer>& Transforms;
		const Ref<Buffer>& SourceInstances;
		uint32_t NumSourceInstances;
		const Ref<Buffer>& SkinnedAABBs; // Only used for skeletal meshes
		const MeshesDrawLists& DrawLists;
		bool bSkeletal;

		FrustumCulledMeshes& Output;
	};

	struct CullTarget
	{
		FrustumCullingResult& Result;
		const Ref<Buffer>& Instances;
		const Ref<Buffer>* ViewRegions = nullptr; // Only for shadow culling
		const Ref<Buffer>* Views = nullptr;       // Only for shadow culling
		uint32_t NumViews = 1;                    // Each view has its own region in `Result` & `Instances`
	};

	struct CameraCullingPushData
	{
		glm::mat4 View = glm::mat4(1);
		CullingFrustum Frustum;
		uint32_t NumMeshes = 0;
		uint32_t MeshOffset = 0;
		uint32_t MaxDrawCalls = 0;
	};
	static_assert(sizeof(CameraCullingPushData) <= 128);

	struct ShadowCullingPushData
	{
		uint32_t NumMeshes = 0;
		uint32_t MeshOffset = 0;
		uint32_t MaxDrawCalls = 0;
		uint32_t InstancesPerView = 0;
		uint32_t ViewOffset = 0;
	};
	static_assert(sizeof(ShadowCullingPushData) <= 128);

	static void EnsureSize(const Ref<Buffer>& buffer, size_t required)
	{
		if (buffer->GetSize() < required)
			buffer->Resize((required * 12) / 10);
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
	static void Prepare(const Ref<CommandBuffer>& cmd, const MeshDrawDataInfo& meshes, bool bSkeletalMeshes, FrustumCulledMeshes::PerSideData::Data& data)
	{
		data.MeshDatas.clear();
		data.MeshMaterialData.clear();
		data.SkeletalPushDatas.clear();

		SkeletalPushData pushData{};
		for (const auto& mesh : meshes.DrawData)
		{
			MeshData meshData{};
			meshData.MaterialsOffset = (uint32_t)data.MeshMaterialData.size();

			pushData.VertexCount = mesh.VerticesCount;
			pushData.VerticesOffset = mesh.SkinnedVertexOffset;

			for (const auto& matRenderData : mesh.PerMaterialData)
			{
				const uint32_t instanceCount = matRenderData.InstanceCount;
				if (instanceCount > 0)
				{
					data.MeshMaterialData.emplace_back(matRenderData);
					if (bSkeletalMeshes)
					{
						pushData.InstanceOffset = matRenderData.FirstInstance;
						data.SkeletalPushDatas.emplace_back(pushData);
					}
				}
			}
			meshData.MaterialsCount = (uint32_t)data.MeshMaterialData.size() - meshData.MaterialsOffset;

			if (meshData.MaterialsCount > 0)
			{
				meshData.VertexOffset = mesh.VertexOffset;
				meshData.MinAABB = mesh.MeshAABB.Min;
				meshData.MaxAABB = mesh.MeshAABB.Max;
				data.MeshDatas.emplace_back(meshData);
			}
		}

		Upload(cmd, data.MeshDatasBuffer, data.MeshDatas);
		Upload(cmd, data.MeshMaterialsDatasBuffer, data.MeshMaterialData);
		if (bSkeletalMeshes)
			Upload(cmd, data.SkeletalPushDatasBuffer, data.SkeletalPushDatas);
	}

	static CullContext MakeStaticMeshesContext(const Ref<CommandBuffer>& cmd, const Ref<PipelineCompute>& pipeline, SceneRenderer& renderer, FrustumCulledMeshes& output)
	{
		static Ref<Buffer> s_NullBuffer;
		const auto& meshes = renderer.GetStaticMeshesBuffers();

		return CullContext{
			.Cmd = cmd,
			.Pipeline = pipeline,
			.Frustum = renderer.GetCullingFrustumData(),
			.Stats = renderer.GetStats(),
			.Transforms = renderer.GetMeshTransformsBuffer(),
			.SourceInstances = meshes.InstanceBuffer,
			.NumSourceInstances = (uint32_t)meshes.InstanceVertices.size(),
			.SkinnedAABBs = s_NullBuffer,
			.DrawLists = renderer.GetStaticMeshesDrawData(),
			.bSkeletal = false,
			.Output = output,
		};
	}

	static CullContext MakeSkeletalMeshesContext(const Ref<CommandBuffer>& cmd, const Ref<PipelineCompute>& pipeline, SceneRenderer& renderer, FrustumCulledMeshes& output)
	{
		const auto& meshes = renderer.GetSkeletalMeshesBuffers();

		return CullContext{
			.Cmd = cmd,
			.Pipeline = pipeline,
			.Frustum = renderer.GetCullingFrustumData(),
			.Stats = renderer.GetStats(),
			.Transforms = renderer.GetSkeletalMeshTransformsBuffer(),
			.SourceInstances = meshes.InstanceBuffer,
			.NumSourceInstances = (uint32_t)meshes.InstanceVertices.size(),
			.SkinnedAABBs = renderer.GetSkinnedAABBs(),
			.DrawLists = renderer.GetSkeletalMeshesDrawData(),
			.bSkeletal = true,
			.Output = output,
		};
	}

	template<typename PushDataType>
	static void DispatchCulling(const CullContext& ctx, uint32_t numMeshes, uint32_t numViews, PushDataType& pushData)
	{
		constexpr uint32_t maxMeshesPerDispatch = 1024u;
		constexpr uint32_t maxViewsPerDispatch = 65535u; // The minimum `maxComputeWorkGroupCount[1]` guaranteed by Vulkan

		// Only shadow culling has multiple views. The camera culling shader doesn't have a view offset
		constexpr bool bHasViewOffset = requires(PushDataType data) { data.ViewOffset; };
		EG_CORE_ASSERT(bHasViewOffset || numViews == 1);

		// One group handles one mesh, so that all instances are processed in parallel. Reduces wave divergence
		const uint32_t meshesPerBatch = glm::min(numMeshes, maxMeshesPerDispatch);
		for (uint32_t viewOffset = 0; viewOffset < numViews; viewOffset += maxViewsPerDispatch)
		{
			const uint32_t viewsPerBatch = glm::min(numViews - viewOffset, maxViewsPerDispatch);
			if constexpr (bHasViewOffset)
				pushData.ViewOffset = viewOffset;

			for (uint32_t meshOffset = 0; meshOffset < numMeshes; meshOffset += meshesPerBatch)
			{
				pushData.MeshOffset = meshOffset;
				ctx.Cmd->Dispatch(ctx.Pipeline, glm::uvec3(meshesPerBatch, viewsPerBatch, 1), &pushData);
				ctx.Stats.Dispatches++;
			}
		}
	}

	template<typename PushDataType>
	static void Cull_Internal(const CullContext& ctx, FrustumCulledMeshes::PerSideData::Data& data, const CullTarget& target, uint32_t maxDrawCalls, PushDataType pushData)
	{
		const uint32_t numMeshes = data.GetNumMeshes();
		if (numMeshes == 0)
			return;

		const auto& cmd = ctx.Cmd;
		const auto& pipeline = ctx.Pipeline;
		FrustumCullingResult& result = target.Result;

		EnsureSize(result.IndirectArgsBuffer, size_t(target.NumViews) * maxDrawCalls * sizeof(DrawIndexedIndirectCommand));
		EnsureSize(result.DrawCountBuffer, size_t(target.NumViews) * sizeof(uint32_t));
		result.MaxDrawCalls = maxDrawCalls;

		pipeline->SetBuffer(data.MeshDatasBuffer, 0, 0);
		pipeline->SetBuffer(data.MeshMaterialsDatasBuffer, 0, 1);
		pipeline->SetBuffer(ctx.SourceInstances, 0, 2);
		pipeline->SetBuffer(ctx.Transforms, 0, 3);
		pipeline->SetBuffer(target.Instances, 0, 4);
		pipeline->SetBuffer(result.IndirectArgsBuffer, 0, 5);
		pipeline->SetBuffer(result.DrawCountBuffer, 0, 6);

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

		cmd->FillBuffer(result.DrawCountBuffer, 0);
		cmd->TransitionLayout(result.IndirectArgsBuffer, result.IndirectArgsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
		cmd->TransitionLayout(result.DrawCountBuffer, result.DrawCountBuffer->GetLayout(), BufferLayoutType::StorageBuffer);

		pushData.NumMeshes = numMeshes;
		pushData.MaxDrawCalls = maxDrawCalls;
		DispatchCulling(ctx, numMeshes, target.NumViews, pushData);

		// Required, otherwise we won't be able to cull again with different buffers
		// Because it would cause old descriptors to be overwritten while in use. So we reset them.
		// TODO: Fix when manual descriptors system is implemented
		pipeline->ResetDescriptors();

		cmd->TransitionLayout(result.IndirectArgsBuffer, result.IndirectArgsBuffer->GetLayout(), BufferReadAccess::IndirectArgument);
		cmd->TransitionLayout(result.DrawCountBuffer, result.DrawCountBuffer->GetLayout(), BufferReadAccess::IndirectArgument);
	}

	static void HandleInstanceBufferAllocation(Ref<Buffer>& buffer, size_t requiredSize)
	{
		if (!buffer)
		{
			BufferSpecifications specs{};
			specs.Usage = BufferUsage::StorageBuffer | BufferUsage::VertexBuffer;
			specs.Size = requiredSize;
			specs.Layout = BufferLayoutType::StorageBuffer;
			buffer = Buffer::Create(specs, "FrustumCulling_CulledInstanceBuffer");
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

		HandleInstanceBufferAllocation(output->InstanceBuffer, origInstanceBuffer->GetSize());

		const BufferLayout origIvbLayout = origInstanceBuffer->GetLayout();
		const BufferLayout ivbLayout = output->InstanceBuffer->GetLayout();
		cmd->TransitionLayout(origInstanceBuffer, origIvbLayout, BufferLayoutType::StorageBuffer);
		cmd->TransitionLayout(output->InstanceBuffer, ivbLayout, BufferLayoutType::StorageBuffer);

		const std::pair<const MeshesDrawLists::SideDrawLists*, FrustumCulledMeshes::PerSideData*> sides[] = {
			{ &drawData.SingleSided, &output->SingleSided },
			{ &drawData.DoubleSided, &output->DoubleSided },
		};

		CameraCullingPushData pushData{};
		pushData.View = ctx.Frustum.View;
		pushData.Frustum = ctx.Frustum.Frustum;

		for (auto [src, dst] : sides)
		{
			for (auto blendMode : magic_enum::enum_values<MaterialBlendMode>())
			{
				const auto& meshes = src->Get(blendMode);
				auto& datas = dst->BlendModes[uint32_t(blendMode)];

				Prepare(cmd, meshes, ctx.bSkeletal, datas);
				Cull_Internal(ctx, datas, CullTarget{ .Result = datas.Result, .Instances = output->InstanceBuffer }, meshes.DrawCallsCount, pushData);
			}
		}

		cmd->TransitionLayout(origInstanceBuffer, BufferLayoutType::StorageBuffer, origIvbLayout);
		// Static meshes read instances as per-instance vertex attributes. Skeletal meshes read them from a storage buffer in the vertex shader
		cmd->TransitionLayout(output->InstanceBuffer, BufferLayoutType::StorageBuffer, BufferReadAccess::Vertex | BufferReadAccess::NonPixelShaderRead);
	}

	// @numRegions. Total number of instance regions that `views` use
	static void CullShadowCasterMeshes(const CullContext& ctx, const Ref<Buffer>& viewsBuffer, const Ref<Buffer>& viewRegionsBuffer, uint32_t numViews, uint32_t numRegions, bool bTranslucentCasters)
	{
		const auto& cmd = ctx.Cmd;
		FrustumCulledMeshes& output = ctx.Output;

		// The region of each view has to be able to hold all source instances
		const uint32_t instancesPerView = ctx.NumSourceInstances;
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

		for (FrustumCulledMeshes::PerSideData* side : { &output.SingleSided, &output.DoubleSided })
		{
			for (uint32_t blendMode = 0; blendMode < (uint32_t)side->BlendModes.size(); ++blendMode)
			{
				if (!bTranslucentCasters && blendMode == uint32_t(MaterialBlendMode::Translucent))
					continue;

				auto& data = side->BlendModes[blendMode];
				const CullTarget target{ .Result = data.ShadowResult, .Instances = output.ShadowInstanceBuffer, .ViewRegions = &viewRegionsBuffer, .Views = &viewsBuffer, .NumViews = numViews };
				Cull_Internal(ctx, data, target, data.Result.MaxDrawCalls, pushData);
			}
		}

		cmd->TransitionLayout(ctx.SourceInstances, BufferLayoutType::StorageBuffer, origIvbLayout);
		// Static meshes read instances as per-instance vertex attributes. Skeletal meshes read them from a storage buffer in the vertex shader
		cmd->TransitionLayout(output.ShadowInstanceBuffer, BufferLayoutType::StorageBuffer, BufferReadAccess::Vertex | BufferReadAccess::NonPixelShaderRead);
	}

	FrustumCullingTask::FrustumCullingTask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		PipelineComputeState state{};
		state.ComputeShader = Shader::Create("frustum_culling.comp", ShaderType::Compute);
		m_StaticFrustumCulling = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling.comp", ShaderType::Compute, { {"EG_SKELETAL", {}} });
		m_SkeletalFrustumCulling = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling.comp", ShaderType::Compute, { {"EG_SHADOW_CULLING", {}} });
		m_StaticShadowCulling = PipelineCompute::Create(state);

		state.ComputeShader = Shader::Create("frustum_culling.comp", ShaderType::Compute, { {"EG_SKELETAL", {}}, {"EG_SHADOW_CULLING", {}} });
		m_SkeletalShadowCulling = PipelineCompute::Create(state);

		BufferSpecifications viewsSpecs{};
		viewsSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;
		viewsSpecs.Size = 16 * sizeof(ShadowCullingView);
		viewsSpecs.Layout = BufferLayoutType::StorageBuffer;
		m_ShadowCullingViewsBuffer = Buffer::Create(viewsSpecs, "FrustumCulling_ShadowCullingViews");

		viewsSpecs.Size = 16 * sizeof(uint32_t);
		m_ShadowCullingViewRegionsBuffer = Buffer::Create(viewsSpecs, "FrustumCulling_ShadowCullingViewRegions");

		m_CulledStaticMeshes.Init(false);
		m_CulledSkeletalMeshes.Init(true);
	}

	void FrustumCullingTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Meshes");
		EG_CPU_TIMING_SCOPED("Frustum Culling Meshes");

		{
			EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Meshes. Static Meshes");
			EG_CPU_TIMING_SCOPED("Frustum Culling Meshes. Static Meshes");
			CullMeshes(MakeStaticMeshesContext(cmd, m_StaticFrustumCulling, m_Renderer, m_CulledStaticMeshes));
		}
		{
			EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Meshes. Skeletal Meshes");
			EG_CPU_TIMING_SCOPED("Frustum Culling Meshes. Skeletal Meshes");
			CullMeshes(MakeSkeletalMeshesContext(cmd, m_SkeletalFrustumCulling, m_Renderer, m_CulledSkeletalMeshes));
		}

		m_PreparedFrame = RenderManager::GetFrameNumber_RT();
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
			CullShadowCasterMeshes(MakeStaticMeshesContext(cmd, m_StaticShadowCulling, m_Renderer, m_CulledStaticMeshes), m_ShadowCullingViewsBuffer, m_ShadowCullingViewRegionsBuffer, numViews, numRegions, bTranslucentCasters);
		}
		{
			EG_GPU_TIMING_SCOPED(cmd, "Frustum Culling Shadow Casters. Skeletal Meshes");
			EG_CPU_TIMING_SCOPED("Frustum Culling Shadow Casters. Skeletal Meshes");
			CullShadowCasterMeshes(MakeSkeletalMeshesContext(cmd, m_SkeletalShadowCulling, m_Renderer, m_CulledSkeletalMeshes), m_ShadowCullingViewsBuffer, m_ShadowCullingViewRegionsBuffer, numViews, numRegions, bTranslucentCasters);
		}
	}

	void FrustumCulledMeshes::PerSideData::Data::Init(bool bSkeletalMeshes)
	{
		Result.Init();
		ShadowResult.Init();

		constexpr uint32_t reserveCount = 100;

		BufferSpecifications specs{};
		specs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;
		specs.Size = reserveCount * sizeof(MeshData);
		specs.Layout = BufferLayoutType::StorageBuffer;
		MeshDatasBuffer = Buffer::Create(specs, "FrustumCulling_MeshesData");

		specs.Size = reserveCount * sizeof(MeshDrawData::MaterialData);
		MeshMaterialsDatasBuffer = Buffer::Create(specs, "FrustumCulling_MaterialsData");

		MeshDatas.reserve(reserveCount);
		MeshMaterialData.reserve(reserveCount);

		if (bSkeletalMeshes)
		{
			specs.Size = reserveCount * sizeof(SkeletalPushData);
			SkeletalPushDatasBuffer = Buffer::Create(specs, "FrustumCulling_SkeletalPushData");

			SkeletalPushDatas.reserve(reserveCount);
		}
	}

	void FrustumCullingResult::Init()
	{
		BufferSpecifications specs{};
		specs.Usage = BufferUsage::StorageBuffer | BufferUsage::IndirectBuffer | BufferUsage::TransferDst;
		specs.Size = sizeof(uint32_t);
		specs.Layout = BufferLayoutType::StorageBuffer;
		DrawCountBuffer = Buffer::Create(specs, "FrustumCulling_DrawCount");

		specs.Size = 100 * sizeof(DrawIndexedIndirectCommand);
		IndirectArgsBuffer = Buffer::Create(specs, "FrustumCulling_IndirectArgs");
	}
}
