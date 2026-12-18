#include "egpch.h"
#include "AssetImporterPanel.h"
#include "ContentBrowserPanel.h"
#include "../EditorResources.h"
#include "../AssetEditors/MeshProcessingEditor.h"

#include "Eagle/Core/Application.h"
#include "Eagle/UI/UI.h"

#include <stb_image/stb_image.h>

namespace Eagle
{
	static const char* s_RootMotionHelpMsg = "Animation root motion will be used to drive the transformation of an entity\n"
		"Base Pose: use base pose root bone transform\n"
		"Anim First Frame: use root bone transform of the first animation frame";
	static const char* s_2DCommonSettingsHelpMsg = "`Is Normal Map` and `Import Alpha channel` aren't present in common settings. "
		"You can control them via per texture settings";
	static const char* s_CompressionHelpMsg = "If set to true, the engine will try to compress the image. "
		"Most of the time, medium compression is good enough. But if you see some banding/blocks, choose a higher quality, especially for normal maps.";

	static ImVec2 s_DefaultWindowSize = ImVec2(720.f, 450.f);

	static bool IsSizeKnown(glm::ivec2 size) { return size.x > 0 && size.y > 0; }

	static void LimitCubeSizes(AssetImportTextureCubeSettings& settings, glm::ivec2 sourceSize)
	{
		const uint32_t maxLayerSize = AssetTextureCube::GetMaxUsefulLayerSize(glm::uvec2(sourceSize));
		settings.LayerSize = glm::clamp(settings.LayerSize, AssetTextureCube::MinCubeSize, maxLayerSize);
		settings.PrefilterSize = glm::clamp(settings.PrefilterSize, AssetTextureCube::MinCubeSize, settings.LayerSize);
	}

	template <typename Func>
	static void FancyTreeNode(const char* label, bool bDefaultOpen, Func&& func, std::string_view helpMsg = "")
	{
		ImGui::Separator();
		if (UI::PushTreeNode(label, bDefaultOpen, true, helpMsg))
		{
			func();
			UI::PopTreeNode();
			ImGui::Separator();
		}
	}

	TextureImporterPanel::TextureImporterPanel(const std::vector<Path>& paths)
	{
		// Not pre-allocating memory for cube textures. Assumption is that there won't be much of them
		m_2DTextures.reserve(paths.size());

		for (const auto& path : paths)
		{
			const AssetType assetType = AssetImporter::GetAssetTypeByExtension(path);
			EG_CORE_ASSERT(assetType == AssetType::Texture2D || assetType == AssetType::TextureCube);
			if (assetType == AssetType::Texture2D)
			{
				auto& data = m_2DTextures.emplace_back();
				data.AssetPath = path;

				auto& settings = data.Settings;
				settings.bNormalMap = Utils::IsNormalMap(path);
				if (settings.bNormalMap)
				{
					settings.Compression = TextureCompressor::Quality::High;
				}

				int comp = 1;
				stbi_info(Utils::AsString(path).c_str(), &data.Size.x, &data.Size.y, &comp);
				settings.ImportFormat = ChannelsToAssetTexture2DFormat(comp);
			}
			else if (assetType == AssetType::TextureCube)
			{
				auto& data = m_CubeTextures.emplace_back();
				data.AssetPath = path;

				int comp = 1;
				stbi_info(Utils::AsString(path).c_str(), &data.Size.x, &data.Size.y, &comp);
				if (IsSizeKnown(data.Size))
					LimitCubeSizes(data.Settings, data.Size);
			}
		}

		if (!m_2DTextures.empty() && !m_CubeTextures.empty())
		{
			m_WindowName = "Import 2D and Cube textures";
		}
		else if (!m_2DTextures.empty())
		{
			m_WindowName = "Importing 2D textures";
		}
		else if (!m_CubeTextures.empty())
		{
			m_WindowName = "Importing Cube textures";
		}
		else
		{
			EG_CORE_ASSERT(false);
		}
	}

