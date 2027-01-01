#include "egpch.h"
#include "SceneRenderer.h"
#include "RenderManager.h"
#include "Eagle/Renderer/VidWrappers/StagingManager.h"

#include "VidWrappers/RenderCommandManager.h"

#include "Tasks/BloomPassTask.h" 
#include "Tasks/SkyboxPassTask.h" 
#include "Tasks/SkyLightTask.h"
#include "Tasks/PostprocessingPassTask.h" 
#include "Tasks/GridTask.h" 
#include "Tasks/TransparencyTask.h"
#include "Tasks/RenderSkeletalMeshesTask.h"
#include "Tasks/RenderMeshesTask.h"
#include "Tasks/RenderSpritesTask.h"
#include "Tasks/TAATask.h"
#include "Tasks/MSAATask.h"
#include "Tasks/FXAATask.h"
#include "Tasks/VolumetricLightTask.h"
#include "Tasks/DOFTask.h"
#include "Tasks/MotionBlurTask.h"
#include "Tasks/ScreenSpaceReflectionsTask.h"
#include "Tasks/ParticleSystemTask.h"
#include "Tasks/HZBTask.h"
#include "Tasks/RenderLinesTask.h"
#include "Tasks/RenderLines2DTask.h"
#include "Tasks/RenderTrianglesTask.h"
#include "Tasks/RenderBillboardsTask.h"
#include "Tasks/ShadowPassTask.h"
#include "Tasks/PBRPassTask.h"
#include "Tasks/RenderTextUnlitTask.h"
#include "Tasks/RenderTextLitTask.h"
#include "Tasks/RenderText2DTask.h"
#include "Tasks/RenderImages2DTask.h"
#include "Tasks/RenderDecalsTask.h"
#include "Tasks/SSAOTask.h"
#include "Tasks/GTAOTask.h"
#include "Tasks/FogPassTask.h"
#include "Tasks/ScreenSpaceShadowsTask.h"
#include "Tasks/OutlineTask.h"

#include "Eagle/Debug/CPUTimings.h" 
#include "Eagle/Debug/GPUTimings.h"

#include "Eagle/Components/Components.h"
#include "Eagle/Camera/Camera.h"

namespace Eagle
{
	static glm::uvec3 GetHZBSize(const glm::uvec3& size)
	{
		return glm::max(size / 2u, glm::uvec3(1u));
	}

	template <typename TaskClass, typename Task, typename... Args>
	static void InitOptionalTask(Ref<Task>& task, const SceneRendererSettings& settings, bool bEnabled, Args&&... args)
	{
		if (task)
		{
			if (!bEnabled)
				task.reset(); // Deallocating task
			else
				task->InitWithOptions(settings);
		}
		else if (bEnabled)
		{
			task = MakeRef<TaskClass>(std::forward<Args>(args)...);
			task->InitWithOptions(settings);
		}
	}

	SceneRenderer::SceneRenderer(const glm::uvec2 size, const SceneRendererSettings& options)
		: m_Size(size)
	{
		SetOptions(options);

		m_PickRequests.reserve(s_MaxPickRequests - 1);
		m_PickResults.reserve(s_MaxPickRequests);
		m_Options_RT = m_EffectiveOptions;

		{
			BufferSpecifications cameraViewDataBufferSpecs;
			cameraViewDataBufferSpecs.Size = sizeof(CameraData);
			cameraViewDataBufferSpecs.Usage = BufferUsage::UniformBuffer | BufferUsage::TransferDst;
			cameraViewDataBufferSpecs.Layout = BufferReadAccess::Uniform;
			m_CameraDataBuffer = Buffer::Create(cameraViewDataBufferSpecs, "Scene Renderer/Camera Data");
		}

		m_FinalImage = Image::Create(GetOutputImageSpecs(), "Render Targets/Output (LDR)");

		ImageSpecifications colorSpecs;
		colorSpecs.Format = ImageFormat::R11G11B10_Float;
		colorSpecs.Layout = ImageLayoutType::RenderTarget;
		colorSpecs.Size = { m_Size.x, m_Size.y, 1 };
		colorSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::Storage | ImageUsage::TransferSrc | ImageUsage::TransferDst;
		colorSpecs.MipsCount = UINT_MAX;
		m_HDRRTImage = Image::Create(colorSpecs, "Render Targets/HDR");

		m_GBuffer.Init({ m_Size, 1 });
		m_GBuffer.InitOptional(m_Options.InternalState, glm::uvec3(m_Size, 1u));
		// Create tasks
		m_SkinCacheTask = MakeRef<SkinCacheTask>(*this);
		m_MeshCullingTask = MakeRef<MeshCullingTask>(*this);
		m_LightCullingTask = MakeRef<LightCullingTask>(*this);
		m_RenderMeshesTask = MakeRef<RenderMeshesTask>(*this);
		m_RenderSkeletalMeshesTask = MakeRef<RenderSkeletalMeshesTask>(*this);
		m_RenderSpritesTask = MakeRef<RenderSpritesTask>(*this);
		m_RenderDecalsTask = MakeRef<RenderDecalsTask>(*this);
		m_LightsManagerTask = MakeRef<LightsManagerTask>(*this);
		m_GeometryManagerTask = MakeRef<GeometryManagerTask>(*this);
		m_RenderLinesTask = MakeRef<RenderLinesTask>(*this);
		m_RenderLines2DTask = MakeRef<RenderLines2DTask>(*this);
		m_RenderTrianglesTask = MakeRef<RenderTrianglesTask>(*this);
		m_RenderBillboardsTask = MakeRef<RenderBillboardsTask>(*this);
		m_RenderLitTextTask = MakeRef<RenderTextLitTask>(*this);
		m_RenderUnlitTextTask = MakeRef<RenderTextUnlitTask>(*this);
		m_PBRPassTask = MakeRef<PBRPassTask>(*this);
		m_ShadowPassTask = MakeRef<ShadowPassTask>(*this);
		m_SkyboxPassTask = MakeRef<SkyboxPassTask>(*this);
		m_PostProcessingPassTask = MakeRef<PostprocessingPassTask>(*this);
		m_GridTask = MakeRef<GridTask>(*this);
		m_TransparencyTask = MakeRef<TransparencyTask>(*this);
		m_Text2DTask = MakeRef<RenderText2DTask>(*this);
		m_Images2DTask = MakeRef<RenderImages2DTask>(*this);
		m_DOFTask = MakeRef<DOFTask>(*this);
		m_ParticleTask = MakeRef<ParticleSystemTask>(*this);
		m_ScreenSpaceShadows = MakeRef<ScreenSpaceShadowsTask>(*this);
		m_OutlineTask = MakeRef<OutlineTask>(*this);
		
		InitOptionalTask<BloomPassTask>(m_BloomTask, options, options.BloomSettings.bEnable, *this);
		InitOptionalTask<SSAOTask>(m_SSAOTask, options, options.AO == AmbientOcclusion::SSAO, *this);
		InitOptionalTask<GTAOTask>(m_GTAOTask, options, options.AO == AmbientOcclusion::GTAO, *this);
		InitOptionalTask<TAATask>(m_TAATask, options, options.AA == AAMethod::TAA, *this);
		InitOptionalTask<MSAATask>(m_MSAATask, options, options.AA == AAMethod::MSAA, *this);
		InitOptionalTask<FXAATask>(m_FXAATask, options, options.AA == AAMethod::FXAA, *this);
		InitOptionalTask<VolumetricLightTask>(m_VolumetricTask, options, options.VolumetricSettings.bEnable, *this);
		InitOptionalTask<FogPassTask>(m_FogTask, options, options.FogSettings.bEnable, *this);
		InitOptionalTask<MotionBlurTask>(m_MotionBlurTask, options, options.MotionBlur.bEnable, *this);
		InitOptionalTask<ScreenSpaceReflectionsTask>(m_ScreenSpaceReflectionsTask, options, options.ScreenSpaceReflections.bEnable, *this);
		InitOptionalTask<HZBTask>(m_HZBMinTask, options, m_Options.InternalState.bGenerateHZBMin, *this, HZBReductionMode::Min);

		InitWithOptions();
	}

