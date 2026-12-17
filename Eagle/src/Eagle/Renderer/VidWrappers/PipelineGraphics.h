#pragma once

#include "Pipeline.h"
#include "Shader.h"

namespace Eagle
{
	struct Attachment
	{
		Ref<Image> Image;

		ImageLayout InitialLayout;
		ImageLayout FinalLayout;

		ClearOperation ClearOperation = ClearOperation::DontCare;
	};

	struct ColorAttachment : Attachment
	{
		glm::vec4 ClearColor{ 0.f };
		BlendState BlendingState;
		glm::bvec4 WriteMask = glm::bvec4(true); // Which components (RGBA) are written
		bool bBlendEnabled = false;
	};

	struct DepthStencilAttachment : Attachment
	{
		float DepthBias = 0.f;
		float DepthClearValue = 0.f;
		uint32_t StencilClearValue = 0;
		CompareOperation DepthCompareOp = CompareOperation::GreaterEqual;
		bool bWriteDepth = true;
	};

	struct PipelineGraphicsState
	{
	public:
		struct VertexInputAttribute
		{
			uint32_t Location = 0;
		};

	public:
		std::vector<ColorAttachment> ColorAttachments;
		std::vector<Attachment> ResolveAttachments;
		ShaderSpecializationInfo VertexSpecializationInfo;
		ShaderSpecializationInfo FragmentSpecializationInfo;
		std::vector<VertexInputAttribute> PerInstanceAttribs; // Binding 1
		std::vector<VertexInputAttribute> SecondaryVertexAttribs; // Binding 2. Per-vertex attributes stored in a separate vertex buffer
		Ref<Shader> VertexShader = nullptr;
		Ref<Shader> FragmentShader = nullptr; // Optional
		Ref<Shader> GeometryShader = nullptr; // Optional
		DepthStencilAttachment DepthStencilAttachment;
		Topology Topology = Topology::Triangles;
		CullMode CullMode = CullMode::None;
		FrontFaceMode FrontFace = FrontFaceMode::CounterClockwise;
		glm::uvec2 Size = glm::uvec2(0, 0);
		float LineWidth = 1.0f;
		uint32_t MultiViewPasses = 2; // Used if `bEnableMultiViewRendering` is true
		uint32_t FramebufferLayers = 1; // Note: Can't be combined with multi-view rendering
		bool bEnableConservativeRasterization = false;
		bool bEnableDepthClamp = false; // The depth of fragments outside of the near & far planes is clamped to them, instead of clipping them
		bool bImagelessFramebuffer = false;
		bool bEnableMultiViewRendering = false;
		bool bEnableAlphaToCoverage = false;

		SamplesCount GetSamplesCount() const
		{
			SamplesCount samplesCount = s_InvalidSamplesCount;
			InitSamplesCount(DepthStencilAttachment.Image, samplesCount);
			for (auto& attachment : ColorAttachments)
			{
				InitSamplesCount(attachment.Image, samplesCount);
			}
			EG_CORE_ASSERT(samplesCount != s_InvalidSamplesCount);
			return samplesCount;
		}

	private:
		void InitSamplesCount(const Ref<Image>& image, SamplesCount& samplesCount) const
		{
			if (image)
			{
				if (samplesCount == s_InvalidSamplesCount)
					samplesCount = image->GetSamplesCount();
				EG_CORE_ASSERT(samplesCount == image->GetSamplesCount());
			}
		}

	private:
		static constexpr SamplesCount s_InvalidSamplesCount = static_cast<SamplesCount>(-1);
	};

	class PipelineGraphics : virtual public Pipeline
	{
	protected:
		PipelineGraphics(const PipelineGraphicsState& state) : m_State(state) {}

	public:
		virtual ~PipelineGraphics() = default;

		virtual void SetState(const PipelineGraphicsState& state) = 0;
		const PipelineGraphicsState& GetState() const { return m_State; }
		virtual void* GetRenderPassHandle() const = 0;
		virtual void* GetFramebufferHandle() const = 0;

		uint32_t GetWidth() const { return m_Width; }
		uint32_t GetHeight() const { return m_Height; }

		// Resizes framebuffer
		virtual void Resize(uint32_t width, uint32_t height) = 0;
		void Resize(glm::uvec2 size) { Resize(size.x, size.y); }

		static Ref<PipelineGraphics> Create(const PipelineGraphicsState& state, const Ref<PipelineGraphics>& parentPipeline = nullptr);

	protected:
		PipelineGraphicsState m_State;
		uint32_t m_Width = 0;
		uint32_t m_Height = 0;
	};
}
