#include "egpch.h"
#include "MSAATask.h"

#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	static SamplesCount MSAASamples2Samples(MSAASamples msaa)
	{
		switch (msaa)
		{
		case MSAASamples::x2: return SamplesCount::Samples2;
		case MSAASamples::x4: return SamplesCount::Samples4;
		case MSAASamples::x8: return SamplesCount::Samples8;
		default:
			EG_CORE_ASSERT(false);
			return SamplesCount::Samples1;
		}
	}

	MSAATask::MSAATask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		const auto& options = renderer.GetOptions_RT();
		m_Samples = options.MSAAParams.Samples;

		CreateMSAATextures();
		InitPipelines();

		ImageSpecifications resolveInputSpecs = m_Renderer.GetOutputImageSpecs();
		resolveInputSpecs.Usage = ImageUsage::Sampled | ImageUsage::TransferDst;
		resolveInputSpecs.Layout = ImageLayoutType::Unknown;
		m_ResolveInput = Image::Create(resolveInputSpecs, "Anti-Aliasing/MSAA/Resolve Input");
	}
	
	void MSAATask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Deferred MSAA");
		EG_CPU_TIMING_SCOPED("Deferred MSAA");

		cmd->ClearDepthStencilImage(m_MSAADepth, 0.0, 0, m_MSAADepth->GetLayout(), ImageLayoutType::DepthStencilWrite);

		m_DepthPrepass->RecordCommandBuffer(cmd);

		// Resolve pass
		{
			EG_GPU_TIMING_SCOPED(cmd, "Deferred MSAA. Resolve AA");
			EG_CPU_TIMING_SCOPED("Deferred MSAA. Resolve AA");

			struct PushConstants
			{
				glm::vec3 CameraPos = glm::vec3(0);
				float EdgeThreshold = 0.25f;
				glm::ivec2 Size = glm::ivec2{0};
				float NearPlane = 0;
				float FarPlane = 0;
				uint32_t VisualizeEdges = 0;
			} pushData;

			const auto& output = m_Renderer.GetOutput();
			const auto& depth = m_Renderer.GetGBuffer().Depth;
			const auto& normals = m_Renderer.GetGBuffer().Normals;

			const float nearPlane = m_Renderer.GetZNear();
			const float farPlane = m_Renderer.GetZFar();
			const glm::vec2 viewportSize = output->GetSize();
			const auto& options = m_Renderer.GetOptions_RT().MSAAParams;

			pushData.CameraPos = m_Renderer.GetViewPosition();
			pushData.EdgeThreshold = options.EdgeThreshold;
			pushData.Size = viewportSize;
			pushData.VisualizeEdges = options.bVisualizeEdges ? 1u : 0u;
			pushData.NearPlane = m_Renderer.GetZNear();
			pushData.FarPlane = m_Renderer.GetZFar();

			if (m_ResolveInput->GetSize() != output->GetSize())
				m_ResolveInput->Resize(output->GetSize());
			cmd->CopyImage(output, m_ResolveInput, m_ResolveInput->GetLayout(), ImageReadAccess::PixelShaderRead);

			const ImageLayout outputLayout = output->GetLayout();
			const ImageLayout depthLayout = depth->GetLayout();
			const ImageLayout normalsLayout = normals->GetLayout();

			cmd->TransitionLayout(output, outputLayout, ImageLayoutType::StorageImage);
			cmd->TransitionLayout(depth, depthLayout, ImageReadAccess::PixelShaderRead);
			cmd->TransitionLayout(normals, normalsLayout, ImageReadAccess::PixelShaderRead);
			cmd->TransitionLayout(m_MSAADepth, ImageLayoutType::DepthStencilWrite, ImageReadAccess::PixelShaderRead);
			cmd->TransitionLayout(m_MSAANormals, ImageLayoutType::RenderTarget, ImageReadAccess::PixelShaderRead);

			m_ApplyMSAAPipeline->SetImage(output, 0, 0);
			m_ApplyMSAAPipeline->SetImageSampler(m_ResolveInput, Sampler::BilinearSamplerClamp, 0, 1);
			m_ApplyMSAAPipeline->SetImageSampler(m_MSAADepth, Sampler::PointSampler, 0, 2);
			m_ApplyMSAAPipeline->SetImageSampler(m_MSAANormals, Sampler::PointSampler, 0, 3);
			m_ApplyMSAAPipeline->SetImageSampler(depth, Sampler::PointSampler, 0, 4);
			m_ApplyMSAAPipeline->SetImageSampler(normals, Sampler::PointSampler, 0, 5);
			m_ApplyMSAAPipeline->SetBuffer(m_Renderer.GetCameraMatricesBuffer(), 0, 6);

			const glm::uvec3 groupSize = m_ApplyMSAAPipeline->GetWorkGroupSize();
			const glm::uvec2 numGroups = CalcNumGroups(viewportSize, groupSize);
			cmd->Dispatch(m_ApplyMSAAPipeline, numGroups.x, numGroups.y, 1, &pushData);

			cmd->TransitionLayout(output, ImageLayoutType::StorageImage, outputLayout);
			cmd->TransitionLayout(depth, ImageReadAccess::PixelShaderRead, depthLayout);
			cmd->TransitionLayout(normals, ImageReadAccess::PixelShaderRead, normalsLayout);
			cmd->TransitionLayout(m_MSAADepth, ImageReadAccess::PixelShaderRead, ImageLayoutType::DepthStencilWrite);
			cmd->TransitionLayout(m_MSAANormals, ImageReadAccess::PixelShaderRead, ImageLayoutType::RenderTarget);
		}
	}

	void MSAATask::OnResize(glm::uvec2 size)
	{
		m_MSAADepth->Resize(glm::uvec3(size, 1u));
		m_MSAANormals->Resize(glm::uvec3(size, 1u));

		m_DepthPrepass->OnResize(size);
	}

	void MSAATask::CreateMSAATextures()
	{
		const SamplesCount samples = MSAASamples2Samples(m_Samples);
		// Depth
		{
			ImageSpecifications depthSpecs;
			depthSpecs.Format = Application::Get().GetRenderContext()->GetDepthFormat();
			depthSpecs.Layout = ImageLayoutType::DepthStencilWrite;
			depthSpecs.Size = m_MSAADepth ? m_MSAADepth->GetSize() : glm::uvec3(m_Renderer.GetViewportSize(), 1u);
			depthSpecs.Usage = ImageUsage::DepthStencilAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
			depthSpecs.SamplesCount = samples;
			m_MSAADepth = Image::Create(depthSpecs, "Anti-Aliasing/MSAA/Depth");
		}

		// Normals
		{
			ImageSpecifications normalSpecs;
			normalSpecs.Format = ImageFormat::R16G16_Float;
			normalSpecs.Layout = ImageLayoutType::RenderTarget;
			normalSpecs.Size = m_MSAANormals ? m_MSAANormals->GetSize() : glm::uvec3(m_Renderer.GetViewportSize(), 1u);
			normalSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled;
			normalSpecs.SamplesCount = samples;
			m_MSAANormals = Image::Create(normalSpecs, "Anti-Aliasing/MSAA/Normals");
		}
	}

	void MSAATask::InitPipelines()
	{
		InitDepthPrepass();
		InitApplyPipeline();
	}

	void MSAATask::InitDepthPrepass()
	{
		const auto& options = m_Renderer.GetOptions_RT();

		DepthPrepassConfig config;
		config.DebugName = "Deferred MSAA. Depth prepass";
		config.Depth = m_MSAADepth;
		config.Normals = m_MSAANormals;
		config.Geometry = DepthPrepassGeometry::All;
		if (!options.bEnableDebugLinesDepthTest) // Debug geometry doesn't write depth in this case
			config.Geometry = config.Geometry & (~DepthPrepassGeometry::DebugGeometry);
		config.BlendModes = DepthPrepassBlendMode::Opaque | DepthPrepassBlendMode::Masked;
		config.bAlphaToCoverage = true;
		config.LineWidth = options.LineWidth;

		if (m_DepthPrepass)
			m_DepthPrepass->SetConfig(config);
		else
			m_DepthPrepass = MakeRef<DepthPrepassTask>(m_Renderer, config);
	}

	void MSAATask::InitApplyPipeline()
	{
		ShaderDefines defines{};
		defines["EG_MSAA_SAMPLES"] = std::to_string(uint32_t(m_Samples));

		PipelineComputeState state{};
		state.ComputeShader = Shader::Create("msaa/msaa_resolve.comp", ShaderType::Compute, defines);
		m_ApplyMSAAPipeline = PipelineCompute::Create(state);
	}
}