	void SceneRenderer::Render(Timestep ts, float gameTimeScale, const Camera* camera, const glm::mat4& viewMat, glm::vec3 viewPosition, glm::vec3 viewDirection)
	{
		EG_ASSERT(camera);
		gameTimeScale = glm::max(gameTimeScale, 0.f);

		// Make sure the slot we're about to reuse has been consumed
		ResolveObjectPicking();

		// Object picking requests
		const uint32_t pickSlotIndex = RenderManager::GetCurrentFrameIndex_CPU();
		std::array<glm::ivec2, s_MaxPickRequests> pickCoords{};
		uint32_t pickCoordsCount = 0;
		if (!IsRuntime() || m_EffectiveOptions.bEnableObjectPicking)
		{
			const uint64_t frame = RenderManager::GetFrameNumber_CPU();
			std::erase_if(m_PickRequests, [frame](const PickRequest& r) { return frame - r.LastRequestedFrame > s_PickRequestLifetime; });

			if (m_MousePickCoord)
				pickCoords[pickCoordsCount++] = *m_MousePickCoord;
			for (const auto& request : m_PickRequests)
				pickCoords[pickCoordsCount++] = request.Coord;

			auto& slot = m_PickSlots[pickSlotIndex];
			slot.Coords = pickCoords;
			slot.CoordsCount = pickCoordsCount;
			slot.bHasMouse = m_MousePickCoord.has_value();
			slot.SubmittedFrame = frame;
			slot.bPending = true; // Even if empty, so that the resolve clears stale results (e.g. mouse left the viewport)
		}
		else
		{
			m_PickRequests.clear();
			m_PickResults.clear();
			m_MousePickResult.reset();
		}

		std::vector<glm::mat4> cameraCascadeProjections = std::vector<glm::mat4>(EG_CASCADES_COUNT);
		std::vector<float> cameraCascadeFarPlanes = std::vector<float>(EG_CASCADES_COUNT);

		for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
		{
			cameraCascadeProjections[i] = camera->GetCascadeProjection(i);
			cameraCascadeFarPlanes[i] = camera->GetCascadeFarPlane(i);
		}

		const bool bPerspective = camera->GetProjectionMode() == CameraProjectionMode::Perspective;

		FrameData data{ .View = viewMat, .Proj = camera->GetProjection(), .ViewPosition = viewPosition, .ViewDirection = viewDirection, .bRenderGrid = m_bGridEnabled, .Options = m_EffectiveOptions,
			.CascadeProjections = std::move(cameraCascadeProjections), .CascadeFarPlanes = std::move(cameraCascadeFarPlanes), .ShadowDistance = camera->GetShadowFarClip(),
			.CascadesSmoothTransitionAlpha = camera->GetCascadesSmoothTransitionAlpha(), .ZNear = camera->GetPerspectiveNearClip(), .ZFar = camera->GetPerspectiveFarClip(),
			.CameraFOV = camera->GetPerspectiveVerticalFOV(), .bProjectionFlipped = camera->IsProjectionFlipped(), .bPerspective = bPerspective,
			.PickCoords = pickCoords, .PickCoordsCount = pickCoordsCount, .PickSlotIndex = pickSlotIndex, .DeltaTime = ts, .GameTimeScale = gameTimeScale };

		RenderManager::Submit([renderer = shared_from_this(), data = std::move(data)](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->Render_RT(cmd, data);
		});
	}

