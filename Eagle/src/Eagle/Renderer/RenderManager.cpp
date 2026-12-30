#include "egpch.h"

#include "RenderManager.h"
#include "TextureSystem.h"
#include "MaterialSystem.h"

#include "VidWrappers/Buffer.h"
#include "VidWrappers/Framebuffer.h"
#include "VidWrappers/PipelineGraphics.h"
#include "VidWrappers/StagingManager.h"
#include "VidWrappers/RenderCommandManager.h"
#include "VidWrappers/Fence.h"
#include "VidWrappers/Semaphore.h"
#include "VidWrappers/Texture.h"

#include "Eagle/Utils/BlueNoise.h"
#include "Eagle/Utils/LTC.h"
#include "Eagle/Utils/Timer.h"

#include "Platform/Vulkan/VulkanSwapchain.h"

#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Classes/StaticMesh.h"
#include "Eagle/Core/ThreadPool.h"

namespace Eagle
{
	std::mutex g_TimingsMutex;
	static std::mutex s_SubmitMutex;
	static std::mutex s_SubmitFreeMutex;

	struct RendererData
	{
		ThreadPool ThreadPool{"Render Thread", 1};
		std::array<std::future<void>, RendererConfig::FramesInFlight> ThreadPoolTasks;

		Ref<DescriptorManager> DescriptorManager;
		Ref<VulkanSwapchain> Swapchain;

		Ref<Shader> IBLVertex;
		Ref<Shader> IBLFrag;
		Ref<Shader> IBLIrradiance;
		Ref<Shader> IBLPrefilter;

		Ref<PipelineGraphics> PresentPipeline;
		Ref<PipelineGraphics> BRDFLUTPipeline;
		std::vector<Ref<Framebuffer>> PresentFramebuffers;
		Ref<Image> PresentImage;

		Ref<ImGuiLayer>* ImGuiLayer = nullptr; // Pointer is used just to avoid incrementing counter

		Ref<CommandManager> GraphicsCommandManager;
		// Each frame is submitted in two parts, so that the GPU can render the scene while the render thread waits for a swapchain image:
		// 1) `CommandBuffers`: everything that doesn't touch the swapchain image. Signals `SceneFences`
		// 2) `PresentCommandBuffers`: the present pass into the swapchain image. Signals `Fences`
		std::vector<Ref<CommandBuffer>> CommandBuffers;
		std::vector<Ref<CommandBuffer>> PresentCommandBuffers;
		std::vector<Ref<Fence>> Fences;
		std::vector<Ref<Fence>> SceneFences;

		Ref<Image> DummyImage;
		Ref<Image> DummyImageCube;
		Ref<Image> DummyImageR16;
		Ref<Image> DummyImageR16Cube;
		Ref<Image> DummyImage3D;
		Ref<Image> DummyRGBA11FImage;
		Ref<Image> DummyRGBA16FImage;
		Ref<Image> DummyRGBA32FImage;
		Ref<Image> DummyDepthImage;
		Ref<Image> DummyCubeDepthImage;
		Ref<Image> DummyDepthImage16;
		Ref<Image> DummyCubeDepthImage16;
		Ref<Image> BRDFLUTImage;
		Ref<TextureCube> DummyIBL;

#ifdef EG_GPU_TIMINGS
		std::unordered_map<std::string_view, Ref<RHIGPUTiming>> RHIGPUTimings;
		std::unordered_map<std::string_view, Weak<RHIGPUTiming>> RHIGPUTimingsParentless; // Timings that do not have parents
#endif

		Ref<Texture2D> HilbertCurve;
		Ref<Texture2D> WhiteNoise;
		Ref<Texture2D> BlueNoise;
		Ref<Texture2D> LTC1;
		Ref<Texture2D> LTC2;
		glm::vec2 HaltonSequence[s_JitterSize];

		uint32_t CurrentRenderingFrameIndex = 0;
		uint32_t CurrentFrameIndex = 0;
		uint32_t CurrentReleaseFrameIndex = 0;
		uint64_t FrameNumber = 0;
		uint64_t FrameNumber_CPU = 0;

		// `SubmittedFrames` is the number of frames handed to the render thread (main thread only),
		// `AcquiredFrames` is the number of them whose swapchain image is available (incremented by the render thread)
		uint64_t SubmittedFrames = 0;
		std::atomic<uint64_t> AcquiredFrames = 0;
		std::atomic<uint64_t> LastPresentedFrameNumber = 0;

		void (*PresentFunc)(const Ref<CommandBuffer>&, const Ref<Image>&, uint32_t swapchainImageIndex) = nullptr;
	};

	struct ShaderDependencies
	{
		std::vector<Weak<Pipeline>> Pipelines;
	};

	static RendererData* s_RendererData = nullptr;
	bool RenderManager::bImmediateDeletionMode = false;

	static RenderCommandQueue s_CommandQueue[RendererConfig::FramesInFlight];
	static RenderCommandQueue s_ResourceFreeQueue[RendererConfig::ReleaseFramesInFlight];

	// Commands submitted by threads other than the main and the render threads.
	// Those threads can submit at any moment, including while the render thread is executing a frame's `s_CommandQueue`,
	// so they can't write to it. Instead, they write to `s_AsyncCommandQueues`
	static constexpr uint32_t s_AsyncCommandQueueCount = 2;
	static RenderCommandQueue s_AsyncCommandQueues[s_AsyncCommandQueueCount];
	static uint32_t s_AsyncWriteIndex = 0;
	static std::thread::id s_MainThreadID;

	static void ExecuteAsyncCommands()
	{
		uint32_t readIndex = 0;
		{
			std::scoped_lock lock(s_SubmitMutex);
			readIndex = s_AsyncWriteIndex;
			s_AsyncWriteIndex ^= 1u;
		}
		s_AsyncCommandQueues[readIndex].Execute();
	}

	// We never access `Shader` so it's fine to hold raw pointer to it
	static std::unordered_map<const Shader*, ShaderDependencies> s_ShaderDependencies;

#ifdef EG_GPU_TIMINGS
	struct {
		bool operator()(const GPUTimingData& a, const GPUTimingData& b) const
		{
			return a.Timing > b.Timing;
		}
	} s_CustomGPUTimingsLess;
#endif

	struct PresentPushData
	{
		uint32_t FlipX = 0;
		uint32_t FlipY = 0;
	};

#ifdef EG_GPU_TIMINGS
	// Timings that weren't used for this long are removed
	static constexpr std::chrono::seconds s_GPUTimingLifetime(1);

