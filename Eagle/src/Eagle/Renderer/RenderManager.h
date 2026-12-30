#pragma once

#include "RendererContext.h"
#include "VidWrappers/DescriptorManager.h"
#include "VidWrappers/Shader.h"

#include "RenderCommandQueue.h"
#include "Eagle/Core/Application.h"

#include "Eagle/Debug/GPUTimings.h"

struct DirectionalLight;
struct PointLight;
struct SpotLight;

namespace Eagle
{
	class CameraComponent;
	class EditorCamera;
	class PointLightComponent;
	class DirectionalLightComponent;
	class SpotLightComponent;
	class Material;
	class StaticMeshComponent;
	class StaticMesh;
	class Framebuffer;
	class SpriteComponent;
	class Shader;
	class Pipeline;
	class PipelineGraphics;
	class CommandBuffer;
	class Image;
	class Sampler;
	class Texture;
	class Texture2D;
	class TextureCube;
	struct Transform;
	struct PresentPushData;

	struct GPUTimingData
	{
		std::string_view Name;
		float Timing = 0.f;
		std::vector<GPUTimingData> Children;
	};

	using GPUTimingsContainer = std::vector<GPUTimingData>;

	class RenderManager
	{
	public:
		static RendererAPIType GetAPI() { return RendererContext::Current(); }

		static Ref<RendererContext>& GetContext()
		{
			return Application::Get().GetRenderContext();
		}

		static void Init();
		static void Finish();
		static void Shutdown();
		static void Reset(); // Resets some systems such as TextureSystem and MaterialSystem
		static void Wait();
		static void WaitForFramesPresented(); // Blocks until the render thread has submitted and presented every frame ended so far. Unlike `Wait()`, it doesn't wait for the whole GPU
		static void ReleasePendingResources();

		static void OnVSyncEnabled(bool bEnabled);
		static void SetPresentImage(const Ref<Image>& image);

		static void BeginFrame();
		static void EndFrame();

		[[nodiscard]] static Ref<CommandBuffer> AllocateCommandBuffer(bool bBegin);
		[[nodiscard]] static Ref<CommandBuffer> AllocateSecondaryCommandBuffer(bool bBegin);
		static void SubmitCommandBuffer(const Ref<CommandBuffer>& cmd, bool bBlock);

		static const Ref<Image>& GetDummyDepthCubeImage();
		static const Ref<Image>& GetDummyDepthImage();
		static const Ref<Image>& GetDummyDepthCubeImage16();
		static const Ref<Image>& GetDummyDepthImage16();
		static const Ref<TextureCube>& GetDummyIBL();
		static const Ref<Image>& GetBRDFLUTImage();
		static const Ref<Image>& GetDummyImage();
		static const Ref<Image>& GetDummyImageCube();
		static const Ref<Image>& GetDummyImageR16();
		static const Ref<Image>& GetDummyImageR16Cube();
		static const Ref<Image>& GetDummyImage3D();

		static const glm::vec2 GetHalton(uint32_t index);
		static const glm::vec2 GetHalton() { return GetHalton(GetFrameNumber_RT() % s_JitterSize); }

		static const Ref<Texture2D>& GetHilbertCurve();
		static const Ref<Texture2D>& GetWhiteNoise();
		static const Ref<Texture2D>& GetBlueNoise();
		static float GetBlueNoisePhase();

		// Look-up tables of rectangular area lights
		static const Ref<Texture2D>& GetLTC1();
		static const Ref<Texture2D>& GetLTC2();

		static GPUTimingsContainer GetTimings();
#ifdef EG_GPU_TIMINGS
		static void RegisterGPUTiming(const Ref<RHIGPUTiming>& timing, std::string_view name);
		static void RegisterGPUTimingParentless(const Ref<RHIGPUTiming>& timing, std::string_view name);
		static const std::unordered_map<std::string_view, Ref<RHIGPUTiming>>& GetRHITimings();
#endif