	bool TextureImporterPanel::OnImGuiRender(const Path& importTo, bool* pOpen)
	{
		if (m_WindowName.empty())
			return false;

		const char* windowName = m_WindowName.c_str();

		const bool bAnyPopupPresent = ImGui::IsPopupOpen(windowName, ImGuiPopupFlags_AnyPopup);
		const bool bThisOpened = ImGui::IsPopupOpen(windowName);
		if (bAnyPopupPresent && !bThisOpened)
			return false;

		bool bResult = false;

		if (*pOpen)
		{
			if (!UI::OpenModalPopup(windowName))
				return false;

			// Always center this window when appearing
			ImVec2 center = ImGui::GetMainViewport()->GetCenter();
			ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowSize(s_DefaultWindowSize, ImGuiCond_FirstUseEver);
		}

		if (ImGui::BeginPopupModal(windowName, pOpen))
		{
			if (!m_2DTextures.empty())
			{
				FancyTreeNode("Common 2D settings", true, [this]()
				{
					Render2DSettings("", m_Common2DSettings, {-1, -1}, true);
				}, s_2DCommonSettingsHelpMsg);
			}
			if (!m_CubeTextures.empty())
			{
				FancyTreeNode("Common Cube settings", true, [this]()
				{
					RenderCubeSettings("", m_CommonCubeSettings, {-1, -1});
				});
			}

			if (!m_2DTextures.empty())
			{
				FancyTreeNode("2D settings overrides", false, [this]()
				{
					for (auto& texture : m_2DTextures)
					{
						constexpr ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth;
						if (ImGui::TreeNodeEx(&texture, flags, Utils::AsString(texture.AssetPath).c_str()))
						{
							Render2DSettings(texture.AssetPath, texture.Settings, texture.Size, false, &texture.bOverride);
							ImGui::TreePop();
						}
					}
				});
			}

			if (!m_CubeTextures.empty())
			{
				FancyTreeNode("Cube settings overrides", false, [this]()
				{
					for (auto& texture : m_CubeTextures)
					{
						constexpr ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth;
						if (ImGui::TreeNodeEx(&texture, flags, Utils::AsString(texture.AssetPath).c_str()))
						{
							RenderCubeSettings(texture.AssetPath, texture.Settings, texture.Size, &texture.bOverride);
							ImGui::TreePop();
						}
					}
				});
			}

			ImGui::Separator();
			if (ImGui::Button("Cancel"))
				*pOpen = false;
			ImGui::SameLine();
			if (ImGui::Button("Import"))
			{
				std::vector<AssetImportRequest> requests;
				requests.reserve(m_2DTextures.size() + m_CubeTextures.size());
				for (const auto& texture : m_2DTextures)
				{
					AssetImportRequest& request = requests.emplace_back();
					request.PathToRaw = texture.AssetPath;
					request.Type = AssetType::Texture2D;

					AssetImportSettings& settings = request.Settings;
					settings.Texture2DSettings = texture.bOverride ? texture.Settings : m_Common2DSettings;
					settings.Texture2DSettings.bNormalMap = texture.Settings.bNormalMap; // It's always per texture

					// Limit max mips count
					if (!texture.bOverride)
					{
						const int maxMips = (int)CalculateMipCount(uint32_t(texture.Size.x), uint32_t(texture.Size.y));
						settings.Texture2DSettings.MipsCount = glm::min(uint32_t(maxMips), m_Common2DSettings.MipsCount);
					}
				}
				for (const auto& texture : m_CubeTextures)
				{
					AssetImportRequest& request = requests.emplace_back();
					request.PathToRaw = texture.AssetPath;
					request.Type = AssetType::TextureCube;
					request.Settings.TextureCubeSettings = texture.bOverride ? texture.Settings : m_CommonCubeSettings;

					// The common settings don't know the size of each texture, so they're limited here
					if (IsSizeKnown(texture.Size))
						LimitCubeSizes(request.Settings.TextureCubeSettings, texture.Size);
				}

				AssetImporter::ImportAsync(std::move(requests), importTo,
					[](const AssetImportAsyncResult& result)
					{
						if (result.Failed > 0)
							Application::Get().GetImGuiLayer()->AddMessage("At least one texture import failed. See logs for more details");
						ContentBrowserPanel::RequestRefresh();
					},
					[]() { ContentBrowserPanel::RequestRefresh(); });

				*pOpen = false;
				bResult = true;
			}
			ImGui::EndPopup();
		}

		return bResult;
	}

