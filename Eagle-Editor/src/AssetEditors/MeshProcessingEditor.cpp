#include "egpch.h"
#include "MeshProcessingEditor.h"

#include "../Undo/AssetUndo.h"
#include "../Undo/SettingsUndo.h"

#include "Eagle/Asset/Asset.h"
#include "Eagle/Classes/StaticMesh.h"
#include "Eagle/Classes/SkeletalMesh.h"
#include "Eagle/Core/Application.h"
#include "Eagle/Core/Scene.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/UI/UI.h"

namespace Eagle
{
	static const char* s_ApplyHelpMsg = "Processes the mesh's current geometry with these settings. LODs are always regenerated, but changes to LOD0 are permanent. "
		"For example, disabling 'Filter Triangles' and applying again doesn't bring back the removed triangles. "
		"To start from the original geometry, save the asset and reload it from its source file (Content Browser -> Reload the asset). It's then processed with the saved settings.";
	
	namespace MeshProcessingUI
	{
		bool DrawSettings(MeshProcessingSettings& settings)
		{
			bool bChanged = false;

			bChanged |= UI::Property("Filter Triangles", settings.bFilterTriangles,
				"Removes degenerate triangles, and duplicate triangles of the same material. Duplicates with an opposite winding are kept, since they can be required for double-sided geometry");
			bChanged |= UI::Property("Optimize Vertex Cache", settings.bOptimizeVertexCache,
				"Reorders triangles to reduce the number of vertex shader invocations");

			if (!settings.bOptimizeVertexCache)
				UI::PushItemDisabled();
			bChanged |= UI::Property("Optimize Overdraw", settings.bOptimizeOverdraw,
				"Reorders triangles to reduce overdraw. Requires `Optimize Vertex Cache`. "
				"Safe for translucent materials. Their closest fragments of each pixel are sorted (see `Transparency Layers` of the renderer). Only the fragments behind them are blended in the order of triangles");
			if (!settings.bOptimizeOverdraw)
				UI::PushItemDisabled();
			bChanged |= UI::PropertyDrag("Overdraw Threshold", settings.OverdrawThreshold, 0.01f, 1.f, 3.f,
				"How much the overdraw optimization can degrade the vertex cache efficiency to reduce overdraw. 1.05 - up to 5%");
			if (!settings.bOptimizeOverdraw)
				UI::PopItemDisabled();
			if (!settings.bOptimizeVertexCache)
				UI::PopItemDisabled();

			bChanged |= UI::Property("Optimize Vertex Fetch", settings.bOptimizeVertexFetch,
				"Reorders vertices to improve the locality of vertex fetches, and removes unused vertices. "
				"The vertices of the less detailed LODs are placed first, so that they use a smaller range of the vertex buffer");

			bChanged |= UI::PropertySlider("LOD Count", settings.LODCount, 0, (int)MeshProcessingSettings::MaxLODCount,
				"The number of generated LODs, not counting LOD0. 0 - no LODs. LODs are generated from LOD0, and they share its vertices. "
				"Fewer LODs can be generated if the mesh can't be simplified further within `LOD Max Error`");

			if (settings.LODCount == 0)
				UI::PushItemDisabled();
			bChanged |= UI::PropertySlider("LOD Triangle Ratio", settings.LODTriangleRatio, 0.05f, 0.95f,
				"The target number of triangles of each LOD relative to the previous one");
			bChanged |= UI::PropertyDrag("LOD Max Error", settings.LODMaxError, 0.001f, 0.0001f, 1.f,
				"The maximum deviation of the least detailed LOD from LOD0, relative to the size of the mesh (0.05 - 5% of the mesh's size). LODs are only generated while they're within this limit. "
				"It doesn't affect at which distance an LOD is used. An LOD is used when its deviation is smaller than a pixel on the screen");
			bChanged |= UI::PropertyDrag("LOD Normal Weight", settings.LODNormalWeight, 0.01f, 0.f, 10.f,
				"The importance of preserving normals relative to the positions during simplification. 0 - normals are ignored");
			bChanged |= UI::Property("LOD Lock Borders", settings.bLODLockBorders,
				"Vertices on the open borders of the mesh are kept in place. Useful for meshes that are connected to other meshes (for example, modular pieces)");
			bChanged |= UI::Property("LOD Prune", settings.bLODPrune,
				"Allows to remove small disconnected parts of the mesh");
			if (settings.LODCount == 0)
				UI::PopItemDisabled();

			if (bChanged)
				settings = settings.GetValidated();

			return bChanged;
		}
	}

	namespace
	{
		template<typename MeshType>
		struct MeshState
		{
			Ref<MeshType> Mesh;

