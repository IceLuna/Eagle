#include "egpch.h"
#include "SceneRenderer.h"
#include "RenderManager.h"
#include "Eagle/Renderer/VidWrappers/StagingManager.h"

#include "VidWrappers/RenderCommandManager.h"

#include "Tasks/BloomPassTask.h" 
#include "Tasks/SkyboxPassTask.h" 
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
		m_FrustumCullingTask = MakeRef<FrustumCullingTask>(*this);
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
		InitOptionalTask<HZBTask>(m_HZBTask, options, m_Options.InternalState.bGenerateHZB, *this, HZBReductionMode::Max);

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

		RenderManager::Submit([renderer = shared_from_this(), viewMat, proj = camera->GetProjection(), viewPosition, viewDirection, bRenderGrid = m_bGridEnabled, options = m_EffectiveOptions,
			cascadeProjections = std::move(cameraCascadeProjections), cascadeFarPlanes = std::move(cameraCascadeFarPlanes), shadowDistance = camera->GetShadowFarClip(),
			cascadesSmoothTransitionAlpha = camera->GetCascadesSmoothTransitionAlpha(), zNear = camera->GetPerspectiveNearClip(), zFar = camera->GetPerspectiveFarClip(),
			cameraFov = camera->GetPerspectiveVerticalFOV(), bProjectionFlipped = camera->IsProjectionFlipped(), bPerspective,
			pickCoords, pickCoordsCount, pickSlotIndex, ts, gameTimeScale](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->m_DeltaTime = ts;
			renderer->m_GameTimeScale = gameTimeScale;
			renderer->m_bProjectionFlipped = bProjectionFlipped;
			renderer->m_ZNear = zNear;
			renderer->m_ZFar = zFar;
			renderer->m_CameraFOV = cameraFov;
			renderer->m_bPerspectiveCamera = bPerspective;
			if (renderer->m_Options_RT != options)
			{
				renderer->m_Options_RT = options;
				renderer->InitWithOptions();
			}
			if (renderer->m_Options_RT.InternalState.bGenerateHZB)
			{
				if (!renderer->m_HZBTask)
				{
					renderer->m_HZBTask = MakeRef<HZBTask>(*renderer.get(), HZBReductionMode::Max);
				}
			}
			else
			{
				renderer->m_HZBTask.reset();
			}
			renderer->m_Options_RT.InternalState.CascadesSmoothTransitionAlpha = cascadesSmoothTransitionAlpha;

			renderer->m_Stats[renderer->m_FrameIndex] = RenderStats();
			renderer->m_PreparedGeometry = DepthPrepassGeometry::None;

			renderer->m_PrevView = renderer->m_CameraMatrices.View;
			renderer->m_PrevProjection = renderer->m_CameraMatrices.Proj;
			renderer->m_PrevViewProjection = renderer->m_CameraMatrices.ViewProj;

			renderer->m_CameraMatrices.PrevProjUnjittered = renderer->m_CameraMatrices.ProjUnjittered;
			renderer->m_CameraMatrices.ProjUnjittered = proj;
			renderer->m_CameraMatrices.PrevViewProjUnjittered = renderer->m_CameraMatrices.ViewProjUnjittered;
			renderer->m_CameraMatrices.ViewProjUnjittered = proj * viewMat;

			if (options.InternalState.bJitter)
			{
				// The range of numbers from Halton sequence is between 0 to 1.
				// In order to use these numbers as offset for jittering,
				// we need to adjust the range so that the positions are jittered both in positive and negative directions and are not jittered more than the size
				glm::vec2 jitter = RenderManager::GetHalton();
				jitter = (2.0f * (jitter - 0.5f) / glm::vec2(renderer->m_Size));

				proj[2][0] += jitter.x;
				proj[2][1] += jitter.y;
			}

			renderer->m_CameraMatrices.View = viewMat;
			renderer->m_CameraMatrices.Proj = proj;
			renderer->m_CameraMatrices.ViewProj = renderer->m_CameraMatrices.Proj * renderer->m_CameraMatrices.View;
			renderer->m_CameraMatrices.InvViewProj = glm::inverse(renderer->m_CameraMatrices.ViewProj);
			renderer->m_CameraMatrices.PrevViewProj = renderer->m_PrevViewProjection;
			renderer->m_CameraMatrices.InvProj = glm::inverse(renderer->m_CameraMatrices.Proj);
			renderer->m_CameraMatrices.PrevProj = renderer->m_PrevProjection;
			renderer->m_CameraMatrices.PrevView = renderer->m_PrevView;
			if (!renderer->m_bHasPrevCameraMatrices)
			{
				CameraData& matrices = renderer->m_CameraMatrices;
				renderer->m_PrevView = matrices.PrevView = matrices.View;
				renderer->m_PrevProjection = matrices.PrevProj = matrices.Proj;
				renderer->m_PrevViewProjection = matrices.PrevViewProj = matrices.ViewProj;
				matrices.PrevProjUnjittered = matrices.ProjUnjittered;
				matrices.PrevViewProjUnjittered = matrices.ViewProjUnjittered;
				renderer->m_bHasPrevCameraMatrices = true;
			}
			cmd->Write(renderer->m_CameraDataBuffer, &renderer->m_CameraMatrices, sizeof(CameraData), 0, renderer->m_CameraDataBuffer->GetLayout(), BufferReadAccess::Uniform);

			renderer->m_ViewPos = viewPosition;
			renderer->m_ViewDir = viewDirection;
			renderer->m_CameraCascadeProjections = std::move(cascadeProjections);
			renderer->m_CameraCascadeFarPlanes = std::move(cascadeFarPlanes);
			renderer->m_MaxShadowDistance = shadowDistance;

			if (renderer->m_bUseDebugCullingFrustum)
			{
				renderer->m_CullingData = renderer->m_DebugCullingData;
				renderer->m_bUseDebugCullingFrustum = false;
			}
			else
			{
				const auto& size = renderer->m_Size;
				const float aspectRatio = float(size.x) / size.y;
				renderer->m_CullingData.Frustum = CalculateFrustum(zNear, zFar, cameraFov, aspectRatio);
				renderer->m_CullingData.View = renderer->m_CameraMatrices.View;
				renderer->m_CullingData.Proj = renderer->m_CameraMatrices.Proj;
				renderer->m_CullingData.InvProj = renderer->m_CameraMatrices.InvProj;
				renderer->m_CullingData.Position = viewPosition;
			}

			cmd->TransitionLayout(renderer->m_FinalImage, renderer->m_FinalImage->GetLayout(), ImageLayoutType::RenderTarget);
			{
				EG_GPU_TIMING_SCOPED(cmd, "Clearing Render Targets");
				EG_CPU_TIMING_SCOPED("Clearing Render Targets");

				cmd->ClearColorImage(renderer->m_HDRRTImage, glm::vec4(0), renderer->m_HDRRTImage->GetLayout(), renderer->m_HDRRTImage->GetLayout());
				renderer->m_GBuffer.Clear(cmd);
			}

			renderer->m_LightsManagerTask->RecordCommandBuffer(cmd);
			renderer->m_GeometryManagerTask->RecordCommandBuffer(cmd);
			renderer->m_SkinCacheTask->RecordCommandBuffer(cmd);
			renderer->m_FrustumCullingTask->RecordCommandBuffer(cmd);
			renderer->m_PreparedGeometry |= DepthPrepassGeometry::Meshes | DepthPrepassGeometry::Sprites | DepthPrepassGeometry::LitTexts | DepthPrepassGeometry::UnlitTexts;

			if (renderer->m_DepthPrepassTask)
				renderer->m_DepthPrepassTask->RecordCommandBuffer(cmd);
			renderer->m_RenderMeshesTask->RecordCommandBuffer(cmd);
			renderer->m_RenderSpritesTask->RecordCommandBuffer(cmd);
			renderer->m_RenderSkeletalMeshesTask->RecordCommandBuffer(cmd);
			renderer->m_RenderLitTextTask->RecordCommandBuffer(cmd);
			renderer->m_RenderDecalsTask->RecordCommandBuffer(cmd);
			if (renderer->m_HZBTask)
				renderer->m_HZBTask->RecordCommandBuffer(cmd);

			renderer->m_LightCullingTask->RecordCommandBuffer(cmd);
			renderer->m_ShadowPassTask->RecordCommandBuffer(cmd);
			renderer->m_ScreenSpaceShadows->RecordCommandBuffer(cmd);

			if (renderer->m_Options_RT.AO == AmbientOcclusion::SSAO)
				renderer->m_SSAOTask->RecordCommandBuffer(cmd);
			else if (renderer->m_Options_RT.AO == AmbientOcclusion::GTAO)
				renderer->m_GTAOTask->RecordCommandBuffer(cmd);

			renderer->m_PBRPassTask->RecordCommandBuffer(cmd);

			if (renderer->IsSkyboxEnabled() && renderer->IsRenderSkyboxEnabled())
				renderer->m_SkyboxPassTask->RecordCommandBuffer(cmd);

			// Before the forward geometry, since it doesn't write GBuffer material data that SSR composites with.
			// TODO v0.7: Particle reflections in SSR pass?
			if (renderer->m_ScreenSpaceReflectionsTask)
				renderer->m_ScreenSpaceReflectionsTask->RecordCommandBuffer(cmd);

			renderer->m_RenderBillboardsTask->RecordCommandBuffer(cmd);
			renderer->m_PreparedGeometry |= DepthPrepassGeometry::Billboards;
			renderer->m_RenderUnlitTextTask->RecordCommandBuffer(cmd);

			renderer->m_ParticleTask->Simulate(cmd);
			renderer->m_PreparedGeometry |= DepthPrepassGeometry::Particles;
			renderer->m_ParticleTask->DrawOpaque(cmd);

			if (renderer->m_Options_RT.FogSettings.bEnable)
				renderer->m_FogTask->RecordCommandBuffer(cmd);

			if (renderer->m_Options_RT.VolumetricSettings.bEnable)
				renderer->m_VolumetricTask->RecordCommandBuffer(cmd);

			// Triangles first, so that lines (for example, the edges of a nav mesh) are drawn over the translucent ones
			renderer->m_RenderTrianglesTask->RecordCommandBuffer(cmd);
			renderer->m_RenderLinesTask->RecordCommandBuffer(cmd);

			renderer->m_TransparencyTask->RecordCommandBuffer(cmd);
			renderer->m_ParticleTask->DrawTranslucent(cmd);
			renderer->m_DOFTask->RecordCommandBuffer(cmd);

			if (renderer->m_Options_RT.AA == AAMethod::TAA)
				renderer->m_TAATask->RecordCommandBuffer(cmd);

			if (renderer->m_MotionBlurTask)
				renderer->m_MotionBlurTask->RecordCommandBuffer(cmd);

			if (renderer->m_Options_RT.BloomSettings.bEnable)
				renderer->m_BloomTask->RecordCommandBuffer(cmd);
			renderer->m_PostProcessingPassTask->RecordCommandBuffer(cmd);

			if (renderer->m_Options_RT.AA == AAMethod::FXAA)
				renderer->m_FXAATask->RecordCommandBuffer(cmd);
			else if (renderer->m_Options_RT.AA == AAMethod::MSAA)
				renderer->m_MSAATask->RecordCommandBuffer(cmd);

			if (bRenderGrid)
				renderer->m_GridTask->RecordCommandBuffer(cmd);

			renderer->m_Images2DTask->RecordCommandBuffer(cmd);
			renderer->m_Text2DTask->RecordCommandBuffer(cmd);
			renderer->m_RenderLines2DTask->RecordCommandBuffer(cmd);

			renderer->m_OutlineTask->RecordCommandBuffer(cmd);

			cmd->TransitionLayout(renderer->m_FinalImage, renderer->m_FinalImage->GetLayout(), ImageReadAccess::PixelShaderRead);
			renderer->m_GBuffer.PrepareForReading(cmd);

			// Object picking: copy only the requested pixels instead of the whole image
			if (pickCoordsCount > 0)
			{
				EG_GPU_TIMING_SCOPED(cmd, "ObjectID readback");
				EG_CPU_TIMING_SCOPED("ObjectID readback");

				auto& readback = renderer->m_PickSlots[pickSlotIndex].Readback;
				if (!readback)
				{
					BufferSpecifications specs;
					specs.Size = s_MaxPickRequests * sizeof(int32_t);
					specs.Usage = BufferUsage::TransferDst;
					specs.MemoryType = MemoryType::GpuToCpu;
					readback = Buffer::Create(specs, "Scene Renderer/Object ID Readback");
				}

				const auto& objectID = renderer->m_GBuffer.ObjectID;
				const glm::ivec2 maxCoord = glm::ivec2(glm::uvec2(objectID->GetSize())) - 1;

				std::array<BufferImageCopy, s_MaxPickRequests> regions;
				for (uint32_t i = 0; i < pickCoordsCount; ++i)
				{
					regions[i].BufferOffset = i * sizeof(int32_t);
					regions[i].ImageOffset = glm::ivec3(glm::clamp(pickCoords[i], glm::ivec2(0), maxCoord), 0);
					regions[i].ImageExtent = glm::uvec3(1u);
				}

				const ImageLayout objectIDLayout = objectID->GetLayout();
				cmd->TransitionLayout(objectID, objectIDLayout, ImageReadAccess::CopySource);
				cmd->TransitionLayout(readback, readback->GetLayout(), BufferLayoutType::CopyDest);
				cmd->CopyImageToBuffer(objectID, readback, std::span<const BufferImageCopy>(regions.data(), pickCoordsCount));
				cmd->TransitionLayout(readback, BufferLayoutType::CopyDest, BufferReadAccess::Host);
				cmd->TransitionLayout(objectID, ImageReadAccess::CopySource, objectIDLayout);
			}

			if (Application::IsGame())
				RenderManager::SetPresentImage(renderer->m_FinalImage);

			renderer->m_Stats_MT = renderer->m_Stats[renderer->m_FrameIndex];
			renderer->m_FrameIndex = (renderer->m_FrameIndex + 1) % RendererConfig::FramesInFlight;
		});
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

	void SceneRenderer::SetSkybox(const Ref<AssetTextureCube>& cubemap)
	{
		RenderManager::Submit([renderer = shared_from_this(), cubemap](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->m_Cubemap = cubemap;
		});
	}

	void SceneRenderer::SetSkybox(const SkySettings& sky)
	{
		RenderManager::Submit([renderer = shared_from_this(), sky](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->m_Sky = sky;
		});
	}

	void SceneRenderer::SetSkyboxIntensity(float intensity)
	{
		RenderManager::Submit([renderer = shared_from_this(), intensity](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->m_CubemapIntensity = glm::max(0.f, intensity);
		});
	}

	void SceneRenderer::SetUseSkyAsBackground(bool value)
	{
		RenderManager::Submit([renderer = shared_from_this(), value](const Ref<CommandBuffer>& cmd) mutable
		{
			renderer->m_bUseSkyAsBackground = value;
		});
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
		m_FrustumCullingTask->OnResize(m_Size);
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

		if (m_HZBTask)
			m_HZBTask->OnResize(m_Size);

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
		m_FrustumCullingTask->InitWithOptions(options);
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
		InitOptionalTask<HZBTask>(m_HZBTask, options, options.InternalState.bGenerateHZB, *this, HZBReductionMode::Max);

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

		if (optional.bGenerateHZB)
		{
			if (!HZB)
			{
				ImageSpecifications specs{};
				specs.Format = ImageFormat::R32_Float;
				specs.Size = size;
				specs.MipsCount = UINT_MAX;
				specs.Usage = ImageUsage::Storage | ImageUsage::Sampled | ImageUsage::TransferSrc | ImageUsage::TransferDst;
				specs.Layout = ImageLayoutType::StorageImage;
				HZB = Image::Create(specs, "Culling/HZB");
			}
		}
		else
		{
			HZB.reset();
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
		if (HZB)
			HZB->Resize(size);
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

	const std::vector<Ref<Image>>& SceneRenderer::GetPointLightShadowMaps() const
	{
		return m_ShadowPassTask->GetPointLightShadowMaps();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetPointLightShadowMapsColored() const
	{
		return m_ShadowPassTask->GetPointLightShadowMapsColored();
	}

	const std::vector<Ref<Image>>& SceneRenderer::GetPointLightShadowMapsColoredDepth() const
	{
		return m_ShadowPassTask->GetPointLightShadowMapsColoredDepth();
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