	static void UpdateGPUTimings()
	{
		std::scoped_lock lock(g_TimingsMutex);

		const auto now = std::chrono::steady_clock::now();
		for (auto& [name, timing] : s_RendererData->RHIGPUTimings)
			timing->Update(s_RendererData->CurrentRenderingFrameIndex, now);

		const auto IsOld = [now](const Ref<RHIGPUTiming>& timing) { return (now - timing->GetLastUsedTime()) > s_GPUTimingLifetime; };

		// First, we need to deinit timings before releasing the memory
		// Because they can point to each other and if one of the dies, the other might try to access it during deinitialization
		for (auto& [name, timing] : s_RendererData->RHIGPUTimings)
		{
			if (IsOld(timing))
				timing->Destroy();
		}

		std::erase_if(s_RendererData->RHIGPUTimings, [&IsOld](const auto& it) { return IsOld(it.second); });
	}

	static GPUTimingData ProcessTimingChildren(const RHIGPUTiming* timing)
	{
		GPUTimingData data;
		data.Name = timing->GetName();
		data.Timing = timing->GetTiming();

		// Intentional copy
		const auto children = timing->GetChildren();
		data.Children.reserve(children.size());
		for (const auto& child : children)
		{
			auto& childData = data.Children.emplace_back();
			childData.Name = child->GetName();
			childData.Timing = child->GetTiming();
		}

		const size_t childsCount = children.size();
		for (size_t i = 0; i < childsCount; ++i)
		{
			const auto& child = children[i];
			for (const auto& childsChild : child->GetChildren())
				data.Children[i].Children.push_back(ProcessTimingChildren(childsChild));
			std::sort(data.Children[i].Children.begin(), data.Children[i].Children.end(), s_CustomGPUTimingsLess);
		}
		std::sort(data.Children.begin(), data.Children.end(), s_CustomGPUTimingsLess);

		return data;
	}
#endif

	static GPUTimingsContainer SortGPUTimings()
	{
		GPUTimingsContainer timings;
#ifdef EG_GPU_TIMINGS
		for (auto it = s_RendererData->RHIGPUTimingsParentless.begin(); it != s_RendererData->RHIGPUTimingsParentless.end();)
		{
			if (it->second.expired())
			{
				it = s_RendererData->RHIGPUTimingsParentless.erase(it);
				continue;
			}

			Ref<RHIGPUTiming> timing = it->second.lock();
			auto& lastTiming = timings.emplace_back(ProcessTimingChildren(timing.get()));
			++it;
		}

		std::sort(timings.begin(), timings.end(), s_CustomGPUTimingsLess);
#endif

		return timings;
	}

	static void InitHaltonSequence()
	{
		constexpr float scale = 1.f;
		for (uint32_t i = 0; i < s_JitterSize; ++i)
		{
			s_RendererData->HaltonSequence[i].x = scale * CreateHaltonSequence(i + 1u, 2u);
			s_RendererData->HaltonSequence[i].y = scale * CreateHaltonSequence(i + 1u, 3u);
		}
	}

	static Ref<Image> CreateDepthImage(glm::uvec3 size, std::string_view debugName, bool bCube, bool b16Bit = false)
	{
		ImageSpecifications depthSpecs;
		depthSpecs.Format = b16Bit ? ImageFormat::D16_UNorm : Application::Get().GetRenderContext()->GetDepthFormat();
		depthSpecs.Usage = ImageUsage::DepthStencilAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;
		depthSpecs.bIsCube = bCube;
		depthSpecs.Size = size;
		return Image::Create(depthSpecs, debugName.data());
	}

	static void SetupPresentPipeline()
	{
		const auto& swapchainImages = s_RendererData->Swapchain->GetImages();
		const auto& size = swapchainImages[0]->GetSize();

		ColorAttachment colorAttachment;
		colorAttachment.Image = swapchainImages[0];
		colorAttachment.InitialLayout = ImageLayoutType::Unknown;
		colorAttachment.FinalLayout = ImageLayoutType::Present;
		colorAttachment.ClearOperation = ClearOperation::Clear;
		colorAttachment.ClearColor = glm::vec4{ 0.f, 0.f, 0.f, 1.f };

		PipelineGraphicsState state;
		state.VertexShader = Shader::Create("present.vert", ShaderType::Vertex);
		state.FragmentShader = Shader::Create("present.frag", ShaderType::Fragment);
		state.ColorAttachments.push_back(colorAttachment);
		state.CullMode = CullMode::Back;

		s_RendererData->PresentPipeline = PipelineGraphics::Create(state);
		for (const auto& image : swapchainImages)
			s_RendererData->PresentFramebuffers.push_back(Framebuffer::Create({ image }, size, s_RendererData->PresentPipeline->GetRenderPassHandle()));
	}

	static void SetupBRDFLUTPipeline()
	{
		ColorAttachment colorAttachment;
		colorAttachment.ClearOperation = ClearOperation::Clear;
		colorAttachment.InitialLayout = ImageLayoutType::Unknown;
		colorAttachment.FinalLayout = ImageReadAccess::PixelShaderRead;
		colorAttachment.Image = s_RendererData->BRDFLUTImage;

		PipelineGraphicsState brdfLutState;
		brdfLutState.VertexShader = Shader::Create("present.vert", ShaderType::Vertex);
		brdfLutState.FragmentShader = Shader::Create("brdf_lut.frag", ShaderType::Fragment);
		brdfLutState.ColorAttachments.push_back(colorAttachment);
		brdfLutState.Size = { RendererConfig::BRDFLUTSize, RendererConfig::BRDFLUTSize };

		s_RendererData->BRDFLUTPipeline = PipelineGraphics::Create(brdfLutState);
	}

	static uint32_t HilbertIndex(uint32_t posX, uint32_t posY)
	{
		// From https://www.shadertoy.com/view/3tB3z3 - except we're using R2 here
		const uint32_t hilbertLevel = 6u;
		const uint32_t hilbertWidth = 1u << hilbertLevel;

		uint32_t index = 0u;
		for (uint32_t curLevel = hilbertWidth / 2u; curLevel > 0u; curLevel /= 2u)
		{
			uint32_t regionX = (posX & curLevel) > 0u;
			uint32_t regionY = (posY & curLevel) > 0u;
			index += curLevel * curLevel * ((3U * regionX) ^ regionY);
			if (regionY == 0u)
			{
				if (regionX == 1u)
				{
					posX = uint32_t((hilbertWidth - 1u)) - posX;
					posY = uint32_t((hilbertWidth - 1u)) - posY;
				}

				uint32_t temp = posX;
				posX = posY;
				posY = temp;
			}
		}
		return index;
	}

	// Hilbert look-up texture
	static void InitHilbertCurve()
	{
		constexpr uint32_t size = 64u;
		ScopedDataBuffer dataBuffer(size * size * sizeof(uint16_t));
		uint16_t* data = (uint16_t*)dataBuffer.Data();

		for (int y = 0; y < size; ++y)
		{
			for (int x = 0; x < size; ++x)
			{
				uint32_t r2index = HilbertIndex(x, y);
				EG_CORE_ASSERT(r2index < 65536);
				data[x + y * size] = uint16_t(r2index);
			}
		}

		Texture2DSpecifications specs{};
		specs.FilterMode = FilterMode::Point;
		s_RendererData->HilbertCurve = Texture2D::Create("Engine/Noise/Hilbert Curve", ImageFormat::R16_UInt, glm::uvec2(size), data, specs);
	}

