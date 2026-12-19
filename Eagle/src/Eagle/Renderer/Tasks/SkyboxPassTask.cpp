#include "egpch.h"
#include "SkyboxPassTask.h"

#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/VidWrappers/Texture.h"

#include "Eagle/Asset/Asset.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	SkyboxPassTask::SkyboxPassTask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		const auto& sky = m_Renderer.GetSkySettings();
		m_Clouds.bCirrus = sky.bEnableCirrusClouds;
		m_Clouds.bCumulus = sky.bEnableCumulusClouds;
		m_Clouds.CumulusLayers = sky.CumulusLayers;

		bMotionRequired = m_Renderer.GetOptions_RT().InternalState.bMotionBuffer;
		InitPipeline();
	}

	void SkyboxPassTask::InitWithOptions(const SceneRendererSettings& settings)
	{
		if (bMotionRequired == settings.InternalState.bMotionBuffer)
			return;

		bMotionRequired = settings.InternalState.bMotionBuffer;
		InitPipeline();
	}

	void SkyboxPassTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		const auto& skybox = m_Renderer.GetSkybox();
		const bool bSkyboxValid = skybox && skybox->GetTexture()->IsLoaded();
		const bool bSkyAsBackground = m_Renderer.GetUseSkyAsBackground();

		if (!bSkyboxValid && !bSkyAsBackground)
			return;

		EG_GPU_TIMING_SCOPED(cmd, "Skybox Pass");
		EG_CPU_TIMING_SCOPED("Skybox Pass");

		const glm::mat4 ViewProj = m_Renderer.GetProjectionMatrix() * glm::mat4(glm::mat3(m_Renderer.GetViewMatrix()));

		if (bSkyAsBackground)
		{
			struct PushData
			{
				glm::vec3 SunPos = glm::vec3(0.f, 0.f, -1.f);
				float SkyIntensity = 11.f;

				glm::vec3 Nitrogen = glm::vec3(0.650f, 0.570f, 0.475f);
				float CloudsIntensity = 1.f;
				float ScatteringDir = 0.995f;

				float Cirrus = 0.4f;
				float Cumulus = 0.8f;
			} pushData;

			const auto& sky = m_Renderer.GetSkySettings();

			pushData.SunPos = sky.SunPos;
			pushData.SkyIntensity = sky.SkyIntensity;
			pushData.CloudsIntensity = sky.CloudsIntensity;
			pushData.Nitrogen = sky.CloudsColor;
			pushData.ScatteringDir = sky.Scattering;
			pushData.Cirrus = sky.Cirrus;
			pushData.Cumulus = sky.Cumulus;

			Clouds clouds;
			clouds.bCirrus = sky.bEnableCirrusClouds;
			clouds.bCumulus = sky.bEnableCumulusClouds;
			clouds.CumulusLayers = sky.CumulusLayers;
			if (clouds != m_Clouds)
			{
				m_Clouds = clouds;
				ReloadSkyPipeline();
			}

			if (bMotionRequired)
				m_SkyPipeline->SetBuffer(m_Renderer.GetCameraMatricesBuffer(), 0, 1);
			cmd->BeginGraphics(m_SkyPipeline);
			cmd->SetGraphicsRootConstants(&ViewProj[0][0], &pushData);
		}
		else
		{
			m_IBLPipeline->SetImageSampler(skybox->GetTexture()->GetImage(), Sampler::BilinearSampler, 0, 0);
			if (bMotionRequired)
				m_IBLPipeline->SetBuffer(m_Renderer.GetCameraMatricesBuffer(), 0, 1);
			const float intensity = m_Renderer.GetSkyboxIntensity();
			cmd->BeginGraphics(m_IBLPipeline);
			cmd->SetGraphicsRootConstants(&ViewProj[0][0], &intensity);
		}
		cmd->Draw(36, 0);
		cmd->EndGraphics();

		auto& stats = m_Renderer.GetStats();
		++stats.DrawCalls;
	}

	void SkyboxPassTask::InitPipeline()
	{
		ColorAttachment colorAttachment;
		colorAttachment.ClearOperation = ClearOperation::Load;
		colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
		colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
		colorAttachment.Image = m_Renderer.GetHDROutput();

		DepthStencilAttachment depthAttachment;
		depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
		depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
		depthAttachment.Image = m_Renderer.GetGBuffer().Depth;
		depthAttachment.bWriteDepth = false;
		depthAttachment.ClearOperation = ClearOperation::Load;
		depthAttachment.DepthCompareOp = CompareOperation::GreaterEqual;

		ShaderDefines defines;
		if (bMotionRequired)
			defines["EG_MOTION"] = "";

		PipelineGraphicsState state;
		state.VertexShader = Shader::Create("skybox.vert", ShaderType::Vertex, defines);
		state.FragmentShader = Shader::Create("skybox_ibl.frag", ShaderType::Fragment, defines);
		state.ColorAttachments.push_back(colorAttachment);
		if (bMotionRequired)
		{
			ColorAttachment motionAttachment;
			motionAttachment.Image = m_Renderer.GetGBuffer().Motion;
			motionAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			motionAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			motionAttachment.ClearOperation = ClearOperation::Load;
			state.ColorAttachments.push_back(motionAttachment);
		}
		state.DepthStencilAttachment = depthAttachment;
		state.CullMode = CullMode::Back;

		if (m_IBLPipeline)
			m_IBLPipeline->SetState(state);
		else
			m_IBLPipeline = PipelineGraphics::Create(state);

		state.FragmentShader = Shader::Create("skybox_sky.frag", ShaderType::Fragment, defines);
		
		ShaderSpecializationInfo constants;
		constants.Data = &m_Clouds;
		constants.Size = sizeof(Clouds);
		constants.MapEntries = { {0, 0, 4}, {1, 4, 4}, {2, 8, 4} };
		state.FragmentSpecializationInfo = constants;

		if (m_SkyPipeline)
			m_SkyPipeline->SetState(state);
		else
			m_SkyPipeline = PipelineGraphics::Create(state);
	}
	
	void SkyboxPassTask::ReloadSkyPipeline()
	{
		auto state = m_SkyPipeline->GetState();
		ShaderSpecializationInfo constants;
		constants.Data = &m_Clouds;
		constants.Size = sizeof(Clouds);
		constants.MapEntries = { {0, 0, 4}, {1, 4, 4}, {2, 8, 4} };
		state.FragmentSpecializationInfo = constants;

		m_SkyPipeline->SetState(state);
	}
}
