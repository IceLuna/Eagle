#pragma once

#include "RendererTask.h"

#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"

namespace Eagle
{
	class Buffer;

	class RenderTrianglesTask : public RendererTask
	{
	public:
		RenderTrianglesTask(SceneRenderer& renderer);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;

		void OnResize(const glm::uvec2 size) override
		{
			m_Pipeline->Resize(size.x, size.y);
			m_TranslucentPipeline->Resize(size.x, size.y);
		}

		void InitWithOptions(const SceneRendererSettings& settings) override
		{
			if (settings.bEnableDebugLinesDepthTest == bEnableDebugLinesDepthTest)
				return;

			bEnableDebugLinesDepthTest = settings.bEnableDebugLinesDepthTest;

			InitPipelines();
		}

		void SetDebugTriangles(const std::vector<RendererTriangle>& triangles);

		void DrawOpaque(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline) { Draw(cmd, pipeline, m_OpaqueVerticesCount, 0u); }

	private:
		void InitPipelines();
		void Draw(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, uint32_t verticesCount, uint32_t firstVertex);
		void RenderTriangles(const Ref<CommandBuffer>& cmd);
		void UploadVertexBuffer(const Ref<CommandBuffer>& cmd);

	private:
		Ref<PipelineGraphics> m_Pipeline;
		Ref<PipelineGraphics> m_TranslucentPipeline;
		Ref<Buffer> m_VertexBuffer;
		std::vector<RendererDebugVertex> m_Vertices; // Opaque triangles first, then translucent ones
		uint32_t m_OpaqueVerticesCount = 0u;
		bool bEnableDebugLinesDepthTest = true;

		static constexpr size_t s_DefaultTrianglesCount = 256; // How much triangles we can render without reallocating
		static constexpr size_t s_DefaultTrianglesVerticesCount = s_DefaultTrianglesCount * 3;
		static constexpr size_t s_BaseLinesVertexBufferSize = s_DefaultTrianglesVerticesCount * sizeof(RendererDebugVertex);
	};
}
