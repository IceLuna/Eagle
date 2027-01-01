#include "egpch.h"
#include "LightCullingTask.h"

#include "Eagle/Renderer/RenderManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

#include "../../Eagle-Editor/assets/shaders/defines.h"
#include "../../Eagle-Editor/assets/shaders/common_structures.h"
#include "../../Eagle-Editor/assets/shaders/light_culling/utils.h"

static_assert(sizeof(PointLight) == sizeof(Eagle::LightsManagerTask::PointLight));
static_assert(sizeof(SpotLight) == sizeof(Eagle::LightsManagerTask::SpotLight));
static_assert(sizeof(RectLight) == sizeof(Eagle::LightsManagerTask::RectLight));
static_assert(sizeof(DirectionalLight) == sizeof(Eagle::LightsManagerTask::DirectionalLight));

namespace Eagle
{
	// Point & rect lights share the slots. If an entity has both, their entity IDs are the same, so this bit makes the ID of the rect light unique
	static constexpr uint64_t s_RectLightIDBit = 1ull << 32;

	uint32_t ShadowMapSlots::Acquire(uint64_t lightID)
	{
		auto it = m_LightSlots.find(lightID);
		if (it == m_LightSlots.end())
		{
			uint32_t slot = 0;
			while (slot < (uint32_t)m_Slots.size() && !m_Slots[slot].bFree)
				++slot;

			if (slot == (uint32_t)m_Slots.size())
			{
				if (slot >= EG_MAX_LIGHT_SHADOW_MAPS)
					return EG_INVALID_SHADOW_MAP;
				m_Slots.emplace_back();
			}

			m_Slots[slot].LightID = lightID;
			m_Slots[slot].bFree = false;
			it = m_LightSlots.emplace(lightID, slot).first;
		}

		m_Slots[it->second].UnusedFrames = 0;
		return it->second;
	}

	void ShadowMapSlots::Update()
	{
		for (auto& slot : m_Slots)
		{
			if (!slot.bFree && ++slot.UnusedFrames > s_ReleaseDelay)
			{
				m_LightSlots.erase(slot.LightID);
				slot.bFree = true;
			}
		}

		while (!m_Slots.empty() && m_Slots.back().bFree)
			m_Slots.pop_back();
	}

	LightCullingTask::LightCullingTask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		constexpr size_t reserveCount = 10;

		BufferSpecifications specs{};
		specs.Layout = BufferLayoutType::StorageBuffer;
		specs.Size = reserveCount * sizeof(LightsManagerTask::PointLight);
		specs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;
		m_CulledPointLightsBuffer = Buffer::Create(specs, "Culling/Lights/Point Lights");

		specs.Size = reserveCount * sizeof(LightsManagerTask::SpotLight);
		m_CulledSpotLightsBuffer = Buffer::Create(specs, "Culling/Lights/Spot Lights");

		specs.Size = reserveCount * sizeof(LightsManagerTask::RectLight);
		m_CulledRectLightsBuffer = Buffer::Create(specs, "Culling/Lights/Rect Lights");

		specs.Layout = BufferReadAccess::Uniform;
		specs.Usage = BufferUsage::UniformBuffer | BufferUsage::TransferDst;
		specs.Size = 3 * sizeof(uint32_t);
		m_CountersBuffer = Buffer::Create(specs, "Culling/Lights/Counters");