	void TextureImporterPanel::Render2DSettings(const Path& path, AssetImportTexture2DSettings& settings, glm::ivec2 size, bool bDrawingCommon, bool* bOverride)
	{
		UI::BeginPropertyGrid("TextureImporter");

		if (!path.empty())
			UI::Text("Path", Utils::AsString(path));
		if (size.x > 0 && size.y > 0)
			UI::Text("Size", std::to_string(size.x) + 'x' + std::to_string(size.y));
		ImGui::Separator();

		if (bOverride)
		{
			UI::Property("Override", *bOverride, "Enable if you need to override import settings for this texture");

			if ((*bOverride) == false)
			{
				UI::PushItemDisabled();
			}
		}

		constexpr int minMips = 1;
		const int maxMips = (int)CalculateMipCount(uint32_t(size.x), uint32_t(size.y));
		int mips = int(settings.MipsCount);

		UI::ComboEnum("Format", settings.ImportFormat);
		UI::ComboEnum("Filter mode", settings.FilterMode);
		UI::ComboEnum("Address mode", settings.AddressMode);
		UI::PropertySlider("Anisotropy", settings.Anisotropy, 1.f, 16.f, "The final max value will be limited by the hardware capabilities");
		if (!bDrawingCommon)
		{
			if (UI::PropertySlider("Mips", mips, minMips, maxMips))
				settings.MipsCount = uint32_t(glm::clamp(mips, minMips, maxMips));
		}
		else // We're rendering common settings, so display an input field
		{
			if (UI::PropertyDrag("Max Mips", settings.MipsCount))
				settings.MipsCount = glm::max(1u, settings.MipsCount);
		}
		UI::ComboEnum("Compression", settings.Compression, s_CompressionHelpMsg);
		if (!bDrawingCommon)
		{
			UI::Property("Is Normal Map", settings.bNormalMap, "Set to true, if the importing image is a normal map. Currently, it only affects the result if the compression is enabled");
		}

		if (bOverride && ((*bOverride) == false))
		{
			UI::PopItemDisabled();
		}

		UI::EndPropertyGrid();
	}

	void TextureImporterPanel::RenderCubeSettings(const Path& path, AssetImportTextureCubeSettings& settings, glm::ivec2 size, bool* bOverride)
	{
		UI::BeginPropertyGrid("TextureImporter");

		if (!path.empty())
			UI::Text("Path", Utils::AsString(path));
		if (size.x > 0 && size.y > 0)
			UI::Text("Size", std::to_string(size.x) + 'x' + std::to_string(size.y));
		ImGui::Separator();

		if (bOverride)
		{
			UI::Property("Override", *bOverride, "Enable if you need to override import settings for this texture");

			if ((*bOverride) == false)
			{
				UI::PushItemDisabled();
			}
		}

		UI::Property("Compress", settings.bCompress);
		UI::ComboEnum("Format", settings.ImportFormat);
		if (IsSizeKnown(size))
		{
			const uint32_t maxLayerSize = AssetTextureCube::GetMaxUsefulLayerSize(glm::uvec2(size));
			const std::string layerHelp = "Resolution of a cube side.\nLimited to " + std::to_string(maxLayerSize) + ", since the source image is " +
				std::to_string(size.x) + 'x' + std::to_string(size.y) + ". A larger side wouldn't add any detail";
			if (UI::PropertySlider("Layer Size", settings.LayerSize, int(AssetTextureCube::MinCubeSize), int(maxLayerSize), layerHelp))
				settings.LayerSize = AssetTextureCube::SnapCubeSize(settings.LayerSize, maxLayerSize);

			const std::string prefilterHelp = "The quality of IBL reflection.\nLimited to the Layer Size (" + std::to_string(settings.LayerSize) +
				"), since the reflection is generated from the cube. A larger size wouldn't add any detail";
			if (UI::PropertySlider("Prefilter Size", settings.PrefilterSize, int(AssetTextureCube::MinCubeSize), int(settings.LayerSize), prefilterHelp))
				settings.PrefilterSize = AssetTextureCube::SnapCubeSize(settings.PrefilterSize, settings.LayerSize);

			LimitCubeSizes(settings, size);
		}
		else // The common settings. Each texture is limited to the detail its source has on import
		{
			if (UI::PropertyDrag("Layer Size", settings.LayerSize, 16.f, 32, 0, "Resolution of a cube side.\n"
				"It's limited for each texture to the detail of its source image. A larger side wouldn't add any detail"))
				settings.LayerSize = glm::clamp(settings.LayerSize, AssetTextureCube::MinCubeSize, AssetTextureCube::MaxCubeSize);
			if (UI::PropertyDrag("Prefilter Size", settings.PrefilterSize, 16.f, 32, 0, "The quality of IBL reflection.\n"
				"It's limited for each texture to its Layer Size, since the reflection is generated from the cube"))
				settings.PrefilterSize = glm::clamp(settings.PrefilterSize, AssetTextureCube::MinCubeSize, AssetTextureCube::MaxCubeSize);
		}

		if (bOverride && ((*bOverride) == false))
		{
			UI::PopItemDisabled();
		}

		UI::EndPropertyGrid();
	}

