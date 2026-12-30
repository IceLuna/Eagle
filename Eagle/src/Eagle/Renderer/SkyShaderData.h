#pragma once

#include "RendererUtils.h"
#include "VidWrappers/Shader.h"
#include "../../Eagle-Editor/assets/shaders/defines.h"

namespace Eagle
{
	inline glm::vec3 GetSunTransmittance(const glm::vec3& sunDirection, float haze);

	struct SkyPushData
	{
		glm::vec3 SunPos;
		float SkyIntensity;
		glm::vec3 Nitrogen;
		float CloudsIntensity;
		float ScatteringDir;
		float Cirrus;
		float Cumulus;
		float Haze;
		uint32_t GroundNightColors[3]; // Ground RGB, night RGB. Half floats
		uint32_t SunDisk; // Radius, brightness. Half floats

		// @sunRadius. In radians. If it's 0, the disk isn't rendered
		SkyPushData(const SkySettings& sky, const glm::vec3& sunDirection, float sunRadius)
			: SunPos(sunDirection)
			, SkyIntensity(sky.SkyIntensity)
			, Nitrogen(sky.CloudsColor)
			, CloudsIntensity(sky.CloudsIntensity)
			, ScatteringDir(sky.Scattering)
			, Cirrus(sky.Cirrus)
			, Cumulus(sky.Cumulus)
			, Haze(sky.Haze)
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

	// How much of the sun's light gets through the atmosphere to the camera.
	inline glm::vec3 GetSunTransmittance(const glm::vec3& sunDirection, float haze)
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

		return glm::exp(-(EG_SKY_MIE_SCATTERING * haze * odMie + glm::vec3(EG_SKY_RAYLEIGH_SCATTERING) * odRlh));
	}
}
