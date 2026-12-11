#pragma once

#include "Eagle/Core/Core.h"

#include <string>

namespace Eagle
{
	class AssetAnimation;

	enum class BlendSpaceEventsTriggerMode
	{
		None, // No events will be triggered
		HighestWeightedAnimation, // Events will be triggered only from the highest weighted anim
		AllAnimations
	};

	struct BlendSpaceVertex
	{
		Ref<AssetAnimation> Animation;
		glm::dvec2 Coord = glm::dvec2(0.0);
		float AnimSpeed = 1.f;
		uint32_t Index = 0; // For internal use. Vertex index into `std::vector<BlendSpaceVertex>` inside `AssetAnimationBlendSpace`

		bool operator== (const BlendSpaceVertex& other) const
		{
			return Animation == other.Animation && Coord == other.Coord && AnimSpeed == other.AnimSpeed;
		}
	};

	// A sample of a blend space and its weight in the pose
	struct BlendSpaceSample
	{
		const BlendSpaceVertex* Vertex = nullptr;
		float Weight = 0.f;
	};

	struct BlendSpaceAxisSettings
	{
		std::string Name = "Axis";
		double Min = 0.f;
		double Max = 1.f;

		bool operator== (const BlendSpaceAxisSettings& other) const = default;
	};

	inline size_t FindHighestWeightedBlendSpaceSample(const std::vector<BlendSpaceSample>& samples)
	{
		size_t result = 0;
		for (size_t i = 1; i < samples.size(); ++i)
		{
			if (samples[i].Weight > samples[result].Weight)
				result = i;
		}

		return result;
	}
}
