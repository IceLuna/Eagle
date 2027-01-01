#pragma once

#include "RendererTask.h"
#include "../../Eagle-Editor/assets/shaders/defines.h"

namespace Eagle
{
	class PointLightComponent;
	class SpotLightComponent;
	class RectLightComponent;
	class DirectionalLightComponent;
	class Buffer;
	
	class LightsManagerTask : public RendererTask
	{
	public:
		struct PointLight
		{
			glm::vec3 Position;
			float Radius2; // Sign bit is used as a flag for `bCastsShadows`

			glm::vec3 LightColor;
			float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`

			uint32_t ShadowMapIndex = EG_INVALID_SHADOW_MAP;
			uint32_t ViewProjOffset; // Note: it's invalid to use it on shader side because point light transforms aren't uploaded. Currently, used to fetch it on the CPU side
			float Radius;
			float ShadowNearPlane;

			float SourceRadius;
			float IndirectIntensity;
			uint32_t Padding0;
			uint32_t Padding1;

			void SetCastsShadows(bool bCastsShadows)
			{
				uint32_t* radius2 = (uint32_t*)&Radius2;
				if (bCastsShadows)
				{
					*radius2 = (*radius2) | 0x80000000;
				}
				else
				{
					*radius2 = (*radius2) & (~0x80000000);
				}
			}

			void SetIsVolumetric(bool bVolumetric)
			{
				uint32_t* value = (uint32_t*)&VolumetricFogIntensity;
				if (bVolumetric)
					*value = (*value) | 0x80000000;
				else
					*value = (*value) & (~0x80000000);
			}

			bool DoesCastShadows() const { return (*((uint32_t*)(&Radius2)) & 0x80000000) != 0; }
			bool IsVolumetric() const { return (*((uint32_t*)(&VolumetricFogIntensity)) & 0x80000000) != 0; }
		};

		struct DirectionalLight
		{
			float CascadePlaneDistances[EG_CASCADES_COUNT];

			glm::vec3 Direction;
			uint32_t ViewProjOffset; // Offset into the transforms buffer

			glm::vec3 LightColor;
			uint32_t Flags;

			glm::vec3 Ambient;
			float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`

			float TanHalfSourceAngle;
			uint32_t Padding0;
			uint32_t Padding1;
			uint32_t Padding2;

			void SetIsVolumetric(bool bVolumetric)
			{
				uint32_t* value = (uint32_t*)&VolumetricFogIntensity;
				if (bVolumetric)
					*value = (*value) | 0x80000000;
				else
					*value = (*value) & (~0x80000000);
			}

			bool DoesCastShadows() const { return (Flags & EG_DIR_LIGHT_CASTS_SHADOWS_MASK) != 0; }
			bool DoesCastScreenSpaceShadows() const { return (Flags & EG_DIR_LIGHT_CASTS_SCREEN_SPACE_SHADOWS_MASK) != 0; }
			bool IsVolumetric() const { return (*((uint32_t*)(&VolumetricFogIntensity)) & 0x80000000) != 0; }
		};

		struct SpotLight
		{
			glm::vec3 Position;
			float InnerCutOffCos;

			glm::vec3 Direction;
			float OuterCutOffRadians;

			glm::vec3 LightColor;
			uint32_t ViewProjOffset; // Offset into the transforms buffer

			float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`
			float Distance;
			uint32_t bCastsShadows;
			uint32_t ShadowMapIndex = EG_INVALID_SHADOW_MAP;

			float SourceRadius;
			float ShadowNearPlane;
			uint32_t Padding0;
			uint32_t Padding1;

			void SetIsVolumetric(bool bVolumetric)
			{
				uint32_t* value = (uint32_t*)&VolumetricFogIntensity;
				if (bVolumetric)
					*value = (*value) | 0x80000000;
				else
					*value = (*value) & (~0x80000000);
			}

			bool IsVolumetric() const { return (*((uint32_t*)(&VolumetricFogIntensity)) & 0x80000000) != 0; }
		};

		struct RectLight
		{
			glm::vec3 Position;
			float BoundingRadius; // Radius of the sphere around `Position`. Used for culling & as the far plane of the shadow map

			glm::vec3 HalfWidth; // `Right vector` * `half of the width`
			float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`

			glm::vec3 HalfHeight; // `Up vector` * `half of the height`
			float Range; // Distance from the closest point

			glm::vec3 LightColor;
			uint32_t bTwoSided;

			uint32_t bCastsShadows;
			uint32_t ShadowMapIndex = EG_INVALID_SHADOW_MAP;
			uint32_t ViewProjOffset; // Note: it's invalid to use it on shader side, same as `PointLight::ViewProjOffset`
			float ShadowNearPlane;

			float IndirectIntensity;
			uint32_t Padding0;
			uint32_t Padding1;
			uint32_t Padding2;

