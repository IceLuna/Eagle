#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineCompute.h"

namespace Eagle
{
	class Image;

	class TAATask : public RendererTask
	{
	public:
		TAATask(SceneRenderer& renderer);
		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;

		void OnResize(glm::uvec2 size) override;

	private:
		void InitPipeline();

	private:
		Ref<PipelineCompute> m_Pipeline;
		Ref<Image> m_FinalImage;
		std::array<Ref<Image>, 2> m_HistoryImages;
		Ref<Image> m_Result;
		uint8_t m_PingPong = 0u;
	};
}