		InitPipelines();
		OnResize(m_Renderer.GetViewportSize());
	}

	void LightCullingTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		EG_CPU_TIMING_SCOPED("Light Culling");
		EG_GPU_TIMING_SCOPED(cmd, "Light Culling");

		const auto& origPLBuffer = m_Renderer.GetPointLightsBuffer();
		const auto& origSLBuffer = m_Renderer.GetSpotLightsBuffer();
		const auto& origRLBuffer = m_Renderer.GetRectLightsBuffer();

		if (const size_t reqSize = origPLBuffer->GetSize(); reqSize > m_CulledPointLightsBuffer->GetSize())
		{
			m_CulledPointLightsBuffer->Resize(reqSize);
		}
		if (const size_t reqSize = origSLBuffer->GetSize(); reqSize > m_CulledSpotLightsBuffer->GetSize())
		{
			m_CulledSpotLightsBuffer->Resize(reqSize);
		}
		if (const size_t reqSize = origRLBuffer->GetSize(); reqSize > m_CulledRectLightsBuffer->GetSize())
		{
			m_CulledRectLightsBuffer->Resize(reqSize);
		}

		CullForCameraView(cmd);
		Cull(cmd);
	}
	
	// Culling is perfomed on the CPU to be able to avoid rendering shadow maps for culled lights.
	// There's a shader that does it on the GPU (cull_for_camera_view.comp), but then how do we NOT render
	// shadow maps for culled lights?
	void LightCullingTask::CullForCameraView(const Ref<CommandBuffer>& cmd)
	{
		EG_CPU_TIMING_SCOPED("Light Culling. Culling for camera frustum");

		const glm::vec2 size = m_Renderer.GetViewportSize();
		const glm::vec2 rcpScreenSize = vec2(1) / size;
		const float maxShadowDistance2 = m_Renderer.GetShadowMaxDistance() * m_Renderer.GetShadowMaxDistance();

		const float fMinDepth = 1.f;
		const float fMaxDepth = 0.f;

		const auto& frustumData = m_Renderer.GetCullingFrustumData();
		const glm::mat4& invProj = frustumData.InvProj;
		const glm::mat4& view = frustumData.View;
		const glm::vec3& cameraPos = frustumData.Position;

		::Frustum frustum;
		::AABB aabb;
		CalculateFrustumAndAABB(invProj, rcpScreenSize, vec2(0), size, fMinDepth, fMaxDepth, frustum, aabb);

		const float maxDepthVS = ScreenToView(invProj, vec4(0, 0, fMaxDepth, 1), rcpScreenSize).z;
		const float nearClipVS = ScreenToView(invProj, vec4(0, 0, 1, 1), rcpScreenSize).z;

		m_CulledPointLights.clear();
		m_CulledSpotLights.clear();
		m_CulledRectLights.clear();

		// Point lights
		{
			const auto& lights = m_Renderer.GetPointLights();
			const auto& lightIDs = m_Renderer.GetPointLightIDs();
			for (size_t lightIndex = 0; lightIndex < lights.size(); ++lightIndex)
			{
				const auto& light = lights[lightIndex];
				const ::Sphere sphere = SphereFromPointLight((::PointLight&)light, view);
				if (SphereInsideFrustum(sphere, frustum, nearClipVS, maxDepthVS))
				{
					if (SphereIntersectsAABB(sphere, aabb))
					{
						auto& emplaced = m_CulledPointLights.emplace_back(light);
						if (emplaced.DoesCastShadows())
						{
							const float distance2 = glm::distance2(cameraPos, light.Position);
							const bool bInShadowRange = distance2 <= maxShadowDistance2;
							if (bInShadowRange)
								emplaced.ShadowMapIndex = m_CubeShadowMapSlots.Acquire(lightIDs[lightIndex]);
							emplaced.SetCastsShadows(emplaced.ShadowMapIndex != EG_INVALID_SHADOW_MAP);
						}
					}
				}
			}
		}

		// Spot lights
		{
			const auto& lights = m_Renderer.GetSpotLights();
			const auto& lightIDs = m_Renderer.GetSpotLightIDs();
			for (size_t lightIndex = 0; lightIndex < lights.size(); ++lightIndex)
			{
				const auto& light = lights[lightIndex];
				const ::Cone cone = ConeFromSpotLight((::SpotLight&)light, view);
				if (ConeInsideFrustum(cone, frustum, nearClipVS, maxDepthVS))
				{
					auto& emplaced = m_CulledSpotLights.emplace_back(light);
					if (emplaced.bCastsShadows != 0)
					{
						const float distance2 = glm::distance2(cameraPos, light.Position);
						const bool bInShadowRange = distance2 <= maxShadowDistance2;
						if (bInShadowRange)
							emplaced.ShadowMapIndex = m_SpotLightShadowMapSlots.Acquire(lightIDs[lightIndex]);
						emplaced.bCastsShadows = emplaced.ShadowMapIndex != EG_INVALID_SHADOW_MAP ? 1u : 0u;
					}
				}
			}
		}

		// Rect lights
		{
			const auto& lights = m_Renderer.GetRectLights();
			const auto& lightIDs = m_Renderer.GetRectLightIDs();
			for (size_t lightIndex = 0; lightIndex < lights.size(); ++lightIndex)
			{
				const auto& light = lights[lightIndex];
				const ::Sphere sphere = SphereFromRectLight((::RectLight&)light, view);
				if (SphereInsideFrustum(sphere, frustum, nearClipVS, maxDepthVS) && RectLightIntersectsAABB((::RectLight&)light, sphere, aabb, view))
				{
					auto& emplaced = m_CulledRectLights.emplace_back(light);
					if (emplaced.bCastsShadows != 0)
					{
						const float distance2 = glm::distance2(cameraPos, light.Position);
						const bool bInShadowRange = distance2 <= maxShadowDistance2;
						if (bInShadowRange)
							emplaced.ShadowMapIndex = m_CubeShadowMapSlots.Acquire(s_RectLightIDBit | lightIDs[lightIndex]);
						emplaced.bCastsShadows = emplaced.ShadowMapIndex != EG_INVALID_SHADOW_MAP ? 1u : 0u;
					}
				}
			}
		}

		m_CubeShadowMapSlots.Update();
		m_SpotLightShadowMapSlots.Update();

		if (!m_CulledPointLights.empty())
			cmd->Write(m_CulledPointLightsBuffer, m_CulledPointLights.data(), sizeof(PointLight) * m_CulledPointLights.size(), 0, m_CulledPointLightsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
		if (!m_CulledSpotLights.empty())
			cmd->Write(m_CulledSpotLightsBuffer, m_CulledSpotLights.data(), sizeof(SpotLight) * m_CulledSpotLights.size(), 0, m_CulledSpotLightsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);

		if (!m_CulledRectLights.empty())
			cmd->Write(m_CulledRectLightsBuffer, m_CulledRectLights.data(), sizeof(RectLight) * m_CulledRectLights.size(), 0, m_CulledRectLightsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);

		const uint32_t counters[3] = {
			(uint32_t)m_CulledPointLights.size(),
			(uint32_t)m_CulledSpotLights.size(),
			(uint32_t)m_CulledRectLights.size()
		};
		cmd->Write(m_CountersBuffer, counters, sizeof(counters), 0, m_CountersBuffer->GetLayout(), BufferReadAccess::Uniform);
	}

	void LightCullingTask::Cull(const Ref<CommandBuffer>& cmd)
	{
		EG_CPU_TIMING_SCOPED("Light Culling. Tile Culling");
		EG_GPU_TIMING_SCOPED(cmd, "Light Culling. Tile Culling");

		struct PushData
		{
			glm::uvec2 Size;
			uint32_t TilesBufferWidth;
		} pushData;
		pushData.Size = m_Renderer.GetViewportSize();
		pushData.TilesBufferWidth = m_TilesBufferWidth;

		const auto& depth = m_Renderer.GetGBuffer().Depth;
		const auto& output = m_Renderer.GetHDROutput();

		const ImageLayout outputLayout = output->GetLayout();
		const ImageLayout depthLayout = depth->GetLayout();
		cmd->TransitionLayout(depth, depthLayout, ImageReadAccess::NonPixelShaderRead);

		if (bVisualizeTiles)
		{
			cmd->TransitionLayout(output, outputLayout, ImageLayoutType::StorageImage);
			m_TileCulling->SetImage(output, 0, 6);
		}

		m_TileCulling->SetBuffer(m_CulledPointLightsBuffer, 0, 0);
		m_TileCulling->SetBuffer(m_CulledSpotLightsBuffer, 0, 1);
		m_TileCulling->SetBuffer(m_CulledRectLightsBuffer, 0, 2);
		m_TileCulling->SetBuffer(m_CountersBuffer, 0, 3);
		m_TileCulling->SetBuffer(m_Renderer.GetCameraMatricesBuffer(), 0, 4);
		m_TileCulling->SetImageSampler(depth, Sampler::PointSampler, 0, 5);

		m_TileCulling->SetBuffer(m_Tiles_Opaque_PL, 1, 0);
		m_TileCulling->SetBuffer(m_Tiles_Opaque_SL, 1, 1);
		m_TileCulling->SetBuffer(m_Tiles_Translucent_PL, 1, 2);
		m_TileCulling->SetBuffer(m_Tiles_Translucent_SL, 1, 3);
		m_TileCulling->SetBuffer(m_Tiles_Opaque_RL, 1, 4);
		m_TileCulling->SetBuffer(m_Tiles_Translucent_RL, 1, 5);

		constexpr uint32_t tileSize = EG_LIGHT_CULLING_TILE_SIZE;
		const glm::uvec3 groupSize = glm::uvec3(tileSize, tileSize, 1);
		const glm::uvec2 numGroups = CalcNumGroups(pushData.Size, groupSize);
		cmd->Dispatch(m_TileCulling, numGroups, &pushData);

		cmd->Barrier(m_Tiles_Opaque_PL);
		cmd->Barrier(m_Tiles_Opaque_SL);
		cmd->Barrier(m_Tiles_Translucent_PL);
		cmd->Barrier(m_Tiles_Translucent_SL);
		cmd->Barrier(m_Tiles_Opaque_RL);
		cmd->Barrier(m_Tiles_Translucent_RL);
		cmd->TransitionLayout(depth, ImageReadAccess::NonPixelShaderRead, depthLayout);
		if (bVisualizeTiles)
		{
			cmd->TransitionLayout(output, ImageLayoutType::StorageImage, outputLayout);
		}
	}

	void LightCullingTask::OnResize(const glm::uvec2 size)
	{
		const glm::uvec2 numTiles = CalcNumGroups(size, EG_LIGHT_CULLING_TILE_SIZE);
		m_TilesBufferWidth = numTiles.x;

		const size_t totalSize = numTiles.x * numTiles.y * EG_LIGHTS_BUCKET_COUNT * sizeof(uint32_t);

		if (!m_Tiles_Opaque_PL)
		{
			BufferSpecifications specs{};
			specs.Layout = BufferLayoutType::StorageBuffer;
			specs.Usage = BufferUsage::StorageBuffer;
			specs.Size = totalSize;

			m_Tiles_Opaque_PL = Buffer::Create(specs, "Culling/Lights/Opaque Point Lights Tiles");
			m_Tiles_Opaque_SL = Buffer::Create(specs, "Culling/Lights/Opaque Spot Lights Tiles");
			m_Tiles_Translucent_PL = Buffer::Create(specs, "Culling/Lights/Translucent Point Lights Tiles");
			m_Tiles_Translucent_SL = Buffer::Create(specs, "Culling/Lights/Translucent Spot Lights Tiles");
			m_Tiles_Opaque_RL = Buffer::Create(specs, "Culling/Lights/Opaque Rect Lights Tiles");
			m_Tiles_Translucent_RL = Buffer::Create(specs, "Culling/Lights/Translucent Rect Lights Tiles");
			return;
		}

		m_Tiles_Opaque_PL->Resize(totalSize);
		m_Tiles_Opaque_SL->Resize(totalSize);
		m_Tiles_Translucent_PL->Resize(totalSize);
		m_Tiles_Translucent_SL->Resize(totalSize);
		m_Tiles_Opaque_RL->Resize(totalSize);
		m_Tiles_Translucent_RL->Resize(totalSize);
	}

	void LightCullingTask::InitPipelines()
	{
		ShaderDefines defines{};
		if (bVisualizeTiles)
		{
			defines["EG_DEBUG_LIGHT_CULLING"] = {};
		}

		PipelineComputeState state{};
		state.ComputeShader = Shader::Create("light_culling/culling.comp", ShaderType::Compute, defines);
		m_TileCulling = PipelineCompute::Create(state);
	}
}