	MeshImporterPanel::MeshImporterPanel(const std::vector<Path>& paths)
	{
		for (const auto& path : paths)
		{
			const AssetType assetType = AssetImporter::GetAssetTypeByExtension(path);
			EG_CORE_ASSERT(assetType == AssetType::StaticMesh || assetType == AssetType::StaticMesh);

			auto& data = m_Meshes.emplace_back();
			data.AssetPath = path;
		}
	}

	bool MeshImporterPanel::OnImGuiRender(const Path& importTo, bool* pOpen)
	{
		if (m_Meshes.empty())
			return false;

		const char* windowName = "Import a mesh";

		const bool bAnyPopupPresent = ImGui::IsPopupOpen(windowName, ImGuiPopupFlags_AnyPopup);
		const bool bThisOpened = ImGui::IsPopupOpen(windowName);
		if (bAnyPopupPresent && !bThisOpened)
			return false;

		bool bResult = false;

		if (*pOpen)
		{
			if (!UI::OpenModalPopup(windowName))
				return false;

			// Always center this window when appearing
			ImVec2 center = ImGui::GetMainViewport()->GetCenter();
			ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowSize(s_DefaultWindowSize, ImGuiCond_FirstUseEver);
		}

		if (ImGui::BeginPopupModal(windowName, pOpen))
		{
			FancyTreeNode("Import settings", true, [this]()
			{
				RenderSettings("", m_CommonSettings, m_AsSkeletal);
			});

			FancyTreeNode("Per-mesh file import settings overrides", false, [this]()
			{
				for (auto& mesh : m_Meshes)
				{
					constexpr ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
						ImGuiTreeNodeFlags_SpanAvailWidth;

					if (ImGui::TreeNodeEx(&mesh, flags, Utils::AsString(mesh.AssetPath).c_str()))
					{
						RenderSettings(mesh.AssetPath, mesh.Settings, mesh.bSkeletal, &mesh.bOverride);
						ImGui::TreePop();
					}
				}
			});

			ImGui::Separator();
			if (ImGui::Button("Cancel"))
				*pOpen = false;
			ImGui::SameLine();

			// Always can create if not a skeletal. Can't create if importing only animations and a skeletal is not selected
			const bool bCanCreate = !m_AsSkeletal || !m_CommonSettings.bOnlyImportAnimations || m_CommonSettings.AnimationSettings.Skeletal;
			if (!bCanCreate)
				UI::PushItemDisabled();

			if (ImGui::Button("Import"))
			{
				bool bAnyInvalid = false;
				std::vector<AssetImportRequest> requests;
				requests.reserve(m_Meshes.size());
				for (const auto& mesh : m_Meshes)
				{
					const AssetImportSettings& settings = mesh.bOverride ? mesh.Settings : m_CommonSettings;
					const bool bSkeletal = mesh.bOverride ? mesh.bSkeletal : m_AsSkeletal;

					const bool bCanCreate = !bSkeletal || !settings.bOnlyImportAnimations || settings.AnimationSettings.Skeletal;
					if (!bCanCreate)
					{
						EG_CORE_ERROR("Failed to import {}: `Import Animations Only` is set but skeletal mesh is not selected for them to use!", mesh.AssetPath);
						bAnyInvalid = true;
						continue;
					}

					AssetImportRequest& request = requests.emplace_back();
					request.PathToRaw = mesh.AssetPath;
					request.Settings = settings;
					request.Type = bSkeletal ?
						settings.bOnlyImportAnimations ? AssetType::Animation : AssetType::SkeletalMesh
						: AssetType::StaticMesh;
				}

				AssetImporter::ImportAsync(std::move(requests), importTo,
					[bAnyInvalid](const AssetImportAsyncResult& result)
					{
						if (bAnyInvalid || result.Failed > 0)
							Application::Get().GetImGuiLayer()->AddMessage("At least one mesh failed to import. See logs for more details");
						ContentBrowserPanel::RequestRefresh();
					},
					[]() { ContentBrowserPanel::RequestRefresh(); });

				*pOpen = false;
				bResult = true;
			}

			if (!bCanCreate)
				UI::PopItemDisabled();

			ImGui::EndPopup();
		}

		return bResult;
	}

