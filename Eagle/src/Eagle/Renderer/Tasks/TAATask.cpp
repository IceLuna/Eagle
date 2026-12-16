#include "egpch.h"
#include "TAATask.h"

#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	TAATask::TAATask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		m_FinalImage = m_Renderer.GetHDROutput();
		InitPipeline();
	}
	
	void TAATask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "TAA");
		EG_CPU_TIMING_SCOPED("TAA");

		struct PushData
		{
			glm::uvec2 Size;
			glm::vec2 TexelSize;
			uint32_t ResetHistory = 0;
		} pushData;
		pushData.Size = m_FinalImage->GetSize();
		pushData.TexelSize = 1.f / glm::vec2(pushData.Size);

		const auto& size = pushData.Size;
		const glm::uvec3 groupSize = m_Pipeline->GetWorkGroupSize();
		const glm::uvec2 numGroups = CalcNumGroups(size, groupSize);

		if (!m_HistoryImages[0])
		{
			ImageSpecifications colorSpecs;
			colorSpecs.Format = m_FinalImage->GetFormat();
			colorSpecs.Size = { size.x, size.y, 1 };
			colorSpecs.Usage = ImageUsage::Storage | ImageUsage::TransferSrc;
			m_Result = Image::Create(colorSpecs, "Anti-Aliasing/TAA/Result");

			// The history is accumulated with higher precision than the output, otherwise it converges to a biased color
			colorSpecs.Format = ImageFormat::R16G16B16A16_Float;
			colorSpecs.Usage = ImageUsage::Sampled | ImageUsage::Storage;
			for (uint32_t i = 0; i < m_HistoryImages.size(); ++i)
				m_HistoryImages[i] = Image::Create(colorSpecs, "Anti-Aliasing/TAA/History " + std::to_string(i));

			cmd->TransitionLayout(m_Result, ImageLayoutType::Unknown, ImageLayoutType::StorageImage);

			pushData.ResetHistory = 1;
		}

		auto& stats = m_Renderer.GetStats();
		const auto& gbuffer = m_Renderer.GetGBuffer();
		const auto& historyRead = m_HistoryImages[m_PingPong];
		const auto& historyWrite = m_HistoryImages[1u - m_PingPong];

		m_Pipeline->SetImageSampler(historyRead, Sampler::BilinearSamplerClamp, 0, 0);
		m_Pipeline->SetImageSampler(gbuffer.Motion, Sampler::PointSamplerClamp, 0, 1);
		m_Pipeline->SetImage(m_FinalImage, 0, 2);
		m_Pipeline->SetImage(m_Result, 0, 3);
		m_Pipeline->SetImage(historyWrite, 0, 4);
		m_Pipeline->SetBuffer(m_Renderer.GetExposureBuffer(), 0, 5);

		const ImageLayout finalLayout = m_FinalImage->GetLayout();
		const ImageLayout motionLayout = gbuffer.Motion->GetLayout();

		cmd->TransitionLayout(historyRead, historyRead->GetLayout(), ImageReadAccess::NonPixelShaderRead);
		cmd->TransitionLayout(historyWrite, historyWrite->GetLayout(), ImageLayoutType::StorageImage);
		cmd->TransitionLayout(m_FinalImage, finalLayout, ImageLayoutType::StorageImage);
		cmd->TransitionLayout(gbuffer.Motion, motionLayout, ImageReadAccess::PixelShaderRead);

		cmd->Dispatch(m_Pipeline, numGroups.x, numGroups.y, 1, &pushData);
		++stats.Dispatches;

		cmd->TransitionLayout(m_FinalImage, ImageLayoutType::StorageImage, finalLayout);
		cmd->TransitionLayout(gbuffer.Motion, ImageReadAccess::PixelShaderRead, motionLayout);
		
		cmd->CopyImage(m_Result, ImageView{}, m_FinalImage, ImageView{}, glm::ivec3{0}, glm::ivec3{0}, m_FinalImage->GetSize());

		m_PingPong = 1u - m_PingPong;
	}

	void TAATask::OnResize(glm::uvec2 size)
	{
		for (uint32_t i = 0; i < m_HistoryImages.size(); ++i)
			m_HistoryImages[i].reset();
		m_Result.reset();
	}
	
	void TAATask::InitPipeline()
	{
		PipelineComputeState state;
		state.ComputeShader = Shader::Create("taa.comp", ShaderType::Compute);
		m_Pipeline = PipelineCompute::Create(state);
	}
}