			size_t GetMemoryUsage() const
			{
				using VertexType = typename std::remove_cvref_t<decltype(Mesh->GetVertices())>::value_type;

				size_t indicesCount = 0;
				for (const MeshLOD& lod : Mesh->GetLODs())
					indicesCount += lod.GetIndicesCount();
				return sizeof(*this) + Mesh->GetVerticesCount() * sizeof(VertexType) + indicesCount * sizeof(Index);
			}

			bool operator==(const MeshState& other) const = default;
		};

		std::string FormatMemory(size_t bytes)
		{
			char buffer[64];
			std::snprintf(buffer, sizeof(buffer), "%.1f Kb", double(bytes) / 1024.0);
			return buffer;
		}
	}

	template<typename AssetType>
	MeshProcessingEditor<AssetType>::MeshProcessingEditor(const Ref<AssetType>& asset, UndoHistory& history, std::function<void()> onMeshChanged)
		: m_Asset(asset)
		, m_History(history)
		, m_OnMeshChanged(std::move(onMeshChanged))
		, m_Settings(asset->GetMesh()->GetProcessingSettings())
		, m_SettingsTracker(
			[](MeshProcessingEditor* const& editor) -> std::optional<MeshProcessingSettings> { return editor->m_Settings; },
			[](UndoHistory& history, MeshProcessingEditor* const& editor, MeshProcessingSettings&& before, MeshProcessingSettings&& after)
			{
				history.Record("Edit Mesh Processing Settings", MakeScope<ValueCommand<MeshProcessingSettings>>(std::move(before), std::move(after),
					[editor](const MeshProcessingSettings& settings) { editor->m_Settings = settings; }));
			})
	{
	}

	template<typename AssetType>
	bool MeshProcessingEditor<AssetType>::Draw(const Ref<Scene>& previewScene)
	{
		bool bChanged = false;

		ImGui::Separator();
		if (!UI::PushTreeNode("Optimization & LODs", false, true, "Optimizes the geometry of the mesh and generates its LODs"))
			return false;

		const Ref<MeshType>& mesh = m_Asset->GetMesh();

		// LOD preview
		{
			const uint32_t lodsCount = mesh->GetLODsCount();
			std::vector<std::string> options;
			options.reserve(lodsCount + 1u);
			options.emplace_back("Auto");
			for (uint32_t i = 0; i < lodsCount; ++i)
				options.push_back("LOD" + std::to_string(i));

			const uint32_t currentOption = m_PreviewLOD < 0 ? 0u : glm::min(uint32_t(m_PreviewLOD), lodsCount - 1u) + 1u;

			UI::BeginPropertyGrid("MeshProcessingPreview");
			int selected = 0;
			if (UI::Combo("Preview LOD", currentOption, options, selected, {}, "Forces an LOD in the preview. `Auto` - LODs are selected based on their size on the screen"))
			{
				m_PreviewLOD = selected - 1;
				previewScene->GetSceneRenderer()->SetForcedLOD(m_PreviewLOD);
			}
			UI::EndPropertyGrid();
		}

		DrawLODs();

		// Settings
		ImGui::Separator();
		m_SettingsTracker.BeginFrame(&m_History, this);
		UI::BeginPropertyGrid("MeshProcessingSettings");
		MeshProcessingUI::DrawSettings(m_Settings);
		UI::EndPropertyGrid();

		const bool bSameSettings = m_Settings == mesh->GetProcessingSettings();
		if (bSameSettings)
			UI::PushItemDisabled();
		if (ImGui::Button("Apply"))
			bChanged = Apply();
		if (bSameSettings)
			UI::PopItemDisabled();
		ImGui::SameLine();

		UI::HelpMarker(s_ApplyHelpMsg);

		ImGui::SameLine();
		if (ImGui::Button("Revert"))
			m_Settings = mesh->GetProcessingSettings();
		UI::Tooltip("Sets the settings to the ones the current geometry was processed with");

		ImGui::SameLine();
		if (ImGui::Button("Defaults"))
			m_Settings = MeshProcessingSettings{};

		DrawReport();

		UI::PopTreeNode();
		return bChanged;
	}

	template<typename AssetType>
	bool MeshProcessingEditor<AssetType>::Apply()
	{
		m_History.FlushPendingEdits();

		const Ref<MeshType> before = m_Asset->GetMesh();
		Ref<MeshType> after = MeshProcessing::Process(before, m_Settings);
		if (!after)
		{
			Application::Get().GetImGuiLayer()->AddMessage("Failed to process the mesh. Its geometry is invalid");
			return false;
		}

		m_Asset->SetMesh(after);

		m_History.Record("Apply Mesh Processing", MakeScope<AssetStateCommand<AssetType, MeshState<MeshType>>>(m_Asset, MeshState<MeshType>{ before }, MeshState<MeshType>{ after },
			[this](const Ref<AssetType>& asset, const MeshState<MeshType>& state)
			{
				asset->SetMesh(state.Mesh);
				m_OnMeshChanged();
			}));

		m_OnMeshChanged();
		return true;
	}