	void SceneRenderer::Render_RT(const Ref<CommandBuffer>& cmd, FrameData& data)
	{
		m_DeltaTime = data.DeltaTime;
		m_GameTimeScale = data.GameTimeScale;
		m_bProjectionFlipped = data.bProjectionFlipped;
		m_ZNear = data.ZNear;
		m_ZFar = data.ZFar;
		m_CameraFOV = data.CameraFOV;
		m_bPerspectiveCamera = data.bPerspective;
		if (m_Options_RT != data.Options)
		{
			m_Options_RT = data.Options;
			InitWithOptions();
		}
		if (m_Options_RT.InternalState.bGenerateHZBMin)
		{
			if (!m_HZBMinTask)
			{
				m_HZBMinTask = MakeRef<HZBTask>(*this, HZBReductionMode::Min);
			}
		}
		else
		{
			m_HZBMinTask.reset();
		}
		m_Options_RT.InternalState.CascadesSmoothTransitionAlpha = data.CascadesSmoothTransitionAlpha;

		m_Stats[m_FrameIndex] = RenderStats();
		m_PreparedGeometry = DepthPrepassGeometry::None;

		m_PrevView = m_CameraMatrices.View;
		m_PrevProjection = m_CameraMatrices.Proj;
		m_PrevViewProjection = m_CameraMatrices.ViewProj;

		m_CameraMatrices.PrevProjUnjittered = m_CameraMatrices.ProjUnjittered;
		m_CameraMatrices.ProjUnjittered = data.Proj;
		m_CameraMatrices.PrevViewProjUnjittered = m_CameraMatrices.ViewProjUnjittered;
		m_CameraMatrices.ViewProjUnjittered = data.Proj * data.View;

		if (data.Options.InternalState.bJitter)
		{
			// The range of numbers from Halton sequence is between 0 to 1.
			// In order to use these numbers as offset for jittering,
			// we need to adjust the range so that the positions are jittered both in positive and negative directions and are not jittered more than the size
			glm::vec2 jitter = RenderManager::GetHalton();
			jitter = (2.0f * (jitter - 0.5f) / glm::vec2(m_Size));

			data.Proj[2][0] += jitter.x;
			data.Proj[2][1] += jitter.y;
		}

		m_CameraMatrices.View = data.View;
		m_CameraMatrices.Proj = data.Proj;
		m_CameraMatrices.ViewProj = m_CameraMatrices.Proj * m_CameraMatrices.View;
		m_CameraMatrices.InvViewProj = glm::inverse(m_CameraMatrices.ViewProj);
		m_CameraMatrices.PrevViewProj = m_PrevViewProjection;
		m_CameraMatrices.InvProj = glm::inverse(m_CameraMatrices.Proj);
		m_CameraMatrices.PrevProj = m_PrevProjection;
		m_CameraMatrices.PrevView = m_PrevView;
		if (!m_bHasPrevCameraMatrices)
		{
			CameraData& matrices = m_CameraMatrices;
			m_PrevView = matrices.PrevView = matrices.View;
			m_PrevProjection = matrices.PrevProj = matrices.Proj;
			m_PrevViewProjection = matrices.PrevViewProj = matrices.ViewProj;
			matrices.PrevProjUnjittered = matrices.ProjUnjittered;
			matrices.PrevViewProjUnjittered = matrices.ViewProjUnjittered;
			m_bHasPrevCameraMatrices = true;
		}
		cmd->Write(m_CameraDataBuffer, &m_CameraMatrices, sizeof(CameraData), 0, m_CameraDataBuffer->GetLayout(), BufferReadAccess::Uniform);

		m_ViewPos = data.ViewPosition;
		m_ViewDir = data.ViewDirection;
		m_CameraCascadeProjections = std::move(data.CascadeProjections);
		m_CameraCascadeFarPlanes = std::move(data.CascadeFarPlanes);
		m_MaxShadowDistance = data.ShadowDistance;

		const bool bDebugCulling = m_bUseDebugCullingFrustum;
		if (m_bUseDebugCullingFrustum)
		{
			m_CullingData = m_DebugCullingData;
			m_bUseDebugCullingFrustum = false;
		}
		else
		{
			const auto& size = m_Size;
			const float aspectRatio = float(size.x) / size.y;
			m_CullingData.Frustum = CalculateFrustum(data.ZNear, data.ZFar, data.CameraFOV, aspectRatio);
			m_CullingData.View = m_CameraMatrices.View;
			m_CullingData.Proj = m_CameraMatrices.Proj;
			m_CullingData.InvProj = m_CameraMatrices.InvProj;
			m_CullingData.Position = data.ViewPosition;
		}
		UpdateDebugCulling(cmd, bDebugCulling);

		cmd->TransitionLayout(m_FinalImage, m_FinalImage->GetLayout(), ImageLayoutType::RenderTarget);
		{
			EG_GPU_TIMING_SCOPED(cmd, "Clearing Render Targets");
			EG_CPU_TIMING_SCOPED("Clearing Render Targets");

			cmd->ClearColorImage(m_HDRRTImage, glm::vec4(0), m_HDRRTImage->GetLayout(), m_HDRRTImage->GetLayout());
			m_GBuffer.Clear(cmd);
			if (m_DebugCullingDepth)
				cmd->ClearDepthStencilImage(m_DebugCullingDepth, 0.f, 0, m_DebugCullingDepth->GetLayout(), ImageLayoutType::DepthStencilWrite);
		}

		UpdateSkyLight(cmd);
		m_LightsManagerTask->RecordCommandBuffer(cmd);
		m_GeometryManagerTask->RecordCommandBuffer(cmd);
		m_SkinCacheTask->RecordCommandBuffer(cmd);
		m_MeshCullingTask->RecordCommandBuffer(cmd);
		m_PreparedGeometry |= DepthPrepassGeometry::Meshes | DepthPrepassGeometry::Sprites | DepthPrepassGeometry::LitTexts | DepthPrepassGeometry::UnlitTexts;

		// With occlusion culling, the meshes are rendered in two passes. The first pass renders the meshes that were visible in the last frame
		if (m_DepthPrepassTask)
			m_DepthPrepassTask->Render(cmd, CullingPass::First);
		m_RenderMeshesTask->Render(cmd, CullingPass::First);
		m_RenderSpritesTask->RecordCommandBuffer(cmd);
		m_RenderSkeletalMeshesTask->Render(cmd, CullingPass::First);
		m_RenderLitTextTask->RecordCommandBuffer(cmd);
		if (m_DebugCullingDepthPrepassTask)
			m_DebugCullingDepthPrepassTask->Render(cmd, CullingPass::First);

		// The second pass renders the meshes that became visible. They're culled against the HZB built from the first pass
		const bool bOcclusionCulling = m_Options_RT.bOcclusionCulling;
		if (bOcclusionCulling)
		{
			m_HZBMinTask->RecordCommandBuffer(cmd);
			m_MeshCullingTask->CullSecondPass(cmd);
			if (m_DepthPrepassTask)
				m_DepthPrepassTask->Render(cmd, CullingPass::Second);
			m_RenderMeshesTask->Render(cmd, CullingPass::Second);
			m_RenderSkeletalMeshesTask->Render(cmd, CullingPass::Second);
			if (m_DebugCullingDepthPrepassTask)
				m_DebugCullingDepthPrepassTask->Render(cmd, CullingPass::Second);
		}

		m_RenderDecalsTask->RecordCommandBuffer(cmd);
		if (m_HZBMinTask)
			m_HZBMinTask->RecordCommandBuffer(cmd);

		m_LightCullingTask->RecordCommandBuffer(cmd);
		m_ShadowPassTask->RecordCommandBuffer(cmd);
		m_ScreenSpaceShadows->RecordCommandBuffer(cmd);

		if (m_Options_RT.AO == AmbientOcclusion::SSAO)
			m_SSAOTask->RecordCommandBuffer(cmd);
		else if (m_Options_RT.AO == AmbientOcclusion::GTAO)
			m_GTAOTask->RecordCommandBuffer(cmd);

		m_PBRPassTask->RecordCommandBuffer(cmd);

		if (IsSkyboxEnabled() && IsRenderSkyboxEnabled())
			m_SkyboxPassTask->RecordCommandBuffer(cmd);

		// Before the forward geometry, since it doesn't write GBuffer material data that SSR composites with.
		// TODO v0.7: Particle reflections in SSR pass?
		if (m_ScreenSpaceReflectionsTask)
			m_ScreenSpaceReflectionsTask->RecordCommandBuffer(cmd);

		m_RenderBillboardsTask->RecordCommandBuffer(cmd);
		m_PreparedGeometry |= DepthPrepassGeometry::Billboards;
		m_RenderUnlitTextTask->RecordCommandBuffer(cmd);

		{
			EG_GPU_TIMING_SCOPED(cmd, "Particle System");
			EG_CPU_TIMING_SCOPED("Particle System");
			m_ParticleTask->Simulate(cmd);
			m_PreparedGeometry |= DepthPrepassGeometry::Particles;

			m_ParticleTask->DrawOpaque(cmd);
		}

		if (m_Options_RT.FogSettings.bEnable)
			m_FogTask->RecordCommandBuffer(cmd);

		if (m_Options_RT.VolumetricSettings.bEnable)
			m_VolumetricTask->RecordCommandBuffer(cmd);

		// Triangles first, so that lines (for example, the edges of a nav mesh) are drawn over the translucent ones
		m_RenderTrianglesTask->RecordCommandBuffer(cmd);
		m_RenderLinesTask->RecordCommandBuffer(cmd);
		m_PreparedGeometry |= DepthPrepassGeometry::DebugGeometry;

		m_TransparencyTask->RecordCommandBuffer(cmd);
		{
			EG_GPU_TIMING_SCOPED(cmd, "Particle System");
			EG_CPU_TIMING_SCOPED("Particle System");
			m_ParticleTask->DrawTranslucent(cmd);
		}
		m_DOFTask->RecordCommandBuffer(cmd);

		if (m_Options_RT.AA == AAMethod::TAA)
			m_TAATask->RecordCommandBuffer(cmd);

		if (m_MotionBlurTask)
			m_MotionBlurTask->RecordCommandBuffer(cmd);

		if (m_Options_RT.BloomSettings.bEnable)
			m_BloomTask->RecordCommandBuffer(cmd);
		m_PostProcessingPassTask->RecordCommandBuffer(cmd);

		if (m_Options_RT.AA == AAMethod::FXAA)
			m_FXAATask->RecordCommandBuffer(cmd);
		else if (m_Options_RT.AA == AAMethod::MSAA)
			m_MSAATask->RecordCommandBuffer(cmd);

		if (data.bRenderGrid)
			m_GridTask->RecordCommandBuffer(cmd);

		m_Images2DTask->RecordCommandBuffer(cmd);
		m_Text2DTask->RecordCommandBuffer(cmd);
		m_RenderLines2DTask->RecordCommandBuffer(cmd);

		m_OutlineTask->RecordCommandBuffer(cmd);

		cmd->TransitionLayout(m_FinalImage, m_FinalImage->GetLayout(), ImageReadAccess::PixelShaderRead);
		m_GBuffer.PrepareForReading(cmd);

		// Object picking: copy only the requested pixels instead of the whole image
		if (data.PickCoordsCount > 0)
		{
			EG_GPU_TIMING_SCOPED(cmd, "ObjectID readback");
			EG_CPU_TIMING_SCOPED("ObjectID readback");

			auto& readback = m_PickSlots[data.PickSlotIndex].Readback;
			if (!readback)
			{
				BufferSpecifications specs;
				specs.Size = s_MaxPickRequests * sizeof(int32_t);
				specs.Usage = BufferUsage::TransferDst;
				specs.MemoryType = MemoryType::GpuToCpu;
				readback = Buffer::Create(specs, "Scene Renderer/Object ID Readback");
			}

			const auto& objectID = m_GBuffer.ObjectID;
			const glm::ivec2 maxCoord = glm::ivec2(glm::uvec2(objectID->GetSize())) - 1;

			std::array<BufferImageCopy, s_MaxPickRequests> regions;
			for (uint32_t i = 0; i < data.PickCoordsCount; ++i)
			{
				regions[i].BufferOffset = i * sizeof(int32_t);
				regions[i].ImageOffset = glm::ivec3(glm::clamp(data.PickCoords[i], glm::ivec2(0), maxCoord), 0);
				regions[i].ImageExtent = glm::uvec3(1u);
			}

			const ImageLayout objectIDLayout = objectID->GetLayout();
			cmd->TransitionLayout(objectID, objectIDLayout, ImageReadAccess::CopySource);
			cmd->TransitionLayout(readback, readback->GetLayout(), BufferLayoutType::CopyDest);
			cmd->CopyImageToBuffer(objectID, readback, std::span<const BufferImageCopy>(regions.data(), data.PickCoordsCount));
			cmd->TransitionLayout(readback, BufferLayoutType::CopyDest, BufferReadAccess::Host);
			cmd->TransitionLayout(objectID, ImageReadAccess::CopySource, objectIDLayout);
		}

		if (Application::IsGame())
			RenderManager::SetPresentImage(m_FinalImage);

		m_Stats_MT = m_Stats[m_FrameIndex];
		m_FrameIndex = (m_FrameIndex + 1) % RendererConfig::FramesInFlight;
	}

