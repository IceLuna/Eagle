#include "egpch.h"
#include "VulkanTextureCube.h"
#include "VulkanPipelineGraphics.h"
#include "VulkanUtils.h"
#include "VulkanFence.h"
#include "VulkanTexture2D.h"

#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/IBLResources.h"
#include "Eagle/Renderer/TextureCompressor.h"

namespace Eagle
{
	struct GenerationData
	{
		Ref<Image> SourceImage;
		Ref<Image> CubeImage;
		Ref<Sampler> CubemapSampler;
		IBL::Resources IBL;
		Ref<PipelineGraphics> IBLPipeline;
		Ref<PipelineGraphics> IrradiancePipeline;
		Ref<PipelineGraphics> PrefilterPipeline;
		IBL::Framebuffers Framebuffers;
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
		data.CubemapSampler = IBL::CreateCubemapSampler(data.CubeImage);
		data.IBL = IBL::Resources(m_Format, m_PrefilterSize, m_DebugName);

		data.IBLPipeline = RenderManager::CreateIBLPipeline(data.CubeImage, Shader::Create("ibl.frag", ShaderType::Fragment));
		data.IrradiancePipeline = RenderManager::CreateIrradiancePipeline(data.IBL.Irradiance);
		data.PrefilterPipeline = RenderManager::CreatePrefilterPipeline(data.IBL.Prefilter);

		data.Framebuffers = IBL::CreateCubemapFramebuffers(data.CubeImage, 0, data.IBLPipeline);
		data.IBL.CreateFramebuffers(data.IrradiancePipeline, data.PrefilterPipeline);

		RenderManager::Submit([texture = shared_from_this(), data = std::move(data)](const Ref<CommandBuffer>& cmd)
		{
			Ref<Image> image = data.CubeImage;

			data.IBLPipeline->SetImageSampler(data.SourceImage, Sampler::PointSampler, 0, 0);
			data.IrradiancePipeline->SetImageSampler(image, data.CubemapSampler, 0, 0);
			data.PrefilterPipeline->SetImageSampler(image, data.CubemapSampler, 0, 0);

			for (uint32_t i = 0; i < data.Framebuffers.size(); ++i)
			{
				IBL::DrawCubemapFace(cmd, data.IBLPipeline, data.Framebuffers[i], i);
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

			for (uint32_t i = 0; i < data.IBL.IrradianceFramebuffers.size(); ++i)
			{
				IBL::DrawCubemapFace(cmd, data.IrradiancePipeline, data.IBL.IrradianceFramebuffers[i], i);
			}

			for (uint32_t mip = 0; mip < data.IBL.PrefilterFramebuffers.size(); ++mip)
			{
				for (uint32_t i = 0; i < data.IBL.PrefilterFramebuffers[mip].size(); ++i)
					data.IBL.DrawPrefilterFace(cmd, data.PrefilterPipeline, mip, i, data.LayerSize);
			}

			texture->m_Image = std::move(image);
			texture->m_IrradianceImage = data.IBL.Irradiance;
			texture->m_PrefilterImage = data.IBL.Prefilter;
			texture->m_PrefilterImageSampler = data.IBL.PrefilterSampler;
			texture->m_MemoryUsage = texture->m_Image->GetMemoryUsage() + texture->m_IrradianceImage->GetMemoryUsage() + texture->m_PrefilterImage->GetMemoryUsage();
			texture->m_Loaded = true;
		});

		// Released in game builds since it's not needed anymore.
		if (Application::IsGame())
			m_Texture2D.reset();
	}
}
