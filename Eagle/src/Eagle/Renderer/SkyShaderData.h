#pragma once

#include "RendererUtils.h"
#include "VidWrappers/Shader.h"
#include "../../Eagle-Editor/assets/shaders/defines.h"

namespace Eagle
{
	struct SkyPushData
	{
		glm::vec3 SunPos;
		float SkyIntensity;
		glm::vec3 Nitrogen;
		float CloudsIntensity;
		float ScatteringDir;
		float Cirrus;
		float Cumulus;

		SkyPushData(const SkySettings& sky, const glm::vec3& sunDirection)
			: SunPos(sunDirection)
			, SkyIntensity(sky.SkyIntensity)
			, Nitrogen(sky.CloudsColor)
			, CloudsIntensity(sky.CloudsIntensity)
			, ScatteringDir(sky.Scattering)
			, Cirrus(sky.Cirrus)
			, Cumulus(sky.Cumulus) {}
	};
	static_assert(sizeof(SkyPushData) == 44);

	struct SkyCloudsConstants
	{
		uint32_t bCirrus = 0;
		uint32_t bCumulus = 0;
		uint32_t CumulusLayers = 3u;

		SkyCloudsConstants() = default;
		SkyCloudsConstants(const SkySettings& sky)
			: bCirrus(sky.bEnableCirrusClouds)
			, bCumulus(sky.bEnableCumulusClouds)
			, CumulusLayers(sky.CumulusLayers) {}

		ShaderSpecializationInfo GetSpecializationInfo() const
		{
			ShaderSpecializationInfo constants;
			constants.Data = this;
			constants.Size = sizeof(SkyCloudsConstants);
			constants.MapEntries = { {0, 0, 4}, {1, 4, 4}, {2, 8, 4} };
			return constants;
		}

		bool operator== (const SkyCloudsConstants& other) const = default;
	};
	static_assert(sizeof(SkyCloudsConstants) == 12);

	// How much of the sun's light gets through the atmosphere to the camera.
	inline glm::vec3 GetSunTransmittance(const glm::vec3& sunDirection)
	{
		constexpr uint32_t stepsCount = 16;
		constexpr float cameraRadius2 = EG_SKY_CAMERA_RADIUS * EG_SKY_CAMERA_RADIUS;

		// Signed distance along the ray from its closest point to the center of the planet
		const float cameraOffset = EG_SKY_CAMERA_RADIUS * sunDirection.y;
		const float closestRadius2 = cameraRadius2 - cameraOffset * cameraOffset;
		if (cameraOffset < 0.f && closestRadius2 < EG_SKY_PLANET_RADIUS * EG_SKY_PLANET_RADIUS)
			return glm::vec3(0.f);

		const float rayLength = glm::sqrt(EG_SKY_ATMOSPHERE_RADIUS * EG_SKY_ATMOSPHERE_RADIUS - closestRadius2) - cameraOffset;

		float odRlh = 0.f;
		float odMie = 0.f;
		for (uint32_t i = 0; i < stepsCount; ++i)
		{
			// Steps get longer with the distance, the same as in the shader
			const float start = float(i) / stepsCount;
			const float end = float(i + 1) / stepsCount;
			const float tStart = rayLength * start * start;
			const float tEnd = rayLength * end * end;
			const float offset = cameraOffset + 0.5f * (tStart + tEnd);
			const float height = glm::sqrt(closestRadius2 + offset * offset) - EG_SKY_PLANET_RADIUS;

			odRlh += glm::exp(-height / EG_SKY_RAYLEIGH_HEIGHT) * (tEnd - tStart);
			odMie += glm::exp(-height / EG_SKY_MIE_HEIGHT) * (tEnd - tStart);
		}

		return glm::exp(-(EG_SKY_MIE_SCATTERING * odMie + glm::vec3(EG_SKY_RAYLEIGH_SCATTERING) * odRlh));
	}
}
