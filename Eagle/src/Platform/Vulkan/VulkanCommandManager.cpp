#include "egpch.h"
#include "VulkanCommandManager.h"
#include "VulkanContext.h"
#include "VulkanDevice.h"
#include "VulkanPipelineGraphics.h"
#include "VulkanPipelineCompute.h"
#include "VulkanFramebuffer.h"
#include "VulkanImage.h"
#include "VulkanBuffer.h"
#include "VulkanShader.h"
#include "VulkanUtils.h"
#include "VulkanFence.h"
#include "VulkanSemaphore.h"

#include "Eagle/Renderer/VidWrappers/StagingManager.h"
#include "Eagle/Renderer/VidWrappers/DescriptorManager.h"
#include "Eagle/Renderer/RendererUtils.h"

namespace Eagle
{
	static uint32_t SelectQueueFamilyIndex(CommandQueueFamily queueFamily, const QueueFamilyIndices& indices)
	{
		switch (queueFamily)
		{
		case CommandQueueFamily::Graphics: return indices.GraphicsFamily;
		case CommandQueueFamily::Compute:  return indices.ComputeFamily;
		case CommandQueueFamily::Transfer: return indices.TransferFamily;
		}
		EG_CORE_ASSERT(!"Unknown queue family");
		return uint32_t(-1);
	}

	static VkQueue SelectQueue(CommandQueueFamily queueFamily, const VulkanDevice* device, uint32_t queueIndex)
	{
		switch (queueFamily)
		{
		case CommandQueueFamily::Graphics: return device->GetGraphicsQueue(queueIndex);
		case CommandQueueFamily::Compute:  return device->GetComputeQueue();
		case CommandQueueFamily::Transfer: return device->GetTransferQueue();
		}
		EG_CORE_ASSERT(!"Unknown queue family");
		return VK_NULL_HANDLE;
	}

	static VkQueueFlags GetQueueFlags(CommandQueueFamily queueFamily)
	{
		switch (queueFamily)
		{
		case CommandQueueFamily::Graphics: return VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_TRANSFER_BIT | VK_QUEUE_COMPUTE_BIT;
		case CommandQueueFamily::Compute:  return VK_QUEUE_COMPUTE_BIT;
		case CommandQueueFamily::Transfer: return VK_QUEUE_TRANSFER_BIT;
		}
		EG_CORE_ASSERT(!"Unknown queue family");
		return VK_QUEUE_GRAPHICS_BIT;
	}

	// Whether a render pass begun with `a` can continue with `b`.
	// Formats & samples aren't compared here, since the attachments of a pipeline's state can be dummy images. The validation layers check them
	static bool AreRenderPassesCompatible(const PipelineGraphicsState& a, const PipelineGraphicsState& b)
	{
		if (a.ColorAttachments.size() != b.ColorAttachments.size() || bool(a.DepthStencilAttachment.Image) != bool(b.DepthStencilAttachment.Image))
			return false;

		for (size_t i = 0; i < a.ColorAttachments.size(); ++i)
		{
			if (a.ColorAttachments[i].FinalLayout != b.ColorAttachments[i].FinalLayout)
				return false;
		}
		if (a.DepthStencilAttachment.Image && a.DepthStencilAttachment.FinalLayout != b.DepthStencilAttachment.FinalLayout)
			return false;

		return a.bEnableMultiViewRendering == b.bEnableMultiViewRendering && (!a.bEnableMultiViewRendering || a.MultiViewPasses == b.MultiViewPasses);
	}

	//------------------
	// COMMAND MANAGER
	//------------------
	VulkanCommandManager::VulkanCommandManager(CommandQueueFamily queueFamily, bool bAllowReuse, uint32_t queueIndex)
	{
		const VulkanDevice* device = VulkanContext::GetDevice();
		VkDevice vulkanDevice = device->GetVulkanDevice();
		m_QueueFamilyIndex = SelectQueueFamilyIndex(queueFamily, device->GetPhysicalDevice()->GetFamilyIndices());
		m_Queue = SelectQueue(queueFamily, device, queueIndex);
		m_QueueFlags = GetQueueFlags(queueFamily);

		VkCommandPoolCreateInfo ci{};
		ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		ci.queueFamilyIndex = m_QueueFamilyIndex;
		ci.flags = bAllowReuse ? VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT : 0;

		VK_CHECK(vkCreateCommandPool(vulkanDevice, &ci, nullptr, &m_CommandPool));
	}

	VulkanCommandManager::~VulkanCommandManager()
	{
		if (m_CommandPool)
		{
			RenderManager::SubmitResourceFree([pool = m_CommandPool]()
			{
				vkDestroyCommandPool(VulkanContext::GetDevice()->GetVulkanDevice(), pool, nullptr);
			});
			m_CommandPool = VK_NULL_HANDLE;
		}
	}

	Ref<CommandBuffer> VulkanCommandManager::AllocateCommandBuffer(bool bBegin)
	{
		Ref<VulkanCommandBuffer> cmd = MakeRef<VulkanCommandBuffer>(*this, false);
		if (bBegin)
			cmd->Begin();
		return cmd;
	}

	Ref<CommandBuffer> VulkanCommandManager::AllocateSecondaryCommandbuffer(bool bBegin)
	{
		Ref<VulkanCommandBuffer> cmd = MakeRef<VulkanCommandBuffer>(*this, true);
		if (bBegin)
			cmd->Begin();
		return cmd;
	}

	void VulkanCommandManager::Submit(std::span<CommandBuffer*> cmdBuffers,
		const Ref<Fence>& signalFence,
		std::span<const Semaphore*> waitSemaphores,
		std::span<const Semaphore*> signalSemaphores)
	{
		const uint32_t cmdBuffersCount = (uint32_t)cmdBuffers.size();
		const uint32_t waitSemaphoresCount = (uint32_t)waitSemaphores.size();
		const uint32_t signalSemaphoresCount = (uint32_t)signalSemaphores.size();

		std::vector<VkCommandBuffer> vkCmdBuffers(cmdBuffersCount);
		for (uint32_t i = 0; i < cmdBuffersCount; ++i)
		{
			VulkanCommandBuffer* cmdBuffer = (VulkanCommandBuffer*)cmdBuffers[i];
			vkCmdBuffers[i] = cmdBuffer->m_CommandBuffer;

			for (auto& staging : cmdBuffer->m_UsedStagingBuffers)
			{
				if (staging->GetState() == StagingBufferState::Pending)
				{
					staging->SetFence(signalFence);
					staging->SetState(StagingBufferState::InFlight);
				}
			}
			cmdBuffer->m_UsedStagingBuffers.clear();
		}

		std::vector<VkSemaphore> vkSignalSemaphores(signalSemaphoresCount);
		for (uint32_t i = 0; i < signalSemaphoresCount; ++i)
			vkSignalSemaphores[i] = (VkSemaphore)((VulkanSemaphore*)signalSemaphores[i])->GetHandle();

		std::vector<VkSemaphore> vkWaitSemaphores(waitSemaphoresCount);
		std::vector<VkPipelineStageFlags> vkDstStageMask(waitSemaphoresCount);
		for (uint32_t i = 0; i < waitSemaphoresCount; ++i)
		{
			vkWaitSemaphores[i] = (VkSemaphore)((VulkanSemaphore*)waitSemaphores[i])->GetHandle();
			vkDstStageMask[i] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
		}

		VkSubmitInfo info{};
		info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		info.commandBufferCount = cmdBuffersCount;
		info.pCommandBuffers = vkCmdBuffers.data();
		info.waitSemaphoreCount = waitSemaphoresCount;
		info.pWaitSemaphores = vkWaitSemaphores.data();
		info.signalSemaphoreCount = signalSemaphoresCount;
		info.pSignalSemaphores = vkSignalSemaphores.data();
		info.pWaitDstStageMask = vkDstStageMask.data();

		VK_CHECK(vkQueueSubmit(m_Queue, 1, &info, (VkFence)signalFence->GetHandle()));
	}