	void SceneRenderer::ResolveObjectPicking()
	{
		auto& slot = m_PickSlots[RenderManager::GetCurrentFrameIndex_CPU()];
		if (!slot.bPending)
			return;

		slot.bPending = false;

		if (RenderManager::GetFrameNumber_CPU() - slot.SubmittedFrame > RendererConfig::FramesInFlight)
			return;

		m_MousePickResult.reset();
		m_PickResults.clear();
		if (slot.CoordsCount == 0 || !slot.Readback)
			return;

		const int32_t* ids = (const int32_t*)slot.Readback->Map();

		uint32_t i = 0;
		if (slot.bHasMouse)
		{
			m_MousePickResult = PickResult{ slot.Coords[i], ids[i], slot.SubmittedFrame };
			++i;
		}

		for (; i < slot.CoordsCount; ++i)
			m_PickResults.push_back({ slot.Coords[i], ids[i], slot.SubmittedFrame });

		slot.Readback->Unmap();
	}

	const Ref<Buffer>& SceneRenderer::GetExposureBuffer() const
	{
		return m_PostProcessingPassTask->GetExposureBuffer();
	}

	bool SceneRenderer::GetObjectIDUnderMouse(int32_t& outObjectID) const
	{
		if (!m_MousePickResult)
			return false;

		outObjectID = m_MousePickResult->ObjectID;
		return true;
	}

	bool SceneRenderer::GetObjectIDAt(glm::ivec2 coord, int32_t& outObjectID)
	{
		if (m_MousePickCoord && *m_MousePickCoord == coord)
			return GetObjectIDUnderMouse(outObjectID);

		RequestPick(coord);

		auto resultIt = std::find_if(m_PickResults.begin(), m_PickResults.end(), [coord](const PickResult& r) { return r.Coord == coord; });
		if (resultIt == m_PickResults.end())
			return false;

		outObjectID = resultIt->ObjectID;
		return true;
	}

	bool SceneRenderer::GetObjectIDAtSince(glm::ivec2 coord, uint64_t minFrame, int32_t& outObjectID)
	{
		auto IsMatch = [coord, minFrame](const PickResult& r) { return r.Coord == coord && r.Frame >= minFrame; };
		if (m_MousePickResult && IsMatch(*m_MousePickResult))
		{
			outObjectID = m_MousePickResult->ObjectID;
			return true;
		}

		auto resultIt = std::find_if(m_PickResults.begin(), m_PickResults.end(), IsMatch);
		if (resultIt != m_PickResults.end())
		{
			outObjectID = resultIt->ObjectID;
			return true;
		}

		RequestPick(coord);

		return false;
	}

	void SceneRenderer::RequestPick(glm::ivec2 coord)
	{
		const uint64_t frame = RenderManager::GetFrameNumber_CPU();
		auto requestIt = std::find_if(m_PickRequests.begin(), m_PickRequests.end(), [coord](const PickRequest& r) { return r.Coord == coord; });
		if (requestIt != m_PickRequests.end())
			requestIt->LastRequestedFrame = frame;
		else if (m_PickRequests.size() < s_MaxPickRequests - 1) // -1 for the mouse
			m_PickRequests.push_back({ coord, frame });
	}

	void SceneRenderer::SetProjectUIScaleSettings(const UIScaleSettings& settings)
	{
		m_ProjectUIScaleSettings = settings;
		ApplyUIScaleSettings();
	}

	void SceneRenderer::SetUIScaleSettingsOverride(const std::optional<UIScaleSettings>& settings)
	{
		m_UIScaleSettingsOverride = settings;
		ApplyUIScaleSettings();
	}

	void SceneRenderer::ApplyUIScaleSettings()
	{
		RenderManager::Submit([renderer = shared_from_this(), settings = GetUIScaleSettings()](const Ref<CommandBuffer>&)
		{
			renderer->m_UIScaleSettings_RT = settings;
		});
	}

	void SceneRenderer::SetOutputImage(const Ref<Image>& image)
	{
		RenderManager::Submit([renderer = shared_from_this(), image](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->m_FinalImage = image;
		});
	}

