#include "egpch.h"
#include "VulkanAllocator.h"
#include "VulkanDevice.h"
#include "VulkanContext.h"
#include "VulkanImage.h"

namespace Eagle
{
    namespace Utils
    {
        static VmaMemoryUsage MemoryTypeToVmaUsage(MemoryType memory_type)
        {
            switch (memory_type)
            {
                case MemoryType::Gpu: return VMA_MEMORY_USAGE_GPU_ONLY;
                case MemoryType::Cpu: return VMA_MEMORY_USAGE_CPU_ONLY;
                case MemoryType::CpuToGpu: return VMA_MEMORY_USAGE_CPU_TO_GPU;
                case MemoryType::GpuToCpu: return VMA_MEMORY_USAGE_GPU_TO_CPU;
                default:
                    EG_CORE_ASSERT(!"Unknown memory type");
                    return VMA_MEMORY_USAGE_UNKNOWN;
            }
        }
    }

    struct VulkanAllocatorData
    {
        const VulkanDevice* Device;
        VmaAllocator Allocator;
        uint64_t TotalAllocatedBytes = 0;
        uint64_t TotalFreedBytes = 0;
    };

    static VulkanAllocatorData* s_AllocatorData = nullptr;
#ifdef EG_GPU_MEMORY_STATS
	static ankerl::unordered_dense::map<VmaAllocation, GPUResourceDebugData> s_Allocations;
#endif

	static std::mutex s_Mutex;

	// Note: lock the mutex before calling
	static void TrackAllocation(VmaAllocation allocation, const VmaAllocationInfo& allocationInfo, const std::string& debugName, bool bImage)
	{
#ifdef EG_GPU_MEMORY_STATS
		GPUResourceDebugData& data = s_Allocations[allocation];

		const auto& memoryProps = s_AllocatorData->Device->GetPhysicalDevice()->GetMemoryProperties();
		data.Name = debugName;
		data.Size = allocationInfo.size;
		data.HeapIndex = memoryProps.memoryTypes[allocationInfo.memoryType].heapIndex;
		data.bImage = bImage;
#endif
	}

	void VulkanAllocator::Init()
	{
		const VulkanDevice* device = VulkanContext::GetDevice();
		s_AllocatorData = new VulkanAllocatorData;
		s_AllocatorData->Device = device;

		VmaAllocatorCreateInfo ci{};
		ci.vulkanApiVersion = VulkanContext::GetVulkanAPIVersion();
		ci.physicalDevice = device->GetPhysicalDevice()->GetVulkanPhysicalDevice();
		ci.device = device->GetVulkanDevice();
		ci.instance = VulkanContext::GetInstance();
		if (device->GetPhysicalDevice()->GetSupportedFeatures().bSupportsMemoryBudget)
			ci.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;

		vmaCreateAllocator(&ci, &s_AllocatorData->Allocator);
	}

	void VulkanAllocator::Shutdown()
	{
#ifdef EG_GPU_MEMORY_STATS
		for (auto& [allocation, data] : s_Allocations)
			EG_CORE_ERROR("Vulkan: Memory leak: {}", data.Name);
		s_Allocations.clear();
#endif

		vmaDestroyAllocator(s_AllocatorData->Allocator);

		if (s_AllocatorData->TotalAllocatedBytes != s_AllocatorData->TotalFreedBytes)
		{
			EG_RENDERER_CRITICAL("[Vulkan allocator] Memory leak detected! Totally allocated bytes = {0}; Totally freed bytes = {1}",
				s_AllocatorData->TotalAllocatedBytes, s_AllocatorData->TotalFreedBytes);
		}

		delete s_AllocatorData;
		s_AllocatorData = nullptr;
	}

	VmaAllocation VulkanAllocator::AllocateBuffer(const VkBufferCreateInfo* bufferCI, MemoryType usage, const std::string& debugName, VkBuffer* outBuffer)
	{
		VmaAllocationCreateInfo ci{};
		ci.usage = Utils::MemoryTypeToVmaUsage(usage);

		std::scoped_lock lock(s_Mutex);
		VmaAllocation allocation;
		vmaCreateBuffer(s_AllocatorData->Allocator, bufferCI, &ci, outBuffer, &allocation, nullptr);

		VmaAllocationInfo allocationInfo{};
		vmaGetAllocationInfo(s_AllocatorData->Allocator, allocation, &allocationInfo);
		s_AllocatorData->TotalAllocatedBytes += allocationInfo.size;
		TrackAllocation(allocation, allocationInfo, debugName, false);

		return allocation;
	}

