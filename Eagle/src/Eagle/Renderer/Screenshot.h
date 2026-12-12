#pragma once

#include "Eagle/Core/DataBuffer.h"

namespace Eagle
{
	class Image;

	// Saves rendered images (for example, `SceneRenderer::GetOutput()`) as PNG files
	namespace Screenshot
	{
		// Copies an R8G8B8A8 image to the CPU. Blocks until it's copied
		ScopedDataBuffer Read(const Ref<Image>& image);

		ScopedDataBuffer Downscale(DataBuffer pixels, glm::uvec2 srcSize, glm::uvec2 size);
		bool SavePNG(const Path& path, DataBuffer pixels, glm::uvec2 size);
	}
}
