#pragma once

#include "DescriptorManager.h"
#include "Eagle/Renderer/RendererUtils.h"
#include "Fence.h"
#include "Semaphore.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	enum class CommandQueueFamily
	{
		Graphics,
		Compute,
		Transfer
	};

	class CommandBuffer;
	class PipelineGraphics;
	class PipelineCompute;
	class Framebuffer;
	class Image;
	class Buffer;
	class StagingBuffer;

	class CommandManager
	{
	protected:
		CommandManager() = default;

	public:
		static Ref<CommandManager> Create(CommandQueueFamily queueFamily, bool bAllowReuse, uint32_t queueIndex = 0);

		virtual ~CommandManager() = default;

		CommandManager(const CommandManager&) = delete;
		CommandManager(CommandManager&& other) = delete;

		CommandManager& operator=(const CommandManager&) = delete;
		CommandManager& operator=(CommandManager&& other) noexcept = delete;

		virtual void* GetHandle() const = 0;

		[[nodiscard]] virtual Ref<CommandBuffer> AllocateCommandBuffer(bool bBegin = true) = 0;
		[[nodiscard]] virtual Ref<CommandBuffer> AllocateSecondaryCommandbuffer(bool bBegin = true) = 0;

		// @cmdBuffers can be empty
		// @signalFence can be null
		virtual void Submit(std::span<CommandBuffer*> cmdBuffers,
			const Ref<Fence>& signalFence,
			std::span<const Semaphore*> waitSemaphores = {},
			std::span<const Semaphore*> signalSemaphores = {}) = 0;

		virtual void Submit(std::span<CommandBuffer*> cmdBuffers,
			std::span<const Semaphore*> waitSemaphores = {},
			std::span<const Semaphore*> signalSemaphores = {}) = 0;

		void Submit(const Ref<CommandBuffer>& cmd,
			const Ref<Fence>& signalFence,
			std::span<const Semaphore*> waitSemaphores = {},
			const Ref<Semaphore>& signalSemaphore = {})
		{
			auto cmds = std::array{ cmd.get() };
			if (signalSemaphore)
			{
				auto signalSemaphores = std::array<const Semaphore*, 1>{ signalSemaphore.get() };
				Submit(cmds, signalFence, waitSemaphores, signalSemaphores);
			}
			else
			{
				Submit(cmds, signalFence);
			}
		}

		void Submit(const Ref<CommandBuffer>& cmd,
			std::span<const Semaphore*> waitSemaphores,
			const Ref<Semaphore>& signalSemaphore)
		{
			auto cmds = std::array{ cmd.get() };
			if (signalSemaphore)
			{
				auto signalSemaphores = std::array<const Semaphore*, 1>{ signalSemaphore.get() };
				Submit(cmds, waitSemaphores, signalSemaphores);
			}
			else
			{
				Submit(cmds);
			}
		}

		void Submit(const Ref<CommandBuffer>& cmd,
			const Ref<Fence>& fence,
			const Ref<Semaphore>& waitSemaphore,
			const Ref<Semaphore>& signalSemaphore)
		{
			auto cmds = std::array{ cmd.get() };
			auto waitSemaphores = std::array<const Semaphore*, 1>{ waitSemaphore.get() };
			auto signalSemaphores = std::array<const Semaphore*, 1>{ signalSemaphore.get() };
			Submit(cmds, fence, waitSemaphores, signalSemaphores);
		}

		void Submit(const Ref<CommandBuffer>& cmd)
		{
			auto cmds = std::array{ cmd.get() };
			Submit(cmds);
		}

		void Submit(const Ref<CommandBuffer>& cmd, std::span<const Semaphore*> waitSemaphores)
		{
			auto cmds = std::array{ cmd.get() };
			Submit(cmds, waitSemaphores);
		}
	};

	class CommandBuffer
	{
	protected:
		CommandBuffer() = default;

	public:
		CommandBuffer(const CommandBuffer&) = delete;
		CommandBuffer(CommandBuffer&& other) = delete;
		virtual ~CommandBuffer() = default;

		CommandBuffer& operator=(const CommandBuffer&) = delete;
		CommandBuffer& operator=(CommandBuffer&& other) = delete;

		virtual const void* GetHandle() const = 0;
		virtual bool IsSecondary() const = 0;

		virtual void Begin() = 0;
		virtual void End() = 0;

		void Dispatch(const Ref<PipelineCompute>& pipeline, const glm::uvec2& numGroups, const void* pushConstants = nullptr)
		{
			Dispatch(pipeline, numGroups.x, numGroups.y, 1, pushConstants);
		}
		void Dispatch(const Ref<PipelineCompute>& pipeline, const glm::uvec3& numGroups, const void* pushConstants = nullptr)
		{
			Dispatch(pipeline, numGroups.x, numGroups.y, numGroups.z, pushConstants);
		}
		virtual void Dispatch(const Ref<PipelineCompute>& pipeline, uint32_t numGroupsX, uint32_t numGroupsY, uint32_t numGroupsZ, const void* pushConstants = nullptr) = 0;
		virtual void DispatchIndirect(const Ref<PipelineCompute>& pipeline, const Ref<Buffer>& args, size_t offset, const void* pushConstants = nullptr) = 0;

		virtual void BeginGraphics(const Ref<PipelineGraphics>& pipeline) = 0;
		virtual void BeginGraphics(const Ref<PipelineGraphics>& pipeline, const Ref<Framebuffer>& framebuffer) = 0;
		// Switches to another pipeline within the render pass begun by `BeginGraphics()`, so that several pipelines can draw in a single render pass.
		// Note: `pipeline` must be compatible with the render pass
		virtual void BindGraphicsPipeline(const Ref<PipelineGraphics>& pipeline) = 0;
		virtual void EndGraphics() = 0;
		virtual void Draw(uint32_t vertexCount, uint32_t firstVertex) = 0;
		virtual void DrawIndirect(const Ref<Buffer>& args, size_t offset, uint32_t drawCount, uint32_t stride) = 0;
		virtual void Draw(const Ref<Buffer>& vertexBuffer, uint32_t vertexCount, uint32_t firstVertex) = 0;
		virtual void DrawIndirect(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& args, size_t offset, uint32_t drawCount, uint32_t stride) = 0;
		virtual void DrawInstancedIndirect(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& args, size_t offset, uint32_t drawCount, uint32_t stride, const Ref<Buffer>& perInstanceBuffer) = 0;
		virtual void DrawInstanced(const Ref<Buffer>& vertexBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance, const Ref<Buffer>& perInstanceBuffer) = 0;
		virtual void DrawInstanced(const Ref<Buffer>& perInstanceBuffer, uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance) = 0;
		virtual void DrawIndexedInstanced(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, uint32_t indexCount, uint32_t firstIndex, int32_t vertexOffset,
			uint32_t instanceCount, uint32_t firstInstance, const Ref<Buffer>& perInstanceBuffer, const Ref<Buffer>& secondaryVertexBuffer = nullptr) = 0;
		virtual void DrawIndexedInstancedIndirectCount(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, const Ref<Buffer>& indirectBuffer, const Ref<Buffer>& countBuffer,
			const Ref<Buffer>& perInstanceBuffer, uint32_t maxDrawCount, size_t indirectOffset = 0, size_t countBufferOffset = 0, const Ref<Buffer>& secondaryVertexBuffer = nullptr) = 0;
		virtual void DrawIndexed(const Ref<Buffer>& vertexBuffer, const Ref<Buffer>& indexBuffer, uint32_t indexCount, uint32_t firstIndex, uint32_t vertexOffset) = 0;
		virtual void ExecuteSecondary(const Ref<CommandBuffer>& secondaryCmd) = 0;

		virtual void SetGraphicsRootConstants(const void* vertexRootConstants, const void* fragmentRootConstants) = 0;
		virtual void SetGraphicsCullMode(CullMode cullMode) = 0;
		
		void StorageImageBarrier(const Ref<Image>& image) { TransitionLayout(image, ImageLayoutType::StorageImage, ImageLayoutType::StorageImage); }
		virtual void TransitionLayout(const Ref<Image>& image, ImageLayout oldLayout, ImageLayout newLayout) = 0;
		virtual void TransitionLayout(const Ref<Image>& image, const ImageView& imageView, ImageLayout oldLayout, ImageLayout newLayout) = 0;
		virtual void TransitionLayouts(std::span<const Ref<Image>> images, ImageLayout newLayout) = 0;
		virtual void ClearColorImage(const Ref<Image>& image, const glm::vec4& color, ImageLayout layout, ImageLayout newLayout) = 0;
		virtual void ClearDepthStencilImage(const Ref<Image>& image, float depthValue, uint32_t stencilValue, ImageLayout layout, ImageLayout newLayout) = 0;

		// Clears whole render targets (including all layers) using render passes, which lets drivers use fast clears.
		// After the clear, color targets are in `RenderTarget` layout, depth-stencil ones are in `DepthStencilWrite` layout.
		// Note: targets must be distinct, have a single mip, and be created with `ColorAttachment` or `DepthStencilAttachment` usage
		virtual void ClearRenderTargets(std::span<const RenderTargetClear> targets) = 0;

		void CopyImage(const Ref<Image>& src, const ImageView& srcView,
			const Ref<Image>& dst, const ImageView& dstView,
			const glm::ivec3& srcOffset, const glm::ivec3& dstOffset,
			const glm::uvec3& size)
		{
			CopyImage(src, srcView, dst, dstView, dst->GetLayout(), dst->GetLayout(), srcOffset, dstOffset, size);
		}

		void CopyImage(const Ref<Image>& src, const Ref<Image>& dst, ImageLayout dstOldLayout, ImageLayout dstNewLayout)
		{
			EG_CORE_ASSERT(src->GetSize() == dst->GetSize());
			CopyImage(src, ImageView{}, dst, ImageView{}, dstOldLayout, dstNewLayout, {}, {}, dst->GetSize());
		}

		virtual void CopyImage(const Ref<Image>& src, const ImageView& srcView,
			const Ref<Image>& dst, const ImageView& dstView, ImageLayout dstOldLayout, ImageLayout dstNewLayout,
			const glm::ivec3& srcOffset, const glm::ivec3& dstOffset,
			const glm::uvec3& size) = 0;

		virtual void TransitionLayout(const Ref<Buffer>& buffer, BufferLayout oldLayout, BufferLayout newLayout) = 0;
		virtual void CopyBuffer(const Ref<Buffer>& src, const Ref<Buffer>& dst, size_t srcOffset, size_t dstOffset, size_t size) = 0;
		virtual void CopyBufferTransitionless(const Ref<Buffer>& src, const Ref<Buffer>& dst, size_t srcOffset, size_t dstOffset, size_t size) = 0; // Doesn't transition layouts
		virtual void CopyBuffer(const Ref<StagingBuffer>& src, const Ref<Buffer>& dst, size_t srcOffset, size_t dstOffset, size_t size) = 0;
		virtual void FillBuffer(const Ref<Buffer>& dst, uint32_t data, size_t offset = 0, size_t numBytes = 0) = 0;

		void Barrier(const Ref<Buffer>& buffer) { TransitionLayout(buffer, buffer->GetLayout(), buffer->GetLayout()); }
		void Barrier(const Ref<Image>& image) { TransitionLayout(image, image->GetLayout(), image->GetLayout()); }

		virtual void CopyBufferToImage(const Ref<Buffer>& src, const Ref<Image>& dst, const std::vector<BufferImageCopy>& regions) = 0;
		virtual void CopyImageToBuffer(const Ref<Image>& src, const Ref<Buffer>& dst, std::span<const BufferImageCopy> regions) = 0;

		virtual void Write(const Ref<Image>& image, const void* data, size_t size, ImageLayout initialLayout, ImageLayout finalLayout) = 0;
		virtual void Write(const Ref<Buffer>& buffer, const void* data, size_t size, size_t offset, BufferLayout initialLayout, BufferLayout finalLayout) = 0;
		virtual void WriteTransitionless(Ref<Buffer>& buffer, const void* data, size_t size, size_t offset) = 0;

		virtual void GenerateMips(const Ref<Image>& image, ImageLayout initialLayout, ImageLayout finalLayout) = 0;
		virtual void GenerateMips(const Ref<Image>& image, const std::vector<ScopedDataBuffer>& dataPerMip, ImageLayout initialLayout, ImageLayout finalLayout) = 0;

#ifdef EG_GPU_TIMINGS
		virtual void StartTiming(const Ref<RHIGPUTiming>& timing, uint32_t queryIndex) = 0;
		virtual void EndTiming(const Ref<RHIGPUTiming>& timing, uint32_t queryIndex) = 0;
		virtual void BeginMarker(std::string_view name) = 0;
		virtual void EndMarker() = 0;
#endif
	};
}
