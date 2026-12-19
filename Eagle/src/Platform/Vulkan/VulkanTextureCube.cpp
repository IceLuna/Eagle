#include "egpch.h"
#include "VulkanTextureCube.h"
#include "VulkanFramebuffer.h"
#include "VulkanPipelineGraphics.h"
#include "VulkanUtils.h"
#include "VulkanFence.h"
#include "VulkanTexture2D.h"
#include "VulkanSampler.h"

#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/TextureCompressor.h"
#include "Eagle/Math/Math.h"

#include <glm/gtx/transform.hpp>

namespace Eagle
{
	static const glm::mat4 g_CaptureProjection = Math::Perspective(glm::radians(90.0f), 1.0f, 0.1f, 10.0f);
	static const glm::mat4 g_CaptureViews[] =
	{
	   glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(1.0f,  0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
	   glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f,  0.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
	   glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f,  1.0f,  0.0f), glm::vec3(0.0f,  0.0f,  1.0f)),
	   glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, -1.0f,  0.0f), glm::vec3(0.0f,  0.0f, -1.0f)),
	   glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f,  0.0f,  1.0f), glm::vec3(0.0f, -1.0f,  0.0f)),
	   glm::lookAt(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f,  0.0f, -1.0f), glm::vec3(0.0f, -1.0f,  0.0f))
	};
	static const glm::mat4 g_CaptureVPs[] =
	{
		g_CaptureProjection * g_CaptureViews[0],
		g_CaptureProjection * g_CaptureViews[1],
		g_CaptureProjection * g_CaptureViews[2],
		g_CaptureProjection * g_CaptureViews[3],
		g_CaptureProjection * g_CaptureViews[4],
		g_CaptureProjection * g_CaptureViews[5]
	};

	struct GenerationData
	{
		Ref<Image> SourceImage;
		Ref<Image> CubeImage;
		Ref<Image> IrradianceImage;
		Ref<Image> PrefilterImage;
		Ref<Sampler> CubemapSampler;
		Ref<Sampler> PrefilterImageSampler;
		Ref<PipelineGraphics> IBLPipeline;
		Ref<PipelineGraphics> IrradiancePipeline;
		Ref<PipelineGraphics> PrefilterPipeline;
		std::array<Ref<Framebuffer>, 6> Framebuffers;
		std::array<Ref<Framebuffer>, 6> IrradianceFramebuffers;
		std::vector<std::array<Ref<Framebuffer>, 6>> PrefilterFramebuffers;
		uint32_t LayerSize = 0;
		bool bCompress = false;
	};

	VulkanTextureCube::VulkanTextureCube(const std::string& name, ImageFormat format, const void* data, glm::uvec2 size, uint32_t layerSize, uint32_t prefilterSize, bool bCompress)
		: TextureCube(format, layerSize, prefilterSize, bCompress)
		, m_DebugName(name)
	{
		const std::string sourceName = m_DebugName + "/Source";
		if (m_Compress)
		{
			m_Texture2D = MakeRef<VulkanTexture2D>(ImageFormat::BC6H_UFloat16, size, sourceName);
			TextureCompressor::CompressHDR(data, size, m_Format, m_Texture2D->GetImage());
		}
		else
		{
			m_Texture2D = Texture2D::Create(sourceName, m_Format, size, data, Texture2DSpecifications{});
		}
		m_Sampler = Sampler::PointSampler;

		// The data is not uploaded to the GPU here.
		// It's called from the outside because it requires `shared_from_this()` to be called for safety.
		// But we can't call it from a constructor
	}

	VulkanTextureCube::VulkanTextureCube(const Ref<Texture2D>& texture, uint32_t layerSize, uint32_t prefilterSize, bool bCompress, const std::string& debugName)
		: TextureCube(texture, layerSize, prefilterSize, bCompress)
		, m_DebugName(!debugName.empty() ? debugName : (texture && texture->GetImage() ? texture->GetImage()->GetDebugName() : std::string("Textures/Cube Maps/Unnamed")))
	{
		m_Sampler = Sampler::PointSampler;

		// The data is not uploaded to the GPU here.
		// It's called from the outside because it requires `shared_from_this()` to be called for safety.
		// But we can't call it from a constructor
	}

	void VulkanTextureCube::SetLayerSize(uint32_t layerSize)
	{
		if (m_Size.x == layerSize)
			return;

		m_Size = glm::uvec3(layerSize, layerSize, 1u);
		GenerateIBL();
	}

	void VulkanTextureCube::SetPrefilterSize(uint32_t prefilterSize)
	{
		if (m_PrefilterSize == prefilterSize)
			return;

		m_PrefilterSize = prefilterSize;
		GenerateIBL();
	}

	void VulkanTextureCube::SetData(DataBuffer data, ImageFormat format, bool bCompress)
	{
		const bool bCompressStateChanged = bCompress != m_Compress;
		m_Compress = bCompress;
		m_Format = format;
		if (m_Compress)
		{
			const glm::uvec2 size = m_Texture2D->GetSize();
			if (bCompressStateChanged) // Only makes sense to recrete it if the state changed because we need it to be in `BC6H_UFloat16` format
				m_Texture2D = MakeRef<VulkanTexture2D>(ImageFormat::BC6H_UFloat16, size, m_Texture2D->GetImage()->GetDebugName());
			TextureCompressor::CompressHDR(data.Data, size, m_Format, m_Texture2D->GetImage());
		}
		else
		{
			m_Texture2D->SetData(data, format);
		}
		GenerateIBL();
	}

	void VulkanTextureCube::GenerateIBL()
	{
		// This runs on the main thread (or on the thread that loads the asset), while the render thread might be recording a frame that uses the current IBL.
		// So nothing that the render thread reads is changed here. The new resources are created here and handed over to the render thread,
		// which generates them and then replaces the current ones. Until then, the renderer keeps using the current IBL
		if (!m_Texture2D)
		{
			EG_CORE_ERROR("Failed to generate IBL for '{}'. Its source texture was released (game builds release it after the IBL is generated)", m_DebugName);
			return;
		}

		GenerationData data;
		data.SourceImage = m_Texture2D->GetImage();
		data.LayerSize = m_Size.x;
		data.bCompress = m_Compress;

		ImageSpecifications imageSpecs;
		imageSpecs.Size = m_Size;
		imageSpecs.Format = m_Format;
		imageSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferSrc | ImageUsage::TransferDst;
		imageSpecs.Layout = ImageLayoutType::RenderTarget;
		imageSpecs.bIsCube = true;
		if (VulkanContext::GetDevice()->GetPhysicalDevice()->IsMipGenerationSupported(m_Format))
			imageSpecs.MipsCount = UINT_MAX;
		else
			EG_CORE_ERROR("Mip generation is not support on this GPU for the following format: {}", Utils::GetEnumName(m_Format));

		data.CubeImage = MakeRef<VulkanImage>(imageSpecs, m_DebugName + "/Cube");
		data.CubemapSampler = MakeRef<VulkanSampler>(FilterMode::Trilinear, AddressMode::Clamp, CompareOperation::Never, 0.f, float(data.CubeImage->GetMipsCount() - 1u));

		ImageSpecifications irradianceImageSpecs;
		irradianceImageSpecs.Size = glm::uvec3{ TextureCube::IrradianceSize, TextureCube::IrradianceSize, 1 };
		irradianceImageSpecs.Format = m_Format;
		irradianceImageSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled;
		irradianceImageSpecs.Layout = ImageLayoutType::RenderTarget;
		irradianceImageSpecs.bIsCube = true;
		data.IrradianceImage = MakeRef<VulkanImage>(irradianceImageSpecs, m_DebugName + "/Irradiance");

		ImageSpecifications prefilterImageSpecs;
		prefilterImageSpecs.Size = glm::uvec3{ m_PrefilterSize, m_PrefilterSize, 1 };
		prefilterImageSpecs.Format = m_Format;
		prefilterImageSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferSrc | ImageUsage::TransferDst;
		prefilterImageSpecs.Layout = ImageLayoutType::RenderTarget;
		prefilterImageSpecs.bIsCube = true;
		prefilterImageSpecs.MipsCount = glm::min(CalculateMipCount(prefilterImageSpecs.Size), 6u);
		data.PrefilterImage = MakeRef<VulkanImage>(prefilterImageSpecs, m_DebugName + "/Prefilter");
		data.PrefilterImageSampler = MakeRef<VulkanSampler>(FilterMode::Trilinear, AddressMode::Clamp, CompareOperation::Never, 0.f, float(data.PrefilterImage->GetMipsCount() - 1u));

		data.IBLPipeline = RenderManager::CreateIBLPipeline(data.CubeImage);
		data.IrradiancePipeline = RenderManager::CreateIrradiancePipeline(data.IrradianceImage);
		data.PrefilterPipeline = RenderManager::CreatePrefilterPipeline(data.PrefilterImage);

		const void* renderpassHandle = data.IBLPipeline->GetRenderPassHandle();
		const void* irradianceRenderpassHandle = data.IrradiancePipeline->GetRenderPassHandle();
		ImageView imageView{};
		imageView.LayersCount = 1;
		const glm::uvec2 squareSize = { m_Size.x, m_Size.y };
		const glm::uvec2 irradianceSquareSize = { TextureCube::IrradianceSize, TextureCube::IrradianceSize };
		const glm::uvec2 prefilterSquareSize = { m_PrefilterSize, m_PrefilterSize };

		for (uint32_t i = 0; i < data.Framebuffers.size(); ++i)
		{
			imageView.Layer = i;
			data.Framebuffers[i] = MakeRef<VulkanFramebuffer>(data.CubeImage, imageView, squareSize, renderpassHandle);
			data.IrradianceFramebuffers[i] = MakeRef<VulkanFramebuffer>(data.IrradianceImage, imageView, irradianceSquareSize, irradianceRenderpassHandle);
		}

		imageView = ImageView{};
		imageView.LayersCount = 1;
		const uint32_t mips = prefilterImageSpecs.MipsCount;
		data.PrefilterFramebuffers.resize(mips);
		for (uint32_t mip = 0; mip < mips; ++mip)
		{
			imageView.MipLevel = mip;
			auto& currentLayers = data.PrefilterFramebuffers[mip];

			for (uint32_t layer = 0; layer < currentLayers.size(); ++layer)
			{
				imageView.Layer = layer;
				currentLayers[layer] = MakeRef<VulkanFramebuffer>(data.PrefilterImage, imageView, prefilterSquareSize >> mip, irradianceRenderpassHandle);
			}
		}

		RenderManager::Submit([texture = shared_from_this(), data = std::move(data)](const Ref<CommandBuffer>& cmd)
		{
			Ref<Image> image = data.CubeImage;

			data.IBLPipeline->SetImageSampler(data.SourceImage, Sampler::PointSampler, 0, 0);
			data.IrradiancePipeline->SetImageSampler(image, data.CubemapSampler, 0, 0);
			data.PrefilterPipeline->SetImageSampler(image, data.CubemapSampler, 0, 0);

			for (uint32_t i = 0; i < data.Framebuffers.size(); ++i)
			{
				cmd->BeginGraphics(data.IBLPipeline, data.Framebuffers[i]);
				cmd->SetGraphicsRootConstants(&g_CaptureVPs[i], nullptr);
				cmd->Draw(36, 0);
				cmd->EndGraphics();
			}

			if (image->GetMipsCount() > 1u)
			{
				cmd->TransitionLayout(image, ImageView{ 1u, image->GetMipsCount() - 1u }, ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
				cmd->GenerateMips(image, ImageReadAccess::PixelShaderRead, ImageReadAccess::PixelShaderRead);
			}

			if (data.bCompress)
			{
				image = TextureCompressor::CompressHDR(cmd, image);
			}

			for (uint32_t i = 0; i < data.IrradianceFramebuffers.size(); ++i)
			{
				cmd->BeginGraphics(data.IrradiancePipeline, data.IrradianceFramebuffers[i]);
				cmd->SetGraphicsRootConstants(&g_CaptureVPs[i], nullptr);
				cmd->Draw(36, 0);
				cmd->EndGraphics();
			}

			struct FragmentPushData
			{
				float Roughness;
				uint32_t CubemapRes;
			} fragmentPushData;
			fragmentPushData.CubemapRes = data.LayerSize;

			const uint32_t mipsCount = (uint32_t)data.PrefilterFramebuffers.size();
			for (uint32_t mip = 0; mip < mipsCount; ++mip)
			{
				fragmentPushData.Roughness = float(mip) / float(mipsCount - 1);
				auto& currentLayers = data.PrefilterFramebuffers[mip];
				for (uint32_t layer = 0; layer < currentLayers.size(); ++layer)
				{
					cmd->BeginGraphics(data.PrefilterPipeline, currentLayers[layer]);
					cmd->SetGraphicsRootConstants(&g_CaptureVPs[layer], &fragmentPushData);
					cmd->Draw(36, 0);
					cmd->EndGraphics();
				}
			}

			texture->m_Image = std::move(image);
			texture->m_IrradianceImage = data.IrradianceImage;
			texture->m_PrefilterImage = data.PrefilterImage;
			texture->m_PrefilterImageSampler = data.PrefilterImageSampler;
			texture->m_MemoryUsage = texture->m_Image->GetMemoryUsage() + texture->m_IrradianceImage->GetMemoryUsage() + texture->m_PrefilterImage->GetMemoryUsage();
			texture->m_Loaded = true;
		});

		// Released in game builds since it's not needed anymore.
		if (Application::IsGame())
			m_Texture2D.reset();
	}
}
