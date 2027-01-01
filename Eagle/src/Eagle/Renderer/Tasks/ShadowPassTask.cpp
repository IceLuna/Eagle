#include "egpch.h"
#include "ShadowPassTask.h"

#include "Eagle/Classes/StaticMesh.h"

#include "Eagle/Renderer/RenderManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/Image.h"
#include "Eagle/Renderer/VidWrappers/Sampler.h"
#include "Eagle/Renderer/VidWrappers/Framebuffer.h"
#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/TextureSystem.h"
#include "Eagle/Renderer/MaterialSystem.h"

#include "RenderMeshesTask.h"
#include "RenderSkeletalMeshesTask.h"
#include "RenderSpritesTask.h"
#include "RenderTextLitTask.h"
#include "RenderTextUnlitTask.h"
#include "MeshCullingTask.h"
#include "LightCullingTask.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

#include "../../Eagle-Editor/assets/shaders/common_structures.h"

namespace Eagle
{
	class ShadowMapRenderPass
	{
	public:
		ShadowMapRenderPass(const Ref<CommandBuffer>& cmd, const Ref<Framebuffer>& framebuffer, const Ref<PipelineGraphics>& beginPipeline)
			: m_Cmd(cmd), m_Pipeline(beginPipeline.get())
		{
			m_Cmd->BeginGraphics(beginPipeline, framebuffer);
		}

		~ShadowMapRenderPass()
		{
			m_Cmd->EndGraphics();
		}

		ShadowMapRenderPass(const ShadowMapRenderPass&) = delete;
		ShadowMapRenderPass& operator=(const ShadowMapRenderPass&) = delete;

		void Bind(const Ref<PipelineGraphics>& pipeline)
		{
			if (m_Pipeline != pipeline.get())
				m_Cmd->BindGraphicsPipeline(pipeline);

			m_Pipeline = pipeline.get();
		}

		const Ref<CommandBuffer>& GetCommandBuffer() const { return m_Cmd; }

	private:
		const Ref<CommandBuffer>& m_Cmd;
		const PipelineGraphics* m_Pipeline = nullptr;
	};

	template<typename T>
	static std::array<T, s_MaxBlendModes> MakeBlendModeArray(const T& opaque, const T& masked, const T& translucent)
	{
		std::array<T, s_MaxBlendModes> result{};
		for (auto blendMode : magic_enum::enum_values<MaterialBlendMode>())
		{
			switch (blendMode)
			{
				case MaterialBlendMode::Opaque:      result[uint32_t(blendMode)] = opaque; break;
				case MaterialBlendMode::Masked:      result[uint32_t(blendMode)] = masked; break;
				case MaterialBlendMode::Translucent: result[uint32_t(blendMode)] = translucent; break;
				default:
					EG_CORE_ASSERT(false);
					break;
			}
		}
		return result;
	}

	static bool HasShadowCasters(const CulledMeshes& meshes, MaterialBlendMode blendMode)
	{
		return meshes.SingleSided.BlendModes[uint32_t(blendMode)].GetNumMeshes() > 0 || meshes.DoubleSided.BlendModes[uint32_t(blendMode)].GetNumMeshes() > 0;
	}

	template<typename GeometryData>
	static const auto& GetBlendModeQuads(const QuadsRenderData<GeometryData>& renderData, MaterialBlendMode blendMode)
	{
		switch (blendMode)
		{
			case MaterialBlendMode::Opaque:      return renderData.Opaque;
			case MaterialBlendMode::Masked:      return renderData.Masked;
			case MaterialBlendMode::Translucent: return renderData.Translucent;
			default:
				EG_CORE_ASSERT(false);
				return renderData.Opaque;
		}
	}

	template<typename GeometryData>
	static bool HasQuads(const QuadsRenderData<GeometryData>& singleSided, const QuadsRenderData<GeometryData>& doubleSided, MaterialBlendMode blendMode)
	{
		return !GetBlendModeQuads(singleSided, blendMode).IsEmpty() || !GetBlendModeQuads(doubleSided, blendMode).IsEmpty();
	}

	template<typename RenderTask, typename GeometryData>
	static void DrawQuadShadowCasters(ShadowMapRenderPass& pass, const Ref<PipelineGraphics>& pipeline, const QuadsRenderData<GeometryData>& singleSided, const QuadsRenderData<GeometryData>& doubleSided,
		MaterialBlendMode blendMode, const void* pushData, RenderStats& stats, uint32_t instanceCount)
	{
		const auto& cmd = pass.GetCommandBuffer();
		for (const bool bSingleSided : { true, false })
		{
			const GeometryData& quads = GetBlendModeQuads(bSingleSided ? singleSided : doubleSided, blendMode).ShadowCastingQuads;
			if (quads.QuadVertices.size() < 4)
				continue;

			pass.Bind(pipeline);
			cmd->SetGraphicsCullMode(bSingleSided ? CullMode::Front : CullMode::None);
			RenderTask::DrawShadowCasters(cmd, quads, pushData, stats, instanceCount);
		}
	}

	static void SetMaterialResources(const Ref<PipelineGraphics>& pipeline, uint64_t& texturesUpdatedFrame)
	{
		const uint64_t texturesChangedFrame = TextureSystem::GetUpdatedFrameNumber();
		if (texturesChangedFrame >= texturesUpdatedFrame)
		{
			pipeline->SetImageSamplerArray(TextureSystem::GetImages(), TextureSystem::GetSamplers(), EG_TEXTURES_SET, EG_BINDING_TEXTURES);
			texturesUpdatedFrame = texturesChangedFrame + 1;
		}
		pipeline->SetBuffer(MaterialSystem::GetMaterialsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MATERIALS);
		pipeline->SetBuffer(MaterialSystem::GetMaterialsRawBuffer(), EG_PERSISTENT_SET, EG_BINDING_RAW_MATERIALS);
	}

	// Shadow-map size at which a shadow-map texel is about as large as a screen pixel. Power of two, between 64 and `maxSize`.
	// @range. Max distance from the light to its shadow receivers.
	// @currentSize. Current size of the shadow-map. `0` if there's none
	static uint32_t GetLocalLightSMSize(const SceneRenderer& renderer, uint32_t maxSize, uint32_t currentSize, float distanceToCamera, float range, float tanHalfFov)
	{
		// Screen pixel size at the distance `D` from the camera: `2 * D / (proj[1][1] * viewportHeight)`. With an orthographic camera, it doesn't depend on the distance.
		// Shadow-map texel size at the distance `range` from the light: `2 * range * tanHalfFov / size`.
		// If the camera is within the light's range, receivers can be at any distance from the camera, so the light's range is used as the minimal distance
		const glm::mat4& proj = renderer.GetProjectionMatrix();
		const bool bPerspective = renderer.IsPerspectiveCamera();
		const float viewDistance = bPerspective ? glm::max(glm::max(distanceToCamera, range), 0.001f) : 1.0f;

		// The shadow map size at which one shadow texel covers about as much of the world as one screen pixel.
		// Let `H` = viewport height, `P` = |proj[1][1]| (= 1 / tan(fov / 2) for a perspective camera), `S` = shadow-map size, `x` = distance from the light to a receiver.
		//
		// Screen pixel: at the depth `D`, the view is `2 * D * tan(fov / 2) = 2 * D / P` tall and it's split into `H` pixels:
		//     pixel = 2 * D / (P * H)
		// With an orthographic camera, the view is `2 / P` tall at any depth. It's the same formula with `D = 1`
		//
		// Shadow-map texel: at the distance `x`, the light's projection is `2 * x * tanHalfFov` wide and it's split into `S` texels:
		//     texel = 2 * x * tanHalfFov / S
		//
		// texel = pixel:
		//     2 * x * tanHalfFov / S = 2 * D / (P * H)
		//     S = H * P * x * tanHalfFov / D
		//
		// `x = range`: receivers that are farther from the light get larger texels, and none are farther than its range.
		// `D = viewDistance`: the distance from the camera to the light (a typical value. The worst case `distanceToCamera - range` would make the size grow without bound as the camera approaches the light's range).
		// Inside the light's range, `D = range`, so the result is the largest useful size `H * P * tanHalfFov`. It also keeps the result continuous at `distanceToCamera = range`
		const float desiredSize = float(renderer.GetViewportSize().y) * glm::abs(proj[1][1]) * range * tanHalfFov / viewDistance;

		// Power-of-two steps to avoid frequent resolution changes and reallocations
		uint32_t size = 64u;
		while (size < desiredSize && size < maxSize)
			size *= 2u;
		size = glm::min(size, maxSize);

		// Go a step down only when the desired size is well below the current size. Otherwise, the size would flip at the step boundary
		if (size < currentSize && currentSize <= maxSize && desiredSize > 0.375f * float(currentSize))
			size = currentSize;

		return size;
	}

	static glm::uvec2 GetCubeSMSize(const SceneRenderer& renderer, uint32_t maxSize, uint32_t currentSize, float distance, float radius)
	{
		// Each cube face covers 90 degrees
		return glm::uvec2(GetLocalLightSMSize(renderer, maxSize, currentSize, distance, radius, 1.f));
	}

	static glm::uvec2 GetSpotLightSMSize(const SceneRenderer& renderer, uint32_t spotLightShadowMapSize, uint32_t currentSize, float distanceToCamera, float distance, float outerCutOffRadians)
	{
		// The shadow projection's FOV is twice the outer angle
		return glm::uvec2(GetLocalLightSMSize(renderer, spotLightShadowMapSize, currentSize, distanceToCamera, distance, glm::tan(outerCutOffRadians)));
	}

	static Ref<Image> CreateDepthImage(glm::uvec3 size, const std::string& debugName, bool bCube, bool b16Bit)
	{
		ImageSpecifications depthSpecs;
		depthSpecs.Format = b16Bit ? ImageFormat::D16_UNorm : Application::Get().GetRenderContext()->GetDepthFormat();
		depthSpecs.Usage = ImageUsage::DepthStencilAttachment | ImageUsage::Sampled;
		depthSpecs.bIsCube = bCube;
		depthSpecs.Size = size;
		return Image::Create(depthSpecs, debugName);
	}

