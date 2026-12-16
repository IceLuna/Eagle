#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/RendererUtils.h"
#include "Eagle/Renderer/VidWrappers/PipelineCompute.h"

namespace Eagle
{
	class HZBTask : public RendererTask
	{
	public:
        HZBTask(SceneRenderer& renderer, HZBReductionMode mode);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;
		void OnResize(const glm::uvec2 size) override;

	private:
        void InitPipeline();
        void InitMips();

	private:
        Ref<PipelineCompute> m_Pipeline;
        Ref<Buffer> m_TempDepthCopy;
        Ref<Sampler> m_Sampler;
        std::vector<ImageView> m_HZBMipViews;
        HZBReductionMode m_Reduction = HZBReductionMode::Max;
	};
}
