#include "egpch.h"
#include "TextureCubeAssetEditor.h"

#include "Eagle/Asset/Asset.h"
#include "Eagle/UI/UI.h"
#include "Eagle/Utils/PlatformUtils.h"

#include <imgui_internal.h>

namespace Eagle
{
	// The slider moves in steps of 16, like the drag input it replaced
	static bool CubeSizeSlider(const char* id, int& size, int maxSize)
	{
		if (!ImGui::SliderInt(id, &size, int(AssetTextureCube::MinCubeSize), maxSize, "%d", ImGuiSliderFlags_AlwaysClamp))
			return false;

		size = int(AssetTextureCube::SnapCubeSize(uint32_t(glm::max(size, 0)), uint32_t(maxSize)));
		return true;
	}

	TextureCubeAssetEditor::TextureCubeAssetEditor(const Ref<AssetTextureCube>& asset)
		: m_Asset(asset)
		, m_EditTracker(&DescribeState)
	{
		m_LayersSize = (int)m_Asset->GetLayerSize();
		m_PrefilterSize = (int)m_Asset->GetPrefilterSize();

		m_UndoHistory.SetOnAppliedCallback([this](const UndoTransaction&, bool)
		{
			m_LayersSize = (int)m_Asset->GetLayerSize();
			m_PrefilterSize = (int)m_Asset->GetPrefilterSize();
		});
	}

