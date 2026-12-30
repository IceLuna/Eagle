#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/SkyShaderData.h"
#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"

namespace Eagle
{
	class Image;

	class SkyboxPassTask : public RendererTask
	{
	public:
		SkyboxPassTask(SceneRenderer& renderer);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;
		void InitWithOptions(const SceneRendererSettings& settings) override;
		void OnResize(glm::uvec2 size) override
		{
			m_IBLPipeline->Resize(size.x, size.y);
			m_SkyPipeline->Resize(size.x, size.y);
		}

	private:
		void InitPipeline();
		void ReloadSkyPipeline();

	private:
		Ref<PipelineGraphics> m_IBLPipeline;
		Ref<PipelineGraphics> m_SkyPipeline;
		bool bMotionRequired = false;

		SkyCloudsConstants m_Clouds;
	};
}