			void SetIsVolumetric(bool bVolumetric)
			{
				uint32_t* value = (uint32_t*)&VolumetricFogIntensity;
				if (bVolumetric)
					*value = (*value) | 0x80000000;
				else
					*value = (*value) & (~0x80000000);
			}

			bool IsVolumetric() const { return (*((uint32_t*)(&VolumetricFogIntensity)) & 0x80000000) != 0; }
		};

	public:
		LightsManagerTask(SceneRenderer& renderer);

		void SetPointLights(const std::vector<const PointLightComponent*>& pointLights);
		void SetSpotLights(const std::vector<const SpotLightComponent*>& spotLights);
		void SetRectLights(const std::vector<const RectLightComponent*>& rectLights);
		void SetDirectionalLight(const DirectionalLightComponent* directionalLightComponent);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override;
		void OnResize(glm::uvec2 size) override {}

		const std::vector<PointLight>& GetPointLights() const { return m_PointLights; }
		const std::vector<SpotLight>& GetSpotLights() const { return m_SpotLights; }
		const std::vector<RectLight>& GetRectLights() const { return m_RectLights; }
		const std::vector<uint32_t>& GetPointLightIDs() const { return m_PointLightIDs; }
		const std::vector<uint32_t>& GetSpotLightIDs() const { return m_SpotLightIDs; }
		const std::vector<uint32_t>& GetRectLightIDs() const { return m_RectLightIDs; }
		const DirectionalLight& GetDirectionalLight() const { return m_DirectionalLight; }
		const std::vector<glm::mat4>& GetLightMatrices() const { return m_LightMatrices; }
		const std::vector<glm::mat4>& GetPointLightMatrices() const { return m_PointLightMatrices; }
		const std::vector<glm::mat4>& GetRectLightMatrices() const { return m_RectLightMatrices; }
		bool HasDirectionalLight() const { return bHasDirectionalLight; }

		const Ref<Buffer>& GetPointLightsBuffer() const { return m_PointLightsBuffer; }
		const Ref<Buffer>& GetSpotLightsBuffer() const { return m_SpotLightsBuffer; }
		const Ref<Buffer>& GetRectLightsBuffer() const { return m_RectLightsBuffer; }
		const Ref<Buffer>& GetDirectionalLightBuffer() const { return m_DirectionalLightBuffer; }
		const Ref<Buffer>& GetLightMatricesBuffer() const { return m_MatricesBuffer; }

		bool HasVolumetricLights() const { return bHasVolumetricPointLights || bHasVolumetricSpotLights || bHasVolumetricRectLights || bHasVolumetricDirectionalLights; }

	private:
		void UploadLightBuffers(const Ref<CommandBuffer>& cmd);
		void UpdateShadowProjections();

	private:
		std::vector<PointLight> m_PointLights;
		std::vector<SpotLight> m_SpotLights;
		std::vector<RectLight> m_RectLights;
		std::vector<uint32_t> m_PointLightIDs; // Entity IDs of `m_PointLights`
		std::vector<uint32_t> m_SpotLightIDs; // Entity IDs of `m_SpotLights`
		std::vector<uint32_t> m_RectLightIDs; // Entity IDs of `m_RectLights`
		DirectionalLight m_DirectionalLight{};

		std::vector<glm::mat4> m_LightMatrices;
		std::vector<glm::mat4> m_PointLightMatrices;
		std::vector<glm::mat4> m_SpotLightMatrices;
		std::vector<glm::mat4> m_RectLightMatrices;
		std::vector<glm::mat4> m_PointLightViews;
		std::vector<glm::mat4> m_SpotLightViews;
		std::vector<glm::mat4> m_RectLightViews;
		std::array<glm::mat4, EG_CASCADES_COUNT> m_DirLightMatrices = {};

		Ref<Buffer> m_PointLightsBuffer;
		Ref<Buffer> m_SpotLightsBuffer;
		Ref<Buffer> m_RectLightsBuffer;
		Ref<Buffer> m_DirectionalLightBuffer;
		Ref<Buffer> m_MatricesBuffer;

		bool bPointLightsDirty = true;
		bool bSpotLightsDirty = true;
		bool bRectLightsDirty = true;
		bool bHasDirectionalLight = false;
		bool b16BitShadowMaps = false;

		bool bHasVolumetricPointLights = false;
		bool bHasVolumetricSpotLights = false;
		bool bHasVolumetricRectLights = false;
		bool bHasVolumetricDirectionalLights = false;

		static constexpr size_t s_BaseLightsCount = 10;
		static constexpr size_t s_BasePointLightsBufferSize = s_BaseLightsCount * sizeof(PointLight);
		static constexpr size_t s_BaseSpotLightsBufferSize = s_BaseLightsCount * sizeof(SpotLight);
		static constexpr size_t s_BaseRectLightsBufferSize = s_BaseLightsCount * sizeof(RectLight);
	};
}