	ImageSpecifications SceneRenderer::GetOutputImageSpecs() const
	{
		ImageSpecifications specs;
		specs.Format = ImageFormat::R8G8B8A8_UNorm;
		specs.Layout = ImageLayoutType::RenderTarget;
		specs.Size = { m_Size.x, m_Size.y, 1 };
		specs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::Storage | ImageUsage::TransferSrc | ImageUsage::TransferDst;

		return specs;
	}

	void SceneRenderer::AddParticleSystem(const ParticleSystemComponent& system, float timeScale)
	{
		m_ParticleTask->AddParticleSystem(system, timeScale);
	}

	void SceneRenderer::UpdateParticleSystem(const ParticleSystemComponent& system)
	{
		m_ParticleTask->UpdateParticleSystem(system);
	}

	void SceneRenderer::RemoveParticleSystem(const ParticleSystemComponent& system, bool bForceImmediateRemoval)
	{
		m_ParticleTask->RemoveParticleSystem(system, bForceImmediateRemoval);
	}

	void SceneRenderer::UpdateParticleTransforms(const std::unordered_set<const ParticleSystemComponent*>& systems)
	{
		m_ParticleTask->UpdateTransforms(systems);
	}

	void SceneRenderer::RemoveAllParticleSystems()
	{
		m_ParticleTask->RemoveAllParticleSystems();
	}

	void SceneRenderer::SetParticleTimeScales(std::vector<std::pair<GUID, float>>&& systemTimeScales)
	{
		m_ParticleTask->SetTimeScales(std::move(systemTimeScales));
	}

	void SceneRenderer::SetOutlines(ankerl::unordered_dense::map<uint32_t, OutlineSettings> outlines)
	{
		RenderManager::Submit([task = m_OutlineTask, outlines = std::move(outlines)](const Ref<CommandBuffer>&) mutable
		{
			task->SetOutlines(std::move(outlines));
		});
	}

	void SceneRenderer::SetSkyLight(const std::optional<SkyLightSettings>& skyLight)
	{
		RenderManager::Submit([renderer = shared_from_this(), skyLight](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->m_bSkyboxEnabled = skyLight.has_value();
			if (skyLight)
				renderer->m_SkyLight = *skyLight;
		});
	}

	void SceneRenderer::UpdateSkyLight(const Ref<CommandBuffer>& cmd)
	{
		if (!IsSkyUsed())
		{
			m_SkyLightTask.reset();
			return;
		}

		// The noise of the clouds is 3D and they are its horizontal slice, so moving it vertically changes their shape
		constexpr float metersToNoise = 0.7f / (EG_SKY_CLOUDS_RADIUS - EG_SKY_PLANET_RADIUS); // 0.7 is the scale of cumulus clouds in the shader
		constexpr float changeSpeed = 10.f; // In m/s
		const SkySettings& sky = GetSkySettings();
		const float windDirection = glm::radians(sky.WindDirection);
		const glm::vec3 velocity = glm::vec3(glm::cos(windDirection) * sky.WindSpeed, changeSpeed * sky.CloudsChangeSpeed, glm::sin(windDirection) * sky.WindSpeed);
		m_CloudsOffset -= velocity * metersToNoise * GetGameDeltaTime_RT();

		if (!m_SkyLightTask)
			m_SkyLightTask = MakeRef<SkyLightTask>(*this);
		m_SkyLightTask->RecordCommandBuffer(cmd);
	}

	IBL::Images SceneRenderer::GetIBL() const
	{
		if (m_SkyLightTask)
			return m_SkyLightTask->GetIBL();

		const auto& iblAsset = GetSkybox();
		const bool bHasIBL = IsSkyboxEnabled() && iblAsset && iblAsset->GetTexture()->IsLoaded();
		const auto& ibl = bHasIBL ? iblAsset->GetTexture() : RenderManager::GetDummyIBL();
		return { ibl->GetIrradianceImage(), ibl->GetPrefilterImage(), ibl->GetPrefilterImageSampler(), bHasIBL };
	}

	void SceneRenderer::SetOptions(const SceneRendererSettings& options)
	{
		m_Options = options;
		m_Options.ScreenSpaceShadows.Validate();
		RecalculateOptions();
	}

	void SceneRenderer::SetPostProcessOverride(const GUID& owner, const PostProcessOverride& postProcess)
	{
		if (m_PostProcessOverrideOwner == owner && m_PostProcessOverride == postProcess)
			return;

		m_PostProcessOverrideOwner = owner;
		m_PostProcessOverride = postProcess;
		RecalculateOptions();
	}

	void SceneRenderer::ClearPostProcessOverride(const GUID& owner)
	{
		if (m_PostProcessOverrideOwner != owner)
			return;

		ClearPostProcessOverride();
	}

	void SceneRenderer::ClearPostProcessOverride()
	{
		if (m_PostProcessOverride.IsEmpty() && m_PostProcessOverrideOwner.IsNull())
			return;

		m_PostProcessOverride.Clear();
		m_PostProcessOverrideOwner = GUID(0, 0);
		RecalculateOptions();
	}

	void SceneRenderer::RecalculateOptions()
	{
		m_EffectiveOptions = m_Options;
		m_PostProcessOverride.ApplyTo(m_EffectiveOptions);

		const bool bTAAEnabled = m_EffectiveOptions.AA == AAMethod::TAA;
		m_EffectiveOptions.InternalState.bMotionBuffer = bTAAEnabled || m_EffectiveOptions.MotionBlur.bEnable || m_EffectiveOptions.ScreenSpaceReflections.bEnable;
		m_EffectiveOptions.InternalState.bJitter = bTAAEnabled;

		// Particles & meshes occlusion culling. Particles always use it regardless of meshes occlusion culling feature
		m_EffectiveOptions.InternalState.bGenerateHZBMin = true;

		m_Options.InternalState = m_EffectiveOptions.InternalState;
	}