	static void InitWhiteNoise()
	{
		constexpr uint32_t size = 32u;
		ScopedDataBuffer whiteNoiseBuffer(size * size * sizeof(uint32_t)); // rgba8
		uint32_t* whitenoise = (uint32_t*)whiteNoiseBuffer.Data();

		for (int y = 0; y < size; ++y)
		{
			for (int x = 0; x < size; ++x)
			{
				glm::uvec4 noise;
				for (int i = 0; i < 4; ++i)
					noise[i] = Random::UInt(0, 256);

				uint32_t packed = noise.x | (noise.y << 8) | (noise.z << 16) | (noise.w << 24);
				whitenoise[x + y * size] = packed;
			}
		}

		Texture2DSpecifications specs{};
		specs.FilterMode = FilterMode::Point;
		s_RendererData->WhiteNoise = Texture2D::Create("Engine/Noise/White Noise", ImageFormat::R8G8B8A8_UNorm, glm::uvec2(size), whitenoise, specs);
	}

	static void InitBlueNoise()
	{
		constexpr uint32_t size = 128u;
		ScopedDataBuffer dataBuffer(size * size * sizeof(uint32_t));
		uint32_t* bluenoise = (uint32_t*)dataBuffer.Data();

		for (int y = 0; y < size; ++y)
		{
			for (int x = 0; x < size; ++x)
			{
				glm::vec4 noise;
				noise[0] = Utils::BlueNoise(x, y, 0, 0);
				noise[1] = Utils::BlueNoise(x, y, 0, 1);
				noise[2] = Utils::BlueNoise(x, y, 0, 2);
				noise[3] = Utils::BlueNoise(x, y, 0, 3);
				
				glm::uvec4 uNoise = glm::uvec4(noise * 255.f);
				uint32_t packed = uint32_t(uNoise.x) | (uint32_t(uNoise.y) << 8) | (uint32_t(uNoise.z) << 16) | (uint32_t(uNoise.w) << 24);
				bluenoise[x + y * size] = packed;
			}
		}

		Texture2DSpecifications specs{};
		specs.FilterMode = FilterMode::Point;
		s_RendererData->BlueNoise = Texture2D::Create("Engine/Noise/Blue Noise", ImageFormat::R8G8B8A8_UNorm, glm::uvec2(size), bluenoise, specs);
	}

	static void InitLTC()
	{
		Texture2DSpecifications specs{};
		specs.FilterMode = FilterMode::Bilinear;
		specs.AddressMode = AddressMode::Clamp;
		s_RendererData->LTC1 = Texture2D::Create("Engine/LTC/LTC1", ImageFormat::R16G16B16A16_Float, glm::uvec2(Utils::LTCSize), Utils::LTC1, specs);
		s_RendererData->LTC2 = Texture2D::Create("Engine/LTC/LTC2", ImageFormat::R16G16B16A16_Float, glm::uvec2(Utils::LTCSize), Utils::LTC2, specs);
	}