	void TextureCubeAssetEditor::OnImGuiRender(bool* pOpen)
	{
		const Ref<TextureCube>& textureCube = m_Asset->GetTexture();
		const Ref<Texture2D>& textureToView = textureCube->GetTexture2D();

		DrawEditorWindow(pOpen);

		BeginPanel(GetViewportPanelName(), ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse, true);
		ImVec2 availSize = ImGui::GetContentRegionAvail();
		glm::vec2 visualizeImageSize = textureToView->GetSize();

		const float tRatio = visualizeImageSize[0] / visualizeImageSize[1];
		const float wRatio = availSize[0] / availSize[1];

		visualizeImageSize = wRatio > tRatio ? glm::vec2{ visualizeImageSize[0] * availSize[1] / visualizeImageSize[1], availSize[1] }
											 : glm::vec2{ availSize[0], visualizeImageSize[1] * availSize[0] / visualizeImageSize[0] };

		UI::Image(Cast<Texture2D>(textureToView), { visualizeImageSize[0], visualizeImageSize[1] });

		ImGui::End();

		{
			const glm::ivec2 textureSize = glm::ivec2(textureToView->GetSize());
			const std::string textureSizeString = std::to_string(textureSize.x) + "x" + std::to_string(textureSize.y);
			const int maxLayerSize = int(AssetTextureCube::GetMaxUsefulLayerSize(textureToView->GetSize()));
			// The prefilter cube is generated from the cube, so it can't have more detail than it
			const int maxPrefilterSize = glm::clamp(int(m_Asset->GetLayerSize()), int(AssetTextureCube::MinCubeSize), maxLayerSize);
			size_t gpuMemSize = textureCube->GetMemoryUsage();
			auto assetFormat = m_Asset->GetFormat();
			bool bCompress = m_Asset->IsCompressed();
			bool bChanged = false;

			BeginPanel(GetDetailsPanelName());
			m_EditTracker.BeginFrame(&m_UndoHistory, m_Asset);

			UI::BeginPropertyGrid("TextureCubeDetails");
			UI::Text("Name", Utils::AsString(m_Asset->GetPath().stem()));
			UI::Text("Type", "Texture Cube");
			AssetEditor::DrawAlwaysIncludeInGameBuilds(m_Asset);
			UI::Text("Resolution", textureSizeString);

			if (gpuMemSize < 1024)
				UI::Text("GPU memory usage (Bytes)", std::to_string(gpuMemSize), "Cube + Prefilter + Irradiance images");
			else if (gpuMemSize < 1024 * 1024)
				UI::Text("GPU memory usage (KB)", std::to_string(gpuMemSize / 1024.f), "Cube + Prefilter + Irradiance images");
			else
				UI::Text("GPU memory usage (MB)", std::to_string(gpuMemSize / 1024.f / 1024.f), "Cube + Prefilter + Irradiance images");

			if (UI::Property("Compress", bCompress))
			{
				m_Asset->SetCompressed(bCompress);
				bChanged = true;
			}
			if (UI::ComboEnum("Format", assetFormat))
			{
				m_Asset->SetFormat(assetFormat);
				bChanged = true;
			}

			{
				UI::UpdateIDBuffer("Generate Layer size");
				ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
				ImGui::Text("Layer Size");
				ImGui::SameLine();
				UI::HelpMarker("Resolution of a cube side.\nLimited to " + std::to_string(maxLayerSize) + ", since the source image is " + textureSizeString +
					". A larger side wouldn't add any detail");

				ImGui::NextColumn();

				{
					const float labelwidth = ImGui::CalcTextSize("Generate", NULL, true).x;
					const float buttonWidth = labelwidth + ImGui::GetStyle().FramePadding.x * 8.0f;
					const float width = ImGui::GetColumnWidth();
					ImGui::PushItemWidth(width - buttonWidth);
				}

				CubeSizeSlider(UI::GetIDBuffer(), m_LayersSize, maxLayerSize);

				ImGui::PopItemWidth();

				ImGui::SameLine();

				if (ImGui::Button("Generate"))
				{
					m_Asset->SetLayerSize(uint32_t(m_LayersSize));
					bChanged = true;
				}
			}

			{
				ImGui::NextColumn();
				UI::UpdateIDBuffer("Generate Prefilter size");
				ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
				ImGui::Text("Prefilter Size");
				ImGui::SameLine();
				UI::HelpMarker("The quality of IBL reflection.\nLimited to the Layer Size (" + std::to_string(maxPrefilterSize) +
					"), since the reflection is generated from the cube. A larger size wouldn't add any detail");

				ImGui::NextColumn();

				{
					const float labelwidth = ImGui::CalcTextSize("Generate", NULL, true).x;
					const float buttonWidth = labelwidth + ImGui::GetStyle().FramePadding.x * 8.0f;
					const float width = ImGui::GetColumnWidth();
					ImGui::PushItemWidth(width - buttonWidth);
				}

				CubeSizeSlider(UI::GetIDBuffer(), m_PrefilterSize, maxPrefilterSize);

				ImGui::PopItemWidth();

				ImGui::SameLine();

				ImGui::PushID(UI::GetIDBuffer());
				if (ImGui::Button("Generate"))
				{
					m_Asset->SetPrefilterSize(uint32_t(m_PrefilterSize));
					bChanged = true;
				}
				ImGui::PopID();
			}

			UI::EndPropertyGrid();

			ImGui::Separator();
			if (UI::PushTreeNode("Metadata"))
			{
				UI::BeginPropertyGrid("TextureCubeDetails");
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

			ImGui::Separator();
			ImGui::Separator();

			if (bChanged)
			{
				m_Asset->SetDirty(true);
				m_Asset->OnModified();
			}

			if (ImGui::Button("Save asset"))
				Asset::Save(m_Asset);

			ImGui::End();
			m_EditTracker.EndFrame();
		}
	}

	std::string TextureCubeAssetEditor::DescribeState(const AssetTextureCube::Settings& before, const AssetTextureCube::Settings& after)
	{
		return UndoUtils::Describe({
			{ "Format", before.Format != after.Format },
			{ "Compression", before.bCompressed != after.bCompressed },
			{ "Layer Size", before.LayerSize != after.LayerSize },
			{ "Prefilter Size", before.PrefilterSize != after.PrefilterSize },
		}, "Edit Texture Cube");
	}
}
