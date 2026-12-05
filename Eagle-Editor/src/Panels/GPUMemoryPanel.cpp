#include "egpch.h"
#include "GPUMemoryPanel.h"

#include "Eagle/Core/Application.h"
#include "Eagle/Renderer/RendererContext.h"
#include "Eagle/UI/UI.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace Eagle
{
	namespace
	{
		constexpr ImVec4 s_DimTextColor = ImVec4(0.6f, 0.6f, 0.6f, 1.f);
		constexpr ImVec4 s_WarningColor = ImVec4(1.f, 0.8f, 0.2f, 1.f);
		constexpr ImVec4 s_NormalBarColor = ImVec4(0.26f, 0.59f, 0.98f, 1.f);
		constexpr ImVec4 s_HighBarColor = ImVec4(0.9f, 0.6f, 0.15f, 1.f); // Close to the budget
		constexpr ImVec4 s_OverBarColor = ImVec4(0.85f, 0.25f, 0.2f, 1.f); // Over the budget

		std::string FormatBytes(uint64_t bytes)
		{
			constexpr const char* units[] = { "B", "KB", "MB", "GB", "TB" };
			double value = double(bytes);
			size_t unit = 0;
			while (value >= 1024.0 && unit + 1 < std::size(units))
			{
				value /= 1024.0;
				++unit;
			}

			char buffer[32];
			if (unit == 0)
				std::snprintf(buffer, sizeof(buffer), "%llu B", (unsigned long long)bytes);
			else
				std::snprintf(buffer, sizeof(buffer), value < 10.0 ? "%.2f %s" : (value < 100.0 ? "%.1f %s" : "%.0f %s"), value, units[unit]);
			return buffer;
		}

		const char* GetHeapName(const GPUMemoryHeapStats& heap)
		{
			return heap.bDeviceLocal ? "GPU memory (VRAM)" : "Shared GPU memory (system RAM)";
		}

		// The name of a resource, without the part after '#'
		std::string_view GetStatsName(std::string_view name)
		{
			if (const size_t hash = name.find('#'); hash != std::string_view::npos)
				name = name.substr(0, hash);
			while (!name.empty() && name.back() == ' ')
				name.remove_suffix(1);
			return name.empty() ? std::string_view("Unnamed") : name;
		}
	}

	void GPUMemoryPanel::OnImGuiRender()
	{
		if (!m_bOpened)
			return;

		ImGui::SetNextWindowSize(ImVec2(640.f, 720.f), ImGuiCond_FirstUseEver);
		if (!ImGui::Begin(GetWindowName(), &m_bOpened))
		{
			ImGui::End();
			return;
		}

		const double now = ImGui::GetTime();
		if (m_LastRefreshTime < 0.0 || (!m_bPaused && now - m_LastRefreshTime >= m_RefreshInterval))
		{
			m_LastRefreshTime = now;
			Refresh();
		}

		DrawHeaps();
		ImGui::Spacing();
		DrawToolbar();
		DrawTable();

		ImGui::End();
	}

	void GPUMemoryPanel::Refresh()
	{
		m_Stats = Application::Get().GetRenderContext()->GetMemoryStats();
		if (m_HeapFilter >= int(m_Stats.Heaps.size()))
			m_HeapFilter = -1;
		RebuildTree();
	}

	void GPUMemoryPanel::RebuildTree()
	{
		m_Root = Node{};

		for (const GPUResourceDebugData& resource : m_Stats.Resources)
		{
			if (m_HeapFilter >= 0 && resource.HeapIndex != uint32_t(m_HeapFilter))
				continue;

			const std::string_view name = GetStatsName(resource.Name);
			if (m_Filter.IsActive() && !m_Filter.PassFilter(name.data(), name.data() + name.size()))
				continue;

			auto addTo = [&resource](Node& node)
			{
				node.Size += resource.Size;
				node.Count++;
				node.ImagesCount += resource.bImage ? 1u : 0u;
			};

			Node* node = &m_Root;
			addTo(*node);
			for (size_t start = 0; start <= name.size();)
			{
				size_t end = name.find('/', start);
				if (end == std::string_view::npos)
					end = name.size();
				std::string_view part = name.substr(start, end - start);
				start = end + 1;

				while (!part.empty() && part.front() == ' ')
					part.remove_prefix(1);
				while (!part.empty() && part.back() == ' ')
					part.remove_suffix(1);
				if (part.empty())
					continue; // For example, "A//B" or a trailing '/'

				auto it = std::find_if(node->Children.begin(), node->Children.end(), [part](const Node& child) { return child.Name == part; });
				if (it == node->Children.end())
				{
					node->Children.emplace_back().Name = part;
					it = node->Children.end() - 1;
				}
				node = &*it;
				addTo(*node);
			}

			// The name had nothing but separators
			if (node == &m_Root)
			{
				auto it = std::find_if(m_Root.Children.begin(), m_Root.Children.end(), [](const Node& child) { return child.Name == "Unnamed"; });
				if (it == m_Root.Children.end())
				{
					m_Root.Children.emplace_back().Name = "Unnamed";
					it = m_Root.Children.end() - 1;
				}
				node = &*it;
				addTo(*node);
			}
			node->OwnSize += resource.Size;
			node->OwnCount++;
		}

		SortTree(m_Root);
	}

	void GPUMemoryPanel::SortTree(Node& node) const
	{
		std::sort(node.Children.begin(), node.Children.end(), [this](const Node& a, const Node& b)
		{
			int order = 0;
			switch (m_SortColumn)
			{
				case SortColumn::Name: order = a.Name.compare(b.Name); break;
				case SortColumn::Count: order = a.Count == b.Count ? 0 : (a.Count < b.Count ? -1 : 1); break;
				case SortColumn::Size: order = a.Size == b.Size ? 0 : (a.Size < b.Size ? -1 : 1); break;
			}
			if (order == 0)
				return a.Name < b.Name;
			return m_bSortAscending ? order < 0 : order > 0;
		});

		for (Node& child : node.Children)
			SortTree(child);
	}

	void GPUMemoryPanel::DrawHeaps() const
	{
		for (size_t i = 0; i < m_Stats.Heaps.size(); ++i)
		{
			const GPUMemoryHeapStats& heap = m_Stats.Heaps[i];
			if (heap.Size == 0)
				continue;

			ImGui::PushID(int(i));

			const float budgetFraction = heap.Budget ? float(double(heap.Usage) / double(heap.Budget)) : 0.f;
			const ImVec4 barColor = budgetFraction > 1.f ? s_OverBarColor : (budgetFraction > 0.9f ? s_HighBarColor : s_NormalBarColor);

			ImGui::TextUnformatted(GetHeapName(heap));
			ImGui::SameLine();
			ImGui::TextColored(s_DimTextColor, "(heap %u, %s)", uint32_t(i), FormatBytes(heap.Size).c_str());

			const std::string overlay = FormatBytes(heap.Usage) + " / " + FormatBytes(heap.Budget) + " budget";
			ImGui::PushStyleColor(ImGuiCol_PlotHistogram, barColor);
			ImGui::ProgressBar(glm::clamp(budgetFraction, 0.f, 1.f), ImVec2(-FLT_MIN, 0.f), overlay.c_str());
			ImGui::PopStyleColor();

			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			{
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.f);
				ImGui::Text("Used by this process: %s", FormatBytes(heap.Usage).c_str());
				if (heap.bDeviceLocal)
				{
					const uint64_t freeInBlocks = heap.BlockBytes > heap.AllocationBytes ? heap.BlockBytes - heap.AllocationBytes : 0;
					const uint64_t other = heap.Usage > heap.BlockBytes ? heap.Usage - heap.BlockBytes : 0;
					ImGui::BulletText("Engine resources: %s", FormatBytes(heap.AllocationBytes).c_str());
					ImGui::BulletText("Free space in the allocator's blocks: %s", FormatBytes(freeInBlocks).c_str());
					ImGui::BulletText("Other (swapchain, ImGui, driver): %s", FormatBytes(other).c_str());
					ImGui::Separator();
					ImGui::TextUnformatted("Budget: how much this process can use. Past it, the driver may start moving memory out of VRAM into shared memory, which slows rendering down");
				}
				else
				{
					ImGui::Separator();
					ImGui::TextUnformatted("System RAM that the GPU reads directly. It isn't the app's RAM usage: it holds the few resources that are deliberately kept in system RAM, "
						"and VRAM contents that the driver moved out when VRAM went over its budget. If this grows while VRAM is at its budget, resources are spilling out of VRAM, "
						"which slows rendering down.");
					ImGui::Spacing();
					ImGui::TextUnformatted("Budget: the share of system RAM that the GPU can use (\"Shared GPU memory\" in the Task Manager)");
				}
				if (!m_Stats.bBudgetSupported)
				{
					ImGui::Spacing();
					ImGui::TextColored(s_WarningColor, "The GPU doesn't support VK_EXT_memory_budget, so these are estimates: "
						"the usage only counts the engine's allocator, and the budget is 80%% of the heap");
				}
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}

			ImGui::PopID();
		}
	}

	void GPUMemoryPanel::DrawToolbar()
	{
		if (!m_Stats.bResourcesTracked)
			return;

		bool bRebuild = false;

		const float comboWidth = ImGui::GetFontSize() * 12.f;
		const float filterWidth = ImGui::GetContentRegionAvail().x - comboWidth - ImGui::GetStyle().ItemSpacing.x;
		ImGui::SetNextItemWidth(glm::max(filterWidth, ImGui::GetFontSize() * 6.f));
		if (ImGui::InputTextWithHint("##Filter", "Filter (inc, -exc)", m_Filter.InputBuf, IM_ARRAYSIZE(m_Filter.InputBuf)))
		{
			m_Filter.Build();
			bRebuild = true;
		}

		ImGui::SameLine();
		ImGui::SetNextItemWidth(comboWidth);
		const std::string preview = m_HeapFilter < 0 ? std::string("All heaps") : GetHeapName(m_Stats.Heaps[m_HeapFilter]);
		if (ImGui::BeginCombo("##Heap", preview.c_str()))
		{
			if (ImGui::Selectable("All heaps", m_HeapFilter < 0))
			{
				m_HeapFilter = -1;
				bRebuild = true;
			}
			for (size_t i = 0; i < m_Stats.Heaps.size(); ++i)
			{
				if (m_Stats.Heaps[i].Size == 0)
					continue;

				const std::string label = std::string(GetHeapName(m_Stats.Heaps[i])) + " (heap " + std::to_string(i) + ")";
				if (ImGui::Selectable(label.c_str(), m_HeapFilter == int(i)))
				{
					m_HeapFilter = int(i);
					bRebuild = true;
				}
			}
			ImGui::EndCombo();
		}

		ImGui::Checkbox("Pause", &m_bPaused);
		ImGui::SetItemTooltip("Stops refreshing, so that the numbers can be read");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.f);
		ImGui::SliderFloat("Refresh interval", &m_RefreshInterval, 0.1f, 5.f, "%.1f s", ImGuiSliderFlags_AlwaysClamp);
		if (m_bPaused)
		{
			ImGui::SameLine();
			if (ImGui::Button("Refresh"))
			{
				m_LastRefreshTime = ImGui::GetTime();
				Refresh();
				bRebuild = false;
			}
		}

		if (bRebuild)
			RebuildTree();
	}

	void GPUMemoryPanel::DrawTable()
	{
		if (!m_Stats.bResourcesTracked)
		{
			ImGui::TextColored(s_WarningColor, "GPU allocations aren't tracked in this build (EG_NO_GPU_MEMORY_STATS)");
			return;
		}

		ImGui::TextColored(s_DimTextColor, "%u allocations: %s (%u images, %u buffers)", m_Root.Count, FormatBytes(m_Root.Size).c_str(),
			m_Root.ImagesCount, m_Root.Count - m_Root.ImagesCount);

		constexpr ImGuiTableFlags tableFlags = ImGuiTableFlags_BordersV | ImGuiTableFlags_BordersOuterH | ImGuiTableFlags_RowBg
			| ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable | ImGuiTableFlags_NoBordersInBody;
		if (!ImGui::BeginTable("##Resources", 4, tableFlags))
			return;

		const float fontSize = ImGui::GetFontSize();
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_NoHide);
		ImGui::TableSetupColumn("Count", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending, fontSize * 4.f);
		ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_PreferSortDescending, fontSize * 5.5f);
		ImGui::TableSetupColumn("Share", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending, fontSize * 6.f);
		ImGui::TableHeadersRow();

		if (ImGuiTableSortSpecs* sortSpecs = ImGui::TableGetSortSpecs(); sortSpecs && sortSpecs->SpecsDirty)
		{
			if (sortSpecs->SpecsCount > 0)
			{
				const ImGuiTableColumnSortSpecs& spec = sortSpecs->Specs[0];
				// Share sorts like Size, it's the same number as a percentage
				m_SortColumn = spec.ColumnIndex == 0 ? SortColumn::Name : (spec.ColumnIndex == 1 ? SortColumn::Count : SortColumn::Size);
				m_bSortAscending = spec.SortDirection == ImGuiSortDirection_Ascending;
			}
			sortSpecs->SpecsDirty = false;
			SortTree(m_Root);
		}

		// While filtering, everything that's left is shown
		const bool bForceOpen = m_Filter.IsActive();
		for (const Node& child : m_Root.Children)
			DrawNode(child, bForceOpen);

		ImGui::EndTable();
	}

	void GPUMemoryPanel::DrawNode(const Node& node, bool bForceOpen) const
	{
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::PushID(node.Name.c_str());

		const bool bLeaf = node.Children.empty();
		ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanFullWidth;
		if (bLeaf)
			flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Bullet;
		if (bForceOpen && !bLeaf)
			ImGui::SetNextItemOpen(true);

		const bool bOpened = ImGui::TreeNodeEx("##Node", flags, "%s", node.Name.c_str());
		DrawNodeColumns(node.Size, node.Count, node.ImagesCount);

		if (bOpened && !bLeaf)
		{
			for (const Node& child : node.Children)
				DrawNode(child, bForceOpen);

			// Allocations named exactly like this category
			if (node.OwnCount > 0)
			{
				ImGui::TableNextRow();
				ImGui::TableNextColumn();
				ImGui::TreeNodeEx("##Own", ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_Bullet,
					"%s (itself)", node.Name.c_str());
				DrawNodeColumns(node.OwnSize, node.OwnCount, 0u);
			}
			ImGui::TreePop();
		}

		ImGui::PopID();
	}

	void GPUMemoryPanel::DrawNodeColumns(uint64_t size, uint32_t count, uint32_t imagesCount) const
	{
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && imagesCount > 0 && imagesCount < count)
			ImGui::SetTooltip("%u images, %u buffers", imagesCount, count - imagesCount);

		ImGui::TableNextColumn();
		ImGui::Text("%u", count);

		ImGui::TableNextColumn();
		ImGui::TextUnformatted(FormatBytes(size).c_str());

		ImGui::TableNextColumn();
		const float fraction = m_Root.Size ? float(double(size) / double(m_Root.Size)) : 0.f;
		char overlay[16];
		std::snprintf(overlay, sizeof(overlay), "%.1f%%", fraction * 100.f);
		ImGui::PushStyleColor(ImGuiCol_PlotHistogram, s_NormalBarColor);
		ImGui::ProgressBar(fraction, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()), overlay);
		ImGui::PopStyleColor();
	}
}