	static Ref<Image> CreateColoredFilterImage(glm::uvec3 size, const std::string& debugName, bool bCube)
	{
		ImageSpecifications specs;
		specs.Format = ImageFormat::R8G8B8A8_UNorm;
		specs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled;
		specs.bIsCube = bCube;
		specs.Size = size;
		return Image::Create(specs, debugName);
	}

	static Ref<Image> CreateDepthImage16(glm::uvec3 size, const std::string& debugName, bool bCube)
	{
		ImageSpecifications depthSpecs;
		depthSpecs.Format = ImageFormat::R16_Float;
		depthSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled;
		depthSpecs.bIsCube = bCube;
		depthSpecs.Size = size;
		return Image::Create(depthSpecs, debugName);
	}

	static void CreateNonVolumetricPipeline(const Ref<PipelineGraphics>& pipeline, Ref<PipelineGraphics>& nonVolumetricPipeline)
	{
		PipelineGraphicsState state = pipeline->GetState();

		// Here we're assuming the colored depth is the last one. Assert, in case it ever changes, since it uses `Max` blend op
		EG_CORE_ASSERT(state.ColorAttachments.back().BlendingState.BlendOp == BlendOperation::Max);
		state.ColorAttachments.pop_back();

		ShaderDefines defines = state.FragmentShader->GetDefines();
		defines.erase("EG_OUTPUT_DEPTH");
		state.FragmentShader = Shader::Create(state.FragmentShader->GetPath(), ShaderType::Fragment, defines);

		nonVolumetricPipeline = PipelineGraphics::Create(state);
	}

	ShadowPassTask::ShadowPassTask(SceneRenderer& renderer)
		: RendererTask(renderer)
		, m_DLShadowMaps(EG_CASCADES_COUNT)
		, m_DLCShadowMaps(EG_CASCADES_COUNT)
		, m_DLCDShadowMaps(EG_CASCADES_COUNT)
	{
		bVolumetricLightsEnabled = m_Renderer.GetOptions().VolumetricSettings.bEnable;
		bTranslucencyShadowsEnabled = m_Renderer.GetOptions().bTranslucentShadows;
		bPCSS = m_Renderer.GetOptions().bEnablePCSS;
		bOutputColoredDepth = (bVolumetricLightsEnabled || bPCSS) && bTranslucencyShadowsEnabled;
		m_Settings.bUse16BitDepth = m_Renderer.GetOptions().ShadowsSettings.bUse16BitDepth;

		m_ColoredShadowMapSampler = Sampler::Create(FilterMode::Bilinear, AddressMode::ClampToOpaqueWhite, CompareOperation::Never, 0.f, 0.f, 1.f);
		m_PCFSampler = Sampler::Create(FilterMode::Bilinear, AddressMode::ClampToOpaqueBlack, CompareOperation::GreaterEqual, 0.f, 0.f, 1.f);
		m_PointSampler = Sampler::Create(FilterMode::Point, AddressMode::ClampToOpaqueBlack, CompareOperation::Never, 0.f, 0.f, 1.f);

		std::fill(m_DLShadowMaps.begin(), m_DLShadowMaps.end(), RenderManager::GetDummyDepthImage());
		std::fill(m_DLCShadowMaps.begin(), m_DLCShadowMaps.end(), RenderManager::GetDummyImage());
		std::fill(m_DLCDShadowMaps.begin(), m_DLCDShadowMaps.end(), RenderManager::GetDummyImageR16());

		InitPipelines();

		BufferSpecifications cubeVPsBufferSpecs;
		cubeVPsBufferSpecs.Size = sizeof(glm::mat4) * 6 * 10;
		cubeVPsBufferSpecs.Layout = BufferLayoutType::StorageBuffer;
		cubeVPsBufferSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;
		m_CubeVPsBuffer = Buffer::Create(cubeVPsBufferSpecs, "Shadow Maps/Cube/View Projections");

		InitWithOptions(m_Renderer.GetOptions());
	}

	void ShadowPassTask::InitPipelines()
	{
		InitOpacityMaskedMeshPipelines();
		InitTranslucentMeshPipelines();

		InitOpacitySkeletalMeshPipelines();
		InitMaskedSkeletalMeshPipelines();
		InitTranslucentSkeletalMeshPipelines();

		InitOpacitySpritesPipelines();
		InitMaskedSpritesPipelines();
		InitTranslucentSpritesPipelines();
		
		InitOpaqueLitTextsPipelines();
		InitMaskedLitTextsPipelines();
		InitTranslucentLitTextsPipelines();

		InitUnlitTextsPipelines();
		InitTranslucentUnlitTextsPipelines();
		InitNonVolumetricPipelines();
	}

	void ShadowPassTask::CreatePipeline(Ref<PipelineGraphics>& pipeline, PipelineGraphicsState state)
	{
		if (m_Settings.bUse16BitDepth)
		{
			DepthStencilAttachment& depthAttachment = state.DepthStencilAttachment;
			depthAttachment.Image = depthAttachment.Image->IsCube() ? RenderManager::GetDummyDepthCubeImage16() : RenderManager::GetDummyDepthImage16();

			// Constant depth bias in 16-bit depth steps. Moves the stored depth away from the light (reverse-Z) by 2 steps, so that the rounding of
			// the stored depth (up to a step, together with the rounding of the compared depth) doesn't shadow receivers on the caster's own surface.
			constexpr float depthBias16Bit = -2.f;
			if (depthAttachment.bWriteDepth)
				depthAttachment.DepthBias = depthBias16Bit;
		}

		// Casters in front of the near plane aren't clipped
		state.bEnableDepthClamp = true;

		if (pipeline)
			pipeline->SetState(state);
		else
			pipeline = PipelineGraphics::Create(state);
	}

	void ShadowPassTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Shadow pass");
		EG_CPU_TIMING_SCOPED("Shadow pass");

		HandleCubeShadowMapsResources(cmd);
		HandleSpotLightResources(cmd);
		HandleDirectionalLightResources(cmd);
		CullShadowCasters(cmd);

		PrepareShadowMapsForRendering(cmd);

		RenderDirectionalLightShadowMaps(cmd);
		RenderCubeShadowMaps(cmd);
		RenderSpotLightShadowMaps(cmd);