		template<typename FuncT>
		static void Submit(FuncT&& func)
		{
			if (IsRenderThread())
			{
				func(GetCurrentFrameCommandBuffer());
				return;
			}

			std::scoped_lock lock(GetSubmitMutex());

			auto renderCmd = [](void* ptr)
			{
				auto f = (FuncT*)ptr;
				(*f)(GetCurrentFrameCommandBuffer());
				f->~FuncT();
			};
			auto mem = GetRenderCommandQueue().Allocate(renderCmd, sizeof(func));
			new(mem) FuncT(std::forward<FuncT>(func));
		}

		template<typename FuncT>
		static void SubmitResourceFree(FuncT&& func)
		{
			if (bImmediateDeletionMode)
			{
				func();
				return;
			}

			std::scoped_lock lock(GetSubmitFreeMutex());

			auto renderCmd = [](void* ptr)
			{
				auto f = (FuncT*)ptr;
				(*f)();
				f->~FuncT();
			};

			if (!IsRenderThread())
			{
				// We need to request resource removal in RenderThread.
				Submit([funcPtr = MakeScope<FuncT>(std::forward<FuncT>(func)), renderCmd](const Ref<CommandBuffer>&)
				{
					// Ideally, we'd just call `SubmitResourceFree()` here, but we can't because of recursive template evaluation: SubmitResourceFree() -> Submit() -> SubmitResourceFree()
					// So, we just do it manually (duplicate the code from below)
					const uint32_t frameIndex = RenderManager::GetCurrentReleaseFrameIndex();
					auto mem = GetResourceReleaseQueue(frameIndex).Allocate(renderCmd, sizeof(*funcPtr));
					new(mem) FuncT(std::forward<FuncT>(*funcPtr));
				});
				return;
			}

			const uint32_t frameIndex = RenderManager::GetCurrentReleaseFrameIndex();
			auto mem = GetResourceReleaseQueue(frameIndex).Allocate(renderCmd, sizeof(func));
			new(mem) FuncT(std::forward<FuncT>(func));
		}

		static bool IsRenderThread();

		// Runs `func` on the render thread and blocks until it's done
		static void ExecuteOnRenderThread(const std::function<void()>& func);

		static void RegisterShaderDependency(const Shader* shader, const Ref<Pipeline>& pipeline);
		static void RemoveShaderDependency(const Shader* shader, const Ref<Pipeline>& pipeline);
		static void OnShaderReloaded(const Shader* shader);

		static RenderCommandQueue& GetResourceReleaseQueue(uint32_t index);

		static const RendererCapabilities& GetCapabilities();
		static uint32_t GetCurrentFrameIndex(); // Render Thread
		static uint32_t GetCurrentFrameIndex_CPU();
		static uint32_t GetCurrentReleaseFrameIndex();
		static const Ref<DescriptorManager>& GetDescriptorSetManager();
		static Ref<PipelineGraphics> CreateIBLPipeline(const Ref<Image>& attachment, const Ref<Shader>& fragmentShader, const ShaderSpecializationInfo& fragmentConstants = {});
		static Ref<PipelineGraphics> CreateIrradiancePipeline(const Ref<Image>& attachment, const ShaderDefines& defines = {});
		static Ref<PipelineGraphics> CreatePrefilterPipeline(const Ref<Image>& attachment);
		static const Ref<PipelineGraphics>& GetBRDFLUTPipeline();
		static void* GetPresentRenderPassHandle();
		static uint64_t GetFrameNumber_RT();
		static uint64_t GetFrameNumber_CPU();

		// The last frame that was presented into a valid swapchain
		static uint64_t GetLastPresentedFrameNumber();

		static void SetImmediateDeletionMode(bool bEnabled) { bImmediateDeletionMode = bEnabled; }

	private:
		static const Ref<CommandBuffer>& GetCurrentFrameCommandBuffer();
		static RenderCommandQueue& GetRenderCommandQueue();

		static void PresentEditor(const Ref<CommandBuffer>& cmd, const Ref<Image>& srcImage, uint32_t swapchainImageIndex);
		static void PresentGame(const Ref<CommandBuffer>& cmd, const Ref<Image>& srcImage, uint32_t swapchainImageIndex);

		static std::mutex& GetSubmitMutex();
		static std::mutex& GetSubmitFreeMutex();

		static bool bImmediateDeletionMode;
	};

	namespace Utils
	{
		void DumpGPUInfo();
	}
}