	void VulkanCommandManager::Submit(std::span<CommandBuffer*> cmdBuffers,
		std::span<const Semaphore*> waitSemaphores,
		std::span<const Semaphore*> signalSemaphores)
	{
		Submit(cmdBuffers, Fence::Create(),
			waitSemaphores, signalSemaphores);
	}

	//------------------
	// COMMAND BUFFER
	//------------------

	VulkanCommandBuffer::VulkanCommandBuffer(const VulkanCommandManager& manager, bool bSecondary)
	{
		m_Device = VulkanContext::GetDevice()->GetVulkanDevice();
		m_CommandPool = manager.m_CommandPool;
		m_QueueFlags = manager.m_QueueFlags;
		m_bIsPrimary = !bSecondary;

		VkCommandBufferAllocateInfo info{};
		info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		info.commandPool = m_CommandPool;
		info.commandBufferCount = 1;
		info.level = bSecondary ? VK_COMMAND_BUFFER_LEVEL_SECONDARY : VK_COMMAND_BUFFER_LEVEL_PRIMARY;

		VK_CHECK(vkAllocateCommandBuffers(m_Device, &info, &m_CommandBuffer));
	}

	VulkanCommandBuffer::~VulkanCommandBuffer()
	{
		if (m_CommandBuffer)
		{
			RenderManager::SubmitResourceFree([device = m_Device, pool = m_CommandPool, buffer = m_CommandBuffer]()
			{
				vkFreeCommandBuffers(device, pool, 1, &buffer);
			});
			m_CommandBuffer = VK_NULL_HANDLE;
		}
	}

	void VulkanCommandBuffer::Begin()
	{
		EG_CORE_ASSERT(m_bIsRecording == false);
		VkCommandBufferBeginInfo info{};
		info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		info.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;

		VK_CHECK(vkBeginCommandBuffer(m_CommandBuffer, &info));
		m_bIsRecording = true;
	}

	void VulkanCommandBuffer::End()
	{
		EG_CORE_ASSERT(m_bIsRecording == true);
		vkEndCommandBuffer(m_CommandBuffer);
		m_bIsRecording = false;
	}

	void VulkanCommandBuffer::Dispatch(const Ref<PipelineCompute>& pipeline, uint32_t numGroupsX, uint32_t numGroupsY, uint32_t numGroupsZ, const void* pushConstants)
	{
		vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, (VkPipeline)pipeline->GetPipelineHandle());

		Ref<Pipeline> purePipeline = Cast<Pipeline>(pipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_COMPUTE);

		if (pushConstants)
		{
			auto& ranges = pipeline->GetState().ComputeShader->GetPushConstantRanges();
			EG_CORE_ASSERT(ranges.size());
			vkCmdPushConstants(m_CommandBuffer, (VkPipelineLayout)pipeline->GetPipelineLayoutHandle(),
				ShaderTypeToVulkan(ranges[0].ShaderStage), ranges[0].Offset, ranges[0].Size, pushConstants);
		}