	static const char* s_ResetLocationHelpMsg = "Meshes normally keep the position they had "
		"within the source file, which is usually not (0, 0, 0) since they're separated from the rest of the meshes. "
		"If true, each mesh's location gets reset to zero on import. Rotation & scale are kept. Only has an effect when `Combine Meshes` is disabled.";

	void MeshImporterPanel::RenderSettings(const Path& path, AssetImportSettings& settings, bool& bSkeletal, bool* bOverride)
	{
		auto& meshSettings = settings.MeshSettings;

		UI::BeginPropertyGrid("MeshImporter");

		if (!path.empty())
			UI::Text("Path", Utils::AsString(path));

		ImGui::Separator();

		UI::Property("Combine Meshes", meshSettings.bCombineMeshes, "If true, all meshes found in the file are merged into a single mesh asset");

		if (meshSettings.bCombineMeshes)
			UI::PushItemDisabled();
		UI::Property("Reset Location", meshSettings.bResetLocation, s_ResetLocationHelpMsg);
		if (meshSettings.bCombineMeshes)
			UI::PopItemDisabled();

		// It means we're rendering common settings
		if (bOverride == nullptr)
		{
			UI::Property("Create a scene", meshSettings.bCreateScene, "If true, a scene asset will be create that contains imported mesh assets");
		}

		if (bOverride)
		{
			UI::Property("Override", *bOverride, "Enable if you need to override import settings for this mesh");

			if ((*bOverride) == false)
			{
				UI::PushItemDisabled();
			}
		}

		UI::Property("As Skeletal", bSkeletal, "Try to import as a skeletal mesh. If a mesh doesn't have bones, it'll be imported as a static mesh");
		ImGui::Separator();

		if (settings.bOnlyImportAnimations && bSkeletal)
			UI::PushItemDisabled();

		if (!bSkeletal)
			UI::PushItemDisabled();
		UI::Property("Import animations", meshSettings.bImportAnimations, "Animation assets will be imported if the mesh contains any");
		if (!bSkeletal)
			UI::PopItemDisabled();

		UI::Property("Import materials", meshSettings.bImportMaterials, "Material assets will be imported if the mesh contains any");

		if (settings.bOnlyImportAnimations && bSkeletal)
			UI::PopItemDisabled();

		ImGui::Separator();

		if (!bSkeletal)
			UI::PushItemDisabled();

		if (!meshSettings.bImportAnimations)
			UI::PushItemDisabled();

		UI::ComboEnum("Root Motion Mode", settings.AnimationSettings.RootMotionType, s_RootMotionHelpMsg);

		if (!meshSettings.bImportAnimations)
			UI::PopItemDisabled();

		UI::Property("Import animations only", settings.bOnlyImportAnimations, "Set this flag if you want only animations to be imported for the reference skeletal mesh asset)");

		{
			if (!bSkeletal || !settings.bOnlyImportAnimations)
				UI::PushItemDisabled();

			EditorResources::DrawAssetSelection("Skeletal", settings.AnimationSettings.Skeletal, "Select skeletal asset to be used for the animation");

			if (!bSkeletal || !settings.bOnlyImportAnimations)
				UI::PopItemDisabled();
		}

		if (!bSkeletal)
			UI::PopItemDisabled();

		if (bOverride && ((*bOverride) == false))
		{
			UI::PopItemDisabled();
		}

		UI::EndPropertyGrid();

		const bool bDisableProcessing = (bOverride && ((*bOverride) == false)) || (settings.bOnlyImportAnimations && bSkeletal);
		if (UI::PushTreeNode("Optimization & LODs", false, true, "Optimizes the geometry of the meshes and generates their LODs. The settings are stored in the assets, and can be changed later in the mesh editors"))
		{
			if (bDisableProcessing)
				UI::PushItemDisabled();

			UI::BeginPropertyGrid("MeshImporterProcessing");
			MeshProcessingUI::DrawSettings(meshSettings.Processing);
			UI::EndPropertyGrid();
			if (ImGui::Button("Defaults"))
				meshSettings.Processing = MeshProcessingSettings{};

			if (bDisableProcessing)
				UI::PopItemDisabled();
			UI::PopTreeNode();
		}
	}
	