	void RenderManager::Init()
	{
		bImmediateDeletionMode = false;
		s_MainThreadID = std::this_thread::get_id();

		Application& app = Application::Get();
		const bool bGame = Application::IsGame();
		s_RendererData = new RendererData();
		s_RendererData->Swapchain = app.GetWindow().GetSwapchain();
		s_RendererData->PresentFunc = bGame ? &RenderManager::PresentGame : &RenderManager::PresentEditor;

		InitHaltonSequence();

		s_RendererData->Swapchain->SetOnSwapchainRecreatedCallback([data = s_RendererData]()
		{
			data->PresentFramebuffers.clear();
			const auto& swapchainImages = data->Swapchain->GetImages();
			glm::uvec2 size = s_RendererData->Swapchain->GetSize();
			const void* renderPassHandle = data->PresentPipeline->GetRenderPassHandle();

			for (const auto& image : swapchainImages)
				data->PresentFramebuffers.push_back(Framebuffer::Create({ image }, size, data->PresentPipeline->GetRenderPassHandle()));
		});

		s_RendererData->GraphicsCommandManager = CommandManager::Create(CommandQueueFamily::Graphics, true);
		s_RendererData->CommandBuffers.reserve(RendererConfig::FramesInFlight);
		s_RendererData->PresentCommandBuffers.reserve(RendererConfig::FramesInFlight);
		s_RendererData->Fences.reserve(RendererConfig::FramesInFlight);
		s_RendererData->SceneFences.reserve(RendererConfig::FramesInFlight);
		for (uint32_t i = 0; i < RendererConfig::FramesInFlight; ++i)
		{
			s_RendererData->CommandBuffers.push_back(s_RendererData->GraphicsCommandManager->AllocateCommandBuffer(false));
			s_RendererData->PresentCommandBuffers.push_back(s_RendererData->GraphicsCommandManager->AllocateCommandBuffer(false));
			s_RendererData->Fences.push_back(Fence::Create(true));
			s_RendererData->SceneFences.push_back(Fence::Create(true));
		}
		s_RendererData->DescriptorManager = DescriptorManager::Create(DescriptorManager::MaxNumDescriptors, DescriptorManager::MaxSets);

		const uint32_t whitePixel = 0xffffffff;
		const uint32_t blackPixel = 0xff000000;
		const uint32_t half = 0xff7f7f7f;
		const uint32_t red = 0xff0000ff;
		const uint32_t green = 0xff00ff00;
		const uint32_t blue = 0xffff0000;
		Texture2D::WhiteTexture = Texture2D::Create("Engine/Default Textures/White", ImageFormat::R8G8B8A8_UNorm, {1, 1}, &whitePixel);
		Texture2D::BlackTexture = Texture2D::Create("Engine/Default Textures/Black", ImageFormat::R8G8B8A8_UNorm, {1, 1}, &blackPixel);
		Texture2D::GrayTexture = Texture2D::Create("Engine/Default Textures/Gray", ImageFormat::R8G8B8A8_UNorm, {1, 1}, &half);
		Texture2D::RedTexture = Texture2D::Create("Engine/Default Textures/Red", ImageFormat::R8G8B8A8_UNorm, {1, 1}, &red);
		Texture2D::GreenTexture = Texture2D::Create("Engine/Default Textures/Green", ImageFormat::R8G8B8A8_UNorm, {1, 1}, &green);
		Texture2D::BlueTexture = Texture2D::Create("Engine/Default Textures/Blue", ImageFormat::R8G8B8A8_UNorm, {1, 1}, &blue);
		Texture2D::DummyTexture = Texture2D::Create("Engine/Default Textures/None", ImageFormat::R8G8B8A8_UNorm, {1, 1}, &blackPixel);

		if (!bGame)
		{
			Texture2D::NoneIconTexture = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/none.png");
			Texture2D::PointLightIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/pointlight.png");
			Texture2D::DirectionalLightIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/directionallight.png");
			Texture2D::SpotLightIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/spotlight.png");
			Texture2D::RectLightIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/rectlight.png");
		}

		BufferSpecifications dummyBufferSpecs;
		dummyBufferSpecs.Size = 4;
		dummyBufferSpecs.Usage = BufferUsage::StorageBuffer;
		dummyBufferSpecs.Layout = BufferLayoutType::StorageBuffer;
		Buffer::Dummy = Buffer::Create(dummyBufferSpecs, "Engine/Dummy Buffer");

		Sampler::PointSampler = Sampler::Create(FilterMode::Point, AddressMode::Wrap, CompareOperation::Never, 0.f, 0.f, 1.f);
		Sampler::PointSamplerClamp = Sampler::Create(FilterMode::Point, AddressMode::Clamp, CompareOperation::Never, 0.f, 0.f, 1.f);
		Sampler::BilinearSampler = Sampler::Create(FilterMode::Bilinear, AddressMode::Wrap, CompareOperation::Never, 0.f, 0.f, 1.f);
		Sampler::BilinearSamplerClamp = Sampler::Create(FilterMode::Bilinear, AddressMode::Clamp, CompareOperation::Never, 0.f, 0.f, 1.f);
		Sampler::TrilinearSampler = Sampler::Create(FilterMode::Trilinear, AddressMode::Wrap, CompareOperation::Never, 0.f, 16.f, 1.f);
		Sampler::TrilinearSamplerClamp = Sampler::Create(FilterMode::Trilinear, AddressMode::Clamp, CompareOperation::Never, 0.f, 16.f, 1.f);

		ImageSpecifications colorSpecs;
		colorSpecs.Layout = ImageLayoutType::Unknown;
		colorSpecs.Size = { 1, 1, 1 };
		colorSpecs.Usage = ImageUsage::ColorAttachment | ImageUsage::Sampled | ImageUsage::TransferDst;

		colorSpecs.Format = ImageFormat::R11G11B10_Float;
		s_RendererData->DummyRGBA11FImage = Image::Create(colorSpecs, "Engine/Dummy Images/RGBA11F");
		colorSpecs.Format = ImageFormat::R16G16B16A16_Float;
		s_RendererData->DummyRGBA16FImage = Image::Create(colorSpecs, "Engine/Dummy Images/RGBA16F");
		colorSpecs.Format = ImageFormat::R32G32B32A32_Float;
		s_RendererData->DummyRGBA32FImage = Image::Create(colorSpecs, "Engine/Dummy Images/RGBA32F");

		colorSpecs.Format = ImageFormat::R8G8B8A8_UNorm;
		s_RendererData->DummyImage = Image::Create(colorSpecs, "Engine/Dummy Images/2D");

		colorSpecs.Format = ImageFormat::R16_Float;
		s_RendererData->DummyImageR16 = Image::Create(colorSpecs, "Engine/Dummy Images/2D R16");
		
		colorSpecs.bIsCube = true;
		s_RendererData->DummyImageR16Cube = Image::Create(colorSpecs, "Engine/Dummy Images/Cube R16");

		colorSpecs.Format = ImageFormat::R8G8B8A8_UNorm;
		s_RendererData->DummyImageCube = Image::Create(colorSpecs, "Engine/Dummy Images/Cube");
		colorSpecs.bIsCube = false;

		colorSpecs.Type = ImageType::Type3D;
		s_RendererData->DummyImage3D = Image::Create(colorSpecs, "Engine/Dummy Images/3D");
		colorSpecs.Type = ImageType::Type2D;

		{
			colorSpecs.Size = { RendererConfig::BRDFLUTSize, RendererConfig::BRDFLUTSize, 1 };
			colorSpecs.Format = ImageFormat::R16G16_Float;
			s_RendererData->BRDFLUTImage = Image::Create(colorSpecs, "Engine/BRDF LUT");
		}

		s_RendererData->DummyCubeDepthImage = CreateDepthImage(glm::uvec3{ 1, 1, 1 }, "Engine/Dummy Images/Depth Cube", true);
		s_RendererData->DummyDepthImage = CreateDepthImage(glm::uvec3{ 1, 1, 1 }, "Engine/Dummy Images/Depth", false);
		s_RendererData->DummyCubeDepthImage16 = CreateDepthImage(glm::uvec3{ 1, 1, 1 }, "Engine/Dummy Images/Depth Cube 16-bit", true, true);
		s_RendererData->DummyDepthImage16 = CreateDepthImage(glm::uvec3{ 1, 1, 1 }, "Engine/Dummy Images/Depth 16-bit", false, true);

		s_RendererData->IBLVertex     = Shader::Create("ibl.vert", ShaderType::Vertex);
		s_RendererData->IBLFrag       = Shader::Create("ibl.frag", ShaderType::Fragment);
		s_RendererData->IBLIrradiance = Shader::Create("generate_irradiance.frag", ShaderType::Fragment);
		s_RendererData->IBLPrefilter  = Shader::Create("prefilter_ibl.frag", ShaderType::Fragment);

		MaterialSystem::Init();
		TextureSystem::Init();
		// Init renderer pipelines
		SetupPresentPipeline();
		SetupBRDFLUTPipeline();
		InitHilbertCurve();
		InitBlueNoise();
		InitWhiteNoise();
		InitLTC();

		s_RendererData->DummyIBL = TextureCube::Create(Texture2D::BlackTexture, 1, 1, false, "Engine/Dummy IBL");

		RenderManager::Submit([](const Ref<CommandBuffer>& cmd)
		{
			cmd->ClearDepthStencilImage(s_RendererData->DummyDepthImage, 0, 0, ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
			cmd->ClearDepthStencilImage(s_RendererData->DummyCubeDepthImage, 0, 0, ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
			cmd->ClearDepthStencilImage(s_RendererData->DummyDepthImage16, 0, 0, ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
			cmd->ClearDepthStencilImage(s_RendererData->DummyCubeDepthImage16, 0, 0, ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
			cmd->ClearColorImage(s_RendererData->DummyImage, glm::vec4(0), ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
			cmd->ClearColorImage(s_RendererData->DummyImageCube, glm::vec4(0), ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
			cmd->ClearColorImage(s_RendererData->DummyImageR16, glm::vec4(0), ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
			cmd->ClearColorImage(s_RendererData->DummyImageR16Cube, glm::vec4(0), ImageLayoutType::Unknown, ImageReadAccess::PixelShaderRead);
		});

		// Render BRDF LUT
		{
			RenderManager::Submit([](const Ref<CommandBuffer>& cmd)
			{
				struct PushData
				{
					uint32_t FlipX = 0;
					uint32_t FlipY = 1;
				} pushData;
				cmd->BeginGraphics(s_RendererData->BRDFLUTPipeline);
				cmd->SetGraphicsRootConstants(&pushData, nullptr);
				cmd->Draw(6, 0);
				cmd->EndGraphics();
			});
		}

		auto& cmd = s_RendererData->CommandBuffers[0];
		cmd->Begin();
		s_CommandQueue[0].Execute();
		cmd->End();
		RenderManager::SubmitCommandBuffer(cmd, true);
		s_RendererData->CommandBuffers[0] = s_RendererData->GraphicsCommandManager->AllocateCommandBuffer(false);
	}

	void RenderManager::Finish()
	{
		EG_CORE_ASSERT(!IsRenderThread(), "Must be the main thread");

		Wait();

		s_RendererData->ThreadPool->wait();
		s_RendererData->ThreadPool->submit_task([]()
		{
			auto& fence = s_RendererData->Fences[s_RendererData->CurrentFrameIndex];
			fence->Reset();
			auto& cmd = GetCurrentFrameCommandBuffer();
			cmd->Begin();
			for (uint32_t i = 0; i < s_AsyncCommandQueueCount; ++i)
				ExecuteAsyncCommands();
			for (uint32_t i = 0; i < RendererConfig::FramesInFlight; ++i)
				s_CommandQueue[i].Execute();
			cmd->End();
			s_RendererData->GraphicsCommandManager->Submit(cmd, fence);
			fence->Wait();
		}).wait();

		Wait();
	}

	const Ref<Image>& RenderManager::GetDummyDepthCubeImage()
	{
		return s_RendererData->DummyCubeDepthImage;
	}

	const Ref<Image>& RenderManager::GetDummyDepthImage()
	{
		return s_RendererData->DummyDepthImage;
	}

	const Ref<Image>& RenderManager::GetDummyDepthCubeImage16()
	{
		return s_RendererData->DummyCubeDepthImage16;
	}

	const Ref<Image>& RenderManager::GetDummyDepthImage16()
	{
		return s_RendererData->DummyDepthImage16;
	}

	const Ref<TextureCube>& RenderManager::GetDummyIBL()
	{
		return s_RendererData->DummyIBL;
	}

	const Ref<Image>& RenderManager::GetBRDFLUTImage()
	{
		return s_RendererData->BRDFLUTImage;
	}

	const Ref<Image>& RenderManager::GetDummyImage()
	{
		return s_RendererData->DummyImage;
	}

	const Ref<Image>& RenderManager::GetDummyImageCube()
	{
		return s_RendererData->DummyImageCube;
	}

	const Ref<Image>& RenderManager::GetDummyImageR16()
	{
		return s_RendererData->DummyImageR16;
	}

	const Ref<Image>& RenderManager::GetDummyImageR16Cube()
	{
		return s_RendererData->DummyImageR16Cube;
	}

	const Ref<Image>& RenderManager::GetDummyImage3D()
	{
		return s_RendererData->DummyImage3D;
	}

	const glm::vec2 RenderManager::GetHalton(uint32_t index)
	{
		EG_ASSERT(index < s_JitterSize);
		return s_RendererData->HaltonSequence[index];
	}

	const Ref<Texture2D>& RenderManager::GetBlueNoise()
	{
		return s_RendererData->BlueNoise;
	}

	const Ref<Texture2D>& RenderManager::GetHilbertCurve()
	{
		return s_RendererData->HilbertCurve;
	}

	const Ref<Texture2D>& RenderManager::GetWhiteNoise()
	{
		return s_RendererData->WhiteNoise;
	}

	const Ref<Texture2D>& RenderManager::GetLTC1()
	{
		return s_RendererData->LTC1;
	}

	const Ref<Texture2D>& RenderManager::GetLTC2()
	{
		return s_RendererData->LTC2;
	}

	float RenderManager::GetBlueNoisePhase()
	{
		return (s_RendererData->FrameNumber & 0xFF) * 1.6180339887f;
	}

	void RenderManager::Shutdown()
	{
#ifdef EG_GPU_TIMINGS
		for (auto& [unused, timing] : s_RendererData->RHIGPUTimings)
			timing->SetParent(nullptr);
		s_RendererData->RHIGPUTimings.clear();
#endif
		s_ShaderDependencies.clear();

		StagingManager::ReleaseBuffers();
		ShaderManager::Reset();

		Texture2D::DummyTexture.reset();
		Texture2D::WhiteTexture.reset();
		Texture2D::BlackTexture.reset();
		Texture2D::GrayTexture.reset();
		Texture2D::RedTexture.reset();
		Texture2D::GreenTexture.reset();
		Texture2D::BlueTexture.reset();
		Texture2D::NoneIconTexture.reset();
		Texture2D::PointLightIcon.reset();
		Texture2D::DirectionalLightIcon.reset();
		Texture2D::SpotLightIcon.reset();
		Texture2D::RectLightIcon.reset();
		Buffer::Dummy.reset();

		Sampler::PointSampler.reset();
		Sampler::PointSamplerClamp.reset();
		Sampler::BilinearSampler.reset();
		Sampler::BilinearSamplerClamp.reset();
		Sampler::TrilinearSampler.reset();
		Sampler::TrilinearSamplerClamp.reset();
		TextureSystem::Reset();
		MaterialSystem::Shutdown();

		Finish();

		ReleasePendingResources();

		bImmediateDeletionMode = true; // Required to immediately release data during `delete s_RendererData`
		delete s_RendererData;
		s_RendererData = nullptr;
	}

	void RenderManager::Reset()
	{
		Wait();

		TextureSystem::Reset();
		MaterialSystem::Reset();
		StagingManager::ReleaseBuffers();

		Finish();
		ReleasePendingResources();
	}

	void RenderManager::Wait()
	{
		for (auto& task : s_RendererData->ThreadPoolTasks)
		{
			if (task.valid())
			{
				task.wait();
				task = {};
			}
		}
		Application::Get().GetRenderContext()->WaitIdle();
	}

	void RenderManager::WaitForFramesPresented()
	{
		// The future is kept for `BeginFrame()` to process it
		const uint32_t lastFrameIndex = (s_RendererData->CurrentFrameIndex + RendererConfig::FramesInFlight - 1) % RendererConfig::FramesInFlight;
		auto& task = s_RendererData->ThreadPoolTasks[lastFrameIndex];
		if (task.valid())
		{
			EG_CPU_TIMING_SCOPED("Waiting for the frame to be presented");
			task.wait();
		}
	}

	void RenderManager::ReleasePendingResources()
	{
		for (uint32_t i = 0; i < RendererConfig::ReleaseFramesInFlight; ++i)
			RenderManager::GetResourceReleaseQueue(i).Execute();
	}

	void RenderManager::OnVSyncEnabled(bool bEnabled)
	{
		Wait();
		ReleasePendingResources();
	}

	void RenderManager::SetPresentImage(const Ref<Image>& image)
	{
		EG_CORE_ASSERT(IsRenderThread());
		s_RendererData->PresentImage = image;
	}

	void RenderManager::BeginFrame()
	{
		// With VSync, the render thread is paced by the display. It waits for a swapchain image before presenting each frame.
		// Without this wait, the main thread would run up to `FramesInFlight` frames ahead of it, so every frame would be shown several vsyncs
		// after its input was read, which means a noticable input lag/latency. So, the main thread doesn't start a frame until the previous one
		// got its swapchain image. A frame is then shown ~2 vsyncs after its input is read (the swapchain itself still queues a frame).
		if (s_RendererData->Swapchain->IsVSyncEnabled())
		{
			EG_CPU_TIMING_SCOPED("Waiting for the previous frame's swapchain image");
			const uint64_t submittedFrames = s_RendererData->SubmittedFrames;
			uint64_t acquiredFrames = s_RendererData->AcquiredFrames.load();
			while (acquiredFrames < submittedFrames)
			{
				s_RendererData->AcquiredFrames.wait(acquiredFrames);
				acquiredFrames = s_RendererData->AcquiredFrames.load();
			}
		}

		// Waiting for the previous execution to finish
		auto& fence = s_RendererData->Fences[s_RendererData->CurrentFrameIndex];
		auto& task = s_RendererData->ThreadPoolTasks[s_RendererData->CurrentFrameIndex];
		{
			EG_CPU_TIMING_SCOPED("Waiting for GPU");
			if (task.valid())
			{
				task.wait();
				task = {};
			}
			fence->Wait();
		}

		s_RendererData->ImGuiLayer = &Application::Get().GetImGuiLayer();
	}

	void RenderManager::EndFrame()
	{
		auto& pool = s_RendererData->ThreadPool;
		auto& tasks = s_RendererData->ThreadPoolTasks;
		const glm::uvec2 windowSize = s_RendererData->Swapchain->GetWindowFramebufferSize(); // The size the swapchain should have for this frame

		tasks[s_RendererData->CurrentFrameIndex] = 
			pool->submit_task([frameIndex = s_RendererData->CurrentFrameIndex, windowSize]()
		{
			EG_CPU_TIMING_SCOPED("Preparing a frame");

			StagingManager::NextFrame();

			auto& fence = s_RendererData->Fences[frameIndex];
			auto& sceneFence = s_RendererData->SceneFences[frameIndex];
			fence->Reset();

			// `BeginFrame` already waited on `fence`, which was submitted after this one, so this wait should return immediately.
			// But it's here just to be safe. Also, resetting a fence while its signal is still pending is invalid, so `Wait` needs to be called
			sceneFence->Wait();
			sceneFence->Reset();

			// Done before the swapchain is recreated below, since that releases the resources of the previous one.
			// Otherwise, they'd be freed right away, by this, while the previous frames might still use them
			{
				EG_CPU_TIMING_SCOPED("Freeing resources");
				s_ResourceFreeQueue[s_RendererData->CurrentReleaseFrameIndex].Execute();
			}

			uint32_t swapchainImageIndex = 0;
			s_RendererData->Swapchain->ResizeIfNeeded(windowSize);
			Ref<Semaphore> imageAcquireSemaphore = s_RendererData->Swapchain->AcquireImage(frameIndex, &swapchainImageIndex);
			const bool bSwapchainValid = s_RendererData->Swapchain->IsValid() && imageAcquireSemaphore;

#ifdef EG_GPU_TIMINGS
			UpdateGPUTimings();
#endif

			// Part 1: everything that doesn't touch the swapchain image.
			// It doesn't wait on the acquire semaphore, so the GPU starts on it right away, while we wait for the swapchain image below
			auto& cmd = GetCurrentFrameCommandBuffer();
			cmd->Begin();
			{
				EG_CPU_TIMING_SCOPED("Building Command buffer");
				EG_GPU_TIMING_SCOPED(cmd, "Whole frame");
				ExecuteAsyncCommands(); // Before anything else, so that the resources created by other threads are ready to be used by this frame
				MaterialSystem::Update(cmd);
				s_CommandQueue[frameIndex].Execute();
			}
			cmd->End();
			{
				EG_CPU_TIMING_SCOPED("Submit scene");
				s_RendererData->GraphicsCommandManager->Submit(cmd, sceneFence);
			}

			// Frame pacing
			{
				// The render thread waits on this before submitting a frame, so it blocks until the swapchain image is actually free.
				// Without it, `vkAcquireNextImageKHR` returns immediately and only the GPU waits (on the acquire semaphore). Then the only throttle is
				// `RenderManager::BeginFrame` waiting on frame N-FramesInFlight's fence. With VSync, once the swapchain queue is full, each fence signals
				// a fixed number of vsyncs after its submit, so every frame-in-flight slot keeps its own vsync phase forever and nothing pushes the slots apart.
				// After a burst (for example, `RenderManager::Wait()` on resize, then several frames issued back-to-back), two slots can end up sharing a vsync,
				// and they stay that way: BeginFrame waits go 0ms / 17ms / 33ms on a 60Hz display, and frames are timed unevenly.
				// Waiting here moves the throttle to the render thread, so frames come out evenly spaced.
				// It also means the GPU never idles on the acquire semaphore, since the image is free by the time we submit.

				EG_CPU_TIMING_SCOPED("Waiting for swapchain image");
				s_RendererData->Swapchain->WaitForAcquireFence();

				// Let the main thread start the next frame
				s_RendererData->AcquiredFrames.fetch_add(1);
				s_RendererData->AcquiredFrames.notify_all();
			}

			// Part 2: the present pass into the swapchain image (which is free by now).
			// It's submitted even if the swapchain is invalid as an empty command buffer, so that `fence` still gets signaled
			auto& presentCmd = s_RendererData->PresentCommandBuffers[frameIndex];
			presentCmd->Begin();
			if (bSwapchainValid)
			{
				EG_CPU_TIMING_SCOPED("Building Present Command buffer");
				s_RendererData->PresentFunc(presentCmd, s_RendererData->PresentImage, swapchainImageIndex);
			}
			presentCmd->End();

			{
				EG_CPU_TIMING_SCOPED("Submit & Present");
				// No fence here. `fence` is signaled below after the platform windows
				// Otherwise, some resources could be freed while they're still in use by ImGui layer.
				// So, we first submit all CMDs, and then signal the fence separately
				EG_CORE_ASSERT(!imageAcquireSemaphore || bSwapchainValid); // An image is only acquired from a valid swapchain
				if (bSwapchainValid)
				{
					const Ref<Semaphore>& renderCompleteSemaphore = s_RendererData->Swapchain->GetRenderCompleteSemaphore(swapchainImageIndex);
					s_RendererData->GraphicsCommandManager->Submit(presentCmd, Ref<Fence>{}, imageAcquireSemaphore, renderCompleteSemaphore);
					s_RendererData->Swapchain->Present(renderCompleteSemaphore, swapchainImageIndex);
					s_RendererData->LastPresentedFrameNumber.store(s_RendererData->FrameNumber + 1);
				}
				else
				{
					s_RendererData->GraphicsCommandManager->Submit(presentCmd, Ref<Fence>{});
				}
			}

			// ImGui windows, that were dragged outside of the main window, are rendered here after this frame's work and on the same queue.
			// So the images they display (for example, the scene viewport) are synchronized by the same barriers as the main window's ImGui pass
			{
				EG_CPU_TIMING_SCOPED("ImGui platform windows");
				(*s_RendererData->ImGuiLayer)->RenderPlatformWindows();
			}

			// `fence` is signaled after all previously submitted work on this queue has completed
			s_RendererData->GraphicsCommandManager->Submit(std::span<CommandBuffer*>{}, fence);

			s_RendererData->Swapchain->ReleaseRetiredSwapchains();

			s_RendererData->CurrentRenderingFrameIndex = (s_RendererData->CurrentRenderingFrameIndex + 1) % RendererConfig::FramesInFlight;
			s_RendererData->CurrentReleaseFrameIndex = (s_RendererData->CurrentReleaseFrameIndex + 1) % RendererConfig::FramesInFlight;
			s_RendererData->FrameNumber++;
		});

		s_RendererData->FrameNumber_CPU++;
		s_RendererData->SubmittedFrames++;
		s_RendererData->CurrentFrameIndex = (s_RendererData->CurrentFrameIndex + 1) % RendererConfig::FramesInFlight;
	}

	void RenderManager::PresentEditor(const Ref<CommandBuffer>& cmd, const Ref<Image>& presentImage, uint32_t swapchainImageIndex)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Present+ImGui");

		PresentPushData pushData{0, 0};

		const auto& data = s_RendererData;
		cmd->BeginGraphics(data->PresentPipeline, data->PresentFramebuffers[swapchainImageIndex]);
		cmd->SetGraphicsRootConstants(&pushData, nullptr);
		(*data->ImGuiLayer)->Render(cmd);
		cmd->EndGraphics();
	}

	void RenderManager::PresentGame(const Ref<CommandBuffer>& cmd, const Ref<Image>& presentImage, uint32_t swapchainImageIndex)
	{
		EG_GPU_TIMING_SCOPED(cmd, "Present");
		const auto& data = s_RendererData;

		const ImageLayout layout = presentImage ? presentImage->GetLayout() : ImageLayoutType::Unknown;

		if (presentImage)
		{
			cmd->TransitionLayout(presentImage, layout, ImageReadAccess::PixelShaderRead);
			data->PresentPipeline->SetImageSampler(presentImage, Sampler::PointSampler, 0, 0);
		}
		
		cmd->BeginGraphics(data->PresentPipeline, data->PresentFramebuffers[swapchainImageIndex]);

		if (presentImage)
		{
			PresentPushData pushData{ 0, 0 };
			cmd->SetGraphicsRootConstants(&pushData, nullptr);
			cmd->Draw(6, 0);
		}

		(*data->ImGuiLayer)->Render(cmd);
		cmd->EndGraphics();

		if (presentImage)
		{
			cmd->TransitionLayout(presentImage, ImageReadAccess::PixelShaderRead, layout);
		}
	}

	std::mutex& RenderManager::GetSubmitMutex()
	{
		return s_SubmitMutex;
	}

	std::mutex& RenderManager::GetSubmitFreeMutex()
	{
		return s_SubmitFreeMutex;
	}

	RenderCommandQueue& RenderManager::GetRenderCommandQueue()
	{
		if (std::this_thread::get_id() == s_MainThreadID)
			return s_CommandQueue[s_RendererData->CurrentFrameIndex];

		return s_AsyncCommandQueues[s_AsyncWriteIndex];
	}

	bool RenderManager::IsRenderThread()
	{
		return std::this_thread::get_id() == s_RendererData->ThreadPool->get_thread_ids()[0];
	}

	void RenderManager::ExecuteOnRenderThread(const std::function<void()>& func)
	{
		if (s_RendererData == nullptr || IsRenderThread())
		{
			func();
			return;
		}

		s_RendererData->ThreadPool->submit_task([&func]() { func(); }).wait();
	}

	void RenderManager::RegisterShaderDependency(const Shader* shader, const Ref<Pipeline>& pipeline)
	{
		s_ShaderDependencies[shader].Pipelines.push_back(pipeline);
	}

	void RenderManager::RemoveShaderDependency(const Shader* shader, const Ref<Pipeline>& pipeline)
	{
		auto it = s_ShaderDependencies.find(shader);
		if (it != s_ShaderDependencies.end())
		{
			auto& pipelines = (*it).second.Pipelines;
			for (auto it = pipelines.begin(); it != pipelines.end(); ++it)
			{
				const Weak<Pipeline>& weakPipeline = *it;
				if (auto sharedPipeline = weakPipeline.lock())
				{
					if (pipeline == sharedPipeline)
					{
						pipelines.erase(it);
						break;
					}
				}
			}
		}
	}

	void RenderManager::OnShaderReloaded(const Shader* shader)
	{
		auto it = s_ShaderDependencies.find(shader);
		if (it != s_ShaderDependencies.end())
		{
			auto& pipelines = it->second.Pipelines;
			for (auto it = pipelines.begin(); it != pipelines.end(); )
			{
				if (auto pipeline = (*it).lock())
				{
					pipeline->Recreate();
					++it;
				}
				else
				{
					it = pipelines.erase(it);
				}
			}
		}
	}

	Ref<CommandBuffer> RenderManager::AllocateCommandBuffer(bool bBegin)
	{
		return s_RendererData->GraphicsCommandManager->AllocateCommandBuffer(bBegin);
	}

	Ref<CommandBuffer> RenderManager::AllocateSecondaryCommandBuffer(bool bBegin)
	{
		return s_RendererData->GraphicsCommandManager->AllocateSecondaryCommandbuffer(bBegin);
	}

	void RenderManager::SubmitCommandBuffer(const Ref<CommandBuffer>& cmd, bool bBlock)
	{
		auto doSubmit = [&cmd, &bBlock]()
		{
			if (bBlock)
			{
				Ref<Fence> waitFence = Fence::Create();
				s_RendererData->GraphicsCommandManager->Submit(cmd, waitFence);
				waitFence->Wait();
			}
			else
			{
				s_RendererData->GraphicsCommandManager->Submit(cmd);
			}
		};

		if (IsRenderThread())
		{
			doSubmit();
		}
		else
		{
			auto& pool = s_RendererData->ThreadPool;
			pool->submit_task(doSubmit).wait();
		}
	}

	RenderCommandQueue& RenderManager::GetResourceReleaseQueue(uint32_t index)
	{
		return s_ResourceFreeQueue[index];
	}

	const Ref<CommandBuffer>& RenderManager::GetCurrentFrameCommandBuffer()
	{
		return s_RendererData->CommandBuffers[s_RendererData->CurrentRenderingFrameIndex];
	}

	const RendererCapabilities& RenderManager::GetCapabilities()
	{
		return Application::Get().GetRenderContext()->GetCapabilities();
	}

	uint32_t RenderManager::GetCurrentFrameIndex()
	{
		return s_RendererData->CurrentRenderingFrameIndex;
	}

	uint32_t RenderManager::GetCurrentFrameIndex_CPU()
	{
		return s_RendererData->CurrentFrameIndex;
	}

	uint32_t RenderManager::GetCurrentReleaseFrameIndex()
	{
		return s_RendererData->CurrentReleaseFrameIndex;
	}

	const Ref<DescriptorManager>& RenderManager::GetDescriptorSetManager()
	{
		return s_RendererData->DescriptorManager;
	}

	Ref<PipelineGraphics> RenderManager::CreateIBLPipeline(const Ref<Image>& attachment, const Ref<Shader>& fragmentShader, const ShaderSpecializationInfo& fragmentConstants)
	{
		ColorAttachment colorAttachment;
		colorAttachment.ClearOperation = ClearOperation::Clear;
		colorAttachment.InitialLayout = ImageLayoutType::Unknown;
		colorAttachment.FinalLayout = ImageReadAccess::PixelShaderRead;
		colorAttachment.Image = attachment;

		PipelineGraphicsState state;
		state.VertexShader = s_RendererData->IBLVertex;
		state.FragmentShader = fragmentShader;
		state.FragmentSpecializationInfo = fragmentConstants;
		state.ColorAttachments.push_back(colorAttachment);
		state.Size = { TextureCube::SkyboxSize, TextureCube::SkyboxSize };
		state.bImagelessFramebuffer = true;

		return PipelineGraphics::Create(state);
	}

	Ref<PipelineGraphics> RenderManager::CreateIrradiancePipeline(const Ref<Image>& attachment, const ShaderDefines& defines)
	{
		ColorAttachment colorAttachment;
		colorAttachment.ClearOperation = ClearOperation::Clear;
		colorAttachment.InitialLayout = ImageLayoutType::Unknown;
		colorAttachment.FinalLayout = ImageReadAccess::PixelShaderRead;
		colorAttachment.Image = attachment;

		PipelineGraphicsState irradianceState;
		irradianceState.VertexShader = s_RendererData->IBLVertex;
		irradianceState.FragmentShader = Shader::Create("generate_irradiance.frag", ShaderType::Fragment, defines);
		irradianceState.ColorAttachments.push_back(colorAttachment);
		irradianceState.Size = { TextureCube::IrradianceSize, TextureCube::IrradianceSize };
		irradianceState.bImagelessFramebuffer = true;

		return PipelineGraphics::Create(irradianceState);
	}

	Ref<PipelineGraphics> RenderManager::CreatePrefilterPipeline(const Ref<Image>& attachment)
	{
		ColorAttachment colorAttachment;
		colorAttachment.ClearOperation = ClearOperation::Clear;
		colorAttachment.InitialLayout = ImageLayoutType::Unknown;
		colorAttachment.FinalLayout = ImageReadAccess::PixelShaderRead;
		colorAttachment.Image = attachment;

		PipelineGraphicsState prefilterState;
		prefilterState.VertexShader = s_RendererData->IBLVertex;
		prefilterState.FragmentShader = Shader::Create("prefilter_ibl.frag", ShaderType::Fragment);
		prefilterState.ColorAttachments.push_back(colorAttachment);
		prefilterState.Size = { 1, 1 };
		prefilterState.bImagelessFramebuffer = true;

		return PipelineGraphics::Create(prefilterState);
	}

	const Ref<PipelineGraphics>& RenderManager::GetBRDFLUTPipeline()
	{
		return s_RendererData->BRDFLUTPipeline;
	}

	void* RenderManager::GetPresentRenderPassHandle()
	{
		return s_RendererData->PresentPipeline->GetRenderPassHandle();
	}

	uint64_t RenderManager::GetFrameNumber_CPU()
	{
		return s_RendererData->FrameNumber_CPU;
	}

	uint64_t RenderManager::GetFrameNumber_RT()
	{
		return s_RendererData->FrameNumber;
	}

	uint64_t RenderManager::GetLastPresentedFrameNumber()
	{
		return s_RendererData->LastPresentedFrameNumber.load();
	}

	GPUTimingsContainer RenderManager::GetTimings()
	{
		GPUTimingsContainer result;
		{
			std::scoped_lock lock(g_TimingsMutex);
			result = SortGPUTimings();
		}
		return result;
	}

#ifdef EG_GPU_TIMINGS
	void RenderManager::RegisterGPUTiming(const Ref<RHIGPUTiming>& timing, std::string_view name)
	{
		std::scoped_lock lock(g_TimingsMutex);
		s_RendererData->RHIGPUTimings[name] = timing;
	}

	void RenderManager::RegisterGPUTimingParentless(const Ref<RHIGPUTiming>& timing, std::string_view name)
	{
		std::scoped_lock lock(g_TimingsMutex);

		if (timing->GetParent() == nullptr)
			s_RendererData->RHIGPUTimingsParentless[name] = timing;
		else
		{
			auto it = s_RendererData->RHIGPUTimingsParentless.find(name);
			if (it != s_RendererData->RHIGPUTimingsParentless.end())
				s_RendererData->RHIGPUTimingsParentless.erase(it);
		}
	}

	const std::unordered_map<std::string_view, Ref<RHIGPUTiming>>& RenderManager::GetRHITimings()
	{
		return s_RendererData->RHIGPUTimings;
	}
#endif

	void Utils::DumpGPUInfo()
	{
		auto& caps = RenderManager::GetCapabilities();
		EG_CORE_TRACE("GPU Info:");
		EG_CORE_TRACE("  Vendor: {0}", caps.Vendor);
		EG_CORE_TRACE("  Device: {0}", caps.Device);
		EG_CORE_TRACE("  Driver Version: {0}", caps.DriverVersion);
		EG_CORE_TRACE("  API Version: {0}", caps.ApiVersion);
		EG_CORE_TRACE("  Max Anisotropy: {0}", caps.MaxAnisotropy);
		EG_CORE_TRACE("  Texture Compression support");
		EG_CORE_TRACE("    BC: {}", caps.bTextureCompressionBC);
		EG_CORE_TRACE("    ETC: {}", caps.bTextureCompressionETC2);
		EG_CORE_TRACE("    ASTC LDR: {}", caps.bTextureCompressionASTC_LDR);
	}
}
