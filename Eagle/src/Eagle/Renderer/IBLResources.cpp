#include "egpch.h"
#include "IBLResources.h"

#include "Eagle/Math/Math.h"
#include "Eagle/Renderer/VidWrappers/Framebuffer.h"
#include "Eagle/Renderer/VidWrappers/Image.h"
#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/VidWrappers/Sampler.h"
#include "Eagle/Renderer/VidWrappers/Texture.h"

#include <glm/gtx/transform.hpp>

namespace Eagle::IBL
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

	Framebuffers CreateCubemapFramebuffers(const Ref<Image>& cubemap, uint32_t mip, const Ref<PipelineGraphics>& pipeline)
	{
		const glm::uvec2 size = glm::uvec2(cubemap->GetSize()) >> mip;

		Framebuffers framebuffers;
		for (uint32_t face = 0; face < (uint32_t)framebuffers.size(); ++face)
			framebuffers[face] = Framebuffer::Create(cubemap, ImageView{ mip, 1u, face, 1u }, size, pipeline->GetRenderPassHandle());

		return framebuffers;
	}

	Ref<Sampler> CreateCubemapSampler(const Ref<Image>& cubemap)
	{
		return Sampler::Create(FilterMode::Trilinear, AddressMode::Clamp, CompareOperation::Never, 0.f, float(cubemap->GetMipsCount() - 1u));
	}

	void DrawCubemapFace(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, const Ref<Framebuffer>& framebuffer, uint32_t face, const void* fragmentPushData)
	{
		cmd->BeginGraphics(pipeline, framebuffer);
		cmd->SetGraphicsRootConstants(&g_CaptureVPs[face], fragmentPushData);
		cmd->Draw(36, 0);
		cmd->EndGraphics();
	}

	Resources::Resources(ImageFormat format, uint32_t prefilterSize, const std::string& debugName)
	{
		ImageSpecifications specs;
		specs.Size = glm::uvec3{ TextureCube::IrradianceSize, TextureCube::IrradianceSize, 1 };
		specs.Format = format;
		specs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled;
		specs.Layout = ImageLayoutType::Unknown;
		specs.bIsCube = true;
		Irradiance = Image::Create(specs, debugName + "/Irradiance");

		specs.Size = glm::uvec3{ prefilterSize, prefilterSize, 1 };
		specs.MipsCount = glm::min(CalculateMipCount(specs.Size), 6u);
		Prefilter = Image::Create(specs, debugName + "/Prefilter");
		PrefilterSampler = CreateCubemapSampler(Prefilter);
	}

	void Resources::CreateFramebuffers(const Ref<PipelineGraphics>& irradiancePipeline, const Ref<PipelineGraphics>& prefilterPipeline)
	{
		IrradianceFramebuffers = CreateCubemapFramebuffers(Irradiance, 0, irradiancePipeline);

		PrefilterFramebuffers.resize(Prefilter->GetMipsCount());
		for (uint32_t mip = 0; mip < (uint32_t)PrefilterFramebuffers.size(); ++mip)
			PrefilterFramebuffers[mip] = CreateCubemapFramebuffers(Prefilter, mip, prefilterPipeline);
	}

	void Resources::DrawPrefilterFace(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, uint32_t mip, uint32_t face, uint32_t cubemapSize) const
	{
		struct FragmentPushData
		{
			float Roughness;
			uint32_t CubemapRes;
		} fragmentPushData;
		fragmentPushData.Roughness = float(mip) / float(PrefilterFramebuffers.size() - 1);
		fragmentPushData.CubemapRes = cubemapSize;

		DrawCubemapFace(cmd, pipeline, PrefilterFramebuffers[mip][face], face, &fragmentPushData);
	}
}