		PrepareShadowMapsForSampling(cmd);
	}

	void ShadowPassTask::HandleCubeShadowMapsResources(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Shadow pass. Handle Cube Shadow Maps Resources");
		EG_CPU_TIMING_SCOPED("Shadow pass. Handle Cube Shadow Maps Resources");

		auto& framebuffers = m_CubeFramebuffers;
		auto& shadowMaps = m_CubeShadowMaps;
		auto& coloredShadowMaps = m_CubeShadowMapsColored;
		auto& depthShadowMaps = m_CubeShadowMapsColoredDepth;
		const auto& pipeline = m_OpacityMPLPipeline;

		auto& translucentFramebuffers = m_CubeFramebuffersColored;
		auto& translucentPipeline = m_TranslucentMPLPipeline;

		// Preallocate
		const ShadowMapSlots& slots = m_Renderer.GetLightCullingTask()->GetCubeShadowMapSlots();
		const uint32_t slotsCount = slots.GetCount();
		shadowMaps.resize(slotsCount, RenderManager::GetDummyDepthCubeImage());
		framebuffers.resize(slotsCount);
		if (bTranslucencyShadowsEnabled)
		{
			coloredShadowMaps.resize(slotsCount, RenderManager::GetDummyImageCube());
			translucentFramebuffers.resize(slotsCount);
			if (bOutputColoredDepth)
				depthShadowMaps.resize(slotsCount, RenderManager::GetDummyImageR16Cube());
		}

		// Release the shadow-maps & framebuffers of free slots
		for (uint32_t slot = 0; slot < slotsCount; ++slot)
		{
			if (!slots.IsFree(slot))
				continue;

			shadowMaps[slot] = RenderManager::GetDummyDepthCubeImage();
			framebuffers[slot].reset();
			if (bTranslucencyShadowsEnabled)
			{
				coloredShadowMaps[slot] = RenderManager::GetDummyImageCube();
				translucentFramebuffers[slot].reset();
				if (bOutputColoredDepth)
					depthShadowMaps[slot] = RenderManager::GetDummyImageR16Cube();
			}
		}

		m_CubeVPs.clear();
		m_CubeShadowLights.clear();
		const auto addLight = [this](const auto& light, float radius, uint32_t maxShadowMapSize, const std::vector<glm::mat4>& matrices)
		{
			if (light.ShadowMapIndex == EG_INVALID_SHADOW_MAP)
				return;

			for (uint32_t i = 0; i < 6; ++i)
			{
				m_CubeVPs.push_back(matrices[light.ViewProjOffset + i]);
			}
			m_CubeShadowLights.push_back({ light.Position, radius, light.ShadowMapIndex, maxShadowMapSize, light.IsVolumetric() });
		};

		for (const auto& pointLight : m_Renderer.GetCulledPointLights())
			addLight(pointLight, pointLight.Radius, m_Settings.PointLightShadowMapSize, m_Renderer.GetPointLightMatrices());
		for (const auto& rectLight : m_Renderer.GetCulledRectLights())
			addLight(rectLight, rectLight.BoundingRadius, m_Settings.RectLightShadowMapSize, m_Renderer.GetRectLightMatrices());

		const glm::vec3 cameraPos = m_Renderer.GetViewPosition();
		for (const auto& light : m_CubeShadowLights)
		{
			const float distanceToCamera = glm::length(cameraPos - light.Position);
			const uint32_t i = light.ShadowMapIndex;

			const uint32_t currentSize = framebuffers[i] ? framebuffers[i]->GetSize().x : 0u;
			const glm::uvec3 smSize = glm::uvec3(GetCubeSMSize(m_Renderer, light.MaxShadowMapSize, currentSize, distanceToCamera, light.Radius), 1u);
			if (!framebuffers[i] || glm::uvec2(smSize) != framebuffers[i]->GetSize())
			{
				// Create SM & framebuffer with the new size
				shadowMaps[i] = CreateDepthImage(smSize, "Shadow Maps/Cube/Regular#" + std::to_string(i), true, m_Settings.bUse16BitDepth);
				framebuffers[i] = Framebuffer::Create({ shadowMaps[i] }, smSize, pipeline->GetRenderPassHandle(), EG_POINT_LIGHT_FACES);
			}

			if (bTranslucencyShadowsEnabled)
			{
				bool bUpdateFb = false;
				if (smSize != coloredShadowMaps[i]->GetSize())
				{
					coloredShadowMaps[i] = CreateColoredFilterImage(smSize, "Shadow Maps/Cube/Colored#" + std::to_string(i), true);
					bUpdateFb = true;
				}

				const bool bColoredDepth = LightOutputsColoredDepth(light.bVolumetric);
				if (bColoredDepth)
				{
					if (smSize != depthShadowMaps[i]->GetSize())
					{
						depthShadowMaps[i] = CreateDepthImage16(smSize, "Shadow Maps/Cube/Colored Depth#" + std::to_string(i), true);
						bUpdateFb = true;
					}
				}
				else if (bOutputColoredDepth && depthShadowMaps[i] != RenderManager::GetDummyImageR16Cube())
				{
					depthShadowMaps[i] = RenderManager::GetDummyImageR16Cube();
					bUpdateFb = true;
				}

				if (bUpdateFb)
				{
					std::vector<Ref<Image>> attachments;
					attachments.reserve(3);
					attachments.push_back(coloredShadowMaps[i]);
					if (bColoredDepth)
						attachments.push_back(depthShadowMaps[i]);
					attachments.push_back(shadowMaps[i]);

					// Note: if no light renders the colored depth, the translucent pipelines are already without it
					const auto& renderPassPipeline = (bColoredDepth || !bOutputColoredDepth) ? translucentPipeline : m_NonVolumetricPLPipelines.Meshes;
					translucentFramebuffers[i] = Framebuffer::Create(attachments, smSize, renderPassPipeline->GetRenderPassHandle(), EG_POINT_LIGHT_FACES);
				}
			}
		}

		const size_t requiredSize = m_CubeVPs.size() * sizeof(glm::mat4);
		if (m_CubeVPsBuffer->GetSize() < requiredSize)
		{
			m_CubeVPsBuffer->Resize((requiredSize * 3) / 2);
		}
		if (requiredSize > 0)
			cmd->Write(m_CubeVPsBuffer, m_CubeVPs.data(), requiredSize, 0, m_CubeVPsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
	}
	
	void ShadowPassTask::HandleSpotLightResources(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Shadow pass. Handle SpotLight Resources");
		EG_CPU_TIMING_SCOPED("Shadow pass. Handle SpotLight Resources");

		const auto& spotLights = m_Renderer.GetCulledSpotLights();
		auto& framebuffers = m_SLFramebuffers;
		auto& shadowMaps = m_SLShadowMaps;
		auto& coloredShadowMaps = m_SLCShadowMaps;
		auto& depthShadowMaps = m_SLCDShadowMaps;
		const auto& pipeline = m_OpacityMSLPipeline;

		auto& translucentFramebuffers = m_SLCFramebuffers;
		auto& translucentPipeline = m_TranslucentMSLPipeline;

		// Preallocate
		const ShadowMapSlots& slots = m_Renderer.GetLightCullingTask()->GetSpotLightShadowMapSlots();
		const uint32_t slotsCount = slots.GetCount();
		shadowMaps.resize(slotsCount, RenderManager::GetDummyDepthImage());
		framebuffers.resize(slotsCount);
		if (bTranslucencyShadowsEnabled)
		{
			coloredShadowMaps.resize(slotsCount, RenderManager::GetDummyImage());
			translucentFramebuffers.resize(slotsCount);
			if (bOutputColoredDepth)
				depthShadowMaps.resize(slotsCount, RenderManager::GetDummyImageR16());
		}

		// Release the shadow-maps & framebuffers of free slots
		for (uint32_t slot = 0; slot < slotsCount; ++slot)
		{
			if (!slots.IsFree(slot))
				continue;

			shadowMaps[slot] = RenderManager::GetDummyDepthImage();
			framebuffers[slot].reset();
			if (bTranslucencyShadowsEnabled)
			{
				coloredShadowMaps[slot] = RenderManager::GetDummyImage();
				translucentFramebuffers[slot].reset();
				if (bOutputColoredDepth)
					depthShadowMaps[slot] = RenderManager::GetDummyImageR16();
			}
		}

		const glm::vec3 cameraPos = m_Renderer.GetViewPosition();
		m_SpotLightIndices.clear();
		for (size_t slIndex = 0; slIndex < spotLights.size(); ++slIndex)
		{
			auto& spotLight = spotLights[slIndex];
			if (spotLight.ShadowMapIndex == EG_INVALID_SHADOW_MAP)
				continue;

			m_SpotLightIndices.push_back(slIndex);

			const float distanceToCamera = glm::length(cameraPos - spotLight.Position);
			const uint32_t i = spotLight.ShadowMapIndex;

			const uint32_t currentSize = framebuffers[i] ? framebuffers[i]->GetSize().x : 0u;
			const glm::uvec3 smSize = glm::uvec3(GetSpotLightSMSize(m_Renderer, m_Settings.SpotLightShadowMapSize, currentSize, distanceToCamera, spotLight.Distance, spotLight.OuterCutOffRadians), 1u);
			if (!framebuffers[i] || glm::uvec2(smSize) != framebuffers[i]->GetSize())
			{
				// Create SM & framebuffer with the new size
				shadowMaps[i] = CreateDepthImage(smSize, "Shadow Maps/Spot Lights/Regular#" + std::to_string(i), false, m_Settings.bUse16BitDepth);
				framebuffers[i] = Framebuffer::Create({ shadowMaps[i] }, smSize, pipeline->GetRenderPassHandle());
			}

			if (bTranslucencyShadowsEnabled)
			{
				bool bUpdateFb = false;
				if (smSize != coloredShadowMaps[i]->GetSize())
				{
					coloredShadowMaps[i] = CreateColoredFilterImage(smSize, "Shadow Maps/Spot Lights/Colored#" + std::to_string(i), false);
					bUpdateFb = true;
				}

				const bool bColoredDepth = LightOutputsColoredDepth(spotLight.IsVolumetric());
				if (bColoredDepth)
				{
					if (smSize != depthShadowMaps[i]->GetSize())
					{
						depthShadowMaps[i] = CreateDepthImage16(smSize, "Shadow Maps/Spot Lights/Colored Depth#" + std::to_string(i), false);
						bUpdateFb = true;
					}
				}
				else if (bOutputColoredDepth && depthShadowMaps[i] != RenderManager::GetDummyImageR16())
				{
					depthShadowMaps[i] = RenderManager::GetDummyImageR16();
					bUpdateFb = true;
				}

				if (bUpdateFb)
				{
					std::vector<Ref<Image>> attachments;
					attachments.reserve(3);
					attachments.push_back(coloredShadowMaps[i]);
					if (bColoredDepth)
						attachments.push_back(depthShadowMaps[i]);
					attachments.push_back(shadowMaps[i]);

					// Note: if no light renders the colored depth, the translucent pipelines are already without it
					const auto& renderPassPipeline = (bColoredDepth || !bOutputColoredDepth) ? translucentPipeline : m_NonVolumetricSLPipelines.Meshes;
					translucentFramebuffers[i] = Framebuffer::Create(attachments, smSize, renderPassPipeline->GetRenderPassHandle());
				}
			}
		}
	}

	void ShadowPassTask::HandleDirectionalLightResources(const Ref<CommandBuffer>& cmd)
	{
		const auto& dirLight = m_Renderer.GetDirectionalLight();
		if (m_Renderer.HasDirectionalLight() && dirLight.DoesCastShadows())
		{
			CreateIfNeededDirectionalLightShadowMaps();
			if (bTranslucencyShadowsEnabled)
			{
				const bool bColoredDepth = LightOutputsColoredDepth(dirLight.IsVolumetric());
				if (bColoredDepth != (m_DLCDShadowMaps[0] != RenderManager::GetDummyImageR16()))
					FreeColoredDirectionalLightShadowMaps();

				CreateIfNeededColoredDirectionalLightShadowMaps();
				if (m_DLCFramebuffers.empty())
					InitColoredDirectionalLightFramebuffers(m_DLCFramebuffers, m_TranslucentMDLPipeline);
			}
		}
		else
		{
			FreeDirectionalLightShadowMaps();
			FreeColoredDirectionalLightShadowMaps();
		}
	}

	void ShadowPassTask::CullShadowCasters(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Shadow pass. Culling shadow casters");
		EG_CPU_TIMING_SCOPED("Shadow pass. Culling shadow casters");

		const auto& lightMatrices = m_Renderer.GetLightMatrices();


		const auto& dirLight = m_Renderer.GetDirectionalLight();
		const bool bHasDirLight = m_Renderer.HasDirectionalLight() && dirLight.DoesCastShadows();

		size_t requiredCount = 0;
		requiredCount += bHasDirLight ? EG_CASCADES_COUNT : 0;
		requiredCount += m_SpotLightIndices.size();
		requiredCount += m_CubeShadowLights.size();

		const size_t requiredSize = requiredCount * sizeof(ShadowCullingView);
		if (m_ShadowCullingViews.Size() < requiredSize)
			m_ShadowCullingViews.Resize((requiredSize * 12) / 10);

		// With depth clamp, the casters in front of the near plane still cast shadows, so the near plane shouldn't cull them
		const auto makeFrustumView = [](const glm::mat4& viewProj)
		{
			ShadowCullingView view = ShadowCullingView::FromViewProjection(viewProj);
			// For `bEnableDepthClamp`
			view.Planes[5] = glm::vec4(0.f, 0.f, 0.f, 1.f); // `z <= w`, the near plane with reverse-Z

			return view;
		};

		size_t size = 0;
		auto addCullingView = [this, &size, &requiredCount](const ShadowCullingView& view)
		{
			if (size >= requiredCount)
			{
				EG_CORE_ASSERT(false);
				return;
			}

			const size_t offset = size * sizeof(ShadowCullingView);
			m_ShadowCullingViews.Read<ShadowCullingView>(offset) = view;
			++size;
		};

		m_DirLightFirstCullingView = (uint32_t)size;
		if (bHasDirLight)
		{
			for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
				addCullingView(makeFrustumView(lightMatrices[dirLight.ViewProjOffset + i]));
		}

		m_SpotLightsFirstCullingView = (uint32_t)size;
		const auto& spotLights = m_Renderer.GetCulledSpotLights();
		for (const size_t index : m_SpotLightIndices)
			addCullingView(makeFrustumView(lightMatrices[spotLights[index].ViewProjOffset]));

		m_CubeShadowLightsFirstCullingView = (uint32_t)size;
		for (const auto& light : m_CubeShadowLights)
			addCullingView(ShadowCullingView::FromPointLight(light.Position, light.Radius));

		std::span views = { (const ShadowCullingView*)m_ShadowCullingViews.Data(), size};
		m_Renderer.GetMeshCullingTask()->CullShadowCasters(cmd, views, bTranslucencyShadowsEnabled);
	}

	void ShadowPassTask::PrepareShadowMapsForRendering(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Shadow pass. Preparing shadow-maps for rendering");
		EG_CPU_TIMING_SCOPED("Shadow pass. Preparing shadow-maps for rendering");

		m_DepthShadowMapsToRender.clear();
		m_ColorShadowMapsToRender.clear();
		const auto addDepth = [this](const Ref<Image>& sm) { m_DepthShadowMapsToRender.push_back(sm); };
		const auto addColor = [this](const Ref<Image>& sm) { m_ColorShadowMapsToRender.push_back(sm); };

		const auto addSlot = [&](uint32_t slot, bool bVolumetricLight, const std::vector<Ref<Image>>& shadowMaps, const std::vector<Ref<Image>>& coloredShadowMaps, const std::vector<Ref<Image>>& coloredDepthShadowMaps)
		{
			addDepth(shadowMaps[slot]);
			if (bTranslucencyShadowsEnabled)
			{
				addColor(coloredShadowMaps[slot]);
				if (LightOutputsColoredDepth(bVolumetricLight))
					addColor(coloredDepthShadowMaps[slot]);
			}
		};

		for (const auto& light : m_CubeShadowLights)
			addSlot(light.ShadowMapIndex, light.bVolumetric, m_CubeShadowMaps, m_CubeShadowMapsColored, m_CubeShadowMapsColoredDepth);

		const auto& spotLights = m_Renderer.GetCulledSpotLights();
		for (const size_t index : m_SpotLightIndices)
		{
			const auto& spotLight = spotLights[index];
			addSlot(spotLight.ShadowMapIndex, spotLight.IsVolumetric(), m_SLShadowMaps, m_SLCShadowMaps, m_SLCDShadowMaps);
		}

		const auto& dirLight = m_Renderer.GetDirectionalLight();
		if (m_Renderer.HasDirectionalLight() && dirLight.DoesCastShadows())
		{
			for (const auto& sm : m_DLShadowMaps)
				addDepth(sm);

			if (bTranslucencyShadowsEnabled)
			{
				for (const auto& sm : m_DLCShadowMaps)
					addColor(sm);
			}
			if (LightOutputsColoredDepth(dirLight.IsVolumetric()))
			{
				for (const auto& sm : m_DLCDShadowMaps)
					addColor(sm);
			}
		}

		cmd->TransitionLayouts(m_DepthShadowMapsToRender, ImageLayoutType::DepthStencilWrite);
		cmd->TransitionLayouts(m_ColorShadowMapsToRender, ImageLayoutType::RenderTarget);
	}

	void ShadowPassTask::PrepareShadowMapsForSampling(const Ref<CommandBuffer>& cmd)
	{
		std::vector<Ref<Image>>& shadowMaps = m_ShadowMapsToSample;
		shadowMaps.clear();

		// The shadow maps of the lights that weren't rendered this frame are already in the sampling layout
		const auto addSlot = [&](uint32_t slot, bool bVolumetricLight, const std::vector<Ref<Image>>& lightShadowMaps, const std::vector<Ref<Image>>& coloredShadowMaps, const std::vector<Ref<Image>>& coloredDepthShadowMaps)
		{
			shadowMaps.push_back(lightShadowMaps[slot]);
			if (bTranslucencyShadowsEnabled)
			{
				shadowMaps.push_back(coloredShadowMaps[slot]);
				if (LightOutputsColoredDepth(bVolumetricLight))
					shadowMaps.push_back(coloredDepthShadowMaps[slot]);
			}
		};

		for (const auto& light : m_CubeShadowLights)
			addSlot(light.ShadowMapIndex, light.bVolumetric, m_CubeShadowMaps, m_CubeShadowMapsColored, m_CubeShadowMapsColoredDepth);

		const auto& spotLights = m_Renderer.GetCulledSpotLights();
		for (const size_t index : m_SpotLightIndices)
			addSlot(spotLights[index].ShadowMapIndex, spotLights[index].IsVolumetric(), m_SLShadowMaps, m_SLCShadowMaps, m_SLCDShadowMaps);

		// While unused, the directional light's shadow maps are a shared dummy image in each slot.
		// Each image is added once, so that the barrier doesn't transition an image twice
		const size_t firstDirLightShadowMap = shadowMaps.size();
		for (const auto* lightShadowMaps : { &m_DLShadowMaps, &m_DLCShadowMaps, &m_DLCDShadowMaps })
		{
			for (const auto& sm : *lightShadowMaps)
			{
				if (std::find(shadowMaps.begin() + firstDirLightShadowMap, shadowMaps.end(), sm) == shadowMaps.end())
					shadowMaps.push_back(sm);
			}
		}

		cmd->TransitionLayouts(shadowMaps, ImageReadAccess::PixelShaderRead);
	}

	void ShadowPassTask::InitWithOptions(const SceneRendererSettings& settings)
	{
		if (settings.ShadowsSettings == m_Settings &&
			settings.VolumetricSettings.bEnable == bVolumetricLightsEnabled &&
			settings.bTranslucentShadows == bTranslucencyShadowsEnabled &&
			settings.bEnablePCSS == bPCSS)
			return;

		const bool bDirLightChanged = !m_Settings.DirLightsEqual(settings.ShadowsSettings);
		const bool bCubeShadowMapsChanged = m_Settings.PointLightShadowMapSize != settings.ShadowsSettings.PointLightShadowMapSize ||
			m_Settings.RectLightShadowMapSize != settings.ShadowsSettings.RectLightShadowMapSize;
		const bool bSpotLightChanged = m_Settings.SpotLightShadowMapSize != settings.ShadowsSettings.SpotLightShadowMapSize;
		const bool bDepthFormatChanged = m_Settings.bUse16BitDepth != settings.ShadowsSettings.bUse16BitDepth;
		m_Settings = settings.ShadowsSettings;

		const bool bColoredDepthChanged = bVolumetricLightsEnabled != settings.VolumetricSettings.bEnable || bPCSS != settings.bEnablePCSS;
		const bool bTranslucencyShadowsChanged = bTranslucencyShadowsEnabled != settings.bTranslucentShadows;

		bVolumetricLightsEnabled = settings.VolumetricSettings.bEnable;
		bTranslucencyShadowsEnabled = settings.bTranslucentShadows;
		bPCSS = settings.bEnablePCSS;

		// Disable if no translucent shadows
		bOutputColoredDepth = (bVolumetricLightsEnabled || bPCSS) && bTranslucencyShadowsEnabled;

		if (bDepthFormatChanged)
		{
			InitPipelines();
		}
		else if (bTranslucencyShadowsChanged || bColoredDepthChanged)
		{
			InitTranslucentMeshPipelines();
			InitTranslucentSkeletalMeshPipelines();
			InitTranslucentSpritesPipelines();
			InitTranslucentLitTextsPipelines();
			InitTranslucentUnlitTextsPipelines();
			InitNonVolumetricPipelines();
		}

		if (bDirLightChanged || bDepthFormatChanged)
		{
			if (m_Renderer.HasDirectionalLight() && m_Renderer.GetDirectionalLight().DoesCastShadows())
			{
				InitDirectionalLightShadowMaps();
				if (bTranslucencyShadowsEnabled)
				{
					InitColoredDirectionalLightShadowMaps();
					InitColoredDirectionalLightFramebuffers(m_DLCFramebuffers, m_TranslucentMDLPipeline);
				}
			}
		}
		else if (bTranslucencyShadowsEnabled && (bColoredDepthChanged || bTranslucencyShadowsChanged))
		{
			if (m_DLShadowMaps[0] != RenderManager::GetDummyDepthImage()) // Init only if main DirLight shadows maps are initialized
				InitColoredDirectionalLightShadowMaps();
			
			if (m_DLCShadowMaps[0] != RenderManager::GetDummyImage())
			{
				InitColoredDirectionalLightFramebuffers(m_DLCFramebuffers, m_TranslucentMDLPipeline);
			}
		}

		if (!bTranslucencyShadowsEnabled)
			FreeColoredDirectionalLightShadowMaps();

		if (bCubeShadowMapsChanged || bDepthFormatChanged)
		{
			m_CubeShadowMaps.clear();
			m_CubeFramebuffers.clear();
			HandleColoredCubeShadowMaps();
		}
		else if (bTranslucencyShadowsChanged || bColoredDepthChanged)
			HandleColoredCubeShadowMaps();

		if (bSpotLightChanged || bDepthFormatChanged)
		{
			m_SLShadowMaps.clear();
			m_SLFramebuffers.clear();
			HandleColoredSpotLightShadowMaps();
		}
		else if (bTranslucencyShadowsChanged || bColoredDepthChanged)
			HandleColoredSpotLightShadowMaps();
	}

	ShadowPassTask::LightTypePipelines ShadowPassTask::GetDirectionalLightPipelines()
	{
		const uint32_t frameIndex = RenderManager::GetCurrentFrameIndex();

		LightTypePipelines pipelines;
		pipelines.Meshes = MakeBlendModeArray(m_OpacityMDLPipeline, m_MaskedMDLPipeline, m_TranslucentMDLPipeline);
		pipelines.SkeletalMeshes = MakeBlendModeArray(m_OpacitySMDLPipeline, m_MaskedSMDLPipeline, m_TranslucentSMDLPipeline);
		pipelines.Sprites = MakeBlendModeArray(m_OpacitySDLPipeline, m_MaskedSDLPipeline, m_TranslucentSDLPipeline);
		pipelines.LitTexts = MakeBlendModeArray(m_OpaqueLitTDLPipeline, m_MaskedLitTDLPipeline, m_TranslucentLitTDLPipeline);
		pipelines.UnlitTexts = m_UnlitTDLPipeline;
		pipelines.TranslucentUnlitTexts = m_TranslucentUnlitTDLPipeline;

		pipelines.MeshesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedMeshesDLTexturesUpdatedFrames[frameIndex], &m_TranslucentMeshesDLTexturesUpdatedFrames[frameIndex]);
		pipelines.SkeletalMeshesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedSkeletalMeshesDLTexturesUpdatedFrames[frameIndex], &m_TranslucentSkeletalMeshesDLTexturesUpdatedFrames[frameIndex]);
		pipelines.SpritesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedSpritesDLTexturesUpdatedFrames[frameIndex], &m_TranslucentSpritesDLTexturesUpdatedFrames[frameIndex]);
		pipelines.LitTextsTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedLitTextsDLTexturesUpdatedFrames[frameIndex], &m_TranslucentLitTextsDLTexturesUpdatedFrames[frameIndex]);
		return pipelines;
	}

	ShadowPassTask::LightTypePipelines ShadowPassTask::GetPointLightPipelines()
	{
		const uint32_t frameIndex = RenderManager::GetCurrentFrameIndex();

		LightTypePipelines pipelines;
		pipelines.bPointLight = true;

		pipelines.Meshes = MakeBlendModeArray(m_OpacityMPLPipeline, m_MaskedMPLPipeline, m_TranslucentMPLPipeline);
		pipelines.SkeletalMeshes = MakeBlendModeArray(m_OpacitySMPLPipeline, m_MaskedSMPLPipeline, m_TranslucentSMPLPipeline);
		pipelines.Sprites = MakeBlendModeArray(m_OpacitySPLPipeline, m_MaskedSPLPipeline, m_TranslucentSPLPipeline);
		pipelines.LitTexts = MakeBlendModeArray(m_OpaqueLitTPLPipeline, m_MaskedLitTPLPipeline, m_TranslucentLitTPLPipeline);
		pipelines.UnlitTexts = m_UnlitTPLPipeline;
		pipelines.TranslucentUnlitTexts = m_TranslucentUnlitTPLPipeline;

		pipelines.MeshesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedMeshesPLTexturesUpdatedFrames[frameIndex], &m_TranslucentMeshesPLTexturesUpdatedFrames[frameIndex]);
		pipelines.SkeletalMeshesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedSkeletalMeshesPLTexturesUpdatedFrames[frameIndex], &m_TranslucentSkeletalMeshesPLTexturesUpdatedFrames[frameIndex]);
		pipelines.SpritesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedSpritesPLTexturesUpdatedFrames[frameIndex], &m_TranslucentSpritesPLTexturesUpdatedFrames[frameIndex]);
		pipelines.LitTextsTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedLitTextsPLTexturesUpdatedFrames[frameIndex], &m_TranslucentLitTextsPLTexturesUpdatedFrames[frameIndex]);

		return pipelines;
	}

	ShadowPassTask::LightTypePipelines ShadowPassTask::GetSpotLightPipelines()
	{
		const uint32_t frameIndex = RenderManager::GetCurrentFrameIndex();

		LightTypePipelines pipelines;
		pipelines.Meshes = MakeBlendModeArray(m_OpacityMSLPipeline, m_MaskedMSLPipeline, m_TranslucentMSLPipeline);
		pipelines.SkeletalMeshes = MakeBlendModeArray(m_OpacitySMSLPipeline, m_MaskedSMSLPipeline, m_TranslucentSMSLPipeline);
		pipelines.Sprites = MakeBlendModeArray(m_OpacitySSLPipeline, m_MaskedSSLPipeline, m_TranslucentSSLPipeline);
		pipelines.LitTexts = MakeBlendModeArray(m_OpaqueLitTSLPipeline, m_MaskedLitTSLPipeline, m_TranslucentLitTSLPipeline);
		pipelines.UnlitTexts = m_UnlitTSLPipeline;
		pipelines.TranslucentUnlitTexts = m_TranslucentUnlitTSLPipeline;

		pipelines.MeshesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedMeshesSLTexturesUpdatedFrames[frameIndex], &m_TranslucentMeshesSLTexturesUpdatedFrames[frameIndex]);
		pipelines.SkeletalMeshesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedSkeletalMeshesSLTexturesUpdatedFrames[frameIndex], &m_TranslucentSkeletalMeshesSLTexturesUpdatedFrames[frameIndex]);
		pipelines.SpritesTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedSpritesSLTexturesUpdatedFrames[frameIndex], &m_TranslucentSpritesSLTexturesUpdatedFrames[frameIndex]);
		pipelines.LitTextsTexturesUpdatedFrame = MakeBlendModeArray<uint64_t*>(nullptr, &m_MaskedLitTextsSLTexturesUpdatedFrames[frameIndex], &m_TranslucentLitTextsSLTexturesUpdatedFrames[frameIndex]);
		return pipelines;
	}

	void ShadowPassTask::InitNonVolumetricPipelines()
	{
		m_NonVolumetricDLPipelines = {};
		m_NonVolumetricPLPipelines = {};
		m_NonVolumetricSLPipelines = {};

		// Note: if no light renders the colored depth, the translucent pipelines are already without it
		if (!HasNonVolumetricPipelines())
			return;

		const auto init = [](NonVolumetricPipelines& result, const Ref<PipelineGraphics>& meshes, const Ref<PipelineGraphics>& skeletalMeshes,
			const Ref<PipelineGraphics>& sprites, const Ref<PipelineGraphics>& litTexts, const Ref<PipelineGraphics>& unlitTexts)
		{
			CreateNonVolumetricPipeline(meshes, result.Meshes);
			CreateNonVolumetricPipeline(skeletalMeshes, result.SkeletalMeshes);
			CreateNonVolumetricPipeline(sprites, result.Sprites);
			CreateNonVolumetricPipeline(litTexts, result.LitTexts);
			CreateNonVolumetricPipeline(unlitTexts, result.UnlitTexts);
		};

		init(m_NonVolumetricDLPipelines, m_TranslucentMDLPipeline, m_TranslucentSMDLPipeline, m_TranslucentSDLPipeline, m_TranslucentLitTDLPipeline, m_TranslucentUnlitTDLPipeline);
		init(m_NonVolumetricPLPipelines, m_TranslucentMPLPipeline, m_TranslucentSMPLPipeline, m_TranslucentSPLPipeline, m_TranslucentLitTPLPipeline, m_TranslucentUnlitTPLPipeline);
		init(m_NonVolumetricSLPipelines, m_TranslucentMSLPipeline, m_TranslucentSMSLPipeline, m_TranslucentSSLPipeline, m_TranslucentLitTSLPipeline, m_TranslucentUnlitTSLPipeline);
	}

	ShadowPassTask::LightTypePipelines ShadowPassTask::GetNonVolumetricPipelines(LightTypePipelines pipelines, NonVolumetricPipelines& nonVolumetricPipelines)
	{
		if (!HasNonVolumetricPipelines())
			return pipelines;

		const uint32_t frameIndex = RenderManager::GetCurrentFrameIndex();
		const uint32_t translucent = uint32_t(MaterialBlendMode::Translucent);

		pipelines.Meshes[translucent] = nonVolumetricPipelines.Meshes;
		pipelines.SkeletalMeshes[translucent] = nonVolumetricPipelines.SkeletalMeshes;
		pipelines.Sprites[translucent] = nonVolumetricPipelines.Sprites;
		pipelines.LitTexts[translucent] = nonVolumetricPipelines.LitTexts;
		pipelines.TranslucentUnlitTexts = nonVolumetricPipelines.UnlitTexts;

		pipelines.MeshesTexturesUpdatedFrame[translucent] = &nonVolumetricPipelines.MeshesTexturesUpdatedFrames[frameIndex];
		pipelines.SkeletalMeshesTexturesUpdatedFrame[translucent] = &nonVolumetricPipelines.SkeletalMeshesTexturesUpdatedFrames[frameIndex];
		pipelines.SpritesTexturesUpdatedFrame[translucent] = &nonVolumetricPipelines.SpritesTexturesUpdatedFrames[frameIndex];
		pipelines.LitTextsTexturesUpdatedFrame[translucent] = &nonVolumetricPipelines.LitTextsTexturesUpdatedFrames[frameIndex];

		return pipelines;
	}

	void ShadowPassTask::PreparePipelines(const LightTypePipelines& pipelines)
	{
		const auto& staticMeshes = m_Renderer.GetCulledStaticMeshes();
		const auto& skeletalMeshes = m_Renderer.GetCulledSkeletalMeshes();
		const auto& singleSidedSprites = m_Renderer.GetSingleSidedSpritesRenderData();
		const auto& doubleSidedSprites = m_Renderer.GetDoubleSidedSpritesRenderData();
		const auto& singleSidedLitTexts = m_Renderer.GetSingleSidedTextsRenderData();
		const auto& doubleSidedLitTexts = m_Renderer.GetDoubleSidedTextsRenderData();
		const auto& singleSidedUnlitTexts = m_Renderer.GetSingleSidedUnlitTextsRenderData();
		const auto& doubleSidedUnlitTexts = m_Renderer.GetDoubleSidedUnlitTextsRenderData();
		const auto& textsTransforms = m_Renderer.GetTextsTransformsBuffer();
		const bool bPointLight = pipelines.bPointLight;

		for (auto blendMode : magic_enum::enum_values<MaterialBlendMode>())
		{
			if (blendMode == MaterialBlendMode::Translucent && !bTranslucencyShadowsEnabled)
				continue;

			const uint32_t i = uint32_t(blendMode);
			const bool bMaterials = blendMode != MaterialBlendMode::Opaque;
			const uint32_t set = bMaterials ? 1u : 0u;

			if (HasShadowCasters(staticMeshes, blendMode))
			{
				const auto& pipeline = pipelines.Meshes[i];
				pipeline->SetBuffer(m_Renderer.GetMeshTransformsBuffer(), set, 0);
				if (bMaterials)
					SetMaterialResources(pipeline, *pipelines.MeshesTexturesUpdatedFrame[i]);
				if (bPointLight)
					pipeline->SetBuffer(m_CubeVPsBuffer, set, 1);
			}

			if (HasShadowCasters(skeletalMeshes, blendMode))
			{
				const auto& pipeline = pipelines.SkeletalMeshes[i];
				pipeline->SetBuffer(m_Renderer.GetSkinnedPositions(), set, 0);
				pipeline->SetBuffer(skeletalMeshes.ShadowInstanceBuffer, set, 1);
				if (bMaterials)
				{
					pipeline->SetBuffer(m_Renderer.GetSkinnedVertexAttributes(), set, 3);
					SetMaterialResources(pipeline, *pipelines.SkeletalMeshesTexturesUpdatedFrame[i]);
				}
				if (bPointLight)
					pipeline->SetBuffer(m_CubeVPsBuffer, set, 2);
			}

			if (HasQuads(singleSidedSprites, doubleSidedSprites, blendMode))
			{
				const auto& pipeline = pipelines.Sprites[i];
				pipeline->SetBuffer(m_Renderer.GetSpritesTransformsBuffer(), set, 0);
				if (bMaterials)
					SetMaterialResources(pipeline, *pipelines.SpritesTexturesUpdatedFrame[i]);
				if (bPointLight)
					pipeline->SetBuffer(m_CubeVPsBuffer, set, 1);
			}

			if (HasQuads(singleSidedLitTexts, doubleSidedLitTexts, blendMode))
			{
				const auto& pipeline = pipelines.LitTexts[i];
				pipeline->SetBuffer(textsTransforms, set, 0);
				pipeline->SetTextureArray(m_Renderer.GetAtlases(), bMaterials ? 3 : 1, 0);
				if (bMaterials)
					SetMaterialResources(pipeline, *pipelines.LitTextsTexturesUpdatedFrame[i]);
				if (bPointLight)
					pipeline->SetBuffer(m_CubeVPsBuffer, set, 1);
			}

			if (HasQuads(singleSidedUnlitTexts, doubleSidedUnlitTexts, blendMode))
			{
				// Masked unlit texts aren't supported by the engine, so this should never happen
				EG_CORE_ASSERT(blendMode != MaterialBlendMode::Masked);

				const auto& pipeline = (blendMode == MaterialBlendMode::Opaque) ? pipelines.UnlitTexts : pipelines.TranslucentUnlitTexts;
				pipeline->SetBuffer(textsTransforms, 0, 0);
				pipeline->SetTextureArray(m_Renderer.GetAtlases(), 1, 0);
				if (bPointLight)
					pipeline->SetBuffer(m_CubeVPsBuffer, 0, 1);
			}
		}
	}

	void ShadowPassTask::RenderShadowMap(const Ref<CommandBuffer>& cmd, const LightTypePipelines& pipelines, const ShadowMapView& view)
	{
		const auto& staticMeshes = m_Renderer.GetCulledStaticMeshes();
		const auto& skeletalMeshes = m_Renderer.GetCulledSkeletalMeshes();
		const auto& staticMeshesBuffers = m_Renderer.GetStaticMeshesBuffers();
		const auto& skeletalMeshesBuffers = m_Renderer.GetSkeletalMeshesBuffers();
		const auto& singleSidedSprites = m_Renderer.GetSingleSidedSpritesRenderData();
		const auto& doubleSidedSprites = m_Renderer.GetDoubleSidedSpritesRenderData();
		const auto& singleSidedLitTexts = m_Renderer.GetSingleSidedTextsRenderData();
		const auto& doubleSidedLitTexts = m_Renderer.GetDoubleSidedTextsRenderData();
		const auto& singleSidedUnlitTexts = m_Renderer.GetSingleSidedUnlitTextsRenderData();
		const auto& doubleSidedUnlitTexts = m_Renderer.GetDoubleSidedUnlitTextsRenderData();
		auto& stats = m_Renderer.GetStats();
		const uint32_t quadInstances = pipelines.bPointLight ? EG_POINT_LIGHT_FACES : 1u;

		const auto drawMeshes = [&](ShadowMapRenderPass& pass, MaterialBlendMode blendMode)
		{
			if (HasShadowCasters(staticMeshes, blendMode))
			{
				pass.Bind(pipelines.Meshes[uint32_t(blendMode)]);
				RenderMeshesTask::DrawShadowCasters(cmd, staticMeshesBuffers, staticMeshes, blendMode, stats, view.CullingView, view.PushData);
			}
		};
		const auto drawSkeletalMeshes = [&](ShadowMapRenderPass& pass, MaterialBlendMode blendMode)
		{
			if (HasShadowCasters(skeletalMeshes, blendMode))
			{
				pass.Bind(pipelines.SkeletalMeshes[uint32_t(blendMode)]);
				RenderSkeletalMeshesTask::DrawShadowCasters(cmd, skeletalMeshesBuffers, skeletalMeshes, blendMode, stats, view.CullingView, view.PushData);
			}
		};
		const auto drawSprites = [&](ShadowMapRenderPass& pass, MaterialBlendMode blendMode)
		{
			DrawQuadShadowCasters<RenderSpritesTask>(pass, pipelines.Sprites[uint32_t(blendMode)], singleSidedSprites, doubleSidedSprites, blendMode, view.PushData, stats, quadInstances);
		};
		const auto drawLitTexts = [&](ShadowMapRenderPass& pass, MaterialBlendMode blendMode)
		{
			DrawQuadShadowCasters<RenderTextLitTask>(pass, pipelines.LitTexts[uint32_t(blendMode)], singleSidedLitTexts, doubleSidedLitTexts, blendMode, view.PushData, stats, quadInstances);
		};
		const auto drawUnlitTexts = [&](ShadowMapRenderPass& pass, const Ref<PipelineGraphics>& pipeline, MaterialBlendMode blendMode)
		{
			DrawQuadShadowCasters<RenderTextUnlitTask>(pass, pipeline, singleSidedUnlitTexts, doubleSidedUnlitTexts, blendMode, view.PushData, stats, quadInstances);
		};

		{
			// The render pass of opaque meshes is started even if there's no meshes to render, so that it clears the attachments
			ShadowMapRenderPass pass(cmd, view.DepthFramebuffer, pipelines.Meshes[uint32_t(MaterialBlendMode::Opaque)]);
			drawMeshes(pass, MaterialBlendMode::Opaque);
			drawMeshes(pass, MaterialBlendMode::Masked);
			drawSkeletalMeshes(pass, MaterialBlendMode::Opaque);
			drawSkeletalMeshes(pass, MaterialBlendMode::Masked);
			drawSprites(pass, MaterialBlendMode::Opaque);
			drawSprites(pass, MaterialBlendMode::Masked);
			drawLitTexts(pass, MaterialBlendMode::Opaque);
			drawLitTexts(pass, MaterialBlendMode::Masked);
			drawUnlitTexts(pass, pipelines.UnlitTexts, MaterialBlendMode::Opaque);
		}

		if (view.TranslucentFramebuffer)
		{
			// The render pass of translucent meshes is started even if there's no meshes to render, so that it clears the attachments
			ShadowMapRenderPass pass(cmd, view.TranslucentFramebuffer, pipelines.Meshes[uint32_t(MaterialBlendMode::Translucent)]);
			drawUnlitTexts(pass, pipelines.TranslucentUnlitTexts, MaterialBlendMode::Translucent);
			drawMeshes(pass, MaterialBlendMode::Translucent);
			drawSkeletalMeshes(pass, MaterialBlendMode::Translucent);
			drawSprites(pass, MaterialBlendMode::Translucent);
			drawLitTexts(pass, MaterialBlendMode::Translucent);
		}
	}

	void ShadowPassTask::RenderDirectionalLightShadowMaps(const Ref<CommandBuffer>& cmd)
	{
		const auto& dirLight = m_Renderer.GetDirectionalLight();
		if (!m_Renderer.HasDirectionalLight() || !dirLight.DoesCastShadows())
			return;

		EG_GPU_TIMING_SCOPED(cmd, "Dir Light Shadow pass");
		EG_CPU_TIMING_SCOPED("Dir Light Shadow pass");

		LightTypePipelines pipelines = GetDirectionalLightPipelines();
		if (!dirLight.IsVolumetric())
			pipelines = GetNonVolumetricPipelines(pipelines, m_NonVolumetricDLPipelines);
		PreparePipelines(pipelines);

		const auto& lightMatrices = m_Renderer.GetLightMatrices();
		for (uint32_t i = 0; i < (uint32_t)m_DLFramebuffers.size(); ++i)
		{
			ShadowMapView view;
			view.DepthFramebuffer = m_DLFramebuffers[i];
			view.PushData = &lightMatrices[dirLight.ViewProjOffset + i];
			view.CullingView = m_DirLightFirstCullingView + i;
			if (bTranslucencyShadowsEnabled && i < m_DLCFramebuffers.size())
				view.TranslucentFramebuffer = m_DLCFramebuffers[i];
			RenderShadowMap(cmd, pipelines, view);
		}
	}

	void ShadowPassTask::RenderCubeShadowMaps(const Ref<CommandBuffer>& cmd)
	{
		if (m_CubeShadowLights.empty())
			return;

		EG_GPU_TIMING_SCOPED(cmd, "Point & Rect Lights Shadow pass");
		EG_CPU_TIMING_SCOPED("Point & Rect Lights Shadow pass");

		const LightTypePipelines pipelines = GetPointLightPipelines();
		PreparePipelines(pipelines);
		const LightTypePipelines nonVolumetricPipelines = GetNonVolumetricPipelines(pipelines, m_NonVolumetricPLPipelines);
		if (HasNonVolumetricPipelines())
			PreparePipelines(nonVolumetricPipelines);

		for (uint32_t i = 0; i < (uint32_t)m_CubeShadowLights.size(); ++i)
		{
			const auto& light = m_CubeShadowLights[i];
			const uint32_t slot = light.ShadowMapIndex;

			ShadowMapView view;
			view.DepthFramebuffer = m_CubeFramebuffers[slot];
			view.PushData = &i; // Index into `m_CubeVPs`
			view.CullingView = m_CubeShadowLightsFirstCullingView + i;
			if (bTranslucencyShadowsEnabled)
				view.TranslucentFramebuffer = m_CubeFramebuffersColored[slot];
			RenderShadowMap(cmd, light.bVolumetric ? pipelines : nonVolumetricPipelines, view);
		}
	}

	void ShadowPassTask::RenderSpotLightShadowMaps(const Ref<CommandBuffer>& cmd)
	{
		if (m_SpotLightIndices.empty())
			return;

		EG_GPU_TIMING_SCOPED(cmd, "Spot Lights Shadow pass");
		EG_CPU_TIMING_SCOPED("Spot Lights Shadow pass");

		const LightTypePipelines pipelines = GetSpotLightPipelines();
		PreparePipelines(pipelines);
		const LightTypePipelines nonVolumetricPipelines = GetNonVolumetricPipelines(pipelines, m_NonVolumetricSLPipelines);
		if (HasNonVolumetricPipelines())
			PreparePipelines(nonVolumetricPipelines);

		const auto& lightMatrices = m_Renderer.GetLightMatrices();
		const auto& spotLights = m_Renderer.GetCulledSpotLights();
		for (uint32_t i = 0; i < (uint32_t)m_SpotLightIndices.size(); ++i)
		{
			const auto& spotLight = spotLights[m_SpotLightIndices[i]];
			const uint32_t slot = spotLight.ShadowMapIndex;

			ShadowMapView view;
			view.DepthFramebuffer = m_SLFramebuffers[slot];
			view.PushData = &lightMatrices[spotLight.ViewProjOffset];
			view.CullingView = m_SpotLightsFirstCullingView + i;
			if (bTranslucencyShadowsEnabled)
				view.TranslucentFramebuffer = m_SLCFramebuffers[slot];
			RenderShadowMap(cmd, spotLight.IsVolumetric() ? pipelines : nonVolumetricPipelines, view);
		}
	}

	void ShadowPassTask::InitOpacityMaskedMeshPipelines()
	{
		// For directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.bWriteDepth = true;
			depthAttachment.ClearOperation = ClearOperation::Clear;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderMeshesTask::PerInstanceAttribs;
			state.SecondaryVertexAttribs = RenderMeshesTask::SecondaryVertexAttribs;
			CreatePipeline(m_OpacityMDLPipeline, state);

			const ShaderDefines defines = { {"EG_MATERIALS_REQUIRED", ""} };
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			CreatePipeline(m_MaskedMDLPipeline, state);
		}

		// For point lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Clear;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_POINT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, defines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.PerInstanceAttribs = RenderMeshesTask::PerInstanceAttribs;
			state.SecondaryVertexAttribs = RenderMeshesTask::SecondaryVertexAttribs;
			CreatePipeline(m_OpacityMPLPipeline, state);

			defines["EG_MATERIALS_REQUIRED"] = "";
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			CreatePipeline(m_MaskedMPLPipeline, state);
		}

		// For Spot lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Clear;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_SPOT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, defines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderMeshesTask::PerInstanceAttribs;
			state.SecondaryVertexAttribs = RenderMeshesTask::SecondaryVertexAttribs;
			CreatePipeline(m_OpacityMSLPipeline, state);

			defines["EG_MATERIALS_REQUIRED"] = "";
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			CreatePipeline(m_MaskedMSLPipeline, state);
		}
	}

	void ShadowPassTask::InitTranslucentMeshPipelines()
	{
		ShaderDefines fragmentDefines;
		if (bOutputColoredDepth)
			fragmentDefines["EG_OUTPUT_DEPTH"] = "";

		// For directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.bWriteDepth = false;
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			const ShaderDefines vertexDefines = { {"EG_MATERIALS_REQUIRED", ""} };

			PipelineGraphicsState state;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderMeshesTask::PerInstanceAttribs;
			state.SecondaryVertexAttribs = RenderMeshesTask::SecondaryVertexAttribs;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, vertexDefines);

			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Clear;
			colorAttachment.ClearColor = glm::vec4(1.f, 1.f, 1.f, 0.f);
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Clear;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			state.DepthStencilAttachment = depthAttachment;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);
			
			CreatePipeline(m_TranslucentMDLPipeline, state);
		}
	
		// For point lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_POINT_LIGHT_PASS"] = "";
			defines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.PerInstanceAttribs = RenderMeshesTask::PerInstanceAttribs;
			state.SecondaryVertexAttribs = RenderMeshesTask::SecondaryVertexAttribs;

			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);

			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImageCube();
			colorAttachment.ClearOperation = ClearOperation::Clear;
			colorAttachment.ClearColor = glm::vec4(1.f, 1.f, 1.f, 0.f);
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16Cube();
			depthColorAttachment.ClearOperation = ClearOperation::Clear;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentMPLPipeline, state);
		}
	
		// For Spot lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_SPOT_LIGHT_PASS"] = "";
			defines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderMeshesTask::PerInstanceAttribs;
			state.SecondaryVertexAttribs = RenderMeshesTask::SecondaryVertexAttribs;

			state.VertexShader = Shader::Create("shadow_maps/shadow_map_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);

			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Clear;
			colorAttachment.ClearColor = glm::vec4(1.f, 1.f, 1.f, 0.f);
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Clear;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentMSLPipeline, state);
		}
	}
	
	void ShadowPassTask::InitOpacitySkeletalMeshPipelines()
	{
		// For directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;

			CreatePipeline(m_OpacitySMDLPipeline, state);
		}

		// For point lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_POINT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, defines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;

			CreatePipeline(m_OpacitySMPLPipeline, state);
		}

		// For Spot lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_SPOT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, defines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;

			CreatePipeline(m_OpacitySMSLPipeline, state);
		}
	}

	void ShadowPassTask::InitMaskedSkeletalMeshPipelines()
	{
		// For directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			const ShaderDefines defines = { {"EG_MATERIALS_REQUIRED", ""} };
			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;

			CreatePipeline(m_MaskedSMDLPipeline, state);
		}

		// For point lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_POINT_LIGHT_PASS"] = "";
			defines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;

			CreatePipeline(m_MaskedSMPLPipeline, state);
		}

		// For Spot lights
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_SPOT_LIGHT_PASS"] = "";
			defines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;

			CreatePipeline(m_MaskedSMSLPipeline, state);
		}
	}

	void ShadowPassTask::InitTranslucentSkeletalMeshPipelines()
	{
		ShaderDefines fragmentDefines;
		if (bOutputColoredDepth)
			fragmentDefines["EG_OUTPUT_DEPTH"] = "";

		// For directional light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			const ShaderDefines vertexDefines = { {"EG_MATERIALS_REQUIRED", ""} };

			PipelineGraphicsState state;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, vertexDefines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentSMDLPipeline, state);
		}

		// For point lights
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImageCube();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16Cube();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_POINT_LIGHT_PASS"] = "";
			defines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;

			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentSMPLPipeline, state);
		}

		// For Spot lights
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines defines;
			defines["EG_SPOT_LIGHT_PASS"] = "";
			defines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_skeletal_meshes.vert", ShaderType::Vertex, defines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentSMSLPipeline, state);
		}
	}

	void ShadowPassTask::InitOpacitySpritesPipelines()
	{
		// Directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_OpacitySDLPipeline, state);
		}

		// Point light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, plDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face

			CreatePipeline(m_OpacitySPLPipeline, state);
		}

		// Spot light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, slDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_OpacitySSLPipeline, state);
		}
	}

	void ShadowPassTask::InitMaskedSpritesPipelines()
	{
		// Directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, { {"EG_MATERIALS_REQUIRED", ""} });
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_MaskedSDLPipeline, state);
		}

		// Point light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";
			plDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, plDefines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face

			CreatePipeline(m_MaskedSPLPipeline, state);
		}

		// Spot light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";
			slDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, slDefines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_masked.frag", ShaderType::Fragment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_MaskedSSLPipeline, state);
		}
	}
	
	void ShadowPassTask::InitTranslucentSpritesPipelines()
	{
		ShaderDefines fragmentDefines;
		if (bOutputColoredDepth)
			fragmentDefines["EG_OUTPUT_DEPTH"] = "";

		// Directional light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, { {"EG_MATERIALS_REQUIRED", ""} });
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentSDLPipeline, state);
		}

		// Point light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImageCube();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16Cube();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";
			plDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, plDefines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentSPLPipeline, state);
		}

		// Spot light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";
			slDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_sprites.vert", ShaderType::Vertex, slDefines);
			state.FragmentShader = Shader::Create("shadow_maps/shadow_map_translucent.frag", ShaderType::Fragment, fragmentDefines);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentSSLPipeline, state);
		}
	}

	void ShadowPassTask::InitOpaqueLitTextsPipelines()
	{
		Ref<Shader> fragShader = Shader::Create("shadow_maps/shadow_map_texts_lit.frag", ShaderType::Fragment);

		// Directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_OpaqueLitTDLPipeline, state);
		}

		// Point light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, plDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face

			CreatePipeline(m_OpaqueLitTPLPipeline, state);
		}

		// Spot light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, slDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_OpaqueLitTSLPipeline, state);
		}
	}
	
	void ShadowPassTask::InitMaskedLitTextsPipelines()
	{
		Ref<Shader> fragShader = Shader::Create("shadow_maps/shadow_map_texts_lit.frag", ShaderType::Fragment, { {"EG_MASKED", ""}, {"EG_MATERIALS_REQUIRED", ""} });

		// Directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, { {"EG_MATERIALS_REQUIRED", ""} });
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_MaskedLitTDLPipeline, state);
		}

		// Point light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";
			plDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, plDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face

			CreatePipeline(m_MaskedLitTPLPipeline, state);
		}

		// Spot light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";
			slDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, slDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_MaskedLitTSLPipeline, state);
		}
	}
	
	void ShadowPassTask::InitTranslucentLitTextsPipelines()
	{
		ShaderDefines fragmentDefines;
		fragmentDefines["EG_TRANSLUCENT"] = "";
		fragmentDefines["EG_MATERIALS_REQUIRED"] = "";
		if (bOutputColoredDepth)
			fragmentDefines["EG_OUTPUT_DEPTH"] = "";

		Ref<Shader> fragShader = Shader::Create("shadow_maps/shadow_map_texts_lit.frag", ShaderType::Fragment, fragmentDefines);

		// Directional light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, { {"EG_MATERIALS_REQUIRED", ""} });
			state.FragmentShader = fragShader;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_TranslucentLitTDLPipeline, state);
		}

		// Point light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImageCube();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16Cube();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";
			plDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, plDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentLitTPLPipeline, state);
		}

		// Spot light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";
			slDefines["EG_MATERIALS_REQUIRED"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_lit.vert", ShaderType::Vertex, slDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentLitTSLPipeline, state);
		}
	}

	void ShadowPassTask::InitUnlitTextsPipelines()
	{
		Ref<Shader> fragShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.frag", ShaderType::Fragment);

		// Directional light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.vert", ShaderType::Vertex);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::None;

			CreatePipeline(m_UnlitTDLPipeline, state);
		}

		// Point light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.vert", ShaderType::Vertex, plDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::None;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face

			CreatePipeline(m_UnlitTPLPipeline, state);
		}

		// Spot light
		{
			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.vert", ShaderType::Vertex, slDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::None;

			CreatePipeline(m_UnlitTSLPipeline, state);
		}
	}

	void ShadowPassTask::InitTranslucentUnlitTextsPipelines()
	{
		ShaderDefines vertexDefines = { {"EG_TRANSLUCENT", ""} };
		ShaderDefines fragmentDefines;
		fragmentDefines["EG_TRANSLUCENT"] = "";
		if (bOutputColoredDepth)
			fragmentDefines["EG_OUTPUT_DEPTH"] = "";

		Ref<Shader> fragShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.frag", ShaderType::Fragment, fragmentDefines);

		// Directional light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.vert", ShaderType::Vertex, vertexDefines);
			state.FragmentShader = fragShader;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;

			CreatePipeline(m_TranslucentUnlitTDLPipeline, state);
		}

		// Point light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImageCube();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16Cube();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthCubeImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines plDefines = vertexDefines;
			plDefines["EG_POINT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.vert", ShaderType::Vertex, plDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.FramebufferLayers = EG_POINT_LIGHT_FACES; // A layer per cube face
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentUnlitTPLPipeline, state);
		}

		// Spot light
		{
			ColorAttachment colorAttachment;
			colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			colorAttachment.Image = RenderManager::GetDummyImage();
			colorAttachment.ClearOperation = ClearOperation::Load;
			colorAttachment.bBlendEnabled = true;
			colorAttachment.BlendingState.BlendSrc = BlendFactor::Zero;
			colorAttachment.BlendingState.BlendDst = BlendFactor::SrcColor;
			colorAttachment.BlendingState.BlendOp = BlendOperation::Add;

			ColorAttachment depthColorAttachment;
			depthColorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			depthColorAttachment.Image = RenderManager::GetDummyImageR16();
			depthColorAttachment.ClearOperation = ClearOperation::Load;
			depthColorAttachment.bBlendEnabled = true;
			depthColorAttachment.BlendingState.BlendSrc = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendDst = BlendFactor::One;
			depthColorAttachment.BlendingState.BlendOp = BlendOperation::Max;

			DepthStencilAttachment depthAttachment;
			depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
			depthAttachment.Image = RenderManager::GetDummyDepthImage();
			depthAttachment.ClearOperation = ClearOperation::Load;
			depthAttachment.bWriteDepth = false;
			depthAttachment.DepthCompareOp = CompareOperation::Greater;

			ShaderDefines slDefines = vertexDefines;
			slDefines["EG_SPOT_LIGHT_PASS"] = "";

			PipelineGraphicsState state;
			state.VertexShader = Shader::Create("shadow_maps/shadow_map_texts_unlit.vert", ShaderType::Vertex, slDefines);
			state.FragmentShader = fragShader;
			state.DepthStencilAttachment = depthAttachment;
			state.CullMode = CullMode::Dynamic;
			state.ColorAttachments.push_back(colorAttachment);
			if (bOutputColoredDepth)
				state.ColorAttachments.push_back(depthColorAttachment);

			CreatePipeline(m_TranslucentUnlitTSLPipeline, state);
		}
	}
	
	void ShadowPassTask::CreateIfNeededDirectionalLightShadowMaps()
	{
		if (m_DLShadowMaps[0] != RenderManager::GetDummyDepthImage())
			return;

		InitDirectionalLightShadowMaps();
	}

	void ShadowPassTask::InitDirectionalLightShadowMaps()
	{
		m_DLShadowMaps.resize(EG_CASCADES_COUNT);
		m_DLFramebuffers.resize(EG_CASCADES_COUNT);

		const auto& csmSizes = m_Settings.DirLightShadowMapSizes;
		for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
		{
			const glm::uvec3 size = glm::uvec3(csmSizes[i], csmSizes[i], 1);
			m_DLShadowMaps[i] = CreateDepthImage(size, std::string("Shadow Maps/Directional/Regular#") + std::to_string(i), false, m_Settings.bUse16BitDepth);
		}

		const void* renderPassHandle = m_OpacityMDLPipeline->GetRenderPassHandle();
		for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
			m_DLFramebuffers[i] = Framebuffer::Create({ m_DLShadowMaps[i] }, glm::uvec2(csmSizes[i]), renderPassHandle);
	}
	
	void ShadowPassTask::FreeDirectionalLightShadowMaps()
	{
		std::fill(m_DLShadowMaps.begin(), m_DLShadowMaps.end(), RenderManager::GetDummyDepthImage());
		m_DLFramebuffers.clear();
	}
	
	void ShadowPassTask::CreateIfNeededColoredDirectionalLightShadowMaps()
	{
		if (m_DLCShadowMaps[0] != RenderManager::GetDummyImage())
			return;

		InitColoredDirectionalLightShadowMaps();
	}

	void ShadowPassTask::InitColoredDirectionalLightShadowMaps()
	{
		const bool bColoredDepth = LightOutputsColoredDepth(m_Renderer.GetDirectionalLight().IsVolumetric());
		m_DLCShadowMaps.resize(EG_CASCADES_COUNT);
		if (bColoredDepth)
			m_DLCDShadowMaps.resize(EG_CASCADES_COUNT);
		else
			std::fill(m_DLCDShadowMaps.begin(), m_DLCDShadowMaps.end(), RenderManager::GetDummyImageR16());

		const auto& csmSizes = m_Settings.DirLightShadowMapSizes;
		for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
		{
			const glm::uvec3 size = glm::uvec3(csmSizes[i], csmSizes[i], 1);
			m_DLCShadowMaps[i] = CreateColoredFilterImage(size, std::string("Shadow Maps/Directional/Colored#") + std::to_string(i), false);
			if (bColoredDepth)
				m_DLCDShadowMaps[i] = CreateDepthImage16(size, std::string("Shadow Maps/Directional/Colored Depth#") + std::to_string(i), false);
		}
	}

	void ShadowPassTask::InitColoredDirectionalLightFramebuffers(std::vector<Ref<Framebuffer>>& framebuffers, const Ref<PipelineGraphics>& pipeline)
	{
		const auto& csmSizes = m_Settings.DirLightShadowMapSizes;
		const auto& nonTraslucentShadowMaps = m_DLShadowMaps;

		// Note: without the colored depth, the framebuffers are used with the non-volumetric pipelines
		const bool bColoredDepth = m_DLCDShadowMaps[0] != RenderManager::GetDummyImageR16();
		const void* renderPassHandle = (bColoredDepth || !bOutputColoredDepth ? pipeline : m_NonVolumetricDLPipelines.Meshes)->GetRenderPassHandle();
		framebuffers.resize(EG_CASCADES_COUNT);
		for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
		{
			std::vector<Ref<Image>> attachments;
			attachments.reserve(3);

			attachments.push_back(m_DLCShadowMaps[i]);
			if (bColoredDepth)
				attachments.push_back(m_DLCDShadowMaps[i]);
			attachments.push_back(nonTraslucentShadowMaps[i]);

			framebuffers[i] = Framebuffer::Create(attachments, glm::uvec2(csmSizes[i]), renderPassHandle);
		}
	}
	
	void ShadowPassTask::FreeColoredDirectionalLightShadowMaps()
	{
		std::fill(m_DLCShadowMaps.begin(), m_DLCShadowMaps.end(), RenderManager::GetDummyImage());
		std::fill(m_DLCDShadowMaps.begin(), m_DLCDShadowMaps.end(), RenderManager::GetDummyImageR16());
		m_DLCFramebuffers.clear();
	}
	
	void ShadowPassTask::HandleColoredCubeShadowMaps()
	{
		m_CubeShadowMapsColored.clear();
		m_CubeShadowMapsColoredDepth.clear();
		m_CubeFramebuffersColored.clear();
	}

	void ShadowPassTask::HandleColoredSpotLightShadowMaps()
	{
		m_SLCShadowMaps.clear();
		m_SLCDShadowMaps.clear();
		m_SLCFramebuffers.clear();
	}
}
