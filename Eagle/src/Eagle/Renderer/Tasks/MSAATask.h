#pragma once

#include "RendererTask.h"
#include "DepthPrepassTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineCompute.h"

namespace Eagle
{
	class Image;

	class MSAATask : public RendererTask
	{
	public:
		MSAATask(SceneRenderer& renderer);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;
		void OnResize(glm::uvec2 size) override;

		void InitWithOptions(const SceneRendererSettings& settings) override
		{
			if (m_Samples != settings.MSAAParams.Samples)
			{
				m_Samples = settings.MSAAParams.Samples;
				CreateMSAATextures();
				InitApplyPipeline();
			}
			InitDepthPrepass();
		}

	private:
		void CreateMSAATextures();

		void InitDepthPrepass();
		void InitApplyPipeline();

		void InitPipelines();

	private:
		Ref<DepthPrepassTask> m_DepthPrepass;
		Ref<PipelineCompute> m_ApplyMSAAPipeline;

		Ref<Image> m_MSAADepth;
		Ref<Image> m_MSAANormals;
		Ref<Image> m_ResolveInput;

		MSAASamples m_Samples;
	};
}
