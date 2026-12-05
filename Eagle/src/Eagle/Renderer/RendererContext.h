#pragma once

#include "Eagle/Renderer/RendererUtils.h"

namespace Eagle
{
	enum class RendererAPIType
	{
		None = 0,
		Vulkan = 1
	};

	struct RendererCapabilities
	{
		std::string Vendor;
		std::string Device;
		std::string DriverVersion;
		std::string ApiVersion;

		size_t DeviceVRAM = 0;
		float MaxAnisotropy = 0.f;

		bool bTextureCompressionASTC_LDR = false;
		bool bTextureCompressionETC2 = false;
		bool bTextureCompressionBC = false;
	};

	class RendererContext
	{
	public:
		RendererContext() = default;
		virtual ~RendererContext() = default;

		virtual void WaitIdle() const = 0;
		virtual ImageFormat GetDepthFormat() const = 0;
		
		const RendererCapabilities& GetCapabilities() const { return m_Caps; }

		// @bIncludeResources. Whether to copy every tracked allocation into `GPUMemoryStats::Resources`
		virtual const GPUMemoryStats GetMemoryStats(bool bIncludeResources = true) const = 0;

		static RendererAPIType Current() { return s_API; }
		static void SetAPI(RendererAPIType api) { s_API = api; }

		static Ref<RendererContext> Create();

	protected:
		RendererCapabilities m_Caps;
		static RendererAPIType s_API;
	};
}
