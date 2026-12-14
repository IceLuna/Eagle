#pragma once

#include "../Undo/EditTracker.h"
#include "Eagle/Asset/Asset.h"
#include "Eagle/Utils/MeshProcessing.h"

namespace Eagle
{
	class Scene;

	namespace MeshProcessingUI
	{
		// Must be called within a property grid.
		// Returns true if they were changed
		bool DrawSettings(MeshProcessingSettings& settings);
	}

	// The "Optimization & LODs" section of the static/skeletal mesh asset editors.
	template<typename AssetType>
	class MeshProcessingEditor
	{
	public:
		using MeshType = typename std::remove_cvref_t<decltype(std::declval<const AssetType&>().GetMesh())>::element_type;

		MeshProcessingEditor(const Ref<AssetType>& asset, UndoHistory& history, std::function<void()> onMeshChanged);

		// Should be called within the details panel of the editor, outside of a property grid.
		// @previewScene. The scene of the editor. It's used to preview LODs
		// Returns true if the asset was changed
		bool Draw(const Ref<Scene>& previewScene);

		// Should be called once per frame after the panel, whether it was drawn or not
		void EndFrame() { m_SettingsTracker.EndFrame(); }

	private:
		bool Apply();
		void DrawLODs();
		void DrawReport();

	private:
		Ref<AssetType> m_Asset;
		UndoHistory& m_History;
		std::function<void()> m_OnMeshChanged;

		MeshProcessingSettings m_Settings;
		EditTracker<MeshProcessingEditor*, MeshProcessingSettings> m_SettingsTracker;

		std::optional<MeshAnalysisReport> m_Report;
		Weak<MeshType> m_ReportMesh; // The report is only shown for the mesh it was made for
		int32_t m_PreviewLOD = -1;
	};

	extern template class MeshProcessingEditor<AssetStaticMesh>;
	extern template class MeshProcessingEditor<AssetSkeletalMesh>;
}