		vkCmdDispatch(m_CommandBuffer, numGroupsX, numGroupsY, numGroupsZ);
	}

	void VulkanCommandBuffer::DispatchIndirect(const Ref<PipelineCompute>& pipeline, const Ref<Buffer>& args, size_t offset, const void* pushConstants)
	{
		EG_CORE_ASSERT(args->HasUsage(BufferUsage::IndirectBuffer));

		vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, (VkPipeline)pipeline->GetPipelineHandle());

		Ref<Pipeline> purePipeline = Cast<Pipeline>(pipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_COMPUTE);

		if (pushConstants)
		{
			auto& ranges = pipeline->GetState().ComputeShader->GetPushConstantRanges();
			EG_CORE_ASSERT(ranges.size());
			vkCmdPushConstants(m_CommandBuffer, (VkPipelineLayout)pipeline->GetPipelineLayoutHandle(),
				ShaderTypeToVulkan(ranges[0].ShaderStage), ranges[0].Offset, ranges[0].Size, pushConstants);
		}

		vkCmdDispatchIndirect(m_CommandBuffer, (VkBuffer)args->GetHandle(), offset);
	}

	const std::vector<VkClearValue>& VulkanCommandBuffer::GatherClearValues(const PipelineGraphicsState& state)
	{
		const size_t usedResolveAttachmentsCount = std::count_if(state.ResolveAttachments.begin(), state.ResolveAttachments.end(), [](const auto& attachment) { return attachment.Image; });
		m_ClearValues.assign(state.ColorAttachments.size() + usedResolveAttachmentsCount, VkClearValue{});
		size_t i = 0;
		for (auto& attachment : state.ColorAttachments)
		{
			VkClearValue clearValue{};
			if (attachment.ClearOperation == ClearOperation::Clear)
			{
				memcpy(&clearValue, &attachment.ClearColor, sizeof(clearValue));
				m_ClearValues[i] = clearValue;
			}
			++i;
		}

		if (state.DepthStencilAttachment.Image)
		{
			VkClearValue clearValue{};
			if (state.DepthStencilAttachment.ClearOperation == ClearOperation::Clear)
				clearValue.depthStencil = { state.DepthStencilAttachment.DepthClearValue, state.DepthStencilAttachment.StencilClearValue };

			m_ClearValues.push_back(clearValue);
		}

		return m_ClearValues;
	}

	void VulkanCommandBuffer::BeginGraphics(const Ref<PipelineGraphics>& pipeline)
	{
		Ref<VulkanPipelineGraphics> vulkanPipeline = Cast<VulkanPipelineGraphics>(pipeline);
		const auto& state = pipeline->GetState();
		m_CurrentGraphicsPipeline = vulkanPipeline;
		m_CurrentFramebuffer.reset();

		const std::vector<VkClearValue>& clearValues = GatherClearValues(state);

		VkRenderPassBeginInfo beginInfo{};
		beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		beginInfo.renderPass = vulkanPipeline->m_RenderPass;
		beginInfo.framebuffer = vulkanPipeline->m_Framebuffer;
		beginInfo.clearValueCount = uint32_t(clearValues.size());
		beginInfo.pClearValues = clearValues.data();
		beginInfo.renderArea.extent = { vulkanPipeline->m_Width, vulkanPipeline->m_Height };
		vkCmdBeginRenderPass(m_CommandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
		vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, vulkanPipeline->m_GraphicsPipeline);

		VkViewport viewport{};
		viewport.width = float(vulkanPipeline->m_Width);
		viewport.height = float(vulkanPipeline->m_Height);
		viewport.minDepth = 0.f;
		viewport.maxDepth = 1.f;
		vkCmdSetViewport(m_CommandBuffer, 0, 1, &viewport);

		VkRect2D scissor{};
		scissor.extent = { vulkanPipeline->m_Width, vulkanPipeline->m_Height };
		vkCmdSetScissor(m_CommandBuffer, 0, 1, &scissor);

		if (m_bOverrideCullMode && state.CullMode == CullMode::Dynamic)
		{
			vkCmdSetCullMode(m_CommandBuffer, CullModeToVulkan(m_CullMode));
			m_bOverrideCullMode = false;
		}
	}

	void VulkanCommandBuffer::BeginGraphics(const Ref<PipelineGraphics>& pipeline, const Ref<Framebuffer>& framebuffer)
	{
		m_CurrentGraphicsPipeline = Cast<VulkanPipelineGraphics>(pipeline);
		m_CurrentFramebuffer = framebuffer;

		const auto& state = pipeline->GetState();

		const std::vector<VkClearValue>& clearValues = GatherClearValues(state);

		glm::uvec2 size = framebuffer->GetSize();
		VkRenderPassBeginInfo beginInfo{};
		beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		beginInfo.pNext = nullptr;
		beginInfo.renderPass = m_CurrentGraphicsPipeline->m_RenderPass;
		beginInfo.framebuffer = (VkFramebuffer)framebuffer->GetHandle();
		beginInfo.clearValueCount = uint32_t(clearValues.size());
		beginInfo.pClearValues = clearValues.data();
		beginInfo.renderArea.extent = { size.x, size.y };
		vkCmdBeginRenderPass(m_CommandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
		vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_CurrentGraphicsPipeline->m_GraphicsPipeline);

		VkViewport viewport{};
		viewport.width = float(size.x);
		viewport.height = float(size.y);
		viewport.minDepth = 0.f;
		viewport.maxDepth = 1.f;
		vkCmdSetViewport(m_CommandBuffer, 0, 1, &viewport);

		VkRect2D scissor{};
		scissor.extent = { size.x, size.y };
		vkCmdSetScissor(m_CommandBuffer, 0, 1, &scissor);

		if (m_bOverrideCullMode && state.CullMode == CullMode::Dynamic)
		{
			vkCmdSetCullMode(m_CommandBuffer, CullModeToVulkan(m_CullMode));
			m_bOverrideCullMode = false;
		}
	}

	void VulkanCommandBuffer::BindGraphicsPipeline(const Ref<PipelineGraphics>& pipeline)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline); // Must be within a render pass
		EG_CORE_ASSERT(AreRenderPassesCompatible(m_CurrentGraphicsPipeline->GetState(), pipeline->GetState()));

		m_CurrentGraphicsPipeline = Cast<VulkanPipelineGraphics>(pipeline);
		vkCmdBindPipeline(m_CommandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, m_CurrentGraphicsPipeline->m_GraphicsPipeline);
	}

	void VulkanCommandBuffer::EndGraphics()
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);

		auto& state = m_CurrentGraphicsPipeline->m_State;

		if (m_CurrentFramebuffer)
		{
			uint32_t index = 0;
			auto& images = m_CurrentFramebuffer->GetImages();
			for (auto& attachment : state.ColorAttachments)
			{
				images[index++]->SetImageLayout(attachment.FinalLayout);
			}
			if (state.DepthStencilAttachment.Image)
				images[index++]->SetImageLayout(state.DepthStencilAttachment.FinalLayout);
		}
		else
		{
			for (auto& attachment : state.ColorAttachments)
			{
				if (attachment.Image)
					attachment.Image->SetImageLayout(attachment.FinalLayout);
			}
			if (state.DepthStencilAttachment.Image)
				state.DepthStencilAttachment.Image->SetImageLayout(state.DepthStencilAttachment.FinalLayout);
		}

		vkCmdEndRenderPass(m_CommandBuffer);
		m_CurrentGraphicsPipeline = nullptr;
		m_CurrentFramebuffer = nullptr;
	}

	void VulkanCommandBuffer::Draw(uint32_t vertexCount, uint32_t firstVertex)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);
		vkCmdDraw(m_CommandBuffer, vertexCount, 1, firstVertex, 0);
	}

	void VulkanCommandBuffer::DrawIndirect(const Ref<Buffer>& args, size_t offset, uint32_t drawCount, uint32_t stride)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(args->HasUsage(BufferUsage::IndirectBuffer));

		VkBuffer vkArgs = (VkBuffer)args->GetHandle();
		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);
		vkCmdDrawIndirect(m_CommandBuffer, vkArgs, offset, drawCount, stride);
	}

	void VulkanCommandBuffer::Draw(const Ref<Buffer>& vertexBuffer, uint32_t vertexCount, uint32_t firstVertex)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(vertexBuffer->HasUsage(BufferUsage::VertexBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		VkBuffer vkVertex = (VkBuffer)vertexBuffer->GetHandle();
		VkDeviceSize offsets[] = { 0, 0 };

		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);
		vkCmdBindVertexBuffers(m_CommandBuffer, 0, 1, &vkVertex, offsets);
		vkCmdDraw(m_CommandBuffer, vertexCount, 1, firstVertex, 0);
	}

	void VulkanCommandBuffer::DrawIndirect(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& args, size_t offset, uint32_t drawCount, uint32_t stride)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(vertexBuffer->HasUsage(BufferUsage::VertexBuffer));
		EG_CORE_ASSERT(args->HasUsage(BufferUsage::IndirectBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);

		VkBuffer vkVertex = (VkBuffer)vertexBuffer->GetHandle();
		VkBuffer vkArgs = (VkBuffer)args->GetHandle();
		VkDeviceSize offsets[] = { 0, 0 };
		vkCmdBindVertexBuffers(m_CommandBuffer, 0, 1, &vkVertex, offsets);
		vkCmdDrawIndirect(m_CommandBuffer, vkArgs, offset, drawCount, stride);
	}

	void VulkanCommandBuffer::DrawInstanced(const Ref<Buffer>& vertexBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance, const Ref<Buffer>& perInstanceBuffer)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(vertexBuffer->HasUsage(BufferUsage::VertexBuffer));
		EG_CORE_ASSERT(perInstanceBuffer->HasUsage(BufferUsage::VertexBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);

		VkBuffer vertexBuffers[2] = { (VkBuffer)vertexBuffer->GetHandle(), (VkBuffer)perInstanceBuffer->GetHandle() };
		VkDeviceSize offsets[] = { 0, 0 };
		vkCmdBindVertexBuffers(m_CommandBuffer, 0, 2, vertexBuffers, offsets);
		vkCmdDraw(m_CommandBuffer, vertexCount, instanceCount, firstVertex, firstInstance);
	}

	void VulkanCommandBuffer::DrawInstanced(const Ref<Buffer>& perInstanceBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(perInstanceBuffer->HasUsage(BufferUsage::VertexBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);

		VkBuffer vertexBuffers[] = { (VkBuffer)perInstanceBuffer->GetHandle() };
		VkDeviceSize offsets[] = { 0 };
		vkCmdBindVertexBuffers(m_CommandBuffer, 1, 1, vertexBuffers, offsets);
		vkCmdDraw(m_CommandBuffer, vertexCount, instanceCount, firstVertex, firstInstance);
	}

	void VulkanCommandBuffer::DrawInstancedIndirect(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& args, size_t offset, uint32_t drawCount, uint32_t stride, const Ref<Buffer>& perInstanceBuffer)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(vertexBuffer->HasUsage(BufferUsage::VertexBuffer));
		EG_CORE_ASSERT(perInstanceBuffer->HasUsage(BufferUsage::VertexBuffer));
		EG_CORE_ASSERT(args->HasUsage(BufferUsage::IndirectBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);

		VkBuffer vertexBuffers[2] = { (VkBuffer)vertexBuffer->GetHandle(), (VkBuffer)perInstanceBuffer->GetHandle() };
		VkBuffer vkArgs = (VkBuffer)args->GetHandle();
		VkDeviceSize offsets[] = { 0, 0 };
		vkCmdBindVertexBuffers(m_CommandBuffer, 0, 2, vertexBuffers, offsets);
		vkCmdDrawIndirect(m_CommandBuffer, vkArgs, offset, drawCount, stride);
	}

	void VulkanCommandBuffer::DrawIndexedInstanced(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, uint32_t indexCount, uint32_t firstIndex, int32_t vertexOffset,
		uint32_t instanceCount, uint32_t firstInstance, const Ref<Buffer>& perInstanceBuffer)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(indexBuffer->HasUsage(BufferUsage::IndexBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);

		uint32_t vertexBuffersCount = 0;
		VkBuffer vertexBuffers[2] = { VK_NULL_HANDLE };
		VkDeviceSize offsets[] = { 0, 0 };
		if (vertexBuffer)
		{
			EG_CORE_ASSERT(vertexBuffer->HasUsage(BufferUsage::VertexBuffer));
			vertexBuffers[vertexBuffersCount++] = (VkBuffer)vertexBuffer->GetHandle();
		}
		if (perInstanceBuffer)
		{
			EG_CORE_ASSERT(perInstanceBuffer->HasUsage(BufferUsage::VertexBuffer));
			vertexBuffers[vertexBuffersCount++] = (VkBuffer)perInstanceBuffer->GetHandle();
		}
		if (vertexBuffersCount > 0)
		{
			vkCmdBindVertexBuffers(m_CommandBuffer, 0, vertexBuffersCount, vertexBuffers, offsets);
		}
		vkCmdBindIndexBuffer(m_CommandBuffer, (VkBuffer)indexBuffer->GetHandle(), 0, VK_INDEX_TYPE_UINT32);
		vkCmdDrawIndexed(m_CommandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
	}

	void VulkanCommandBuffer::DrawIndexedInstancedIndirectCount(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, const Ref<Buffer>& indirectBuffer, const Ref<Buffer>& countBuffer,
		const Ref<Buffer>& perInstanceBuffer, uint32_t maxDrawCount, size_t indirectOffset, size_t countBufferOffset)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(indexBuffer->HasUsage(BufferUsage::IndexBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);

		uint32_t vertexBuffersCount = 0;
		VkBuffer vertexBuffers[2] = { VK_NULL_HANDLE };
		VkDeviceSize offsets[] = { 0, 0 };
		if (vertexBuffer)
		{
			EG_CORE_ASSERT(vertexBuffer->HasUsage(BufferUsage::VertexBuffer));
			vertexBuffers[vertexBuffersCount++] = (VkBuffer)vertexBuffer->GetHandle();
		}
		if (perInstanceBuffer)
		{
			EG_CORE_ASSERT(perInstanceBuffer->HasUsage(BufferUsage::VertexBuffer));
			vertexBuffers[vertexBuffersCount++] = (VkBuffer)perInstanceBuffer->GetHandle();
		}
		if (vertexBuffersCount > 0)
		{
			vkCmdBindVertexBuffers(m_CommandBuffer, 0, vertexBuffersCount, vertexBuffers, offsets);
		}

		vkCmdBindIndexBuffer(m_CommandBuffer, (VkBuffer)indexBuffer->GetHandle(), 0, VK_INDEX_TYPE_UINT32);

		const VkBuffer vkIndirect = (VkBuffer)indirectBuffer->GetHandle();
		const VkBuffer vkCount = (VkBuffer)countBuffer->GetHandle();
		vkCmdDrawIndexedIndirectCount(m_CommandBuffer, vkIndirect, indirectOffset,
			vkCount, countBufferOffset, maxDrawCount, sizeof(VkDrawIndexedIndirectCommand)
		);
	}

	void VulkanCommandBuffer::DrawIndexed(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, uint32_t indexCount, uint32_t firstIndex, uint32_t vertexOffset)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		EG_CORE_ASSERT(vertexBuffer->HasUsage(BufferUsage::VertexBuffer));
		EG_CORE_ASSERT(indexBuffer->HasUsage(BufferUsage::IndexBuffer));

		Ref<Pipeline> purePipeline = Cast<Pipeline>(m_CurrentGraphicsPipeline);
		CommitDescriptors(purePipeline, VK_PIPELINE_BIND_POINT_GRAPHICS);

		VkDeviceSize offsets[] = { 0, 0 };
		VkBuffer vkVertex = (VkBuffer)vertexBuffer->GetHandle();
		VkBuffer vkIndex = (VkBuffer)indexBuffer->GetHandle();
		vkCmdBindVertexBuffers(m_CommandBuffer, 0, 1, &vkVertex, offsets);
		vkCmdBindIndexBuffer(m_CommandBuffer, vkIndex, 0, VK_INDEX_TYPE_UINT32);

		vkCmdDrawIndexed(m_CommandBuffer, indexCount, 1, firstIndex, vertexOffset, 0);
	}

	void VulkanCommandBuffer::ExecuteSecondary(const Ref<CommandBuffer>& secondaryCmd)
	{
		EG_ASSERT(secondaryCmd->IsSecondary(), "Must be secondary command buffer");

		VkCommandBuffer vkSecondaryCmd = (VkCommandBuffer)secondaryCmd->GetHandle();
		vkCmdExecuteCommands(m_CommandBuffer, 1, &vkSecondaryCmd);
	}

	void VulkanCommandBuffer::SetGraphicsRootConstants(const void* vertexRootConstants, const void* fragmentRootConstants)
	{
		EG_CORE_ASSERT(m_CurrentGraphicsPipeline);
		const auto& pipelineState = m_CurrentGraphicsPipeline->GetState();

		const Ref<Shader>& vs = pipelineState.VertexShader;
		const Ref<Shader>& fs = pipelineState.FragmentShader;
		VkPipelineLayout pipelineLayout = (VkPipelineLayout)m_CurrentGraphicsPipeline->GetPipelineLayoutHandle();

		// Also sets fragmentRootConstants if present
		if (vertexRootConstants)
		{
			auto& ranges = vs->GetPushConstantRanges();
			EG_CORE_ASSERT(ranges.size());

			uint32_t fsRangeSize = fragmentRootConstants && fs ? fs->GetPushConstantRanges()[0].Size : 0;
			VkPushConstantRange range;
			range.offset = ranges[0].Offset;
			range.size = (vertexRootConstants == fragmentRootConstants) ? std::max(ranges[0].Size, fsRangeSize) : ranges[0].Size;
			range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
			range.stageFlags |= fragmentRootConstants ? VK_SHADER_STAGE_FRAGMENT_BIT : 0;
			if (range.size)
				vkCmdPushConstants(m_CommandBuffer, pipelineLayout, range.stageFlags, range.offset, range.size, vertexRootConstants);
		}
		if (fragmentRootConstants && (vertexRootConstants != fragmentRootConstants))
		{
			auto& ranges = fs->GetPushConstantRanges();
			EG_CORE_ASSERT(ranges.size());
			if (ranges[0].Size == 0)
				return;

			VkPushConstantRange range{};
			range.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
			range.offset = ranges[0].Offset;
			range.size = ranges[0].Size;
			if (vertexRootConstants)
			{
				auto& vsRanges = vs->GetPushConstantRanges();
				EG_CORE_ASSERT(vsRanges.size());

				range.offset += vsRanges[0].Size;
				range.size -= range.offset;
			}
			if (range.size)
				vkCmdPushConstants(m_CommandBuffer, pipelineLayout, range.stageFlags, range.offset, range.size, fragmentRootConstants);
		}
	}

	void VulkanCommandBuffer::SetGraphicsCullMode(CullMode cullMode)
	{
		EG_CORE_ASSERT(cullMode != CullMode::Dynamic); // Invalid value

		if (m_CurrentGraphicsPipeline)
		{
			vkCmdSetCullMode(m_CommandBuffer, CullModeToVulkan(cullMode));
			m_bOverrideCullMode = false;
		}
		else
		{
			// There's no graphics pipeline active. Postpone the call
			m_bOverrideCullMode = true;
			m_CullMode = cullMode;
		}
	}

	void VulkanCommandBuffer::TransitionLayout(const Ref<Image>& image, ImageLayout oldLayout, ImageLayout newLayout)
	{
		TransitionLayout(image, ImageView{ 0, image->GetMipsCount(), 0 }, oldLayout, newLayout);
	}

	void VulkanCommandBuffer::TransitionLayout(const Ref<Image>& image, const ImageView& imageView, ImageLayout oldLayout, ImageLayout newLayout)
	{
		Ref<VulkanImage> vulkanImage = Cast<VulkanImage>(image);
		const VkImageLayout vkOldLayout = ImageLayoutToVulkan(oldLayout);
		const VkImageLayout vkNewLayout = ImageLayoutToVulkan(newLayout);

		if (imageView.MipLevel == 0)
			image->SetImageLayout(newLayout);

		VkImageMemoryBarrier barrier{};
		barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		barrier.oldLayout = vkOldLayout;
		barrier.newLayout = vkNewLayout;
		barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.image = (VkImage)vulkanImage->GetHandle();

		barrier.subresourceRange.baseMipLevel = imageView.MipLevel;
		barrier.subresourceRange.baseArrayLayer = imageView.Layer;
		barrier.subresourceRange.levelCount = imageView.MipLevels;
		barrier.subresourceRange.layerCount = imageView.LayersCount;
		barrier.subresourceRange.aspectMask = vulkanImage->GetTransitionAspectMask(oldLayout, newLayout);

		VkPipelineStageFlags srcStage;
		VkPipelineStageFlags dstStage;

		GetTransitionStagesAndAccesses(vkOldLayout, m_QueueFlags, vkNewLayout, m_QueueFlags, &srcStage, &barrier.srcAccessMask, &dstStage, &barrier.dstAccessMask);

		vkCmdPipelineBarrier(m_CommandBuffer,
			srcStage, dstStage,
			0,
			0, nullptr,
			0, nullptr,
			1, &barrier);
	}

	void VulkanCommandBuffer::TransitionLayouts(std::span<const Ref<Image>> images, ImageLayout newLayout)
	{
		if (images.empty())
			return;

		m_ImageBarriers.clear();
		VkPipelineStageFlags srcStages = 0;
		VkPipelineStageFlags dstStages = 0;
		for (const Ref<Image>& image : images)
		{
			const VulkanImage* vulkanImage = Cast<VulkanImage>(image).get();
			const ImageLayout oldLayout = image->GetLayout();
			ImageView imageView = { 0, image->GetMipsCount(), 0 };

			VkImageMemoryBarrier& barrier = m_ImageBarriers.emplace_back();
			barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
			barrier.oldLayout = ImageLayoutToVulkan(oldLayout);
			barrier.newLayout = ImageLayoutToVulkan(newLayout);
			barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			barrier.image = (VkImage)vulkanImage->GetHandle();

			barrier.subresourceRange.baseMipLevel = imageView.MipLevel;
			barrier.subresourceRange.baseArrayLayer = imageView.Layer;
			barrier.subresourceRange.layerCount = imageView.LayersCount;
			barrier.subresourceRange.levelCount = imageView.LayersCount;
			barrier.subresourceRange.aspectMask = vulkanImage->GetTransitionAspectMask(oldLayout, newLayout);

			VkPipelineStageFlags srcStage, dstStage;
			GetTransitionStagesAndAccesses(barrier.oldLayout, m_QueueFlags, barrier.newLayout, m_QueueFlags, &srcStage, &barrier.srcAccessMask, &dstStage, &barrier.dstAccessMask);
			srcStages |= srcStage;
			dstStages |= dstStage;

			image->SetImageLayout(newLayout);
		}
		vkCmdPipelineBarrier(m_CommandBuffer, srcStages, dstStages, 0, 0, nullptr, 0, nullptr, (uint32_t)m_ImageBarriers.size(), m_ImageBarriers.data());
	}

	void VulkanCommandBuffer::ClearColorImage(const Ref<Image>& image, const glm::vec4& color, ImageLayout layout, ImageLayout newLayout)
	{
		Ref<VulkanImage> vulkanImage = Cast<VulkanImage>(image);
		EG_CORE_ASSERT(vulkanImage->GetDefaultAspectMask() == VK_IMAGE_ASPECT_COLOR_BIT);
		VkClearColorValue clearColor{};
		clearColor.float32[0] = color.r;
		clearColor.float32[1] = color.g;
		clearColor.float32[2] = color.b;
		clearColor.float32[3] = color.a;

		VkImageSubresourceRange range{};
		range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		range.levelCount = vulkanImage->GetMipsCount();
		range.layerCount = vulkanImage->GetLayersCount();

		TransitionLayout(image, layout, ImageLayoutType::CopyDest);
		vkCmdClearColorImage(m_CommandBuffer, (VkImage)vulkanImage->GetHandle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearColor, 1, &range);
		TransitionLayout(image, ImageLayoutType::CopyDest, newLayout);
	}

	void VulkanCommandBuffer::ClearDepthStencilImage(const Ref<Image>& image, float depthValue, uint32_t stencilValue, ImageLayout layout, ImageLayout newLayout)
	{
		Ref<VulkanImage> vulkanImage = Cast<VulkanImage>(image);
		VkImageAspectFlags aspectMask = vulkanImage->GetDefaultAspectMask();
		VkFormat format = vulkanImage->GetVulkanFormat();
		EG_CORE_ASSERT((aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) > 0 || (aspectMask & VK_IMAGE_ASPECT_STENCIL_BIT));

		VkClearDepthStencilValue clearValue{};
		clearValue.depth = depthValue;
		clearValue.stencil = stencilValue;

		VkImageSubresourceRange range{};
		range.aspectMask = aspectMask;
		range.levelCount = vulkanImage->GetMipsCount();
		range.layerCount = vulkanImage->GetLayersCount();

		TransitionLayout(image, layout, ImageLayoutType::CopyDest);
		vkCmdClearDepthStencilImage(m_CommandBuffer, (VkImage)vulkanImage->GetHandle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearValue, 1, &range);
		TransitionLayout(image, ImageLayoutType::CopyDest, newLayout);
	}

	void VulkanCommandBuffer::ClearRenderTargets(std::span<const RenderTargetClear> targets)
	{
		if (targets.empty())
			return;

		m_ImageBarriers.clear();
		VkPipelineStageFlags srcStages = 0;
		VkPipelineStageFlags dstStages = 0;
		for (const RenderTargetClear& target : targets)
		{
			const Ref<Image>& image = target.Image;
			const VulkanImage* vulkanImage = Cast<VulkanImage>(image).get();
			const bool bDepthStencil = (vulkanImage->GetDefaultAspectMask() & (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) != 0;
			const ImageLayout newLayout = bDepthStencil ? target.FinalDepthStencilLayout : target.FinalColorLayout;
			EG_CORE_ASSERT(image->GetMipsCount() == 1);
			EG_CORE_ASSERT(image->HasUsage(bDepthStencil ? ImageUsage::DepthStencilAttachment : ImageUsage::ColorAttachment));

			VkImageMemoryBarrier& barrier = m_ImageBarriers.emplace_back();
			barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
			barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
			barrier.newLayout = ImageLayoutToVulkan(newLayout);
			barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			barrier.image = (VkImage)vulkanImage->GetHandle();
			barrier.subresourceRange.aspectMask = vulkanImage->GetDefaultAspectMask();
			barrier.subresourceRange.baseMipLevel = 0;
			barrier.subresourceRange.levelCount = 1;
			barrier.subresourceRange.baseArrayLayer = 0;
			barrier.subresourceRange.layerCount = image->GetLayersCount();

			VkPipelineStageFlags srcStage, dstStage;
			GetTransitionStagesAndAccesses(ImageLayoutToVulkan(image->GetLayout()), m_QueueFlags, barrier.newLayout, m_QueueFlags, &srcStage, &barrier.srcAccessMask, &dstStage, &barrier.dstAccessMask);
			srcStages |= srcStage;
			dstStages |= dstStage;

			image->SetImageLayout(newLayout);
		}
		vkCmdPipelineBarrier(m_CommandBuffer, srcStages, dstStages, 0, 0, nullptr, 0, nullptr, (uint32_t)m_ImageBarriers.size(), m_ImageBarriers.data());

		// An empty render pass per target
		for (size_t i = 0; i < targets.size(); ++i)
		{
			const RenderTargetClear& target = targets[i];
			const Ref<Image>& image = target.Image;
			const VkImageAspectFlags aspectMask = m_ImageBarriers[i].subresourceRange.aspectMask;
			const glm::uvec3& size = image->GetSize();

			VkRenderingAttachmentInfo attachment{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
			attachment.imageView = (VkImageView)image->GetImageViewHandle();
			attachment.imageLayout = m_ImageBarriers[i].newLayout;
			attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
			attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

			VkRenderingInfo renderingInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO };
			renderingInfo.renderArea.extent = { size.x, size.y };
			renderingInfo.layerCount = image->GetLayersCount();
			if (aspectMask & (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT))
			{
				attachment.clearValue.depthStencil.depth = target.Depth;
				attachment.clearValue.depthStencil.stencil = target.Stencil;
				if (aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT)
					renderingInfo.pDepthAttachment = &attachment;
				if (aspectMask & VK_IMAGE_ASPECT_STENCIL_BIT)
					renderingInfo.pStencilAttachment = &attachment;
			}
			else
			{
				for (uint32_t i = 0; i < 4; ++i)
					attachment.clearValue.color.float32[i] = target.Color[i];
				renderingInfo.colorAttachmentCount = 1;
				renderingInfo.pColorAttachments = &attachment;
			}

			vkCmdBeginRendering(m_CommandBuffer, &renderingInfo);
			vkCmdEndRendering(m_CommandBuffer);
		}
	}

	void VulkanCommandBuffer::CopyImage(const Ref<Image>& src, const ImageView& srcView,
		const Ref<Image>& dst, const ImageView& dstView, ImageLayout dstOldLayout, ImageLayout dstNewLayout,
		const glm::ivec3& srcOffset, const glm::ivec3& dstOffset,
		const glm::uvec3& size)
	{
		Ref<VulkanImage> vulkanSrcImage = Cast<VulkanImage>(src);
		Ref<VulkanImage> vulkanDstImage = Cast<VulkanImage>(dst);

		EG_CORE_ASSERT(vulkanSrcImage->GetDefaultAspectMask() == vulkanDstImage->GetDefaultAspectMask());
		EG_CORE_ASSERT(vulkanSrcImage->HasUsage(ImageUsage::TransferSrc));
		EG_CORE_ASSERT(vulkanDstImage->HasUsage(ImageUsage::TransferDst));

		VkImage vkSrcImage = (VkImage)vulkanSrcImage->GetHandle();
		VkImage vkDstImage = (VkImage)vulkanDstImage->GetHandle();
		VkImageAspectFlags aspectMask = vulkanSrcImage->GetDefaultAspectMask();

		const ImageLayout srcOldLayout = src->GetLayout();

		TransitionLayout(src, srcOldLayout, ImageReadAccess::CopySource);
		TransitionLayout(dst, dstOldLayout, ImageLayoutType::CopyDest);

		// Copy
		{
			VkImageCopy copyRegion{};
			copyRegion.srcOffset = { srcOffset.x, srcOffset.y, srcOffset.z };
			copyRegion.srcSubresource.aspectMask = aspectMask;
			copyRegion.srcSubresource.mipLevel = srcView.MipLevel;
			copyRegion.srcSubresource.baseArrayLayer = srcView.Layer;
			copyRegion.srcSubresource.layerCount = vulkanSrcImage->GetLayersCount();

			copyRegion.dstOffset = { dstOffset.x, dstOffset.y, dstOffset.z };
			copyRegion.dstSubresource.aspectMask = aspectMask;
			copyRegion.dstSubresource.mipLevel = dstView.MipLevel;
			copyRegion.dstSubresource.baseArrayLayer = dstView.Layer;
			copyRegion.dstSubresource.layerCount = vulkanDstImage->GetLayersCount();

			copyRegion.extent = { size.x, size.y, size.z };
			vkCmdCopyImage(m_CommandBuffer, vkSrcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				vkDstImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
				1, &copyRegion);
		}

		TransitionLayout(src, ImageReadAccess::CopySource, srcOldLayout);
		TransitionLayout(dst, ImageLayoutType::CopyDest, dstNewLayout);
	}

	void VulkanCommandBuffer::TransitionLayout(const Ref<Buffer>& buffer, BufferLayout oldLayout, BufferLayout newLayout)
	{
		VkPipelineStageFlags srcStage, dstStage;
		VkAccessFlags srcAccess, dstAccess;

		GetStageAndAccess(oldLayout, m_QueueFlags, &srcStage, &srcAccess);
		GetStageAndAccess(newLayout, m_QueueFlags, &dstStage, &dstAccess);

		VkBufferMemoryBarrier barrier{};
		barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
		barrier.srcAccessMask = srcAccess;
		barrier.dstAccessMask = dstAccess;
		barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		barrier.buffer = (VkBuffer)buffer->GetHandle();
		barrier.size = buffer->GetSize();
		buffer->SetLayout(newLayout);

		vkCmdPipelineBarrier(m_CommandBuffer,
			srcStage, dstStage,
			0,
			0, nullptr,
			1, &barrier,
			0, nullptr);
	}

	void VulkanCommandBuffer::CopyBuffer(const Ref<Buffer>& src, const Ref<Buffer>& dst, size_t srcOffset, size_t dstOffset, size_t size)
	{
		EG_CORE_ASSERT(src->HasUsage(BufferUsage::TransferSrc));
		EG_CORE_ASSERT(dst->HasUsage(BufferUsage::TransferDst));

		const BufferLayout srcOldLayout = src->GetLayout();
		const BufferLayout dstOldLayout = dst->GetLayout();

		TransitionLayout(src, srcOldLayout, BufferReadAccess::CopySource);
		TransitionLayout(dst, dstOldLayout, BufferLayoutType::CopyDest);

		// Copy
		{
			VkBufferCopy region{};
			region.size = size;
			region.srcOffset = srcOffset;
			region.dstOffset = dstOffset;
			vkCmdCopyBuffer(m_CommandBuffer, (VkBuffer)src->GetHandle(), (VkBuffer)dst->GetHandle(), 1, &region);
		}

		TransitionLayout(src, BufferReadAccess::CopySource, srcOldLayout);
		TransitionLayout(dst, BufferLayoutType::CopyDest, dstOldLayout);
	}

	void VulkanCommandBuffer::CopyBufferTransitionless(const Ref<Buffer>& src, const Ref<Buffer>& dst, size_t srcOffset, size_t dstOffset, size_t size)
	{
		EG_CORE_ASSERT(src->HasUsage(BufferUsage::TransferSrc));
		EG_CORE_ASSERT(dst->HasUsage(BufferUsage::TransferDst));
		EG_CORE_ASSERT(src->GetLayout() == BufferReadAccess::CopySource);
		EG_CORE_ASSERT(dst->GetLayout() == BufferLayoutType::CopyDest);

		VkBufferCopy region{};
		region.size = size;
		region.srcOffset = srcOffset;
		region.dstOffset = dstOffset;
		vkCmdCopyBuffer(m_CommandBuffer, (VkBuffer)src->GetHandle(), (VkBuffer)dst->GetHandle(), 1, &region);
	}

	void VulkanCommandBuffer::CopyBuffer(const Ref<StagingBuffer>& src, const Ref<Buffer>& dst, size_t srcOffset, size_t dstOffset, size_t size)
	{
		CopyBuffer(src->GetBuffer(), dst, srcOffset, dstOffset, size);
	}

	void VulkanCommandBuffer::FillBuffer(const Ref<Buffer>& dst, uint32_t data, size_t offset, size_t numBytes)
	{
		EG_CORE_ASSERT(dst->HasUsage(BufferUsage::TransferDst));
		EG_CORE_ASSERT(numBytes % 4 == 0);

		BufferLayout layout = dst->GetLayout();
		TransitionLayout(dst, layout, BufferLayoutType::CopyDest);
		vkCmdFillBuffer(m_CommandBuffer, (VkBuffer)dst->GetHandle(), offset, numBytes ? numBytes : VK_WHOLE_SIZE, data);
		TransitionLayout(dst, BufferLayoutType::CopyDest, layout);
	}

	void VulkanCommandBuffer::CopyBufferToImage(const Ref<Buffer>& src, const Ref<Image>& dst, const std::vector<BufferImageCopy>& regions)
	{
		Ref<VulkanImage> vulkanImage = Cast<VulkanImage>(dst);

		const size_t regionsCount = regions.size();
		EG_CORE_ASSERT(src->HasUsage(BufferUsage::TransferSrc));
		EG_CORE_ASSERT(vulkanImage->HasUsage(ImageUsage::TransferDst));
		EG_CORE_ASSERT(regionsCount > 0);

		std::vector<VkBufferImageCopy> imageCopyRegions;
		imageCopyRegions.reserve(regionsCount);
		VkImageAspectFlags aspectMask = vulkanImage->GetDefaultAspectMask();

		for (auto& region : regions)
		{
			VkBufferImageCopy& copyRegion = imageCopyRegions.emplace_back();
			copyRegion = {};

			copyRegion.bufferOffset = region.BufferOffset;
			copyRegion.bufferRowLength = region.BufferRowLength;
			copyRegion.bufferImageHeight = region.BufferImageHeight;

			copyRegion.imageSubresource.aspectMask = aspectMask;
			copyRegion.imageSubresource.baseArrayLayer = region.ImageArrayLayer;
			copyRegion.imageSubresource.layerCount = region.ImageArrayLayers;
			copyRegion.imageSubresource.mipLevel = region.ImageMipLevel;

			copyRegion.imageOffset = { region.ImageOffset.x, region.ImageOffset.y, region.ImageOffset.z };
			copyRegion.imageExtent = { region.ImageExtent.x, region.ImageExtent.y, region.ImageExtent.z };
		}

		vkCmdCopyBufferToImage(m_CommandBuffer, (VkBuffer)src->GetHandle(), (VkImage)vulkanImage->GetHandle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			uint32_t(regionsCount), imageCopyRegions.data());
	}

	void VulkanCommandBuffer::CopyImageToBuffer(const Ref<Image>& src, const Ref<Buffer>& dst, std::span<const BufferImageCopy> regions)
	{
		Ref<VulkanImage> vulkanImage = Cast<VulkanImage>(src);

		const size_t regionsCount = regions.size();
		EG_CORE_ASSERT(vulkanImage->HasUsage(ImageUsage::TransferSrc));
		EG_CORE_ASSERT(dst->HasUsage(BufferUsage::TransferDst));
		EG_CORE_ASSERT(regionsCount > 0);

		// Small region counts stay on the stack. Only larger ones hit the heap
		constexpr size_t stackRegionsCount = 16;
		std::array<VkBufferImageCopy, stackRegionsCount> stackRegions;
		std::vector<VkBufferImageCopy> heapRegions;
		VkBufferImageCopy* imageCopyRegions = stackRegions.data();
		if (regionsCount > stackRegionsCount)
		{
			heapRegions.resize(regionsCount);
			imageCopyRegions = heapRegions.data();
		}
		VkImageAspectFlags aspectMask = vulkanImage->GetDefaultAspectMask();

		for (size_t i = 0; i < regionsCount; ++i)
		{
			const BufferImageCopy& region = regions[i];
			VkBufferImageCopy& copyRegion = imageCopyRegions[i];
			copyRegion = {};

			copyRegion.bufferOffset = region.BufferOffset;
			copyRegion.bufferRowLength = region.BufferRowLength;
			copyRegion.bufferImageHeight = region.BufferImageHeight;

			copyRegion.imageSubresource.aspectMask = aspectMask;
			copyRegion.imageSubresource.baseArrayLayer = region.ImageArrayLayer;
			copyRegion.imageSubresource.layerCount = region.ImageArrayLayers;
			copyRegion.imageSubresource.mipLevel = region.ImageMipLevel;

			copyRegion.imageOffset = { region.ImageOffset.x, region.ImageOffset.y, region.ImageOffset.z };
			copyRegion.imageExtent = { region.ImageExtent.x, region.ImageExtent.y, region.ImageExtent.z };
		}

		vkCmdCopyImageToBuffer(m_CommandBuffer, (VkImage)vulkanImage->GetHandle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			(VkBuffer)dst->GetHandle(), uint32_t(regionsCount), imageCopyRegions);
	}

	void VulkanCommandBuffer::Write(const Ref<Image>& image, const void* data, size_t size, ImageLayout initialLayout, ImageLayout finalLayout)
	{
		Ref<VulkanImage> vulkanImage = Cast<VulkanImage>(image);

		EG_CORE_ASSERT(vulkanImage->HasUsage(ImageUsage::TransferDst));
		EG_CORE_ASSERT(!vulkanImage->HasUsage(ImageUsage::DepthStencilAttachment)); // Writing to depth-stencil is not supported

		Ref<StagingBuffer> stagingBuffer = StagingManager::AcquireBuffer(size, false);
		m_UsedStagingBuffers.insert(stagingBuffer.get());
		void* mapped = stagingBuffer->Map();
		memcpy(mapped, data, size);
		stagingBuffer->Unmap();

		if (initialLayout != ImageLayoutType::CopyDest)
			TransitionLayout(image, initialLayout, ImageLayoutType::CopyDest);

		auto& imageSize = vulkanImage->GetSize();
		VkBufferImageCopy region{};
		region.imageSubresource.aspectMask = vulkanImage->GetDefaultAspectMask();
		region.imageSubresource.mipLevel = 0;
		region.imageSubresource.baseArrayLayer = 0;
		region.imageSubresource.layerCount = vulkanImage->GetLayersCount();
		region.imageExtent = { imageSize.x, imageSize.y, imageSize.z };

		vkCmdCopyBufferToImage(m_CommandBuffer, (VkBuffer)stagingBuffer->GetBuffer()->GetHandle(), (VkImage)vulkanImage->GetHandle(),
			VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

		if (finalLayout != ImageLayoutType::CopyDest)
			TransitionLayout(image, ImageLayoutType::CopyDest, finalLayout);
	}

	void VulkanCommandBuffer::Write(const Ref<Buffer>& buffer, const void* data, size_t size, size_t offset, BufferLayout initialLayout, BufferLayout finalLayout)
	{
		EG_CORE_ASSERT(buffer);
		EG_CORE_ASSERT(buffer->HasUsage(BufferUsage::TransferDst));

		Ref<StagingBuffer> stagingBuffer = StagingManager::AcquireBuffer(size, false);
		m_UsedStagingBuffers.insert(stagingBuffer.get());
		void* mapped = stagingBuffer->Map();
		memcpy(mapped, data, size);
		stagingBuffer->Unmap();

		if (initialLayout != BufferLayoutType::CopyDest)
			TransitionLayout(buffer, initialLayout, BufferLayoutType::CopyDest);

		// Copy
		{
			auto& src = stagingBuffer->GetBuffer();
			auto& dst = buffer;

			VkBufferCopy region{};
			region.size = size;
			region.srcOffset = 0;
			region.dstOffset = offset;
			vkCmdCopyBuffer(m_CommandBuffer, (VkBuffer)src->GetHandle(), (VkBuffer)dst->GetHandle(), 1, &region);
		}

		if (finalLayout != BufferLayoutType::CopyDest)
			TransitionLayout(buffer, BufferLayoutType::CopyDest, finalLayout);
	}

	void VulkanCommandBuffer::WriteTransitionless(Ref<Buffer>& buffer, const void* data, size_t size, size_t offset)
	{
		EG_CORE_ASSERT(buffer);
		EG_CORE_ASSERT(buffer->HasUsage(BufferUsage::TransferDst));
		EG_CORE_ASSERT(buffer->GetLayout() == BufferLayoutType::CopyDest);

		Ref<StagingBuffer> stagingBuffer = StagingManager::AcquireBuffer(size, false);
		m_UsedStagingBuffers.insert(stagingBuffer.get());
		void* mapped = stagingBuffer->Map();
		memcpy(mapped, data, size);
		stagingBuffer->Unmap();

		// Copy
		{
			auto& src = stagingBuffer->GetBuffer();
			auto& dst = buffer;

			VkBufferCopy region{};
			region.size = size;
			region.srcOffset = 0;
			region.dstOffset = offset;
			vkCmdCopyBuffer(m_CommandBuffer, (VkBuffer)src->GetHandle(), (VkBuffer)dst->GetHandle(), 1, &region);
		}
	}

	void VulkanCommandBuffer::GenerateMips(const Ref<Image>& image, ImageLayout initialLayout, ImageLayout finalLayout)
	{
		EG_CORE_ASSERT(image->HasUsage(ImageUsage::TransferSrc | ImageUsage::TransferDst));
		EG_CORE_ASSERT(image->GetSamplesCount() == SamplesCount::Samples1); // Multisampled images are not supported

		if (!VulkanContext::GetDevice()->GetPhysicalDevice()->IsMipGenerationSupported(image->GetFormat()))
		{
			EG_RENDERER_ERROR("Physical Device does NOT support mips generation!");
			return;
		}

		glm::ivec3 currentMipSize = image->GetSize();
		VkImage vkImage = (VkImage)image->GetHandle();
		const uint32_t mipCount = image->GetMipsCount();
		const uint32_t layersCount = image->GetLayersCount();
		const VkImageAspectFlags aspectMask = Cast<VulkanImage>(image)->GetDefaultAspectMask();
		VkFilter filter = VK_FILTER_LINEAR;
		if (aspectMask == VK_IMAGE_ASPECT_DEPTH_BIT)
			filter = VK_FILTER_NEAREST;

		TransitionLayout(image, initialLayout, ImageLayoutType::CopyDest);
		for (uint32_t i = 1; i < mipCount; ++i)
		{
			// All layers of previous mip are transitioned to copy-source layout
			for (uint32_t layer = 0; layer < layersCount; ++layer)
			{
				ImageView imageView{ i - 1, 1, layer, 1 };
				TransitionLayout(image, imageView, ImageLayoutType::CopyDest, ImageReadAccess::CopySource);
			}

			glm::ivec3 nextMipSize = { currentMipSize.x >> 1, currentMipSize.y >> 1, currentMipSize.z >> 1 };
			nextMipSize = glm::max(glm::ivec3(1), nextMipSize);

			VkImageBlit imageBlit{};
			imageBlit.srcOffsets[0] = { 0, 0, 0 };
			imageBlit.srcOffsets[1] = { currentMipSize.x, currentMipSize.y, currentMipSize.z };
			imageBlit.dstOffsets[0] = { 0, 0, 0 };
			imageBlit.dstOffsets[1] = { nextMipSize.x, nextMipSize.y, nextMipSize.z };

			imageBlit.srcSubresource.aspectMask = aspectMask;
			imageBlit.srcSubresource.mipLevel = i - 1;
			imageBlit.srcSubresource.baseArrayLayer = 0;
			imageBlit.srcSubresource.layerCount = layersCount;

			imageBlit.dstSubresource.aspectMask = aspectMask;
			imageBlit.dstSubresource.mipLevel = i;
			imageBlit.dstSubresource.baseArrayLayer = 0;
			imageBlit.dstSubresource.layerCount = layersCount;

			currentMipSize = nextMipSize;

			vkCmdBlitImage(m_CommandBuffer,
				vkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
				vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
				1, &imageBlit,
				filter);

			// Transition all layers of previous mip to final layout
			for (uint32_t layer = 0; layer < layersCount; ++layer)
			{
				ImageView imageView{ i - 1, 1, layer, 1 };
				TransitionLayout(image, imageView, ImageReadAccess::CopySource, finalLayout);
			}
		}

		// Transition all layers of last mip to final layout
		for (uint32_t layer = 0; layer < layersCount; ++layer)
		{
			ImageView lastImageView{ mipCount - 1, 1, layer, 1 };
			TransitionLayout(image, lastImageView, ImageLayoutType::CopyDest, finalLayout);
		}
	}

	void VulkanCommandBuffer::GenerateMips(const Ref<Image>& image, const std::vector<ScopedDataBuffer>& dataPerMip, ImageLayout initialLayout, ImageLayout finalLayout)
	{
		if (dataPerMip.size() < 2)
			return;

		EG_CORE_ASSERT(image->HasUsage(ImageUsage::TransferDst));
		EG_CORE_ASSERT(image->GetSamplesCount() == SamplesCount::Samples1); // Multisampled images are not supported
		EG_CORE_ASSERT(image->GetType() == ImageType::Type2D);
		EG_CORE_ASSERT(image->GetLayersCount() == 1u);

		Ref<VulkanImage> vulkanImage = Cast<VulkanImage>(image);
		const glm::uvec2 baseMipSize = image->GetSize();
		VkImage vkImage = (VkImage)image->GetHandle();
		const uint32_t mipCount = (uint32_t)dataPerMip.size();
		const uint32_t layersCount = image->GetLayersCount();
		VkImageAspectFlags aspectMask = vulkanImage->GetDefaultAspectMask();

		const bool bCompressedFormat = IsCompressedFormat(image->GetFormat());
		constexpr uint32_t compressedBlockSize = 4u;

		TransitionLayout(image, initialLayout, ImageLayoutType::CopyDest);
		for (uint32_t i = 1; i < mipCount; ++i)
		{
			glm::uvec2 mipSize = glm::max(glm::uvec2(1), baseMipSize >> i);

			const auto& data = dataPerMip[i];
			Ref<StagingBuffer> stagingBuffer = StagingManager::AcquireBuffer(data.Size(), false);
			m_UsedStagingBuffers.insert(stagingBuffer.get());
			void* mapped = stagingBuffer->Map();
			memcpy(mapped, data.Data(), data.Size());
			stagingBuffer->Unmap();

			VkBufferImageCopy region = {};
			region.bufferOffset = 0;
			region.bufferRowLength = 0;
			region.imageSubresource.aspectMask = aspectMask;
			region.imageSubresource.mipLevel = i;
			region.imageSubresource.layerCount = 1;
			region.imageExtent.width = mipSize.x;
			region.imageExtent.height = mipSize.y;
			region.imageExtent.depth = 1;

			// Copy each staging buffer to the appropriate mip level of our optimally tiled image.
			vkCmdCopyBufferToImage(m_CommandBuffer, (VkBuffer)stagingBuffer->GetBuffer()->GetHandle(),
				vkImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
		}
		TransitionLayout(image, ImageLayoutType::CopyDest, finalLayout);
	}

#ifdef EG_GPU_TIMINGS
	void VulkanCommandBuffer::StartTiming(const Ref<RHIGPUTiming>& timing, uint32_t queryIndex)
	{
		VkQueryPool pool = (VkQueryPool)timing->GetQueryPoolHandle();
		const uint32_t firstQuery = queryIndex * 2;
		vkCmdResetQueryPool(m_CommandBuffer, pool, firstQuery, 2);
		vkCmdWriteTimestamp(m_CommandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool, firstQuery);
	}

	void VulkanCommandBuffer::EndTiming(const Ref<RHIGPUTiming>& timing, uint32_t queryIndex)
	{
		VkQueryPool pool = (VkQueryPool)timing->GetQueryPoolHandle();
		vkCmdWriteTimestamp(m_CommandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool, queryIndex * 2 + 1);
	}

	void VulkanCommandBuffer::BeginMarker(std::string_view name)
	{
		auto func = VulkanContext::GetFunctions().cmdBeginDebugUtilsLabelEXT;
		if (func)
		{
			EG_ASSERT(name.data());

			VkDebugUtilsLabelEXT label{};
			label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
			label.pLabelName = name.data();
			label.color[0] = 0.0f;
			label.color[1] = 0.0f;
			label.color[2] = 0.0f;
			label.color[3] = 0.0f;

			func(m_CommandBuffer, &label);
		}
	}

	void VulkanCommandBuffer::EndMarker()
	{
		auto func = VulkanContext::GetFunctions().cmdEndDebugUtilsLabelEXT;
		if (func)
		{
			func(m_CommandBuffer);
		}
	}
#endif

	void VulkanCommandBuffer::CommitDescriptors(Ref<Pipeline>& pipeline, VkPipelineBindPoint bindPoint)
	{
		auto& descriptorSetsData = pipeline->GetDescriptorSetsData();
		auto& descriptorSets = pipeline->GetDescriptorSets();

		m_WriteDatas.clear();
		for (auto& [set, setData] : descriptorSetsData)
		{
			if (!setData.IsDirty())
				continue; 

			const DescriptorSet* currentDescriptorSet = nullptr;

			auto it = descriptorSets.find(set);
			if (it == descriptorSets.end())
				currentDescriptorSet = pipeline->AllocateDescriptorSet(set).get();
			else
				currentDescriptorSet = it->second.get();

			EG_CORE_ASSERT(currentDescriptorSet);
			m_WriteDatas.push_back({ currentDescriptorSet, &setData });
		}

		if (!m_WriteDatas.empty())
			DescriptorManager::WriteDescriptors(pipeline, m_WriteDatas);

		VkPipelineLayout vkPipelineLayout = (VkPipelineLayout)pipeline->GetPipelineLayoutHandle();
		for (auto& [set, _] : descriptorSetsData)
		{
			auto it = descriptorSets.find(set);
			EG_CORE_ASSERT(it != descriptorSets.end());

			VkDescriptorSet descriptorSet = (VkDescriptorSet)it->second->GetHandle();
			vkCmdBindDescriptorSets(m_CommandBuffer, bindPoint, vkPipelineLayout,
				set, 1, &descriptorSet, 0, nullptr);
		}
	}

}
