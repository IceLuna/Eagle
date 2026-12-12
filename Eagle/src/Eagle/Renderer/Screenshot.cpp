#include "egpch.h"
#include "Screenshot.h"
#include "RenderManager.h"

#include "VidWrappers/Image.h"
#include "Eagle/Utils/PlatformUtils.h"
#include "Eagle/Utils/Utils.h"

namespace Eagle
{
	ScopedDataBuffer Screenshot::Read(const Ref<Image>& image)
	{
		if (!image || image->GetFormat() != ImageFormat::R8G8B8A8_UNorm || !image->HasUsage(ImageUsage::TransferSrc))
		{
			EG_CORE_ERROR("[Screenshot] Only R8G8B8A8_UNorm images that can be copied from can be read");
			return {};
		}

		ScopedDataBuffer pixels(CalculateImageMemorySize(image->GetFormat(), image->GetSize()));

		// The render thread executes it after the frames that are being rendered
		RenderManager::ExecuteOnRenderThread([&image, &pixels]()
		{
			const ImageLayout layout = image->GetLayout();
			image->Read(pixels.Data(), layout, layout);
		});
		return pixels;
	}

	ScopedDataBuffer Screenshot::Downscale(DataBuffer pixels, glm::uvec2 srcSize, glm::uvec2 size)
	{
		// The centered part of the source with the aspect ratio of `size`
		glm::vec2 cropSize = glm::vec2(srcSize);
		if (cropSize.x * size.y > cropSize.y * size.x)
			cropSize.x = cropSize.y * float(size.x) / float(size.y);
		else
			cropSize.y = cropSize.x * float(size.y) / float(size.x);
		const glm::vec2 cropMin = (glm::vec2(srcSize) - cropSize) * 0.5f;
		const glm::vec2 scale = cropSize / glm::vec2(size); // Source pixels per pixel

		// The range of source pixels covered by a pixel
		auto getRange = [](uint32_t i, float min, float scale, uint32_t srcSize)
		{
			const uint32_t begin = glm::min(uint32_t(min + float(i) * scale), srcSize - 1u);
			const uint32_t end = glm::clamp(uint32_t(min + float(i + 1u) * scale), begin + 1u, srcSize);
			return glm::uvec2(begin, end);
		};

		ScopedDataBuffer result(size_t(size.x) * size.y * 4u);
		const uint8_t* src = (const uint8_t*)pixels.Data;
		uint8_t* dst = (uint8_t*)result.Data();
		for (uint32_t y = 0; y < size.y; ++y)
		{
			const glm::uvec2 rows = getRange(y, cropMin.y, scale.y, srcSize.y);
			for (uint32_t x = 0; x < size.x; ++x)
			{
				const glm::uvec2 columns = getRange(x, cropMin.x, scale.x, srcSize.x);

				glm::uvec4 sum(0u);
				for (uint32_t sy = rows.x; sy < rows.y; ++sy)
				{
					const uint8_t* row = src + (size_t(sy) * srcSize.x) * 4u;
					for (uint32_t sx = columns.x; sx < columns.y; ++sx)
						sum += glm::uvec4(row[sx * 4u], row[sx * 4u + 1u], row[sx * 4u + 2u], row[sx * 4u + 3u]);
				}

				const uint32_t count = (rows.y - rows.x) * (columns.y - columns.x);
				const glm::uvec4 average = (sum + count / 2u) / count;
				uint8_t* pixel = dst + (size_t(y) * size.x + x) * 4u;
				for (int i = 0; i < 4; ++i)
					pixel[i] = uint8_t(average[i]);
			}
		}
		return result;
	}

	bool Screenshot::SavePNG(const Path& path, DataBuffer pixels, glm::uvec2 size)
	{
		uint8_t* data = (uint8_t*)pixels.Data;
		for (size_t i = 3; i < pixels.Size; i += 4)
			data[i] = 255;

		const ScopedDataBuffer png = Utils::ToPNG(pixels, size, 4);
		if (!png)
		{
			EG_CORE_ERROR("[Screenshot] Failed to encode a PNG: {}", path);
			return false;
		}

		namespace fs = std::filesystem;
		std::error_code error;
		fs::create_directories(path.parent_path(), error);

		Path tempPath = path;
		tempPath += ".tmp";
		if (!FileSystem::Write(tempPath, png))
		{
			EG_CORE_ERROR("[Screenshot] Failed to write: {}", tempPath);
			return false;
		}

		fs::rename(tempPath, path, error);
		if (error)
		{
			EG_CORE_ERROR("[Screenshot] Failed to save `{}`: {}", path, error.message());
			fs::remove(tempPath, error);
			return false;
		}
		return true;
	}
}
