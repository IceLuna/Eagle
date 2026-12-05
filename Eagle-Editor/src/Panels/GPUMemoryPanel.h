#pragma once

#include "Eagle/Renderer/RendererUtils.h"

#include <imgui.h>

namespace Eagle
{
	// Shows how much GPU memory is used.
	// Resources are grouped by their names: '/' separates categories, and resources with the same name are shown as one row with a count.
	// Anything after '#' in a name is ignored here
	class GPUMemoryPanel
	{
	public:
		void OnImGuiRender();

		void SetOpened(bool bOpened) { m_bOpened = bOpened; }
		bool IsOpened() const { return m_bOpened; }

		static const char* GetWindowName() { return "GPU Memory"; }

	private:
		// A category, or a resource name (with all of the allocations that have it)
		struct Node
		{
			std::string Name;
			std::vector<Node> Children;
			uint64_t Size = 0; // Including the children
			uint32_t Count = 0; // Allocations, including the children
			uint32_t ImagesCount = 0;

			// Allocations with exactly this name, when it's also a category of other names (for example, "Particles" and "Particles/Emitters")
			uint64_t OwnSize = 0;
			uint32_t OwnCount = 0;
		};

		enum class SortColumn { Name, Count, Size };

		void Refresh();
		void RebuildTree();
		void SortTree(Node& node) const;

		void DrawHeaps() const;
		void DrawToolbar();
		void DrawTable();
		void DrawNode(const Node& node, bool bForceOpen) const;
		void DrawNodeColumns(uint64_t size, uint32_t count, uint32_t imagesCount) const;

	private:
		GPUMemoryStats m_Stats;
		Node m_Root;
		ImGuiTextFilter m_Filter;
		double m_LastRefreshTime = -1.0;
		float m_RefreshInterval = 0.5f; // In seconds
		int m_HeapFilter = -1; // A heap index, or -1 for all of them
		SortColumn m_SortColumn = SortColumn::Size;
		bool m_bSortAscending = false;
		bool m_bPaused = false;
		bool m_bOpened = false;
	};
}
