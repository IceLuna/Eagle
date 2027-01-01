#pragma once

#include "RendererTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineCompute.h"
#include "Eagle/Renderer/Tasks/LightsManagerTask.h"

namespace Eagle
{
	// Keeps a light's shadow map index stable across frames,
	// so that its shadow maps aren't reallocated when other lights appear or disappear
	class ShadowMapSlots
	{
	public:
		// Returns `EG_INVALID_SHADOW_MAP` if all slots are taken
		// @lightID. Has to be unique among all the lights that use these slots
		uint32_t Acquire(uint64_t lightID);

		void Update();

		bool IsFree(uint32_t slot) const { return m_Slots[slot].bFree; }
		uint32_t GetCount() const { return (uint32_t)m_Slots.size(); }

	private:
		struct Slot
		{
			uint64_t LightID = 0;
			uint32_t UnusedFrames = 0;
			bool bFree = true;
		};

		std::vector<Slot> m_Slots;
		std::unordered_map<uint64_t, uint32_t> m_LightSlots; // Light ID -> slot

		static constexpr uint32_t s_ReleaseDelay = 120;
	};

	class LightCullingTask : public RendererTask
	{
	public:
		LightCullingTask(SceneRenderer& renderer);
		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;

		void InitWithOptions(const SceneRendererSettings& settings) override
		{
			if (settings.bVisualizeLightTiles == bVisualizeTiles)
				return;

			bVisualizeTiles = settings.bVisualizeLightTiles;
			InitPipelines();
		}

		void OnResize(const glm::uvec2 size) override;

		const auto& GetCulledPointLights() const { return m_CulledPointLights; }
		const auto& GetCulledSpotLights() const { return m_CulledSpotLights; }
		const auto& GetCulledRectLights() const { return m_CulledRectLights; }

		const ShadowMapSlots& GetCubeShadowMapSlots() const { return m_CubeShadowMapSlots; }
		const ShadowMapSlots& GetSpotLightShadowMapSlots() const { return m_SpotLightShadowMapSlots; }

		const Ref<Buffer>& GetCulledPointLightsBuffer() const { return m_CulledPointLightsBuffer; }
		const Ref<Buffer>& GetCulledSpotLightsBuffer() const { return m_CulledSpotLightsBuffer; }
		const Ref<Buffer>& GetCulledRectLightsBuffer() const { return m_CulledRectLightsBuffer; }
		const Ref<Buffer>& GetLightsCountersBuffer() const { return m_CountersBuffer; }

		const Ref<Buffer>& GetTiles_Opaque_PL() const { return m_Tiles_Opaque_PL; }
		const Ref<Buffer>& GetTiles_Opaque_SL() const { return m_Tiles_Opaque_SL; }
		const Ref<Buffer>& GetTiles_Translucent_PL() const { return m_Tiles_Translucent_PL; }
		const Ref<Buffer>& GetTiles_Translucent_SL() const { return m_Tiles_Translucent_SL; }
		const Ref<Buffer>& GetTiles_Opaque_RL() const { return m_Tiles_Opaque_RL; }
		const Ref<Buffer>& GetTiles_Translucent_RL() const { return m_Tiles_Translucent_RL; }

		uint32_t GetTilesBufferWidth() const { return m_TilesBufferWidth; }

	private:
		void InitPipelines();

		void CullForCameraView(const Ref<CommandBuffer>& cmd);
		void Cull(const Ref<CommandBuffer>& cmd);

	private:
		Ref<PipelineCompute> m_TileCulling;

		Ref<Buffer> m_CulledPointLightsBuffer;
		Ref<Buffer> m_CulledSpotLightsBuffer;
		Ref<Buffer> m_CulledRectLightsBuffer;
		Ref<Buffer> m_CountersBuffer; // Stores three counters: how many culled point, spot & rect lights we have to process

		Ref<Buffer> m_Tiles_Opaque_PL;
		Ref<Buffer> m_Tiles_Opaque_SL;
		Ref<Buffer> m_Tiles_Translucent_PL;
		Ref<Buffer> m_Tiles_Translucent_SL;
		Ref<Buffer> m_Tiles_Opaque_RL;
		Ref<Buffer> m_Tiles_Translucent_RL;

		std::vector<LightsManagerTask::PointLight> m_CulledPointLights;
		std::vector<LightsManagerTask::SpotLight> m_CulledSpotLights;
		std::vector<LightsManagerTask::RectLight> m_CulledRectLights;

		ShadowMapSlots m_CubeShadowMapSlots; // Shared by point & rect lights
		ShadowMapSlots m_SpotLightShadowMapSlots;

		uint32_t m_TilesBufferWidth = 0;

		bool bVisualizeTiles = false;
	};
}