	void SceneRenderer::SetViewportSize(const glm::uvec2 size)
	{
		if (m_Size == size)
			return;

		RenderManager::Wait();
		RenderManager::SetImmediateDeletionMode(true);

		m_Size = glm::max(glm::uvec2(1), size);

		m_FinalImage->Resize({ m_Size, 1 });
		m_HDRRTImage->Resize({ m_Size, 1 });
		m_GBuffer.Resize({ m_Size, 1 });

		// Tasks
		m_LightCullingTask->OnResize(m_Size);
		m_MeshCullingTask->OnResize(m_Size);
		m_SkinCacheTask->OnResize(m_Size);
		m_RenderMeshesTask->OnResize(m_Size);
		m_RenderSkeletalMeshesTask->OnResize(m_Size);
		m_RenderSpritesTask->OnResize(m_Size);
		m_RenderDecalsTask->OnResize(m_Size);
		m_LightsManagerTask->OnResize(m_Size);
		m_RenderLinesTask->OnResize(m_Size);
		m_RenderLines2DTask->OnResize(m_Size);
		m_RenderTrianglesTask->OnResize(m_Size);
		m_RenderBillboardsTask->OnResize(m_Size);
		m_RenderUnlitTextTask->OnResize(m_Size);
		m_RenderLitTextTask->OnResize(m_Size);
		m_Text2DTask->OnResize(m_Size);
		m_Images2DTask->OnResize(m_Size);
		m_PBRPassTask->OnResize(m_Size);
		m_ShadowPassTask->OnResize(m_Size);
		m_ScreenSpaceShadows->OnResize(m_Size);
		m_SkyboxPassTask->OnResize(m_Size);
		m_PostProcessingPassTask->OnResize(m_Size);
		m_GridTask->OnResize(m_Size);
		m_TransparencyTask->OnResize(m_Size);
		m_DOFTask->OnResize(m_Size);
		m_ParticleTask->OnResize(m_Size);
		m_OutlineTask->OnResize(m_Size);

		if (m_BloomTask)
			m_BloomTask->OnResize(m_Size);

		if (m_VolumetricTask)
			m_VolumetricTask->OnResize(m_Size);
		if (m_FogTask)
			m_FogTask->OnResize(m_Size);

		if (m_SSAOTask)
			m_SSAOTask->OnResize(m_Size);
		else if (m_GTAOTask)
			m_GTAOTask->OnResize(m_Size);

		if (m_TAATask)
			m_TAATask->OnResize(m_Size);

		if (m_MSAATask)
			m_MSAATask->OnResize(m_Size);

		if (m_DepthPrepassTask)
			m_DepthPrepassTask->OnResize(m_Size);

		if (m_FXAATask)
			m_FXAATask->OnResize(m_Size);

		if (m_MotionBlurTask)
			m_MotionBlurTask->OnResize(m_Size);

		if (m_ScreenSpaceReflectionsTask)
			m_ScreenSpaceReflectionsTask->OnResize(m_Size);

		if (m_HZBMinTask)
			m_HZBMinTask->OnResize(m_Size);

		if (m_DebugCullingDepth)
		{
			m_DebugCullingDepth->Resize({ m_Size, 1 });
			m_DebugCullingDepthPrepassTask->OnResize(m_Size);
		}

		RenderManager::SetImmediateDeletionMode(false);
		RenderManager::ReleasePendingResources();
		StagingManager::ReleaseBuffers();
	}

	void SceneRenderer::SetMeshesAnimationTransforms(ankerl::unordered_dense::map<uint32_t, std::vector<glm::mat4>>&& transforms)
	{
		RenderManager::Submit([renderer = shared_from_this(), transforms = std::move(transforms)](const Ref<CommandBuffer>&)
		{
			renderer->m_AnimationTransforms = std::move(transforms);
		});
	}

	void SceneRenderer::SetSkeletalParticleAnimationTransforms(ankerl::unordered_dense::map<GUID, ankerl::unordered_dense::map<GUID, std::vector<glm::mat4>>>&& transforms)
	{
		RenderManager::Submit([renderer = shared_from_this(), transforms = std::move(transforms)](const Ref<CommandBuffer>&)
		{
			renderer->m_SkeletalParticlesAnimationTransforms = std::move(transforms);
		});
	}

	void SceneRenderer::SetDebugFrustumCulling(const glm::vec3& cameraPos, const glm::mat4& view, const Camera& camera, float aspectRatio)
	{
		const float fovY = camera.GetPerspectiveVerticalFOV();
		const float nearPlane = camera.GetPerspectiveNearClip();
		const float farPlane = camera.GetPerspectiveFarClip();

		CullingFrustumData data{};
		data.Frustum = CalculateFrustum(nearPlane, farPlane, fovY, aspectRatio);
		data.View = view;
		data.Proj = camera.GetProjection();
		data.InvProj = glm::inverse(data.Proj);
		data.Position = cameraPos;

		RenderManager::Submit([renderer = shared_from_this(), data](const Ref<CommandBuffer>&)
		{
			renderer->m_DebugCullingData = data;
			renderer->m_bUseDebugCullingFrustum = true;
		});
	}

	void SceneRenderer::UpdateDebugCulling(const Ref<CommandBuffer>& cmd, bool bEnable)
	{
		if (!bEnable)
		{
			m_DebugCullingDepthPrepassTask.reset();
			m_DebugCullingDepth.reset();
			m_DebugCullingCameraBuffer.reset();
			return;
		}

		if (!m_DebugCullingDepth)
		{
			m_DebugCullingCameraBuffer = Buffer::Create(m_CameraDataBuffer->GetSpecs(), "Culling/Debug Camera Data");
			m_DebugCullingDepth = Image::Create(m_GBuffer.Depth->GetSpecs(), "Culling/Debug Depth");

			// The same occluders as the GBuffer has, except for texts
			DepthPrepassConfig config;
			config.DebugName = "Debug Culling Depth Prepass";
			config.Depth = m_DebugCullingDepth;
			config.Geometry = DepthPrepassGeometry::Meshes | DepthPrepassGeometry::Sprites;
			config.BlendModes = DepthPrepassBlendMode::Opaque | DepthPrepassBlendMode::Masked;
			config.CameraBuffer = m_DebugCullingCameraBuffer;
			m_DebugCullingDepthPrepassTask = MakeRef<DepthPrepassTask>(*this, config);
		}

		// Unjittered. Previous matrices are the same since there's no history
		CameraData camera{};
		camera.View = camera.PrevView = m_CullingData.View;
		camera.Proj = camera.PrevProj = camera.ProjUnjittered = camera.PrevProjUnjittered = m_CullingData.Proj;
		camera.ViewProj = camera.PrevViewProj = camera.ViewProjUnjittered = camera.PrevViewProjUnjittered = m_CullingData.Proj * m_CullingData.View;
		camera.InvViewProj = glm::inverse(camera.ViewProj);
		camera.InvProj = m_CullingData.InvProj;
		cmd->Write(m_DebugCullingCameraBuffer, &camera, sizeof(CameraData), 0, m_DebugCullingCameraBuffer->GetLayout(), BufferReadAccess::Uniform);
	}

	void SceneRenderer::SetForcedLOD(int32_t lod)
	{
		m_ForcedLOD = glm::max(lod, -1);
		RenderManager::Submit([renderer = shared_from_this(), lod = m_ForcedLOD](const Ref<CommandBuffer>&)
		{
			renderer->m_ForcedLOD_RT = lod;
		});
	}