	VmaAllocation VulkanAllocator::AllocateImage(const VkImageCreateInfo* imageCI, MemoryType usage, const std::string& debugName, VkImage* outImage)
	{
		VmaAllocationCreateInfo ci{};
		ci.usage = Utils::MemoryTypeToVmaUsage(usage);

		std::scoped_lock lock(s_Mutex);
		VmaAllocation allocation;
		vmaCreateImage(s_AllocatorData->Allocator, imageCI, &ci, outImage, &allocation, nullptr);

		VmaAllocationInfo allocationInfo{};
		vmaGetAllocationInfo(s_AllocatorData->Allocator, allocation, &allocationInfo);
		s_AllocatorData->TotalAllocatedBytes += allocationInfo.size;
		TrackAllocation(allocation, allocationInfo, debugName, true);

		return allocation;
	}

	void VulkanAllocator::DestroyImage(VkImage image, VmaAllocation allocation)
	{
		std::scoped_lock lock(s_Mutex);
		VmaAllocationInfo allocationInfo{};
		vmaGetAllocationInfo(s_AllocatorData->Allocator, allocation, &allocationInfo);
		s_AllocatorData->TotalFreedBytes += allocationInfo.size;

		vmaDestroyImage(s_AllocatorData->Allocator, image, allocation);
#ifdef EG_GPU_MEMORY_STATS
		s_Allocations.erase(allocation);
#endif
	}

	void VulkanAllocator::DestroyBuffer(VkBuffer buffer, VmaAllocation allocation)
	{
		std::scoped_lock lock(s_Mutex);
		VmaAllocationInfo allocationInfo{};
		vmaGetAllocationInfo(s_AllocatorData->Allocator, allocation, &allocationInfo);
		s_AllocatorData->TotalFreedBytes += allocationInfo.size;

		vmaDestroyBuffer(s_AllocatorData->Allocator, buffer, allocation);
#ifdef EG_GPU_MEMORY_STATS
		s_Allocations.erase(allocation);
#endif
	}

	bool VulkanAllocator::IsHostVisible(VmaAllocation allocation)
	{
		std::scoped_lock lock(s_Mutex);
		VmaAllocationInfo allocationInfo = {};
		vmaGetAllocationInfo(s_AllocatorData->Allocator, allocation, &allocationInfo);

		VkMemoryPropertyFlags memFlags = 0;
		vmaGetMemoryTypeProperties(s_AllocatorData->Allocator, allocationInfo.memoryType, &memFlags);
		return (memFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
	}

	void* VulkanAllocator::MapMemory(VmaAllocation allocation)
	{
		void* mappedMemory;
		vmaMapMemory(s_AllocatorData->Allocator, allocation, (void**)&mappedMemory);
		return mappedMemory;
	}

	void VulkanAllocator::UnmapMemory(VmaAllocation allocation)
	{
		vmaUnmapMemory(s_AllocatorData->Allocator, allocation);
	}

	void VulkanAllocator::FlushMemory(VmaAllocation allocation)
	{
		vmaFlushAllocation(s_AllocatorData->Allocator, allocation, 0, VK_WHOLE_SIZE);
	}

	GPUMemoryStats VulkanAllocator::GetStats(bool bIncludeResources)
	{
		const auto& memoryProps = s_AllocatorData->Device->GetPhysicalDevice()->GetMemoryProperties();

		GPUMemoryStats result;
		result.bBudgetSupported = s_AllocatorData->Device->GetPhysicalDevice()->GetSupportedFeatures().bSupportsMemoryBudget;
		result.Heaps.resize(memoryProps.memoryHeapCount);

		std::scoped_lock lock(s_Mutex);

		// With `VK_EXT_memory_budget`, it makes VMA fetch the current usage and budget from the driver.
		// Otherwise, they'd be updated only after a number of allocations
		static uint32_t s_FrameIndex = 0;
		s_FrameIndex = (s_FrameIndex + 1) % 1024;
		vmaSetCurrentFrameIndex(s_AllocatorData->Allocator, s_FrameIndex);

		std::vector<VmaBudget> budgets(memoryProps.memoryHeapCount);
		vmaGetHeapBudgets(s_AllocatorData->Allocator, budgets.data());
		for (uint32_t i = 0; i < memoryProps.memoryHeapCount; ++i)
		{
			GPUMemoryHeapStats& heap = result.Heaps[i];
			heap.Size = memoryProps.memoryHeaps[i].size;
			heap.Budget = budgets[i].budget;
			heap.Usage = budgets[i].usage;
			heap.BlockBytes = budgets[i].statistics.blockBytes;
			heap.AllocationBytes = budgets[i].statistics.allocationBytes;
			heap.bDeviceLocal = (memoryProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0;
		}

#ifdef EG_GPU_MEMORY_STATS
		result.bResourcesTracked = true;
		if (bIncludeResources)
		{
			result.Resources.reserve(s_Allocations.size());
			for (auto& [vma, data] : s_Allocations)
				result.Resources.push_back(data);
		}
#endif

		return result;
	}
}
