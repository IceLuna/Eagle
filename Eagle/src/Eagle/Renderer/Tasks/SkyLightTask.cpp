#include "egpch.h"
#include "SkyLightTask.h"

#include "Eagle/Renderer/RenderManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/Image.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/VidWrappers/Texture.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	SkyLightTask::SkyLightTask(SceneRenderer& renderer)
		: RendererTask(renderer)
		, m_Clouds(renderer.GetSkySettings())
	{
		constexpr ImageFormat format = ImageFormat::R16G16B16A16_Float;

		ImageSpecifications specs;
		specs.Size = glm::uvec3(s_CubeSize, s_CubeSize, 1u);
		specs.Format = format;
		specs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferSrc | ImageUsage::TransferDst;
		specs.Layout = ImageLayoutType::Unknown;
		specs.bIsCube = true;
		specs.MipsCount = UINT_MAX;
		m_Cube = Image::Create(specs, "Sky Light/Cube");
		m_CubeSampler = IBL::CreateCubemapSampler(m_Cube);

		for (size_t i = 0; i < m_Results.size(); ++i)
			m_Results[i] = IBL::Resources(format, s_CubeSize, "Sky Light/" + std::to_string(i));

		InitPipelines();
		InitWorkItems();
	}

	void SkyLightTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		const SkySettings& sky = m_Renderer.GetSkySettings();
		const glm::vec3 sunDirection = m_Renderer.GetSunDirection();
		const glm::vec3 cloudsOffset = m_Renderer.GetCloudsOffset();

		// Clouds move every frame, so they are captured with a set delay
		m_TimeSinceCapture += m_Renderer.GetGameDeltaTime_RT();
		const bool bUpdateClouds = sky.bCloudsUpdateLighting && (sky.bEnableCirrusClouds || sky.bEnableCumulusClouds) && cloudsOffset != m_CapturedCloudsOffset &&
			m_TimeSinceCapture >= m_Renderer.GetOptions_RT().SkyLightUpdateInterval;

		if (!m_bGenerating && m_bReady && sky == m_CapturedSky && sunDirection == m_CapturedSunDirection && !bUpdateClouds)
			return;

		EG_GPU_TIMING_SCOPED(cmd, "Sky Light");
		EG_CPU_TIMING_SCOPED("Sky Light");

		const uint32_t resultIndex = m_bReady ? 1u - m_CurrentResult : m_CurrentResult;
		const IBL::Resources& result = m_Results[resultIndex];

		// If the sky changes while the IBL is being generated, the current one is finished first.
		// Otherwise, nothing would ever be finished if the sky changes every frame
		if (!m_bGenerating)
		{
			m_CapturedSky = sky;
			m_CapturedSunDirection = sunDirection;
			m_CapturedCloudsOffset = cloudsOffset;
			m_TimeSinceCapture = 0.f;
			m_NextWorkItem = 0;
			m_GeneratedSamples = 0;
			m_GeneratedFrames = 0;
			m_bGenerating = true;

			CaptureSky(cmd);

			cmd->TransitionLayout(result.Irradiance, result.Irradiance->GetLayout(), ImageLayoutType::RenderTarget);
			cmd->TransitionLayout(result.Prefilter, result.Prefilter->GetLayout(), ImageLayoutType::RenderTarget);
		}

		m_IrradiancePipeline->SetImageSampler(m_Cube, m_CubeSampler, 0, 0);
		m_PrefilterPipeline->SetImageSampler(m_Cube, m_CubeSampler, 0, 0);

		// There's nothing to show yet, so the first one is generated at once
		const uint32_t updateFrames = m_bReady ? glm::max(m_Renderer.GetOptions_RT().SkyLightUpdateFrames, 1u) : 1u;
		m_GeneratedFrames = glm::min(m_GeneratedFrames + 1u, updateFrames);

		// How much should be done by the end of this frame. A limit per frame would take more frames than needed, since items can't be split
		const uint64_t targetSamples = m_TotalSamples * m_GeneratedFrames / updateFrames;
		for (; m_GeneratedSamples < targetSamples; ++m_NextWorkItem)
		{
			const WorkItem& item = m_WorkItems[m_NextWorkItem];
			if (item.bIrradiance)
				IBL::DrawCubemapFace(cmd, m_IrradiancePipeline, result.IrradianceFramebuffers[item.Face], item.Face);
			else
				result.DrawPrefilterFace(cmd, m_PrefilterPipeline, item.Mip, item.Face, s_CubeSize);

			m_GeneratedSamples += item.Samples;
			++m_Renderer.GetStats().DrawCalls;
		}

		if (m_NextWorkItem < m_WorkItems.size())
			return;

		m_CurrentResult = resultIndex;
		m_bGenerating = false;
		m_bReady = true;
	}

	IBL::Images SkyLightTask::GetIBL() const
	{
		const IBL::Resources& result = m_Results[m_CurrentResult];
		return { result.Irradiance, result.Prefilter, result.PrefilterSampler, m_bReady };
	}

	void SkyLightTask::CaptureSky(const Ref<CommandBuffer>& cmd)
	{
		const SkyCloudsConstants clouds(m_CapturedSky);
		if (clouds != m_Clouds)
		{
			m_Clouds = clouds;
			auto state = m_CapturePipeline->GetState();
			state.FragmentSpecializationInfo = m_Clouds.GetSpecializationInfo();
			m_CapturePipeline->SetState(state);
		}

		cmd->TransitionLayout(m_Cube, m_Cube->GetLayout(), ImageLayoutType::RenderTarget);

		const SkyPushData pushData(m_CapturedSky, m_CapturedSunDirection, 0.f, m_CapturedCloudsOffset);
		for (uint32_t face = 0; face < (uint32_t)m_CubeFramebuffers.size(); ++face)
			IBL::DrawCubemapFace(cmd, m_CapturePipeline, m_CubeFramebuffers[face], face, &pushData);

		cmd->TransitionLayout(m_Cube, ImageView{ 1u, m_Cube->GetMipsCount() - 1u }, ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
		cmd->GenerateMips(m_Cube, ImageReadAccess::PixelShaderRead, ImageReadAccess::PixelShaderRead);

		m_Renderer.GetStats().DrawCalls += (uint32_t)m_CubeFramebuffers.size();
	}

	void SkyLightTask::InitPipelines()
	{
		const Ref<Shader> skyShader = Shader::Create("skybox_sky.frag", ShaderType::Fragment, { {"EG_SKY_CAPTURE", ""} });
		m_CapturePipeline = RenderManager::CreateIBLPipeline(m_Cube, skyShader, m_Clouds.GetSpecializationInfo());
		m_IrradiancePipeline = RenderManager::CreateIrradiancePipeline(m_Results[0].Irradiance,
		{
			{ "EG_IRRADIANCE_SAMPLE_DELTA", "0.05f" } // If changed, update `InitWorkItems`
		});
		m_PrefilterPipeline = RenderManager::CreatePrefilterPipeline(m_Results[0].Prefilter);

		m_CubeFramebuffers = IBL::CreateCubemapFramebuffers(m_Cube, 0, m_CapturePipeline);
		for (IBL::Resources& result : m_Results)
			result.CreateFramebuffers(m_IrradiancePipeline, m_PrefilterPipeline);
	}

	void SkyLightTask::InitWorkItems()
	{
		// See `generate_irradiance.frag` and `prefilter_ibl.frag`
		constexpr uint64_t irradianceSamplesPerPixel = 126 * 32; // ceil(2 * PI / delta) * ceil(0.5 * PI / delta)
		constexpr uint64_t prefilterSamplesPerPixel = 1024;

		for (uint32_t face = 0; face < 6; ++face)
			m_WorkItems.push_back({ TextureCube::IrradianceSize * TextureCube::IrradianceSize * irradianceSamplesPerPixel, 0, face, true });

		for (uint32_t mip = 0; mip < m_Results[0].Prefilter->GetMipsCount(); ++mip)
		{
			const uint64_t size = s_CubeSize >> mip;
			const uint64_t samplesPerPixel = (mip == 0) ? 1 : prefilterSamplesPerPixel; // Mip 0 is a mirror reflection, so it's just a copy
			for (uint32_t face = 0; face < 6; ++face)
				m_WorkItems.push_back({ size * size * samplesPerPixel, mip, face, false });
		}

		for (const WorkItem& item : m_WorkItems)
			m_TotalSamples += item.Samples;
	}
}