	void SceneRenderer::InitWithOptions()
	{
		auto& options = m_Options_RT;

		m_GBuffer.InitOptional(options.InternalState, glm::uvec3(m_Size, 1u));
		m_PhotoLinearScale = CalculatePhotoLinearScale(options.PhotoLinearTonemappingParams, options.Gamma);
		m_GeometryManagerTask->InitWithOptions(options);
		m_MeshCullingTask->InitWithOptions(options);
		m_LightsManagerTask->InitWithOptions(options);
		m_LightCullingTask->InitWithOptions(options);
		m_SkinCacheTask->InitWithOptions(options);
		m_RenderMeshesTask->InitWithOptions(options);
		m_RenderSkeletalMeshesTask->InitWithOptions(options);
		m_RenderSpritesTask->InitWithOptions(options);
		m_RenderDecalsTask->InitWithOptions(options);
		m_RenderBillboardsTask->InitWithOptions(options);
		m_RenderLitTextTask->InitWithOptions(options);
		m_RenderUnlitTextTask->InitWithOptions(options);
		m_Text2DTask->InitWithOptions(options);
		m_Images2DTask->InitWithOptions(options);
		m_PBRPassTask->InitWithOptions(options);
		m_SkyboxPassTask->InitWithOptions(options);
		m_RenderLinesTask->InitWithOptions(options);
		m_RenderLines2DTask->InitWithOptions(options);
		m_RenderTrianglesTask->InitWithOptions(options);
		m_PostProcessingPassTask->InitWithOptions(options);
		m_TransparencyTask->InitWithOptions(options);
		m_GridTask->InitWithOptions(options);
		m_ShadowPassTask->InitWithOptions(options);
		m_ScreenSpaceShadows->InitWithOptions(options);
		m_DOFTask->InitWithOptions(options);
		m_ParticleTask->InitWithOptions(options);
		m_OutlineTask->InitWithOptions(options);

		InitOptionalTask<BloomPassTask>(m_BloomTask, options, options.BloomSettings.bEnable, *this);
		InitOptionalTask<SSAOTask>(m_SSAOTask, options, options.AO == AmbientOcclusion::SSAO, *this);
		InitOptionalTask<GTAOTask>(m_GTAOTask, options, options.AO == AmbientOcclusion::GTAO, *this);
		InitOptionalTask<TAATask>(m_TAATask, options, options.AA == AAMethod::TAA, *this);
		InitOptionalTask<MSAATask>(m_MSAATask, options, options.AA == AAMethod::MSAA, *this);
		InitOptionalTask<FXAATask>(m_FXAATask, options, options.AA == AAMethod::FXAA, *this);
		InitOptionalTask<VolumetricLightTask>(m_VolumetricTask, options, options.VolumetricSettings.bEnable, *this);
		InitOptionalTask<FogPassTask>(m_FogTask, options, options.FogSettings.bEnable, *this);
		InitOptionalTask<MotionBlurTask>(m_MotionBlurTask, options, options.MotionBlur.bEnable, *this);
		InitOptionalTask<ScreenSpaceReflectionsTask>(m_ScreenSpaceReflectionsTask, options, options.ScreenSpaceReflections.bEnable, *this);
		InitOptionalTask<HZBTask>(m_HZBMinTask, options, options.InternalState.bGenerateHZBMin, *this, HZBReductionMode::Min);

		if (options.DepthPrepass.bEnable)
		{
			DepthPrepassConfig config;
			config.Depth = m_GBuffer.Depth;
			config.Geometry = DepthPrepassGeometry::Meshes;
			config.BlendModes = DepthPrepassBlendMode::Opaque;
			if (options.DepthPrepass.bIncludeMasked)
				config.BlendModes |= DepthPrepassBlendMode::Masked;

			if (m_DepthPrepassTask)
				m_DepthPrepassTask->SetConfig(config);
			else
				m_DepthPrepassTask = MakeRef<DepthPrepassTask>(*this, config);
		}
		else
			m_DepthPrepassTask.reset();
	}

	void GBuffer::Init(const glm::uvec3& size)
	{
		ImageSpecifications depthSpecs;
		depthSpecs.Format = Application::Get().GetRenderContext()->GetDepthFormat();
		depthSpecs.Layout = ImageLayoutType::DepthStencilWrite;
		depthSpecs.Size = size;
		depthSpecs.Usage = ImageUsage::DepthStencilAttachment | ImageUsage::Sampled | ImageUsage::TransferDst | ImageUsage::TransferSrc;
		Depth = Image::Create(depthSpecs, "Render Targets/GBuffer/Depth");

		ImageSpecifications colorSpecs;
		colorSpecs.Format = ImageFormat::R8G8B8A8_UNorm;
		colorSpecs.Layout = ImageLayoutType::RenderTarget;
		colorSpecs.Size = size;
		colorSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
		Albedo = Image::Create(colorSpecs, "Render Targets/GBuffer/Albedo");

		ImageSpecifications normalSpecs;
		normalSpecs.Format = ImageFormat::R16G16B16A16_Float;
		normalSpecs.Layout = ImageLayoutType::RenderTarget;
		normalSpecs.Size = size;
		normalSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
		Normals = Image::Create(normalSpecs, "Render Targets/GBuffer/Normals");

		ImageSpecifications emissiveSpecs;
		emissiveSpecs.Format = ImageFormat::R11G11B10_Float;
		emissiveSpecs.Layout = ImageLayoutType::RenderTarget;
		emissiveSpecs.Size = size;
		emissiveSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
		Emissive = Image::Create(emissiveSpecs, "Render Targets/GBuffer/Emissive");

		ImageSpecifications materialSpecs;
		materialSpecs.Format = ImageFormat::R8G8B8A8_UNorm;
		materialSpecs.Layout = ImageLayoutType::RenderTarget;
		materialSpecs.Size = size;
		materialSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
		MaterialData = Image::Create(materialSpecs, "Render Targets/GBuffer/Material Data");

		ImageSpecifications flagSpecs;
		flagSpecs.Format = ImageFormat::R8_UInt;
		flagSpecs.Layout = ImageLayoutType::RenderTarget;
		flagSpecs.Size = size;
		flagSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
		Flags = Image::Create(flagSpecs, "Render Targets/GBuffer/Flags");

		ImageSpecifications objectIDSpecs;
		objectIDSpecs.Format = ImageFormat::R32_SInt;
		objectIDSpecs.Layout = ImageLayoutType::RenderTarget;
		objectIDSpecs.Size = size;
		objectIDSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferSrc | ImageUsage::TransferDst;
		ObjectID = Image::Create(objectIDSpecs, "Render Targets/GBuffer/Object ID");
	}
	
	void GBuffer::InitOptional(const SceneRendererInternalState& optional, const glm::uvec3& size)
	{
		if (optional.bMotionBuffer)
		{
			if (!Motion)
			{
				ImageSpecifications velocitySpecs;
				velocitySpecs.Format = ImageFormat::R16G16_Float;
				velocitySpecs.Size = size;
				velocitySpecs.Layout = ImageLayoutType::RenderTarget;
				velocitySpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
				Motion = Image::Create(velocitySpecs, "Render Targets/GBuffer/Motion");
			}
		}
		else
		{
			Motion.reset();
		}

		if (optional.bGenerateHZBMin)
		{
			if (!HZBMin)
			{
				ImageSpecifications specs{};
				specs.Format = ImageFormat::R32_Float;
				specs.Size = GetHZBSize(size);
				specs.MipsCount = UINT_MAX;
				specs.Usage = ImageUsage::Storage | ImageUsage::Sampled | ImageUsage::TransferSrc;
				specs.Layout = ImageLayoutType::StorageImage;
				HZBMin = Image::Create(specs, "Culling/HZB_Min");
			}
		}
		else
		{
			HZBMin.reset();
		}
	}
	
	void GBuffer::Resize(const glm::uvec3& size)
	{
		Albedo->Resize(size);
		MaterialData->Resize(size);
		Normals->Resize(size);
		Emissive->Resize(size);
		ObjectID->Resize(size);
		Depth->Resize(size);
		Flags->Resize(size);
		if (Motion)
			Motion->Resize(size);
		if (HZBMin)
			HZBMin->Resize(GetHZBSize(size));
	}
	
