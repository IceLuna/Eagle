#pragma once

#include "Eagle/Renderer/VidWrappers/Framebuffer.h"
#include "Vulkan.h"

namespace Eagle
{
	class VulkanFramebuffer : public Framebuffer
	{
	public:
		VulkanFramebuffer(const std::vector<Ref<Image>>& images, glm::uvec2 size, const void* renderPassHandle, uint32_t layers = 1);
		VulkanFramebuffer(const Ref<Image>& image, const ImageView& imageView, glm::uvec2 size, const void* renderPassHandle);
		virtual ~VulkanFramebuffer();

		void* GetHandle() const override { return m_Framebuffer; }

	private:
		VkDevice m_Device = VK_NULL_HANDLE;
		VkFramebuffer m_Framebuffer = VK_NULL_HANDLE;
	};
}
