#pragma once

#include "RendererUtils.h"
#include "VidWrappers/Shader.h"
#include "../../Eagle-Editor/assets/shaders/defines.h"

namespace Eagle
{
	inline glm::vec3 GetSunTransmittance(const glm::vec3& sunDirection, float haze, float radius = EG_SKY_CAMERA_RADIUS);

	struct SkyPushData
	{
		glm::vec3 SunPos;
		float SkyIntensity;
		glm::vec3 CloudsLight;
		uint32_t ScatteringDirHaze; // Half floats
		glm::vec3 CloudsOffset;
		uint32_t CirrusCumulus; // Half floats
		uint32_t GroundNightColors[3]; // Ground RGB, night RGB. Half floats
		uint32_t SunDisk; // Radius, brightness. Half floats

		// @sunRadius. In radians. If it's 0, the disk isn't rendered
		SkyPushData(const SkySettings& sky, const glm::vec3& sunDirection, float sunRadius, const glm::vec3& cloudsOffset)
			: SunPos(sunDirection)
			, SkyIntensity(sky.SkyIntensity)
			, CloudsLight(sky.CloudsColor * sky.CloudsIntensity * (sky.SkyIntensity * GetSunTransmittance(sunDirection, sky.Haze, EG_SKY_CLOUDS_RADIUS) + float(EG_PI) * sky.NightColor))
			, ScatteringDirHaze(glm::packHalf2x16({ sky.Scattering, sky.Haze }))
			, CloudsOffset(cloudsOffset)
			, CirrusCumulus(glm::packHalf2x16({ sky.Cirrus, sky.Cumulus }))
		{
			const glm::vec3 sunLight = sky.SkyIntensity * glm::max(sunDirection.y, 0.f) / float(EG_PI) * GetSunTransmittance(sunDirection, sky.Haze);
			const glm::vec3 ground = sky.GroundColor * (sunLight + sky.NightColor);
			const glm::vec3& night = sky.NightColor;
			GroundNightColors[0] = glm::packHalf2x16({ ground.r, ground.g });
			GroundNightColors[1] = glm::packHalf2x16({ ground.b, night.r });
			GroundNightColors[2] = glm::packHalf2x16({ night.g, night.b });
			SunDisk = glm::packHalf2x16({ sunRadius * sky.SunSize, sky.SunBrightness });
		}
	};
	static_assert(sizeof(SkyPushData) == 64);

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

	// How much of the sun's light gets through the atmosphere.
	// @radius is the distance from the center of the planet
	inline glm::vec3 GetSunTransmittance(const glm::vec3& sunDirection, float haze, float radius)
	{
		constexpr uint32_t stepsCount = 16;
		constexpr float sunSize = 0.0093f; // In radians

		// Signed distance along the ray from its closest point to the center of the planet
		const float startOffset = radius * sunDirection.y;
		const float closestRadius2 = radius * radius - startOffset * startOffset;

		// The sun sets gradually
		const float horizon = -glm::sqrt(1.f - EG_SKY_PLANET_RADIUS * EG_SKY_PLANET_RADIUS / (radius * radius));
		const float visibility = glm::clamp((sunDirection.y - horizon) / sunSize + 0.5f, 0.f, 1.f);
		if (visibility == 0.f)
			return glm::vec3(0.f);

		const float rayLength = glm::sqrt(EG_SKY_ATMOSPHERE_RADIUS * EG_SKY_ATMOSPHERE_RADIUS - closestRadius2) - startOffset;

		float odRlh = 0.f;
		float odMie = 0.f;
		float odOzn = 0.f;
		for (uint32_t i = 0; i < stepsCount; ++i)
		{
			// Steps get longer with the distance, the same as in the shader
			const float start = float(i) / stepsCount;
			const float end = float(i + 1) / stepsCount;
			const float tStart = rayLength * start * start;
			const float tEnd = rayLength * end * end;
			const float offset = startOffset + 0.5f * (tStart + tEnd);
			const float height = glm::sqrt(closestRadius2 + offset * offset) - EG_SKY_PLANET_RADIUS;

			odRlh += glm::exp(-height / EG_SKY_RAYLEIGH_HEIGHT) * (tEnd - tStart);
			odMie += glm::exp(-height / EG_SKY_MIE_HEIGHT) * (tEnd - tStart);
			odOzn += glm::max(1.f - glm::abs(height - EG_SKY_OZONE_HEIGHT) / EG_SKY_OZONE_HALF_WIDTH, 0.f) * (tEnd - tStart);
		}

		return visibility * glm::exp(-(EG_SKY_MIE_SCATTERING * haze * odMie + glm::vec3(EG_SKY_RAYLEIGH_SCATTERING) * odRlh + glm::vec3(EG_SKY_OZONE_ABSORPTION) * odOzn));
	}
}