	void GBuffer::Clear(const Ref<CommandBuffer>& cmd)
	{
		std::array<RenderTargetClear, 8> clears;
		uint32_t clearsCount = 0;
		clears[clearsCount++] = { .Image = Depth, .Depth = 0.f };
		clears[clearsCount++] = { .Image = ObjectID, .Color = glm::uintBitsToFloat(glm::uvec4(-1)) };
		if (Motion)
			clears[clearsCount++] = { .Image = Motion, .Color = glm::vec4(0) };

#ifndef EG_RELEASE
		// Note: I think there's no need to clear these buffers.
		clears[clearsCount++] = { .Image = Albedo, .Color = glm::vec4(0) };
		clears[clearsCount++] = { .Image = Normals, .Color = glm::vec4(0) };
		clears[clearsCount++] = { .Image = Emissive, .Color = glm::vec4(0) };
		clears[clearsCount++] = { .Image = MaterialData, .Color = glm::vec4(0) };
		clears[clearsCount++] = { .Image = Flags, .Color = glm::vec4(0) };
#endif

		cmd->ClearRenderTargets(std::span(clears.data(), clearsCount));
	}
	
	void GBuffer::PrepareForReading(const Ref<CommandBuffer>& cmd)
	{
		cmd->TransitionLayout(Depth, Depth->GetLayout(), ImageReadAccess::PixelShaderRead);
		cmd->TransitionLayout(ObjectID, ObjectID->GetLayout(), ImageReadAccess::PixelShaderRead);
		if (Motion)
			cmd->TransitionLayout(Motion, Motion->GetLayout(), ImageReadAccess::PixelShaderRead);

		cmd->TransitionLayout(Albedo, Albedo->GetLayout(), ImageReadAccess::PixelShaderRead);
		cmd->TransitionLayout(Normals, Normals->GetLayout(), ImageReadAccess::PixelShaderRead);
		cmd->TransitionLayout(Emissive, Emissive->GetLayout(), ImageReadAccess::PixelShaderRead);
		cmd->TransitionLayout(MaterialData, MaterialData->GetLayout(), ImageReadAccess::PixelShaderRead);
		cmd->TransitionLayout(Flags, Flags->GetLayout(), ImageReadAccess::PixelShaderRead);
	}

	void SceneRenderer::SetTexts2D(const std::vector<const Text2DComponent*>& texts)
	{
		m_Text2DTask->SetTexts(texts);
	}

	void SceneRenderer::SetImages2D(const std::vector<const Image2DComponent*>& images)
	{
		m_Images2DTask->SetImages(images);
	}

	void SceneRenderer::SetDecals(const std::vector<const DecalComponent*>& decals)
	{
		m_RenderDecalsTask->SetDecals(decals);
	}

	void SceneRenderer::SetBillboards(const std::vector<const BillboardComponent*>& billboards)
	{
		m_RenderBillboardsTask->SetBillboards(billboards);
	}

	void SceneRenderer::SetDebugLines(const std::vector<RendererLine>& lines)
	{
		m_RenderLinesTask->SetDebugLines(lines);
	}

	void SceneRenderer::SetDebugLines2D(const std::vector<RendererLine2D>& lines)
	{
		m_RenderLines2DTask->SetLines(lines);
	}

	void SceneRenderer::SetDebugTriangles(const std::vector<RendererTriangle>& triangles)
	{
		m_RenderTrianglesTask->SetDebugTriangles(triangles);
	}

	void SceneRenderer::AddAdditionalBillboard(const Transform& worldTransform, const Ref<Texture2D>& texture, int entityID)
	{
		m_RenderBillboardsTask->AddAdditionalBillboard(worldTransform, texture, entityID);
	}

	void SceneRenderer::UpdateDecalsTransforms(const std::vector<const DecalComponent*>& decals)
	{
		m_RenderDecalsTask->SetTransforms(decals);
	}

	const std::vector<BillboardVertex>& SceneRenderer::GetBillboardsVertices() const
	{
		return m_RenderBillboardsTask->GetVertices();
	}

	const Ref<Buffer>& SceneRenderer::GetBillboardsVertexBuffer() const
	{
		return m_RenderBillboardsTask->GetVertexBuffer();
	}

	const Ref<Buffer>& SceneRenderer::GetBillboardsIndexBuffer() const
	{
		return m_RenderBillboardsTask->GetIndexBuffer();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetCubeShadowMaps() const
	{
		return m_ShadowPassTask->GetCubeShadowMaps();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetCubeShadowMapsColored() const
	{
		return m_ShadowPassTask->GetCubeShadowMapsColored();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetCubeShadowMapsColoredDepth() const
	{
		return m_ShadowPassTask->GetCubeShadowMapsColoredDepth();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetSpotLightShadowMaps() const
	{
		return m_ShadowPassTask->GetSpotLightShadowMaps();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetSpotLightShadowMapsColored() const
	{
		return m_ShadowPassTask->GetSpotLightShadowMapsColored();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetSpotLightShadowMapsColoredDepth() const
	{
		return m_ShadowPassTask->GetSpotLightShadowMapsColoredDepth();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetDirectionalLightShadowMaps() const
	{
		return m_ShadowPassTask->GetDirectionalLightShadowMaps();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetDirectionalLightShadowMapsColored() const
	{
		return m_ShadowPassTask->GetDirectionalLightShadowMapsColored();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetDirectionalLightShadowMapsColoredDepth() const
	{
		return m_ShadowPassTask->GetDirectionalLightShadowMapsColoredDepth();
	}

	const Ref<Sampler>& SceneRenderer::GetShadowMapPCFSampler() const
	{
		return m_ShadowPassTask->GetPCFSampler();
	}

	const Ref<Sampler>& SceneRenderer::GetShadowMapPointSampler() const
	{
		return m_ShadowPassTask->GetPointSampler();
	}

	const Ref<Sampler>& SceneRenderer::GetColoredShadowMapSampler() const
	{
		return m_ShadowPassTask->GetColoredShadowMapsSampler();
	}

	const Ref<Buffer>& SceneRenderer::GetFogDataBuffer() const
	{
		return m_FogTask->GetFogDataBuffer();
	}

	const Ref<Image>& SceneRenderer::GetSMDistribution() const
	{
		return m_PBRPassTask->GetSMDistribution();
	}

	Ref<Image> SceneRenderer::GetSSAOResult() const
	{
		return m_SSAOTask ? m_SSAOTask->GetResult() : nullptr;
	}

	Ref<Image> SceneRenderer::GetGTAOResult() const
	{
		return m_GTAOTask ? m_GTAOTask->GetResult() : nullptr;
	}

	Ref<Image> SceneRenderer::GetGTAOBentNormals() const
	{
		return m_GTAOTask ? m_GTAOTask->GetBentNormals() : nullptr;
	}

	Ref<Image> SceneRenderer::GetAOResult() const
	{
		const AmbientOcclusion& ao = m_Options_RT.AO;
		return (ao == AmbientOcclusion::SSAO) ? GetSSAOResult() :
			   (ao == AmbientOcclusion::GTAO) ? GetGTAOResult() : nullptr;
	}

	float SceneRenderer::GetSSRRoughnessThreshold() const
	{
		return m_ScreenSpaceReflectionsTask && m_ScreenSpaceReflectionsTask->IsActive() ? m_Options_RT.ScreenSpaceReflections.GetSquaredRoughnessThreshold() : 0.f;
	}

	const Ref<Image>& SceneRenderer::GetScreenSpaceShadows() const
	{
		return m_ScreenSpaceShadows->GetResult();
	}
}
