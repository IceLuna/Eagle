#pragma once

#include "Eagle/Classes/SkeletalMesh.h"
#include "RendererTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"

#include "GeometryManagerTask.h"
#include "FrustumCullingTask.h"

namespace Eagle
{
	class SkeletalMeshComponent;
	struct FrustumCulledMeshes;

	class RenderSkeletalMeshesTask : public RendererTask
	{
	public:
		RenderSkeletalMeshesTask(SceneRenderer& renderer);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override { Render(cmd, CullingPass::All); }
		void Render(const Ref<CommandBuffer>& cmd, CullingPass pass);
		void OnResize(glm::uvec2 size) override
		{
			m_OpaquePipeline->Resize(size.x, size.y);
			m_MaskedPipeline->Resize(size.x, size.y);
		}

		void InitWithOptions(const SceneRendererSettings& settings) override
		{
			if (bMotionRequired == settings.InternalState.bMotionBuffer &&
				bGeometricSpecularAA == settings.bGeometricSpecularAA &&
				m_DepthPrepass == settings.DepthPrepass)
				return;

			bMotionRequired = settings.InternalState.bMotionBuffer;
			bGeometricSpecularAA = settings.bGeometricSpecularAA;
			m_DepthPrepass = settings.DepthPrepass;

			InitPipeline();
		}

		
		static void DrawCulled(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, const SkeletalMeshGeometryData& buffers, const FrustumCulledMeshes& meshes,
			MaterialBlendMode blendMode, RenderStats& stats, const void* vertexPushData = nullptr, CullingPass pass = CullingPass::All);
		static void DrawShadowCasters(const Ref<CommandBuffer>& cmd, const SkeletalMeshGeometryData& buffers, const FrustumCulledMeshes& meshes,
			MaterialBlendMode blendMode, RenderStats& stats, uint32_t viewIndex, const void* vertexPushData = nullptr, CullMode singleSidedCullMode = CullMode::Front);

		inline static const std::vector<PipelineGraphicsState::VertexInputAttribute> PerInstanceAttribs = { { 6u } }; // Locations of Per-Instance data in shader

	private:
		void InitPipeline();
		void RenderOpaque(const Ref<CommandBuffer>& cmd, CullingPass pass);
		void RenderMasked(const Ref<CommandBuffer>& cmd, CullingPass pass);

	private:
		Ref<PipelineGraphics> m_OpaquePipeline;
		Ref<PipelineGraphics> m_MaskedPipeline;

		uint64_t m_OpaqueTexturesUpdatedFrames[RendererConfig::FramesInFlight] = { 0 };
		uint64_t m_MaskedTexturesUpdatedFrames[RendererConfig::FramesInFlight] = { 0 };
		bool bMotionRequired = false;
		bool bGeometricSpecularAA = true;
		DepthPrepassSettings m_DepthPrepass;
	};
}