	template<typename AssetType>
	void MeshProcessingEditor<AssetType>::DrawLODs()
	{
		const Ref<MeshType>& mesh = m_Asset->GetMesh();
		const auto& lods = mesh->GetLODs();

		constexpr ImGuiTableFlags tableFlags = ImGuiTableFlags_BordersV | ImGuiTableFlags_BordersOuterH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame;
		if (!ImGui::BeginTable("##MeshLODs", 3, tableFlags))
			return;

		ImGui::TableSetupColumn("LOD");
		ImGui::TableSetupColumn("Triangles");
		ImGui::TableSetupColumn("Error");
		ImGui::TableHeadersRow();

		for (size_t lod = 0; lod < lods.size(); ++lod)
		{
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::Text("LOD%zu", lod);
			ImGui::TableNextColumn();
			ImGui::Text("%zu", lods[lod].GetIndicesCount() / 3);
			ImGui::TableNextColumn();
			ImGui::Text("%g", lods[lod].Error);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("The maximum deviation from LOD0, in the units of the mesh");
		}

		ImGui::EndTable();
	}

	template<typename AssetType>
	void MeshProcessingEditor<AssetType>::DrawReport()
	{
		const Ref<MeshType>& mesh = m_Asset->GetMesh();

		ImGui::SameLine();
		if (ImGui::Button("Analyze"))
		{
			m_Report = MeshProcessing::Analyze(*mesh);
			m_ReportMesh = mesh;
		}
		UI::Tooltip("Measures the efficiency of each LOD. Can take a while for big meshes, since overdraw is measured by rasterizing them");

		// The report of a mesh that was replaced is outdated
		if (!m_Report || m_ReportMesh.lock() != mesh)
			return;

		const MeshAnalysisReport& report = *m_Report;
		ImGui::Text("Vertices: %u (%s). Indices of all LODs: %s", report.VerticesCount, FormatMemory(report.VerticesMemory).c_str(), FormatMemory(report.IndicesMemory).c_str());

		struct Column
		{
			const char* Name;
			const char* Tooltip;
		};
		static constexpr Column s_Columns[] =
		{
			{ "LOD", nullptr },
			{ "Triangles", nullptr },
			{ "Vertices", "Vertices used by the LOD" },
			{ "Error %", "The maximum deviation from LOD0, relative to the size of the mesh" },
			{ "ACMR", "Vertex shader invocations per triangle. Lower is better: 0.5 (best) - 3 (worst)" },
			{ "ATVR", "Vertex shader invocations per vertex. Lower is better: 1 (best) - 6 (worst)" },
			{ "Overfetch", "Fetched vertex data relative to the vertex data the LOD uses. Lower is better, 1 is the best" },
			{ "Overdraw", "Shaded pixels relative to the covered pixels (measured from several directions). Lower is better, 1 is the best" },
		};
		constexpr int columnsCount = (int)std::size(s_Columns);

		constexpr ImGuiTableFlags tableFlags = ImGuiTableFlags_BordersV | ImGuiTableFlags_BordersOuterH | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchSame;
		if (!ImGui::BeginTable("##MeshAnalysis", columnsCount, tableFlags))
			return;

		for (const Column& column : s_Columns)
			ImGui::TableSetupColumn(column.Name);

		// Headers are submitted manually to show their tooltips
		ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
		for (int column = 0; column < columnsCount; ++column)
		{
			ImGui::TableSetColumnIndex(column);
			ImGui::TableHeader(s_Columns[column].Name);
			if (s_Columns[column].Tooltip && ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", s_Columns[column].Tooltip);
		}

		for (size_t lod = 0; lod < report.LODs.size(); ++lod)
		{
			const MeshLODStatistics& stats = report.LODs[lod];

			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::Text("LOD%zu", lod);
			ImGui::TableNextColumn();
			ImGui::Text("%u", stats.Triangles);
			ImGui::TableNextColumn();
			ImGui::Text("%u", stats.Vertices);
			ImGui::TableNextColumn();
			ImGui::Text("%.2f", stats.RelativeError * 100.f);
			ImGui::TableNextColumn();
			ImGui::Text("%.3f", stats.ACMR);
			ImGui::TableNextColumn();
			ImGui::Text("%.3f", stats.ATVR);
			ImGui::TableNextColumn();
			ImGui::Text("%.3f", stats.Overfetch);
			ImGui::TableNextColumn();
			ImGui::Text("%.3f", stats.Overdraw);
		}

		ImGui::EndTable();
	}

	template class MeshProcessingEditor<AssetStaticMesh>;
	template class MeshProcessingEditor<AssetSkeletalMesh>;
}