	bool AnimationGraphImporterPanel::OnImGuiRender(const Path& importTo, bool* pOpen)
	{
		const char* windowName = "Create an animation graph";

		const bool bAnyPopupPresent = ImGui::IsPopupOpen(windowName, ImGuiPopupFlags_AnyPopup);
		const bool bThisOpened = ImGui::IsPopupOpen(windowName);
		if (bAnyPopupPresent && !bThisOpened)
			return false;

		bool bResult = false;

		if (*pOpen)
		{
			if (!UI::OpenModalPopup(windowName))
				return false;

			// Always center this window when appearing
			ImVec2 center = ImGui::GetMainViewport()->GetCenter();
			ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowSize(s_DefaultWindowSize, ImGuiCond_FirstUseEver);
		}

		if (ImGui::BeginPopupModal(windowName, pOpen))
		{
			UI::BeginPropertyGrid("AnimationGraphImporter");

			EditorResources::DrawAssetSelection("Skeletal", m_Mesh, "Select skeletal asset to be used for the animation graph");

			UI::EndPropertyGrid();

			ImGui::Separator();
			if (ImGui::Button("Cancel"))
				*pOpen = false;
			ImGui::SameLine();

			const bool bCanCreate = m_Mesh.operator bool();
			if (!bCanCreate)
				UI::PushItemDisabled();

			if (ImGui::Button("Create"))
			{
				AssetImporter::CreateAnimationGraph(m_Path, m_Mesh);

				*pOpen = false;
				bResult = true;
			}

			if (!bCanCreate)
				UI::PopItemDisabled();

			ImGui::EndPopup();
		}

		return bResult;
	}
	
	bool AnimationBlendSpaceImporterPanel::OnImGuiRender(const Path& importTo, bool* pOpen)
	{
		const char* windowName = "Create an animation blend space";

		const bool bAnyPopupPresent = ImGui::IsPopupOpen(windowName, ImGuiPopupFlags_AnyPopup);
		const bool bThisOpened = ImGui::IsPopupOpen(windowName);
		if (bAnyPopupPresent && !bThisOpened)
			return false;

		bool bResult = false;

		if (*pOpen)
		{
			if (!UI::OpenModalPopup(windowName))
				return false;

			// Always center this window when appearing
			ImVec2 center = ImGui::GetMainViewport()->GetCenter();
			ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowSize(s_DefaultWindowSize, ImGuiCond_FirstUseEver);
		}

		if (ImGui::BeginPopupModal(windowName, pOpen))
		{
			UI::BeginPropertyGrid("AnimationBlendSpaceImporter");

			EditorResources::DrawAssetSelection("Skeletal", m_Mesh, "Select skeletal asset to be used for the blend space");

			UI::EndPropertyGrid();

			ImGui::Separator();
			if (ImGui::Button("Cancel"))
				*pOpen = false;
			ImGui::SameLine();

			const bool bCanCreate = m_Mesh.operator bool();
			if (!bCanCreate)
				UI::PushItemDisabled();

			if (ImGui::Button("Create"))
			{
				AssetImporter::CreateAnimationBlendSpace(m_Path, m_Mesh);

				*pOpen = false;
				bResult = true;
			}

			if (!bCanCreate)
				UI::PopItemDisabled();

			ImGui::EndPopup();
		}

		return bResult;
	}
}
