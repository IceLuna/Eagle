#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"
#include "Eagle/Renderer/RendererUtils.h"
#include "Eagle/Math/Transform.h"

namespace Eagle
{
	class Buffer;
	class BillboardComponent;
	class Image;
	class Texture2D;
	struct Transform;

	struct BillboardVertex
	{
		glm::vec3 Position = glm::vec3{ 0.f }; // View space
		glm::vec3 PrevPosition = glm::vec3{ 0.f };
		uint32_t TextureIndex = 0;
		int EntityID = -1;
	};

	class RenderBillboardsTask : public RendererTask
	{
	public:
		RenderBillboardsTask(SceneRenderer& renderer);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;
		void OnResize(glm::uvec2 size) override { m_Pipeline->Resize(size.x, size.y); }

		void InitWithOptions(const SceneRendererSettings& settings) override;

		void SetBillboards(const std::vector<const BillboardComponent*>& billboards);
		void AddAdditionalBillboard(const Transform& worldTransform, const Ref<Texture2D>& texture, int entityID = -1);

		const std::vector<BillboardVertex>& GetVertices() const { return m_Vertices; }
		const Ref<Buffer>& GetVertexBuffer() const { return m_VertexBuffer; }
		const Ref<Buffer>& GetIndexBuffer() const { return m_IndexBuffer; }

		static void Draw(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, uint32_t quadsCount, RenderStats& stats);

	private:

		struct BillboardData
		{
			Transform WorldTransform;
			uint32_t TextureIndex = 0;
			int EntityID = -1;

			BillboardData() = default;

			BillboardData(const Transform& transform, uint32_t textureIndex, int entityID)
				: WorldTransform(transform), TextureIndex(textureIndex), EntityID(entityID) {}
		};

		void InitPipeline();
		void UpdateBuffers(const Ref<CommandBuffer>& cmd);
		void UpdateIndexBuffer(const Ref<CommandBuffer>& cmd);
		void RenderBillboards(const Ref<CommandBuffer>& cmd);
		void ProcessBillboardsData();

	private:
		std::vector<BillboardData> m_BillboardsData; // Data to build VertexBuffer from
		std::vector<BillboardVertex> m_Vertices;
		Ref<Buffer> m_VertexBuffer;
		Ref<Buffer> m_IndexBuffer;
		Ref<PipelineGraphics> m_Pipeline;
		uint64_t m_TexturesUpdatedFrames[RendererConfig::FramesInFlight] = { 0 };
		bool bMotionRequired = false;
	};
}
