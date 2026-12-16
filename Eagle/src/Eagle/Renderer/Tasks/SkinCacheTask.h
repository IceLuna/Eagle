#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineCompute.h"
#include "Eagle/Renderer/RendererUtils.h"

namespace Eagle
{
	class Image;

	// Calculates animations for skeletal meshes. Outputs skinned vertices into two different buffers:
	//     1) Positions (GetSkinnedPositions())
	//     2) The rest of the attributes (GetSkinnedVertexAttributes()).
	// Note: skinned vertices are already in the world space coords
	class SkinCacheTask : public RendererTask
	{
	public:
		SkinCacheTask(SceneRenderer& renderer);
		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;

		void InitWithOptions(const SceneRendererSettings& settings) override
		{
			if (bMotionRequired == settings.InternalState.bMotionBuffer)
				return;

			bMotionRequired = settings.InternalState.bMotionBuffer;
			InitPipeline();
		}

		const Ref<Buffer>& GetSkinnedPositions() const { return m_SkinnedPositions; }
		const Ref<Buffer>& GetSkinnedVertexAttributes() const { return m_SkinnedAttributes; }
		const Ref<Buffer>& GetSkinnedAABBs() const { return m_AABBs; }
		const Ref<Buffer>& GetPrevSkinnedVerticesPositions() const { return m_PrevSkinnedVerticesPosition; }

	private:
		void InitPipeline();

	private:
		Ref<PipelineCompute> m_ClearAABBPipeline;
		Ref<PipelineCompute> m_PrepareAABBPipeline;
		Ref<PipelineCompute> m_Pipeline;
		Ref<Buffer> m_SkinnedPositions;
		Ref<Buffer> m_SkinnedAttributes;
		Ref<Buffer> m_AABBs;
		Ref<Buffer> m_PrevSkinnedVerticesPosition;
		uint64_t m_SkeletalMeshesVersion = 0;
		bool bMotionRequired = false;
		bool bVerticesValid = false;
	};
}
