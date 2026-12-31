#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/IBLResources.h"
#include "Eagle/Renderer/SkyShaderData.h"
#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"

namespace Eagle
{
	// Renders the procedural sky into a cubemap and generates IBL from it
	class SkyLightTask : public RendererTask
	{
	public:
		SkyLightTask(SceneRenderer& renderer);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;

		IBL::Images GetIBL() const;

	private:
		// Draws a single face
		struct WorkItem
		{
			uint64_t Samples = 0;
			uint32_t Mip = 0;
			uint32_t Face = 0;
			bool bIrradiance = false;
		};

		void InitPipelines();
		void InitWorkItems();
		void CaptureSky(const Ref<CommandBuffer>& cmd);

	private:
		static constexpr uint32_t s_CubeSize = 128; // Also the size of the prefiltered map. Must be a power of 2

		Ref<Image> m_Cube;
		Ref<Sampler> m_CubeSampler;
		IBL::Framebuffers m_CubeFramebuffers;

		// One is used to light the scene while the other one is being generated
		std::array<IBL::Resources, 2> m_Results;
		uint32_t m_CurrentResult = 0;

		Ref<PipelineGraphics> m_CapturePipeline;
		Ref<PipelineGraphics> m_IrradiancePipeline;
		Ref<PipelineGraphics> m_PrefilterPipeline;
		SkyCloudsConstants m_Clouds;

		SkySettings m_CapturedSky;
		glm::vec3 m_CapturedSunDirection = glm::vec3(0.f);
		glm::vec3 m_CapturedCloudsOffset = glm::vec3(0.f);
		float m_TimeSinceCapture = 0.f; // In seconds
		std::vector<WorkItem> m_WorkItems;
		size_t m_NextWorkItem = 0;
		uint64_t m_TotalSamples = 0; // Of all work items
		uint64_t m_GeneratedSamples = 0; // Of the current update
		uint32_t m_GeneratedFrames = 0; // Of the current update
		bool m_bGenerating = false;
		bool m_bReady = false;
	};
}
