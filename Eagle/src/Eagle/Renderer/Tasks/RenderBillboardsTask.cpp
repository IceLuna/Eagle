#include "egpch.h"
#include "RenderBillboardsTask.h"

#include "Eagle/Renderer/RenderManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/TextureSystem.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/VidWrappers/Buffer.h"
#include "Eagle/Renderer/VidWrappers/Texture.h"

#include "Eagle/Components/Components.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	static constexpr glm::vec4 s_QuadVertexPosition[4] = { { -0.5f, -0.5f, 0.0f, 1.0f }, { 0.5f, -0.5f, 0.0f, 1.0f }, { 0.5f, 0.5f, 0.0f, 1.0f }, { -0.5f, 0.5f, 0.0f, 1.0f } };

	RenderBillboardsTask::RenderBillboardsTask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		BufferSpecifications vertexSpecs;
		vertexSpecs.Size = 1; // Used 1 so that we don't allocate a lot of data here, but rather do it as needed
		vertexSpecs.Layout = BufferReadAccess::Vertex;
		vertexSpecs.Usage = BufferUsage::VertexBuffer | BufferUsage::TransferDst;

		BufferSpecifications indexSpecs;
		indexSpecs.Size = 1; // Used 1 so that we don't allocate a lot of data here, but rather do it as needed
		indexSpecs.Layout = BufferReadAccess::Index;
		indexSpecs.Usage = BufferUsage::IndexBuffer | BufferUsage::TransferDst;

		m_VertexBuffer = Buffer::Create(vertexSpecs, "Billboards/Vertices");
		m_IndexBuffer = Buffer::Create(indexSpecs, "Billboards/Indices");

		InitPipeline();
		InitWithOptions(m_Renderer.GetOptions());
	}

	void RenderBillboardsTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		if (m_BillboardsData.empty())
		{
			m_Vertices.clear();
			return;
		}

		EG_GPU_TIMING_SCOPED(cmd, "Billboards");
		EG_CPU_TIMING_SCOPED("Billboards");

		ProcessBillboardsData();
		UpdateBuffers(cmd);
		RenderBillboards(cmd);
	}

	void RenderBillboardsTask::UpdateBuffers(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Upload billboards buffers");
		EG_CPU_TIMING_SCOPED("Upload billboards buffers");

		// Reserving enough space to hold Vertex & Index data
		const size_t currentVertexSize = m_Vertices.size() * sizeof(BillboardVertex);
		const size_t currentIndexSize = (m_Vertices.size() / 4) * (sizeof(Index) * 6);

		auto& vb = m_VertexBuffer;
		auto& ib = m_IndexBuffer;

		if (currentVertexSize > vb->GetSize())
		{
			size_t newSize = glm::max(currentVertexSize, vb->GetSize() * 3 / 2);
			const size_t alignment = 4 * sizeof(BillboardVertex);
			newSize += alignment - (newSize % alignment);
			vb->Resize(newSize);
		}
		if (currentIndexSize > ib->GetSize())
		{
			size_t newSize = glm::max(currentIndexSize, ib->GetSize() * 3 / 2);
			const size_t alignment = 6 * sizeof(Index);
			newSize += alignment - (newSize % alignment);

			ib->Resize(newSize);
			UpdateIndexBuffer(cmd);
		}

		cmd->Write(vb, m_Vertices.data(), currentVertexSize, 0, vb->GetLayout(), BufferReadAccess::Vertex);
	}

	void RenderBillboardsTask::UpdateIndexBuffer(const Ref<CommandBuffer>& cmd)
	{
		const size_t& ibSize = m_IndexBuffer->GetSize();
		uint32_t offset = 0;
		std::vector<Index> indices(ibSize / sizeof(Index));
		for (size_t i = 0; i < indices.size(); i += 6)
		{
			indices[i + 0] = offset + 0;
			indices[i + 1] = offset + 1;
			indices[i + 2] = offset + 2;

			indices[i + 3] = offset + 2;
			indices[i + 4] = offset + 3;
			indices[i + 5] = offset + 0;

			offset += 4;
		}

		cmd->Write(m_IndexBuffer, indices.data(), ibSize, 0, m_IndexBuffer->GetLayout(), BufferReadAccess::Index);
	}

	void RenderBillboardsTask::RenderBillboards(const Ref<CommandBuffer>& cmd)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Render Billboards");
		EG_CPU_TIMING_SCOPED("Render Billboards");

		const uint64_t texturesChangedFrame = TextureSystem::GetUpdatedFrameNumber();
		const bool bTexturesDirty = texturesChangedFrame >= m_TexturesUpdatedFrames[RenderManager::GetCurrentFrameIndex()];
		if (bTexturesDirty)
		{
			m_Pipeline->SetImageSamplerArray(TextureSystem::GetImages(), TextureSystem::GetSamplers(), EG_TEXTURES_SET, EG_BINDING_TEXTURES);
			m_TexturesUpdatedFrames[RenderManager::GetCurrentFrameIndex()] = texturesChangedFrame + 1;
		}
		m_Pipeline->SetBuffer(m_Renderer.GetCameraMatricesBuffer(), 1, 0);

		const uint32_t quadsCount = (uint32_t)(m_Vertices.size() / 4);
		Draw(cmd, m_Pipeline, m_VertexBuffer, m_IndexBuffer, quadsCount, m_Renderer.GetStats());
	}

	void RenderBillboardsTask::Draw(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, uint32_t quadsCount, RenderStats& stats)
	{
		++stats.DrawCalls;

		cmd->BeginGraphics(pipeline);
		cmd->DrawIndexed(vertexBuffer, indexBuffer, quadsCount * 6, 0, 0);
		cmd->EndGraphics();
	}

	void RenderBillboardsTask::InitWithOptions(const SceneRendererSettings& settings)
	{
		if (settings.InternalState.bMotionBuffer == bMotionRequired)
			return;

		bMotionRequired = settings.InternalState.bMotionBuffer;
		InitPipeline();
	}

	void RenderBillboardsTask::ProcessBillboardsData()
	{
		std::vector<BillboardVertex> oldVertices = std::move(m_Vertices);
		m_Vertices.clear();
		m_Vertices.reserve(m_BillboardsData.size() * 4);

		// Previous positions are found by entity rather than by index, so that adding, removing or reordering billboards doesn't break motion vectors
		struct PrevQuads
		{
			std::vector<size_t> FirstVertices;
			size_t Used = 0;
		};
		ankerl::unordered_dense::map<int, PrevQuads> prevQuads;
		for (size_t i = 0; i + 3 < oldVertices.size(); i += 4)
			prevQuads[oldVertices[i].EntityID].FirstVertices.push_back(i);

		for (auto& billboard : m_BillboardsData)
		{
			const BillboardVertex* prevQuad = nullptr;
			if (auto it = prevQuads.find(billboard.EntityID); it != prevQuads.end() && it->second.Used < it->second.FirstVertices.size())
				prevQuad = &oldVertices[it->second.FirstVertices[it->second.Used++]];

			const Transform& worldTransform = billboard.WorldTransform;
			const glm::mat4 transform = Math::ToTransformMatrix(worldTransform);
			
			const auto& viewMatrix = m_Renderer.GetViewMatrix();
			glm::mat4 modelView = viewMatrix * transform;
			// Remove rotation, apply scaling
			modelView[0] = glm::vec4(worldTransform.Scale3D.x, 0, 0, 0);
			modelView[1] = glm::vec4(0, worldTransform.Scale3D.y, 0, 0);
			modelView[2] = glm::vec4(0, 0, worldTransform.Scale3D.z, 0);
			
			for (int i = 0; i < 4; ++i)
			{
				auto& vertex = m_Vertices.emplace_back();
			
				vertex.Position = modelView * s_QuadVertexPosition[i];
				vertex.TextureIndex = billboard.TextureIndex;
				vertex.EntityID = billboard.EntityID;
				vertex.PrevPosition = prevQuad ? prevQuad[i].Position : vertex.Position;
			}
		}
		m_BillboardsData.clear();
	}

	void RenderBillboardsTask::SetBillboards(const std::vector<const BillboardComponent*>& billboards)
	{
		EG_CPU_TIMING_SCOPED("Renderer. Set Billboards");

		std::vector<BillboardData> tempData;
		tempData.reserve(billboards.size());
		for (auto& billboard : billboards)
		{
			if (!billboard->TextureAsset)
				continue;

			auto& data = tempData.emplace_back();
			data.WorldTransform = billboard->GetWorldTransform();
			data.TextureIndex = TextureSystem::AddTexture(billboard->TextureAsset->GetTexture());
			data.EntityID = billboard->Parent.GetID();
		}

		RenderManager::Submit([task = shared_from_this(), billboards = std::move(tempData)](const Ref<CommandBuffer>& cmd) mutable
		{
			auto thisRef = Cast<RenderBillboardsTask>(task);
			thisRef->m_BillboardsData.reserve(billboards.size());

			for (auto& billboard : billboards)
				thisRef->m_BillboardsData.emplace_back(std::move(billboard));
		});
	}

	void RenderBillboardsTask::AddAdditionalBillboard(const Transform& worldTransform, const Ref<Texture2D>& texture, int entityID)
	{
		if (!texture)
			return;

		const uint32_t textureIndex = TextureSystem::AddTexture(texture);
		RenderManager::Submit([task = shared_from_this(), worldTransform, textureIndex, entityID](const Ref<CommandBuffer>& cmd)
		{
			auto thisRef = Cast<RenderBillboardsTask>(task);
			thisRef->m_BillboardsData.emplace_back(worldTransform, textureIndex, entityID);
		});
	}
	
	void RenderBillboardsTask::InitPipeline()
	{
		const auto& gBuffer = m_Renderer.GetGBuffer();
		ColorAttachment colorAttachment;
		colorAttachment.Image = m_Renderer.GetHDROutput();
		colorAttachment.InitialLayout = ImageLayoutType::RenderTarget;
		colorAttachment.FinalLayout = ImageLayoutType::RenderTarget;
		colorAttachment.ClearOperation = ClearOperation::Load;

		colorAttachment.bBlendEnabled = true;
		colorAttachment.BlendingState.BlendOp = BlendOperation::Add;
		colorAttachment.BlendingState.BlendSrc = BlendFactor::SrcAlpha;
		colorAttachment.BlendingState.BlendDst = BlendFactor::OneMinusSrcAlpha;

		colorAttachment.BlendingState.BlendOpAlpha = BlendOperation::Add;
		colorAttachment.BlendingState.BlendSrcAlpha = BlendFactor::SrcAlpha;
		colorAttachment.BlendingState.BlendDstAlpha = BlendFactor::OneMinusSrcAlpha;

		ColorAttachment objectIDAttachment;
		objectIDAttachment.Image = gBuffer.ObjectID;
		objectIDAttachment.InitialLayout = ImageLayoutType::RenderTarget;
		objectIDAttachment.FinalLayout = ImageLayoutType::RenderTarget;
		objectIDAttachment.ClearOperation = ClearOperation::Load;

		DepthStencilAttachment depthAttachment;
		depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
		depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
		depthAttachment.Image = gBuffer.Depth;
		depthAttachment.bWriteDepth = true;
		depthAttachment.DepthCompareOp = CompareOperation::GreaterEqual;
		depthAttachment.ClearOperation = ClearOperation::Load;

		ShaderDefines vertexDefines;
		ShaderDefines fragmentDefines;
		if (bMotionRequired)
		{
			vertexDefines["EG_MOTION"] = "";
			fragmentDefines["EG_MOTION"] = "";
		}

		PipelineGraphicsState state;
		state.VertexShader = Shader::Create("billboard.vert", ShaderType::Vertex, vertexDefines);
		state.FragmentShader = Shader::Create("billboard.frag", ShaderType::Fragment, fragmentDefines);
		state.ColorAttachments.push_back(colorAttachment);
		state.ColorAttachments.push_back(objectIDAttachment);
		if (bMotionRequired)
		{
			ColorAttachment velocityAttachment;
			velocityAttachment.Image = gBuffer.Motion;
			velocityAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			velocityAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			velocityAttachment.ClearOperation = ClearOperation::Load;
			state.ColorAttachments.push_back(velocityAttachment);
		}

		state.DepthStencilAttachment = depthAttachment;
		state.CullMode = CullMode::Back;

		if (m_Pipeline)
			m_Pipeline->SetState(state);
		else
			m_Pipeline = PipelineGraphics::Create(state);
	}
}
