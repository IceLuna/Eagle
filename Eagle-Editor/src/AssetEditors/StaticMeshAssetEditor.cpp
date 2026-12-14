#include "egpch.h"
#include "StaticMeshAssetEditor.h"

#include "Eagle/Asset/Asset.h"
#include "Eagle/UI/UI.h"
#include "Eagle/Utils/PlatformUtils.h"
#include "Eagle/Components/Components.h"

namespace Eagle
{
	StaticMeshAssetEditor::StaticMeshAssetEditor(const Ref<AssetStaticMesh>& asset)
		: AssetEditor(true), m_Asset(asset)
		, m_EditTracker(&DescribeState)
		, m_ProcessingEditor(asset, m_UndoHistory, [this]() { GetCurrentScene()->SetStaticMeshesDirty(true); })
	{
		const auto& scene = GetCurrentScene();

		Entity entity = scene->CreateEntity("StaticMeshAssetEditor");
		m_Component = &entity.AddComponent<StaticMeshComponent>();
		m_Component->SetMeshAsset(m_Asset);

		auto& camera = scene->EditorCamera;
		camera.SetLocation(glm::vec3(0.f, 5.f, 15.f));
		camera.LookAt(glm::vec3(0, 0, 0));
		const glm::vec3 cameraDir = camera.GetForwardVector();

		const auto& aabb = m_Asset->GetMesh()->GetAABB();
		const glm::vec3 center = aabb.Center();
		camera.SetLocation(center - cameraDir * aabb.MaxSide() * 2.f); // Move back
		camera.LookAt(center);

		m_UndoHistory.SetOnAppliedCallback([this](const UndoTransaction&, bool)
		{
			const auto& mesh = m_Asset->GetMesh();
			for (uint32_t i = 0; i < mesh->GetMaterialSlotsCount(); ++i)
				m_Component->SetMaterialAsset(i, mesh->GetMaterialAsset(i));
		});
	}

	void StaticMeshAssetEditor::OnImGuiRender(bool* pOpen)
	{
		auto& mesh = m_Asset->GetMesh();
		const size_t verticesCount = mesh->GetVerticesCount();
		size_t indicesCount = 0;
		for (uint32_t i = 0; i < mesh->GetMaterialSlotsCount(); ++i)
			indicesCount += mesh->GetIndicesCount(i);
		bool bChanged = false;

		DrawEditorWindow(pOpen);
		BeginPanel(GetDetailsPanelName());
		m_EditTracker.BeginFrame(&m_UndoHistory, m_Asset);

		UI::BeginPropertyGrid("StaticMeshDetails");
		UI::TextWithSeparator("Data");
		UI::Text("Name", Utils::AsString(m_Asset->GetPath().stem()));
		UI::Text("Type", "Static Mesh");
		AssetEditor::DrawAlwaysIncludeInGameBuilds(m_Asset);
		UI::Text("Vertices", std::to_string(verticesCount));
		UI::Text("Indices", std::to_string(indicesCount));
		UI::Text("Vertices Mem Usage (Kb)", std::to_string(verticesCount * sizeof(Vertex) / 1024));
		UI::Text("Indices Mem Usage (Kb)", std::to_string(indicesCount * sizeof(Index) / 1024));
		UI::EndPropertyGrid();

		if (UI::PushTreeNode("Materials", true))
		{
			UI::BeginPropertyGrid("StaticMeshDetails");
			const uint32_t materialsCount = mesh->GetMaterialSlotsCount();
			for (uint32_t i = 0; i < materialsCount; ++i)
			{
				auto materialAsset = mesh->GetMaterialAsset(i);
				if (EditorResources::DrawAssetSelection("Material " + std::to_string(i), materialAsset))
				{
					mesh->SetMaterialAsset(i, materialAsset);
					m_Component->SetMaterialAsset(i, materialAsset);
					bChanged = true;
				}
			}
			UI::EndPropertyGrid();

			UI::PopTreeNode();
		}

		bChanged |= m_ProcessingEditor.Draw(GetCurrentScene());

		ImGui::Separator();
		if (UI::PushTreeNode("Metadata"))
		{
			UI::BeginPropertyGrid("StaticMeshDetails");
			const std::string path = Utils::AsString(m_Asset->GetPathToRaw());
			UI::Text("Path to raw", path);
			if (!path.empty())
				UI::Tooltip(path);
			UI::EndPropertyGrid();
			if (ImGui::Button("Change..."))
			{
				Path path = FileDialog::OpenFile(FileDialog::IMPORT_FILTER);
				if (std::filesystem::exists(path))
				{
					m_Asset->SetPathToRaw(path);
					bChanged = true;
				}
			}

			UI::PopTreeNode();
		}

		if (bChanged)
		{
			m_Asset->SetDirty(true);
			m_Asset->OnModified();
		}

		ImGui::Separator();
		ImGui::Separator();
		if (ImGui::Button("Save asset"))
			Asset::Save(m_Asset);

		ImGui::End();
		m_EditTracker.EndFrame();
		m_ProcessingEditor.EndFrame();

		DrawViewport(false);
	}

	std::string StaticMeshAssetEditor::DescribeState(const AssetStaticMesh::Settings& before, const AssetStaticMesh::Settings& after)
	{
		return "Edit Materials";
	}
}
