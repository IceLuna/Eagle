#pragma once

#include "RendererUtils.h"

#include <array>

namespace Eagle
{
	class CommandBuffer;
	class Framebuffer;
	class PipelineGraphics;
	class Sampler;
}

namespace Eagle::IBL
{
	struct Images
	{
		Ref<Image> Irradiance;
		Ref<Image> Prefilter;
		Ref<Sampler> PrefilterSampler;
		bool bValid = false;
	};

	using Framebuffers = std::array<Ref<Framebuffer>, 6>;

	Framebuffers CreateCubemapFramebuffers(const Ref<Image>& cubemap, uint32_t mip, const Ref<PipelineGraphics>& pipeline);
	Ref<Sampler> CreateCubemapSampler(const Ref<Image>& cubemap);

	// Renders into a face of a cubemap. The vertex shader of the pipeline must be `ibl.vert`
	void DrawCubemapFace(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, const Ref<Framebuffer>& framebuffer, uint32_t face, const void* fragmentPushData = nullptr);

	// Irradiance & prefiltered reflections that are generated from a cubemap
	struct Resources
	{
		Resources() = default;
		Resources(ImageFormat format, uint32_t prefilterSize, const std::string& debugName);

		void CreateFramebuffers(const Ref<PipelineGraphics>& irradiancePipeline, const Ref<PipelineGraphics>& prefilterPipeline);

		void DrawPrefilterFace(const Ref<CommandBuffer>& cmd, const Ref<PipelineGraphics>& pipeline, uint32_t mip, uint32_t face, uint32_t cubemapSize) const;

		Ref<Image> Irradiance;
		Ref<Image> Prefilter;
		Ref<Sampler> PrefilterSampler;
		Framebuffers IrradianceFramebuffers;
		std::vector<Framebuffers> PrefilterFramebuffers; // Per mip
	};
}
