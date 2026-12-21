#include "egpch.h"
#include "HZBTask.h"

#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/VidWrappers/Image.h"
#include "Eagle/Renderer/VidWrappers/Sampler.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	HZBTask::HZBTask(SceneRenderer& renderer, HZBReductionMode mode)
		: RendererTask(renderer)
        , m_Reduction(mode)
	{
        InitPipeline();
        InitMips();
	}

	void HZBTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
        EG_GPU_TIMING_SCOPED(cmd, "HZB generation");
        EG_CPU_TIMING_SCOPED("HZB generation");

        const auto& gbuffer = m_Renderer.GetGBuffer();
        const auto& hzb = GetHZB();
        const auto& depth = gbuffer.Depth;

        // HZB is half-res. mip0 is built from the depth buffer
        const uint32_t mipCount = hzb->GetMipsCount();
        glm::uvec2 mipSize = m_Renderer.GetViewportSize();

        struct PushConstants
        {
            glm::uvec2 Size;
            glm::uvec2 PrevSize;
            int PrevMipLevel;
        } pushData;

        const ImageLayout oldDepthLayout = depth->GetLayout();
        cmd->TransitionLayout(depth, oldDepthLayout, ImageReadAccess::NonPixelShaderRead);
        cmd->TransitionLayout(hzb, hzb->GetLayout(), ImageLayoutType::StorageImage);

        m_Pipeline->SetImageSampler(hzb, m_Sampler, 0, 0);
        m_Pipeline->SetImageArray(hzb, m_HZBMipViews, 0, 1);
        m_Pipeline->SetImageSampler(depth, Sampler::PointSamplerClamp, 0, 2);

        auto& stats = m_Renderer.GetStats();
        for (uint32_t mip = 0; mip < mipCount; ++mip)
        {
            pushData.PrevMipLevel = int(mip) - 1; // -1 - the depth buffer
            pushData.PrevSize = mipSize;
            mipSize = (mip == 0) ? glm::uvec2(hzb->GetSize()) : glm::max(mipSize >> 1u, glm::uvec2(1u));
            pushData.Size = mipSize;

            const glm::uvec3 groupSize = m_Pipeline->GetWorkGroupSize();
            const glm::uvec2 numGroups = CalcNumGroups(mipSize, groupSize);

            if (mip > 0)
                cmd->TransitionLayout(hzb, m_HZBMipViews[mip - 1], ImageLayoutType::StorageImage, ImageLayoutType::StorageImage);

            cmd->Dispatch(m_Pipeline, numGroups.x, numGroups.y, 1, &pushData);
            ++stats.Dispatches;
        }

        cmd->TransitionLayout(hzb, ImageLayoutType::StorageImage, ImageReadAccess::PixelShaderRead);
        cmd->TransitionLayout(depth, ImageReadAccess::NonPixelShaderRead, oldDepthLayout);
    }

	void HZBTask::OnResize(const glm::uvec2 size)
	{
        InitMips();
	}

	void HZBTask::InitPipeline()
	{
        ShaderDefines defines;
        if (m_Reduction == HZBReductionMode::Max)
            defines["HZB_MAX"] = "";

        PipelineComputeState state{};
        state.ComputeShader = Shader::Create("hzb.comp", ShaderType::Compute, defines);
        m_Pipeline = PipelineCompute::Create(state);
	}

	void HZBTask::InitMips()
	{
        m_HZBMipViews.resize(16);
        std::fill(m_HZBMipViews.begin(), m_HZBMipViews.end(), ImageView{});

        const uint32_t mipsCount = GetHZB()->GetMipsCount();
        for (uint32_t mip = 0; mip < mipsCount; ++mip)
            m_HZBMipViews[mip] = ImageView{ mip };

        m_Sampler = Sampler::Create(FilterMode::Point, AddressMode::ClampToOpaqueBlack, CompareOperation::Never, 0.f, float(mipsCount - 1), 1.f);
	}

    const Ref<Image>& HZBTask::GetHZB()
    {
        EG_CORE_ASSERT(m_Reduction == HZBReductionMode::Min, "Update the code below from `HZBMin` to `HZBMax` variable");

        const auto& gbuffer = m_Renderer.GetGBuffer();
        const auto& hzb = (m_Reduction == HZBReductionMode::Min) ? gbuffer.HZBMin : gbuffer.HZBMin;
        return hzb;
    }
}
