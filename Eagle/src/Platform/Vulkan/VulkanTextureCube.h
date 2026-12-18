#pragma once

#include "Eagle/Renderer/VidWrappers/Texture.h"
#include "VulkanImage.h"

namespace Eagle
{
	class VulkanFramebuffer;

	class VulkanTextureCube : public TextureCube, public std::enable_shared_from_this<VulkanTextureCube>
	{
	public:
		VulkanTextureCube(const Ref<Texture2D>& texture, uint32_t layerSize, uint32_t prefilterSize, bool bCompress, const std::string& debugName = {});
		VulkanTextureCube(const std::string& name, ImageFormat format, const void* data, glm::uvec2 size, uint32_t layerSize, uint32_t prefilterSize, bool bCompress);

		void SetLayerSize(uint32_t layerSize) override;
		void SetPrefilterSize(uint32_t prefilterSize) override;
		void SetData(DataBuffer data, ImageFormat format, bool bCompress) override;
		void GenerateIBL();

	private:
		std::string m_DebugName;
	};
}
