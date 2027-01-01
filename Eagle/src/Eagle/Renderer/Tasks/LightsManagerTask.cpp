#include "egpch.h"
#include "LightsManagerTask.h"

#include "Eagle/Renderer/RenderManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/SkyShaderData.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"
#include "Eagle/Renderer/VidWrappers/Buffer.h"
#include "Eagle/Components/Components.h"
#include "Eagle/Math/Math.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	static constexpr glm::vec3 s_Directions[6] = { glm::vec3(1.0, 0.0, 0.0), glm::vec3(-1.0, 0.0, 0.0), glm::vec3(0.0, 1.0, 0.0),
											       glm::vec3(0.0,-1.0, 0.0), glm::vec3(+0.0, 0.0, 1.0), glm::vec3(0.0, 0.0,-1.0) };

	static constexpr glm::vec3 s_UpVectors[6] = { glm::vec3(0.0, -1.0, +0.0), glm::vec3(0.0, -1.0, 0.0), glm::vec3(0.0, +0.0, 1.0),
										          glm::vec3(0.0, +0.0, -1.0), glm::vec3(0.0, -1.0, 0.0), glm::vec3(0.0, -1.0, 0.0) };

	// Near plane of the shadow projection of a point, spot or rect light.
	// @range. The light's radius or distance. It's the far plane
	static float GetShadowNearPlane(float range, bool b16BitShadowMaps)
	{
		const float nearPlane = 0.01f;
		if (!b16BitShadowMaps)
			return nearPlane;

		constexpr float nearPlaneScale = 1.f / 128.f;
		return glm::max(nearPlane, range * nearPlaneScale);
	}

	static void AddCubeViews(std::vector<glm::mat4>& views, const glm::vec3& position)
	{
		for (int i = 0; i < 6; ++i)
			views.emplace_back() = glm::lookAt(position, position + s_Directions[i], s_UpVectors[i]);
	}

	static void UpdateCubeMatrices(std::vector<glm::mat4>& matrices, const std::vector<glm::mat4>& views, uint32_t offset, float nearPlane, float farPlane)
	{
		const glm::mat4 projection = Math::Perspective(glm::radians(90.f), 1.f, nearPlane, farPlane);
		for (uint32_t i = 0; i < 6; ++i)
			matrices[offset + i] = projection * views[offset + i];
	}

	LightsManagerTask::LightsManagerTask(SceneRenderer& renderer)
		: RendererTask(renderer)
	{
		BufferSpecifications pointLightsBufferSpecs;
		pointLightsBufferSpecs.Size = s_BasePointLightsBufferSize;
		pointLightsBufferSpecs.Layout = BufferLayoutType::StorageBuffer;
		pointLightsBufferSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;

		BufferSpecifications spotLightsBufferSpecs;
		spotLightsBufferSpecs.Size = s_BaseSpotLightsBufferSize;
		spotLightsBufferSpecs.Layout = BufferLayoutType::StorageBuffer;
		spotLightsBufferSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;

		BufferSpecifications rectLightsBufferSpecs;
		rectLightsBufferSpecs.Size = s_BaseRectLightsBufferSize;
		rectLightsBufferSpecs.Layout = BufferLayoutType::StorageBuffer;
		rectLightsBufferSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;

		BufferSpecifications directionalLightBufferSpecs;
		directionalLightBufferSpecs.Size = sizeof(DirectionalLight);
		directionalLightBufferSpecs.Layout = BufferLayoutType::StorageBuffer;
		directionalLightBufferSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;

		BufferSpecifications matricesBufferSpecs;
		matricesBufferSpecs.Size = 100 * sizeof(glm::mat4);
		matricesBufferSpecs.Layout = BufferLayoutType::StorageBuffer;
		matricesBufferSpecs.Usage = BufferUsage::StorageBuffer | BufferUsage::TransferDst;

		m_PointLightsBuffer = Buffer::Create(pointLightsBufferSpecs, "Lights/Point Lights");
		m_SpotLightsBuffer = Buffer::Create(spotLightsBufferSpecs, "Lights/Spot Lights");
		m_RectLightsBuffer = Buffer::Create(rectLightsBufferSpecs, "Lights/Rect Lights");
		m_DirectionalLightBuffer = Buffer::Create(directionalLightBufferSpecs, "Lights/Directional Light");
		m_MatricesBuffer = Buffer::Create(matricesBufferSpecs, "Lights/Matrices");
	}

	void LightsManagerTask::SetPointLights(const std::vector<const PointLightComponent*>& pointLights)
	{
		std::vector<PointLight> tempData;
		std::vector<uint32_t> lightIDs;
		std::vector<glm::mat4> views;
		tempData.reserve(pointLights.size());
		lightIDs.reserve(pointLights.size());
		views.reserve(pointLights.size() * 6); // For each face

		bool bHasVolumetric = false;
		for (auto& pointLight : pointLights)
		{
			const bool bCastsShadows = pointLight->DoesCastShadows();
			const bool bVolumetric = pointLight->IsVolumetricLight();
			const float radius = pointLight->GetRadius();
			bHasVolumetric |= bVolumetric;

			lightIDs.push_back(pointLight->Parent.GetID());
			auto& light = tempData.emplace_back();
			light.Position = pointLight->GetWorldTransform().Location;
			light.Radius = radius;
			light.Radius2 = radius * radius;
			light.SourceRadius = pointLight->GetSourceRadius();
			// The bounced light is spread over the area that the light covers
			light.IndirectIntensity = pointLight->GetIndirectIntensity() / glm::max(radius * radius, 1e-6f);
			light.LightColor = pointLight->GetLightColor() * pointLight->GetIntensity();
			light.VolumetricFogIntensity = glm::max(pointLight->GetVolumetricFogIntensity(), 0.0f);
			light.ViewProjOffset = (uint32_t)views.size();
			light.SetCastsShadows(bCastsShadows);
			light.SetIsVolumetric(bVolumetric);

			// The projections are applied on the render thread since they depend on the shadowmap format
			AddCubeViews(views, light.Position);

			EG_CORE_ASSERT(bCastsShadows == light.DoesCastShadows());
			EG_CORE_ASSERT(bVolumetric == light.IsVolumetric());
		}

		RenderManager::Submit([task = shared_from_this(), pointLights = std::move(tempData), lightIDs = std::move(lightIDs), lightViews = std::move(views), bHasVolumetric](const Ref<CommandBuffer>& cmd) mutable
		{
			auto thisRef = Cast<LightsManagerTask>(task);
			thisRef->m_PointLights = std::move(pointLights);
			thisRef->m_PointLightIDs = std::move(lightIDs);
			thisRef->m_PointLightViews = std::move(lightViews);
			thisRef->bHasVolumetricPointLights = bHasVolumetric;
			thisRef->bPointLightsDirty = true;
		});
	}

	void LightsManagerTask::SetSpotLights(const std::vector<const SpotLightComponent*>& spotLights)
	{
		std::vector<SpotLight> tempData;
		std::vector<uint32_t> lightIDs;
		std::vector<glm::mat4> views;
		tempData.reserve(spotLights.size());
		lightIDs.reserve(spotLights.size());
		views.reserve(spotLights.size());

		bool bHasVolumetric = false;
		for (auto& spotLight : spotLights)
		{
			lightIDs.push_back(spotLight->Parent.GetID());
			auto& light = tempData.emplace_back();

			const float outerAngle = glm::clamp(spotLight->GetOuterCutOffAngle(), 1.f, 80.f);
			// Inner angle must not exceed the outer one
			const float innerAngle = glm::clamp(spotLight->GetInnerCutOffAngle(), 1.f, outerAngle);
			const bool bVolumetric = spotLight->IsVolumetricLight();
			bHasVolumetric |= bVolumetric;

			light.Position = spotLight->GetWorldTransform().Location;
			light.LightColor = spotLight->GetLightColor() * spotLight->GetIntensity();
			light.Direction = spotLight->GetForwardVector();
			light.InnerCutOffCos = glm::cos(glm::radians(innerAngle));
			light.OuterCutOffRadians = glm::radians(outerAngle);
			light.VolumetricFogIntensity = glm::max(spotLight->GetVolumetricFogIntensity(), 0.0f);
			const float distance = spotLight->GetDistance();
			light.Distance = distance;
			light.SourceRadius = spotLight->GetSourceRadius();
			light.bCastsShadows = uint32_t(spotLight->DoesCastShadows());
			light.ViewProjOffset = uint32_t(views.size());
			light.SetIsVolumetric(bVolumetric);

			// The projection is applied on the render thread since it depends on the shadowmap format
			views.emplace_back() = glm::lookAt(light.Position, light.Position + light.Direction, spotLight->GetUpVector());

			EG_CORE_ASSERT(bVolumetric == light.IsVolumetric());
		}

		RenderManager::Submit([task = shared_from_this(), spotLights = std::move(tempData), lightIDs = std::move(lightIDs), lightViews = std::move(views), bHasVolumetric](const Ref<CommandBuffer>& cmd) mutable
		{
			auto thisRef = Cast<LightsManagerTask>(task);
			thisRef->m_SpotLights = std::move(spotLights);
			thisRef->m_SpotLightIDs = std::move(lightIDs);
			thisRef->m_SpotLightViews = std::move(lightViews);
			thisRef->bHasVolumetricSpotLights = bHasVolumetric;
			thisRef->bSpotLightsDirty = true;
		});
	}

	void LightsManagerTask::SetRectLights(const std::vector<const RectLightComponent*>& rectLights)
	{
		std::vector<RectLight> tempData;
		std::vector<uint32_t> lightIDs;
		std::vector<glm::mat4> views;
		tempData.reserve(rectLights.size());
		lightIDs.reserve(rectLights.size());
		views.reserve(rectLights.size() * 6); // For each face

		bool bHasVolumetric = false;
		for (auto& rectLight : rectLights)
		{
			const glm::vec2 halfSize = rectLight->GetWorldSize() * 0.5f;
			const float range = rectLight->GetRange();
			if (halfSize.x <= 0.f || halfSize.y <= 0.f || range <= 0.f)
				continue;

			const float area = glm::max(4.f * halfSize.x * halfSize.y, 1e-6f);
			const bool bVolumetric = rectLight->IsVolumetricLight();
			bHasVolumetric |= bVolumetric;

			lightIDs.push_back(rectLight->Parent.GetID());
			auto& light = tempData.emplace_back();
			light.Position = rectLight->GetWorldTransform().Location;
			light.HalfWidth = rectLight->GetRightVector() * halfSize.x;
			light.HalfHeight = rectLight->GetUpVector() * halfSize.y;
			light.Range = range;
			light.BoundingRadius = range + glm::length(halfSize);
			light.VolumetricFogIntensity = glm::max(rectLight->GetVolumetricFogIntensity(), 0.0f);
			light.bTwoSided = uint32_t(rectLight->IsTwoSided());
			light.bCastsShadows = uint32_t(rectLight->DoesCastShadows());
			light.ViewProjOffset = (uint32_t)views.size();
			light.SetIsVolumetric(bVolumetric);

			// The radiance is intensity / area, so that a light doesn't emit more as it gets larger
			light.LightColor = rectLight->GetLightColor() * (rectLight->GetIntensity() / area);
			// `area` cancels the division above
			light.IndirectIntensity = rectLight->GetIndirectIntensity() * area * (rectLight->IsTwoSided() ? 0.5f : 0.25f) / (range * range);

			// The projections are applied on the render thread since they depend on the shadowmap format
			AddCubeViews(views, light.Position);

			EG_CORE_ASSERT(bVolumetric == light.IsVolumetric());
		}

		RenderManager::Submit([task = shared_from_this(), rectLights = std::move(tempData), lightIDs = std::move(lightIDs), lightViews = std::move(views), bHasVolumetric](const Ref<CommandBuffer>& cmd) mutable
		{
			auto thisRef = Cast<LightsManagerTask>(task);
			thisRef->m_RectLights = std::move(rectLights);
			thisRef->m_RectLightIDs = std::move(lightIDs);
			thisRef->m_RectLightViews = std::move(lightViews);
			thisRef->bHasVolumetricRectLights = bHasVolumetric;
			thisRef->bRectLightsDirty = true;
		});
	}

	void LightsManagerTask::SetDirectionalLight(const DirectionalLightComponent* directionalLightComponent)
	{
		if (directionalLightComponent != nullptr)
		{
			RenderManager::Submit([task = shared_from_this(),
				forward = directionalLightComponent->GetForwardVector(),
				lightColor = directionalLightComponent->GetLightColor() * directionalLightComponent->GetIntensity(),
				ambient = directionalLightComponent->GetAmbientColor(),
				volumetricFogIntensity = directionalLightComponent->GetVolumetricFogIntensity(),
				sourceAngle = directionalLightComponent->GetSourceAngle(),
				bVolumetric = directionalLightComponent->IsVolumetricLight(),
			    bCastsShadows = directionalLightComponent->DoesCastShadows(),
				bCastsScreenSpaceShadows = directionalLightComponent->DoesCastScreenSpaceShadows()](const Ref<CommandBuffer>& cmd)
			{
				auto thisRef = Cast<LightsManagerTask>(task);

				thisRef->bHasVolumetricDirectionalLights = bVolumetric;
				thisRef->bHasDirectionalLight = true;

				auto& directionalLight = thisRef->m_DirectionalLight;
				directionalLight.Direction = forward;
				directionalLight.LightColor = lightColor;
				const SkySettings& sky = thisRef->m_Renderer.GetSkySettings();
				if (thisRef->m_Renderer.IsSkyUsed() && sky.bAffectsDirectionalLight)
					directionalLight.LightColor *= GetSunTransmittance(-forward, sky.Haze);
				directionalLight.Ambient = ambient;
				directionalLight.VolumetricFogIntensity = glm::max(volumetricFogIntensity, 0.f);
				directionalLight.TanHalfSourceAngle = glm::tan(glm::radians(sourceAngle) * 0.5f);
				directionalLight.Flags = 0;
				directionalLight.ViewProjOffset = 0u;
				directionalLight.SetIsVolumetric(bVolumetric);

				const bool bHasLight = directionalLight.LightColor != glm::vec3(0.f);
				if (bCastsShadows && bHasLight)
					directionalLight.Flags |= EG_DIR_LIGHT_CASTS_SHADOWS_MASK;
				if (bCastsScreenSpaceShadows && bHasLight)
					directionalLight.Flags |= EG_DIR_LIGHT_CASTS_SCREEN_SPACE_SHADOWS_MASK;

				EG_CORE_ASSERT(bVolumetric == directionalLight.IsVolumetric());
			});
		}
		else
		{
			RenderManager::Submit([task = shared_from_this()](const Ref<CommandBuffer>& cmd)
			{
				auto thisRef = Cast<LightsManagerTask>(task);
				thisRef->bHasVolumetricDirectionalLights = false;
				thisRef->bHasDirectionalLight = false;
			});
		}
	}

	void LightsManagerTask::RecordCommandBuffer(const Ref<CommandBuffer>& cmd)
	{
		UpdateShadowProjections();
		UploadLightBuffers(cmd);
	}

	void LightsManagerTask::UpdateShadowProjections()
	{
		if (bHasDirectionalLight)
		{
			const auto& cascadeProjections = m_Renderer.GetCascadeProjections();
			const auto& cascadeFarPlanes = m_Renderer.GetCascadeFarPlanes();
			auto& directionalLight = m_DirectionalLight;

			for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
				directionalLight.CascadePlaneDistances[i] = cascadeFarPlanes[i];

			const auto& csmSizes = m_Renderer.GetOptions_RT().ShadowsSettings.DirLightShadowMapSizes;
			const auto& viewMatrix = m_Renderer.GetViewMatrix();
			for (uint32_t index = 0; index < EG_CASCADES_COUNT; ++index)
			{
				const glm::mat4& cascadeProj = cascadeProjections[index];
				const std::array frustumCorners = GetFrustumCornersWorldSpace(viewMatrix, cascadeProj);
				glm::vec3 frustumCenter = GetFrustumCenter(frustumCorners);

				float radius = 0.0f;
				for (uint32_t i = 0; i < 8; i++)
				{
					float distance = glm::length(frustumCorners[i] - frustumCenter);
					radius = glm::max(radius, distance);
				}
				radius = std::ceil(radius);

				glm::vec3 maxExtents = glm::vec3(radius);
				glm::vec3 minExtents = -maxExtents;

				// Casters closer to the light than it still cast shadows since the shadow pipelines use depth clamp
				glm::vec3 lightDir = directionalLight.Direction;
				glm::mat4 lightViewMatrix = glm::lookAt(frustumCenter - lightDir * -minExtents.z, frustumCenter, glm::vec3(0.0f, 1.0f, 0.0f));
				glm::mat4 lightOrthoMatrix = Math::Ortho(minExtents.x, maxExtents.x, minExtents.y, maxExtents.y, 0.0f, maxExtents.z - minExtents.z);

				// Offset to texel space to avoid shimmering (from https://stackoverflow.com/questions/33499053/cascaded-shadow-map-shimmering)
				glm::mat4 shadowMatrix = lightOrthoMatrix * lightViewMatrix;
				const float ShadowMapResolution = float(csmSizes[index]);
				glm::vec4 shadowOrigin = (shadowMatrix * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f)) * ShadowMapResolution / 2.0f;
				glm::vec4 roundedOrigin = glm::round(shadowOrigin);
				glm::vec4 roundOffset = roundedOrigin - shadowOrigin;
				roundOffset = roundOffset * 2.0f / ShadowMapResolution;
				roundOffset.z = 0.0f;
				roundOffset.w = 0.0f;

				lightOrthoMatrix[3] += roundOffset;

				m_DirLightMatrices[index] = lightOrthoMatrix * lightViewMatrix;
			}
		}

		const bool b16Bit = m_Renderer.GetOptions_RT().ShadowsSettings.bUse16BitDepth;
		const bool bFormatChanged = b16Bit != b16BitShadowMaps;
		b16BitShadowMaps = b16Bit;

		if (bPointLightsDirty || bFormatChanged)
		{
			m_PointLightMatrices.resize(m_PointLightViews.size());
			for (auto& light : m_PointLights)
			{
				light.ShadowNearPlane = GetShadowNearPlane(light.Radius, b16BitShadowMaps);
				UpdateCubeMatrices(m_PointLightMatrices, m_PointLightViews, light.ViewProjOffset, light.ShadowNearPlane, light.Radius);
			}
			bPointLightsDirty = true; // `ShadowNearPlane` has to be uploaded
		}

		if (bSpotLightsDirty || bFormatChanged)
		{
			m_SpotLightMatrices.resize(m_SpotLightViews.size());
			for (size_t i = 0; i < m_SpotLights.size(); ++i)
			{
				auto& light = m_SpotLights[i];
				const float fovY = light.OuterCutOffRadians * 2.f;
				constexpr float aspectRatio = 1.f;
				light.ShadowNearPlane = GetShadowNearPlane(light.Distance, b16BitShadowMaps);
				m_SpotLightMatrices[i] = Math::Perspective(fovY, aspectRatio, light.ShadowNearPlane, light.Distance) * m_SpotLightViews[i];
			}
			bSpotLightsDirty = true;
		}

		if (bRectLightsDirty || bFormatChanged)
		{
			m_RectLightMatrices.resize(m_RectLightViews.size());
			for (auto& light : m_RectLights)
			{
				light.ShadowNearPlane = GetShadowNearPlane(light.BoundingRadius, b16BitShadowMaps);
				UpdateCubeMatrices(m_RectLightMatrices, m_RectLightViews, light.ViewProjOffset, light.ShadowNearPlane, light.BoundingRadius);
			}
			bRectLightsDirty = true;
		}
	}

	void LightsManagerTask::UploadLightBuffers(const Ref<CommandBuffer>& cmd)
	{
		EG_CPU_TIMING_SCOPED("Upload Light Buffers");
		EG_GPU_TIMING_SCOPED(cmd, "Upload Light Buffers");

		// Matrices buffer layout:
		//	 Spot lights go first
		//	 Dir lights go second
		// Note: Point & rect light matrices aren't uploaded since they're not used by the shaders currently
		// If this is ever changed, revisit how ShadowPass task uses/collects them

		m_LightMatrices.clear();

		const uint32_t spotLightsOffset = (uint32_t)m_LightMatrices.size();
		m_LightMatrices.insert(m_LightMatrices.end(), m_SpotLightMatrices.begin(), m_SpotLightMatrices.end());

		if (bHasDirectionalLight)
		{
			m_DirectionalLight.ViewProjOffset = (uint32_t)m_LightMatrices.size();
			for (uint32_t i = 0; i < EG_CASCADES_COUNT; ++i)
			{
				m_LightMatrices.push_back(m_DirLightMatrices[i]);
			}
		}

		if (bPointLightsDirty)
		{
			const size_t pointLightsDataSize = m_PointLights.size() * sizeof(PointLight);
			if (pointLightsDataSize > m_PointLightsBuffer->GetSize())
				m_PointLightsBuffer->Resize((pointLightsDataSize * 3) / 2);

			if (pointLightsDataSize)
			{
				cmd->Write(m_PointLightsBuffer, m_PointLights.data(), pointLightsDataSize, 0, m_PointLightsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
			}
			bPointLightsDirty = false;
		}

		if (bSpotLightsDirty)
		{
			if (spotLightsOffset > 0)
			{
				for (auto& light : m_SpotLights)
				{
					light.ViewProjOffset += spotLightsOffset;
				}
			}

			const size_t spotLightsDataSize = m_SpotLights.size() * sizeof(SpotLight);
			if (spotLightsDataSize > m_SpotLightsBuffer->GetSize())
				m_SpotLightsBuffer->Resize((spotLightsDataSize * 3) / 2);

			if (spotLightsDataSize)
			{
				cmd->Write(m_SpotLightsBuffer, m_SpotLights.data(), spotLightsDataSize, 0, m_SpotLightsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
			}
			bSpotLightsDirty = false;
		}

		if (bRectLightsDirty)
		{
			const size_t rectLightsDataSize = m_RectLights.size() * sizeof(RectLight);
			if (rectLightsDataSize > m_RectLightsBuffer->GetSize())
				m_RectLightsBuffer->Resize((rectLightsDataSize * 3) / 2);

			if (rectLightsDataSize)
			{
				cmd->Write(m_RectLightsBuffer, m_RectLights.data(), rectLightsDataSize, 0, m_RectLightsBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
			}
			bRectLightsDirty = false;
		}

		if (bHasDirectionalLight)
			cmd->Write(m_DirectionalLightBuffer, &m_DirectionalLight, sizeof(DirectionalLight), 0, m_DirectionalLightBuffer->GetLayout(), BufferLayoutType::StorageBuffer);

		// Upload matrices
		{
			const size_t matricesDataSize = m_LightMatrices.size() * sizeof(glm::mat4);
			if (matricesDataSize > m_MatricesBuffer->GetSize())
				m_MatricesBuffer->Resize((matricesDataSize * 3) / 2);

			if (matricesDataSize)
			{
				cmd->Write(m_MatricesBuffer, m_LightMatrices.data(), matricesDataSize, 0, m_MatricesBuffer->GetLayout(), BufferLayoutType::StorageBuffer);
			}
		}
	}
}
