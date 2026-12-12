#include "egpch.h"
#include "ContentBrowserPanel.h"
#include "../EditorLayer.h"
#include "../EditorResources.h"

#include "Eagle/Core/Project.h"
#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Asset/AssetImporter.h"
#include "Eagle/Utils/PlatformUtils.h"
#include "Eagle/Utils/ThumbnailCache.h"
#include "Eagle/UI/UI.h"
#include "Eagle/UI/Editors/BehaviorGraphEditor.h"

#include "Eagle/Debug/CPUTimings.h"

#include "../AssetEditors/Texture2DAssetEditor.h"
#include "../AssetEditors/TextureCubeAssetEditor.h"
#include "../AssetEditors/MaterialAssetEditor.h"
#include "../AssetEditors/PhysicsMaterialAssetEditor.h"
#include "../AssetEditors/AudioAssetEditor.h"
#include "../AssetEditors/SoundGroupAssetEditor.h"
#include "../AssetEditors/AnimationAssetEditor.h"
#include "../AssetEditors/AnimationGraphAssetEditor.h"
#include "../AssetEditors/EntityAssetEditor.h"
#include "../AssetEditors/StaticMeshAssetEditor.h"
#include "../AssetEditors/SkeletalMeshAssetEditor.h"
#include "../AssetEditors/ParticleSystemAssetEditor.h"
#include "../AssetEditors/FontAssetEditor.h"
#include "../AssetEditors/AnimationBlendSpaceAssetEditor.h"
#include "../AssetEditors/BehaviorGraphAssetEditor.h"
#include "../AssetEditors/SceneSequenceAssetEditor.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace Eagle
{
	static ContentBrowserPanel* s_Instance = nullptr;

	static const char* s_ImportTooltip = "Import a texture, mesh, animation, audio, or font";
	static const char* s_AssetTypeFilterLabel = "Filter";
	static const char* s_AssetTypeFilterPopupID = "##asset_type_filter";
	static_assert(magic_enum::enum_count<AssetType>() <= 64, "`ContentBrowserPanel::m_AssetTypeFilter` can't fit all asset types");
	static bool IsReloadableAsset(AssetType type)
	{
		switch (type)
		{
			case AssetType::Texture2D:
			case AssetType::TextureCube:
			case AssetType::StaticMesh:
			case AssetType::SkeletalMesh:
			case AssetType::Audio:
			case AssetType::Font:
			case AssetType::Animation:
				return true;
			default: return false;
		}
	}

	static bool GetAssetBorderColor(AssetType type, ImVec4& borderColor)
	{
		switch (type)
		{
		case AssetType::Texture2D:
			borderColor = ImVec4(0.75f, 0.25f, 0.25f, 1.f);
			return true;
		case AssetType::TextureCube:
			borderColor = ImVec4(0.75f, 0.25f, 0.25f, 1.f);
			return true;
		case AssetType::StaticMesh:
			borderColor = ImVec4(0.5f, 0.5f, 0.85f, 1.f);
			return true;
		case AssetType::SkeletalMesh:
			borderColor = ImVec4(0.945f, 0.64f, 0.945f, 1.f);
			return true;
		case AssetType::Audio:
			borderColor = ImVec4(0.0f, 0.68f, 1.0f, 1.f);
			return true;
		case AssetType::SoundGroup:
			borderColor = ImVec4(1.0, 0.68f, 0.0f, 1.f);
			return true;
		case AssetType::Font:
			borderColor = ImVec4(0.5f, 0.5f, 0.25f, 1.f);
			return true;
		case AssetType::Material:
			borderColor = ImVec4(0.01f, 0.85f, 0.01f, 1.f);
			return true;
		case AssetType::PhysicsMaterial:
			borderColor = ImVec4(0.78f, 0.75f, 0.5f, 1.f);
			return true;
		case AssetType::Entity:
			borderColor = ImVec4(0.25f, 0.5f, 1.f, 1.f);
			return true;
		case AssetType::Scene:
			borderColor = ImVec4(1.0f, 0.611f, 0.0f, 1.f);
			return true;
		case AssetType::Animation:
			borderColor = ImVec4(0.313f, 0.482f, 0.282f, 1.f);
			return true;
		case AssetType::AnimationGraph:
			borderColor = ImVec4(0.784f, 0.455f, 0.0f, 1.f);
			return true;
		case AssetType::ParticleSystem:
			borderColor = ImVec4(0.0f, 1.0f, 1.0f, 1.f);
			return true;
		case AssetType::AnimationBlendSpace:
			borderColor = ImVec4(1.0f, 0.658f, 0.435f, 1.f);
			return true;
		case AssetType::BehaviorGraph:
			borderColor = ImVec4(1.0f, 0.435f, 0.658f, 1.f);
			return true;
		case AssetType::SceneSequence:
			borderColor = ImVec4(0.9f, 0.85f, 0.2f, 1.f);
			return true;
		}
		return false;
	}

	static void MakeDirectoryEntry(const Path& relativePath, ContentEntry& outEntry)
	{
		outEntry.Filepath = relativePath;
		outEntry.Filename = Utils::AsString(relativePath.filename());
		outEntry.FullPathString = Utils::AsString(relativePath);
		outEntry.AssetRef.reset();
		outEntry.Type = AssetType::None;
		outEntry.bHasBorderColor = false;
		outEntry.bDirectory = true;
	}

	// Returns false if the file is not an asset, in which case it shouldn't be displayed at all.
	// Note that this filtering happens here (and not while drawing) on purpose:
	// the list clipper requires `index -> item` to be a stable 1:1 mapping
	static bool MakeFileEntry(const Path& relativePath, ContentEntry& outEntry)
	{
		Ref<Asset> asset;
		if (AssetManager::Get(relativePath, &asset) == false)
			return false;

		outEntry.Filepath = relativePath;
		outEntry.Filename = Utils::AsString(relativePath.stem());
		outEntry.FullPathString = Utils::AsString(relativePath);
		outEntry.AssetRef = asset;
		outEntry.Type = asset->GetAssetType();
		outEntry.bHasBorderColor = GetAssetBorderColor(outEntry.Type, outEntry.BorderColor);
		outEntry.bDirectory = false;
		return true;
	}

	static int32_t FindEntryIndex(const std::vector<ContentEntry>& entries, const Path& path)
	{
		if (path.empty())
			return -1;

		for (size_t i = 0; i < entries.size(); ++i)
			if (entries[i].Filepath == path)
				return int32_t(i);

		return -1;
	}

	static Path OnPasteAsset(const Path& path, const Path& destinationFolder, bool bCopy)
	{
		if (path.empty())
			return {};

		Path newFilepath;
		bool bFailed = false;

		Ref<Asset> assetToCopy;
		AssetManager::Get(path, &assetToCopy);
		if (assetToCopy)
		{
			const std::string newName = Utils::AsString(path.stem()) + (bCopy ? "_Copy" : "") + Asset::GetExtension();
			newFilepath = destinationFolder / Utils::AsPath(newName);
			if (std::filesystem::exists(newFilepath))
			{
				Application::Get().GetImGuiLayer()->AddMessage("Paste failed. File already exists");
				EG_CORE_ERROR("Paste failed. File already exists: {}", newFilepath);
				bFailed = true;
			}
			else
			{
				if (bCopy)
				{
					if (!AssetManager::Duplicate(assetToCopy, newFilepath))
					{
						Application::Get().GetImGuiLayer()->AddMessage("Copy failed. See logs for more details");
						bFailed = true;
					}
				}
				else
				{
					if (!AssetManager::Rename(assetToCopy, newFilepath))
					{
						Application::Get().GetImGuiLayer()->AddMessage("Move failed. See logs for more details");
						bFailed = true;
					}
				}
			}
		}
		else
		{
			Application::Get().GetImGuiLayer()->AddMessage("Failed to paste an asset. Didn't find an asset");
			EG_CORE_ERROR("Failed to paste an asset. Didn't find an asset at: {}", path);
			bFailed = true;
		}

		return bFailed ? Path{} : newFilepath;
	}

	ContentBrowserPanel::ContentBrowserPanel()
		: m_ProjectPath(Project::GetProjectPath())
		, m_ContentPath(Project::GetContentPath())
		, m_CurrentDirectory(m_ContentPath)
		, m_CurrentDirectoryRelative(std::filesystem::relative(m_CurrentDirectory, m_ProjectPath))
	{
		EG_CORE_ASSERT(!s_Instance);
		s_Instance = this;
		m_FolderIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/foldericon.png", "Icons/");
		m_AsteriskIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/asterisk.png", "Icons/");
		m_RefreshIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/refresh.png", "Icons/");
	}

	ContentBrowserPanel::~ContentBrowserPanel()
	{
		s_Instance = nullptr;
	}

	void ContentBrowserPanel::OnImGuiRender()
	{
		EG_CPU_TIMING_SCOPED("Content Browser");

		ImGui::Begin(GetWindowName(), nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PushID("Content Browser");

		// Save some space for the filter and refresh buttons
		const float padding = 2.0;
		const float width = ImGui::GetContentRegionAvail().x;
		const float buttonSize = ImGui::GetFrameHeight();
		const float filterButtonWidth = ImGui::CalcTextSize(s_AssetTypeFilterLabel).x + ImGui::GetStyle().FramePadding.x * 2.f;
		ImGui::SetNextItemWidth(width - filterButtonWidth - buttonSize - padding * 2.f);
		const bool bSearchInputChanged = UI::InputTextWithHint("##search", m_Search, "Search...");

		// Filter button
		{
			ImGui::SameLine(0, padding);
			DrawAssetTypeFilter();
		}

		// Refresh button
		{
			ImGui::SameLine(0, padding);
			if (UI::ImageButton(m_RefreshIcon, ImVec2(buttonSize, buttonSize) - ImGui::GetStyle().FramePadding * 2))
				m_RefreshBrowser = true;
		}

		if (m_bShowInputName)
		{
			const char* hint = m_InputState == InputNameState::NewFolder ? "Folder name" :
				m_InputState == InputNameState::AssetRename ? "New asset name" : "";
			UI::ButtonType pressedButton = UI::InputPopup("Eagle Editor", hint, m_PopupInput);
			if (pressedButton != UI::ButtonType::None)
			{
				if (pressedButton == UI::ButtonType::OK)
				{
					if (m_InputState == InputNameState::NewFolder)
					{
						const size_t size = m_PopupInput.size() + 1;
						const char* buf_end = NULL;
						ImWchar* wData = new ImWchar[size];
						ImTextStrFromUtf8(wData, int(size), m_PopupInput.c_str(), NULL, &buf_end);
						Path newPath = m_CurrentDirectory / Path((const char16_t*)wData);
						delete[] wData;
						if (std::filesystem::create_directory(newPath))
							SetSelected(std::filesystem::relative(newPath, m_ProjectPath), true);
					}
					else if (m_InputState == InputNameState::AssetRename)
					{
						const Path newFilepath = m_CurrentDirectoryRelative / Utils::AsPath(m_PopupInput + Asset::GetExtension());
						if (std::filesystem::exists(newFilepath))
						{
							Application::Get().GetImGuiLayer()->AddMessage("Rename failed. File already exists");
							EG_CORE_ERROR("Rename failed. File already exists: {}", newFilepath);
						}
						else if (AssetManager::Rename(m_AssetToRename, newFilepath))
						{
							SetSelected(newFilepath, true);
						}
						m_AssetToRename.reset();
					}
					m_RefreshBrowser = true;
				}
				CloseInputField();
			}
		}
		if (m_ShowDeleteConfirmation)
		{
			if (auto button = UI::ShowMessage("Eagle Editor", m_DeleteConfirmationMessage, UI::ButtonType::OK | UI::ButtonType::Cancel); button != UI::ButtonType::None)
			{
				if (button == UI::ButtonType::OK)
				{
					if (m_AssetToDelete)
					{
						AssetManager::Delete(m_AssetToDelete);
						m_AssetToDelete.reset();
					}
					else if (!m_FolderToDelete.empty())
					{
						// Delete assets
						for (auto& dir : std::filesystem::recursive_directory_iterator(m_FolderToDelete))
						{
							const auto& path = dir.path();
							if (!dir.is_directory())
							{
								Ref<Asset> asset;
								if (AssetManager::Get(path, &asset))
								{
									AssetManager::Delete(asset);
								}
							}
						}
						std::filesystem::remove_all(m_FolderToDelete); // Delete folder & its content
						m_FolderToDelete.clear();
					}
					m_RefreshBrowser = true;
				}
				m_ShowDeleteConfirmation = false;
			}
		}

		ImVec2 size = ImGui::GetContentRegionAvail();
		m_ColumnWidth = ThumbnailCache::GetThumbnailSize().x + GImGui->Style.FramePadding.x * 2.f + 1.f;
		const int columns = glm::max(1, int(size[0] / m_ColumnWidth));
		m_ContentBrowserHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);

		// Drawing Path-History buttons on top.
		ImGui::Separator();
		{
			{
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.45f, 0.f, 1.f));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.f, 0.7f, 0.f, 1.f));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.f, 0.35f, 0.f, 1.f));

				if (ImGui::Button("Add asset"))
					m_DrawAddPanel = true;

				ImGui::PopStyleColor(3);

				ImGui::SameLine();
			}
			DrawPathHistory();
		}
		ImGui::Separator();

		// Sets `m_RefreshBrowser` when the OS reports that the current directory was modified,
		// so that the directory is never rescanned just because time passed
		UpdateDirectoryWatcher();

		if (!m_Search.empty() || m_AssetTypeFilter)
		{
			if (bSearchInputChanged || m_RefreshBrowser)
			{
				m_SearchEntries.clear();
				GetSearchingContent(m_Search, m_SearchEntries);
				m_RefreshBrowser = false;
			}
			DrawContent(m_SearchEntries, columns, true);
		}
		else
		{
			if (m_RefreshBrowser)
			{
				RefreshContentInfo();
				m_RefreshBrowser = false;
			}
			DrawContent(m_Entries, columns);
		}

		ImGui::PopID();

		auto& editorLayer = *EditorLayer::Get();
		m_ShowSaveScenePopup = m_ShowSaveScenePopup && editorLayer.GetEditorState() == EditorState::Edit;

		if (m_ShowSaveScenePopup)
		{
			if (const auto& openedScene = editorLayer.GetOpenedSceneAsset(); !openedScene || openedScene->IsDirty())
			{
				UI::ButtonType result = UI::ShowMessage("Eagle Editor", "Do you want to save the current scene?", UI::ButtonType::YesNoCancel);
				if (result != UI::ButtonType::None)
				{
					if (result == UI::ButtonType::Yes)
					{
						if (editorLayer.SaveScene()) // Open a new scene only if the old scene was successfully saved
							editorLayer.OpenScene(m_SceneToOpen);
						m_ShowSaveScenePopup = false;
					}
					else if (result == UI::ButtonType::No)
					{
						editorLayer.OpenScene(m_SceneToOpen);
						m_ShowSaveScenePopup = false;
					}
					else if (result == UI::ButtonType::Cancel)
						m_ShowSaveScenePopup = false;

					m_SceneToOpen.reset();
				}
			}
			else
			{
				editorLayer.OpenScene(m_SceneToOpen);
				m_ShowSaveScenePopup = false;
			}
		}

		HandleAddPanel();

		if (m_DrawTextureImporter)
			m_RefreshBrowser |= m_TextureImporter.OnImGuiRender(m_CurrentDirectoryRelative, &m_DrawTextureImporter);

		if (m_DrawMeshImporter)
			m_RefreshBrowser |= m_MeshImporter.OnImGuiRender(m_CurrentDirectoryRelative, &m_DrawMeshImporter);

		if (m_DrawAnimationGraphImporter)
			m_RefreshBrowser |= m_AnimationGraphImporter.OnImGuiRender(m_CurrentDirectoryRelative, &m_DrawAnimationGraphImporter);

		if (m_DrawAnimationBlendSpaceImporter)
			m_RefreshBrowser |= m_AnimationBlendSpaceImporter.OnImGuiRender(m_CurrentDirectoryRelative, &m_DrawAnimationBlendSpaceImporter);

		ImGui::End();
	}

	void ContentBrowserPanel::RefreshContentInfo()
	{
		m_Entries.clear();

		// If dir is not there anymore, reset to content dir and clear history
		if (!std::filesystem::exists(m_CurrentDirectory))
		{
			m_CurrentDirectory = m_ContentPath;
			m_CurrentDirectoryRelative = std::filesystem::relative(m_CurrentDirectory, m_ProjectPath);
			m_BackHistory.clear();
			m_ForwardHistory.clear();
		}

		const Path& projectPath = Project::GetProjectPath();

		// Directories are drawn first, so they go into `m_Entries` right away while files are gathered
		// separately and appended afterwards
		m_FileEntries.clear();

		ContentEntry entry;
		for (auto& dir : std::filesystem::directory_iterator(m_CurrentDirectory))
		{
			const Path relativePath = std::filesystem::relative(dir.path(), projectPath);

			if (dir.is_directory())
			{
				MakeDirectoryEntry(relativePath, entry);
				m_Entries.push_back(entry);
			}
			else if (MakeFileEntry(relativePath, entry)) // Non-assets are ignored
			{
				m_FileEntries.push_back(entry);
			}
		}

		m_Entries.insert(m_Entries.end(), m_FileEntries.begin(), m_FileEntries.end());
	}

	void ContentBrowserPanel::UpdateDirectoryWatcher()
	{
		// A single file write produces several notifications, and refreshing in the middle of one would pick up
		// a half-written asset. So the refresh is delayed until the reported changes settle down
		constexpr float s_RefreshDelay = 0.15f;

		// Only used when the directory can't be watched (a network/removable drive, missing permissions, ...)
		constexpr float s_PollingInterval = 0.5f;

		const float dt = ImGui::GetIO().DeltaTime;

		// (Re)create the watcher whenever the displayed directory changes
		if (m_WatchedDirectory != m_CurrentDirectory)
		{
			m_WatchedDirectory = m_CurrentDirectory;
			m_PendingRefreshTimer = 0.f;
			m_TimeSinceContentRefresh = 0.f;
			m_RefreshBrowser = true;

			// `m_CurrentDirectory` can be relative (it's resolved against the working directory everywhere else),
			// while the watcher needs a real directory to open
			m_DirectoryWatcher.reset();
			if (std::filesystem::is_directory(m_CurrentDirectory))
				m_DirectoryWatcher = FileWatcher::Create(std::filesystem::absolute(m_CurrentDirectory), false);
		}

		if (m_DirectoryWatcher)
		{
			if (m_DirectoryWatcher->HasChanges())
			{
				m_DirectoryWatcher->ClearEvents();
				m_PendingRefreshTimer = s_RefreshDelay;
			}

			if (m_PendingRefreshTimer > 0.f)
			{
				m_PendingRefreshTimer -= dt;
				if (m_PendingRefreshTimer <= 0.f)
				{
					m_PendingRefreshTimer = 0.f;
					m_RefreshBrowser = true;
				}
			}
			return;
		}

		// No watcher, fall back to polling while the panel is hovered
		m_TimeSinceContentRefresh += dt;
		if (m_ContentBrowserHovered && m_TimeSinceContentRefresh >= s_PollingInterval)
		{
			m_TimeSinceContentRefresh = 0.f;
			m_RefreshBrowser = true;
		}
	}

	void ContentBrowserPanel::RequestRefresh()
	{
		if (s_Instance)
			s_Instance->m_RefreshBrowser = true;
	}

	bool ContentBrowserPanel::HandleImport()
	{
		bool bCreatedAsset = false;

		std::vector<Path> paths = FileDialog::OpenFileMultiselect(FileDialog::IMPORT_FILTER);
		if (!paths.empty())
		{
			std::vector<Path> textures;
			std::vector<Path> meshes;
			std::vector<Path> others;
			for (auto& path : paths)
			{
				const AssetType assetType = AssetImporter::GetAssetTypeByExtension(path);
				if (assetType == AssetType::Texture2D || assetType == AssetType::TextureCube)
				{
					textures.emplace_back(std::move(path));
				}
				else if (assetType == AssetType::StaticMesh || assetType == AssetType::SkeletalMesh)
				{
					meshes.emplace_back(std::move(path));
				}
				else
				{
					others.emplace_back(std::move(path));
				}
			}

			if (!textures.empty())
			{
				m_TextureImporter = TextureImporterPanel(textures);
				m_DrawAddPanel = false;
				m_DrawTextureImporter = true;
			}
			if (!meshes.empty())
			{
				m_MeshImporter = MeshImporterPanel(meshes);
				m_DrawAddPanel = false;
				m_DrawMeshImporter = true;
			}

			if (!others.empty())
			{
				std::vector<AssetImportRequest> requests;
				requests.reserve(others.size());
				for (auto& path : others)
					requests.emplace_back().PathToRaw = std::move(path);

				// Imported in background. The browser is refreshed as soon as each file is done
				AssetImporter::ImportAsync(std::move(requests), m_CurrentDirectoryRelative,
					[](const AssetImportAsyncResult& result)
					{
						if (result.Failed > 0)
							Application::Get().GetImGuiLayer()->AddMessage("At least one asset failed to import. See logs for more details");
						RequestRefresh();
					},
					[]() { RequestRefresh(); });
				bCreatedAsset = true;
			}
		}

		return bCreatedAsset;
	}

	void ContentBrowserPanel::HandleDragDropOnFolder(const Path& destinationFolder)
	{
		if (!ImGui::BeginDragDropTarget())
			return;

		magic_enum::enum_for_each<AssetType>([&destinationFolder, this](AssetType assetType)
		{
			if (assetType == AssetType::None)
				return;

			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GetAssetDragDropCellTag(assetType)))
			{
				const wchar_t* payload_n = (const wchar_t*)payload->Data;
				Path filepath(payload_n);

				if (Path path = OnPasteAsset(filepath, destinationFolder, false); !path.empty())
					SetSelected(path, true);
			}
		});

		ImGui::EndDragDropTarget();
	}

	void ContentBrowserPanel::CloseInputField()
	{
		m_PopupInput.clear();
		m_bShowInputName = false;
		m_InputState = InputNameState::None;
		m_RefreshBrowser = true;
	}

	void ContentBrowserPanel::DrawAssetEditors()
	{
		for (const auto& asset : m_AssetEditorsToClose)
			m_AssetEditors.erase(asset);
		m_AssetEditorsToClose.clear();

		for (auto it = m_AssetEditors.begin(); it != m_AssetEditors.end(); )
		{
			auto& editor = it->second;
			bool bOpened = true;
			{
				EditorFrames::TabContentScope tabScope(editor->GetOwnerTab());
				editor->OnImGuiRender(&bOpened);
			}

			if (bOpened == false)
				it = m_AssetEditors.erase(it);
			else
				++it;
		}
	}

	void ContentBrowserPanel::HandleAddPanel()
	{
		constexpr ImVec2 thumbnailSize = ImVec2(ThumbnailCache::GetThumbnailSize().x, ThumbnailCache::GetThumbnailSize().y);

		if (m_DrawAddPanel)
		{
			ImGui::OpenPopup("Add asset");

			// Always center this window when appearing
			ImVec2 center = ImGui::GetMainViewport()->GetCenter();
			ImVec2 size = ImVec2(720.f, 5.66f * thumbnailSize.y);
			ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
		}

		if (ImGui::BeginPopupModal("Add asset", &m_DrawAddPanel))
		{
			bool bCreatedAsset = false;

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::None), "Import...", thumbnailSize, thumbnailSize.x))
			{
				bCreatedAsset |= HandleImport();
			}
			UI::Tooltip(s_ImportTooltip);

			ImGui::Separator();

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::Entity), "Entity", thumbnailSize, thumbnailSize.x))
			{
				AssetImporter::CreateEntity(m_CurrentDirectoryRelative);
				bCreatedAsset = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::ParticleSystem), "Particle System", thumbnailSize, thumbnailSize.x))
			{
				AssetImporter::CreateParticleSystem(m_CurrentDirectoryRelative);
				bCreatedAsset = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::Material), "Material", thumbnailSize, thumbnailSize.x))
			{
				AssetImporter::CreateMaterial(m_CurrentDirectoryRelative);
				bCreatedAsset = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::PhysicsMaterial), "Physics Material", thumbnailSize, thumbnailSize.x))
			{
				AssetImporter::CreatePhysicsMaterial(m_CurrentDirectoryRelative);
				bCreatedAsset = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::SoundGroup), "Sound Group", thumbnailSize, thumbnailSize.x))
			{
				AssetImporter::CreateSoundGroup(m_CurrentDirectoryRelative);
				bCreatedAsset = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::AnimationGraph), "Animation Graph", thumbnailSize, thumbnailSize.x))
			{
				m_AnimationGraphImporter = AnimationGraphImporterPanel(m_CurrentDirectoryRelative);
				m_DrawAddPanel = false;
				m_DrawAnimationGraphImporter = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::AnimationBlendSpace), "Animation Blend Space", thumbnailSize, thumbnailSize.x))
			{
				m_AnimationBlendSpaceImporter = AnimationBlendSpaceImporterPanel(m_CurrentDirectoryRelative);
				m_DrawAddPanel = false;
				m_DrawAnimationBlendSpaceImporter = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::BehaviorGraph), "Behavior Graph", thumbnailSize, thumbnailSize.x))
			{
				AssetImporter::CreateBehaviorGraph(m_CurrentDirectoryRelative);
				bCreatedAsset = true;
			}

			if (UI::ImageButtonWithTextHorizontal(EditorResources::GetAssetIconTexture(AssetType::SceneSequence), "Scene Sequence", thumbnailSize, thumbnailSize.x))
			{
				AssetImporter::CreateSceneSequence(m_CurrentDirectoryRelative);
				bCreatedAsset = true;
			}

			if (bCreatedAsset)
			{
				// Close popup and refresh content browser
				m_RefreshBrowser = true;
				m_DrawAddPanel = false;
			}

			ImGui::EndPopup();
		}
	}

	void ContentBrowserPanel::OnEvent(Event& e)
	{
		if (e.Handled)
			return;

		for (auto& [_, editor] : m_AssetEditors)
		{
			editor->OnEvent(e);
			if (e.Handled)
				return;
		}

		if (e.GetEventType() == EventType::KeyPressed)
		{
			KeyPressedEvent& key = (KeyPressedEvent&)e;
			if (key.GetKey() == Key::Escape)
			{
				if (m_InputState != InputNameState::None)
				{
					CloseInputField();
					e.Handled |= true;
				}
			}
		}

		if (!m_ContentBrowserHovered)
			return;

		Event::Dispatch<MouseButtonPressedEvent>(e, EG_BIND_FN(ContentBrowserPanel::OnMousePressedEvent));
		Event::Dispatch<KeyPressedEvent>(e, EG_BIND_FN(ContentBrowserPanel::OnKeyPressed));
	}

	void ContentBrowserPanel::OpenAssetEditor(const Ref<Asset>& asset)
	{
		if (AssetManager::IsRuntimeAsset(asset))
			return;

		switch (asset->GetAssetType())
		{
		case AssetType::Texture2D:
			AddAssetEditor<Texture2DAssetEditor, AssetTexture2D>(asset);
			break;
		case AssetType::TextureCube:
			AddAssetEditor<TextureCubeAssetEditor, AssetTextureCube>(asset);
			break;
		case AssetType::StaticMesh:
			AddAssetEditor<StaticMeshAssetEditor, AssetStaticMesh>(asset);
			break;
		case AssetType::SkeletalMesh:
			AddAssetEditor<SkeletalMeshAssetEditor, AssetSkeletalMesh>(asset);
			break;
		case AssetType::Audio:
			AddAssetEditor<AudioAssetEditor, AssetAudio>(asset);
			break;
		case AssetType::SoundGroup:
			AddAssetEditor<SoundGroupAssetEditor, AssetSoundGroup>(asset);
			break;
		case AssetType::Font:
			AddAssetEditor<FontAssetEditor, AssetFont>(asset);
			break;
		case AssetType::Material:
			AddAssetEditor<MaterialAssetEditor, AssetMaterial>(asset);
			break;
		case AssetType::PhysicsMaterial:
			AddAssetEditor<PhysicsMaterialAssetEditor, AssetPhysicsMaterial>(asset);
			break;
		case AssetType::Entity:
			AddAssetEditor<EntityAssetEditor, AssetEntity>(asset, *EditorLayer::Get());
			break;
		case AssetType::Scene:
		{
			m_ShowSaveScenePopup = true;
			m_SceneToOpen = Cast<AssetScene>(asset);
			break;
		}
		case AssetType::Animation:
			AddAssetEditor<AnimationAssetEditor, AssetAnimation>(asset);
			break;
		case AssetType::AnimationGraph:
			AddAssetEditor<AnimationGraphAssetEditor, AssetAnimationGraph>(asset);
			break;
		case AssetType::ParticleSystem:
			AddAssetEditor<ParticleSystemAssetEditor, AssetParticleSystem>(asset);
			break;
		case AssetType::AnimationBlendSpace:
			AddAssetEditor<AnimationBlendSpaceAssetEditor, AssetAnimationBlendSpace>(asset);
			break;
		case AssetType::BehaviorGraph:
			AddAssetEditor<BehaviorGraphAssetEditor, AssetBehaviorGraph>(asset);
			break;
		case AssetType::SceneSequence:
		{
			// Only one scene sequence editor at a time: they all preview through the level viewport camera,
			// so a second one would fight the first for it. Opening another closes the one that's open
			for (const auto& it : m_AssetEditors)
				if (it.first != asset && it.first->GetAssetType() == AssetType::SceneSequence)
					CloseAssetEditor(it.first);

			AddAssetEditor<SceneSequenceAssetEditor, AssetSceneSequence>(asset);
			break;
		}
		}
	}

	ContentBrowserPanel& ContentBrowserPanel::Get()
	{
		return *s_Instance;
	}

	void ContentBrowserPanel::DrawContent(const std::vector<ContentEntry>& entries, int32_t columns, bool bHintFullPath)
	{
		constexpr ImVec2 thumbnailSize = ImVec2(ThumbnailCache::GetThumbnailSize().x, ThumbnailCache::GetThumbnailSize().y);
		const ImGuiStyle& style = ImGui::GetStyle();
		bool bHoveredAnyItem = false;

		ImGui::BeginChild("##scrollable_cb");

		DrawContentBrowserPopupMenu();

		columns = glm::max(1, columns);
		const int32_t itemsCount = int32_t(entries.size());
		const int32_t rowsCount = (itemsCount + columns - 1) / columns;

		// This has to match the height of a cell submitted by `UI::ImageButtonWithText` plus the spacing
		// ImGui inserts between two lines. If it doesn't match, the scrollbar will drift while scrolling.
		// Passing -1.f to `clipper.Begin` instead makes ImGui measure the first row itself,
		// which is always exact but costs one extra frame before the list is displayed
		const float cellHeight = thumbnailSize.y + ImGui::GetTextLineHeight() + 2.f * style.ItemSpacing.y;
		const float rowHeight = cellHeight + style.ItemSpacing.y;

		const float startX = ImGui::GetCursorPosX();

		// The clipper submits the full height of the list, so the scrollbar stays correct
		// even though only the visible rows are actually drawn
		ImGuiListClipper clipper;
		clipper.Begin(rowsCount, rowHeight);

		// Keep the row that contains the selected item alive, otherwise `SetScrollHereY` would never be called for it
		if (m_ScrollToSelected)
		{
			const int32_t selectedIndex = FindEntryIndex(entries, m_SelectedFile);
			if (selectedIndex >= 0)
				clipper.IncludeItemByIndex(selectedIndex / columns);
		}

		while (clipper.Step())
		{
			for (int32_t row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row)
			{
				for (int32_t column = 0; column < columns; ++column)
				{
					const int32_t index = row * columns + column;
					if (index >= itemsCount)
						break;

					if (column > 0)
						ImGui::SameLine();
					ImGui::SetCursorPosX(startX + column * m_ColumnWidth);

					ImGui::PushID(index);
					DrawEntry(entries[index], thumbnailSize, bHintFullPath, bHoveredAnyItem);
					ImGui::PopID();
				}
			}
		}
		clipper.End();

		if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && !bHoveredAnyItem)
		{
			SetSelected("", false);
		}

		ImGui::EndChild();
	}

	void ContentBrowserPanel::DrawEntry(const ContentEntry& entry, const ImVec2& thumbnailSize, bool bHintFullPath, bool& bHoveredAnyItem)
	{
		const Path& path = entry.Filepath;
		const bool bSelected = m_SelectedFile == path;
		const bool bFillBg = bSelected;

		if (entry.bDirectory)
		{
			{
				if (bFillBg)
					UI::PushButtonSelectedStyleColors();

				UI::ImageButtonWithText(m_FolderIcon, entry.Filename, thumbnailSize, bFillBg);

				if (bSelected && m_ScrollToSelected)
				{
					ImGui::SetScrollHereY(0);
					m_ScrollToSelected = false;
				}

				if (bFillBg)
					UI::PopButtonSelectedStyleColors();
			}

			DrawItemPopupMenu(path, entry.FullPathString, true);
			HandleDragDropOnFolder(path);

			bHoveredAnyItem |= ImGui::IsItemHovered();
			if (ImGui::IsItemClicked())
			{
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
				{
					auto prevDir = m_CurrentDirectory;
					m_CurrentDirectory = path;
					m_CurrentDirectoryRelative = std::filesystem::relative(m_CurrentDirectory, m_ProjectPath);
					SetSelected("", false);
					OnDirectoryOpened(prevDir);
				}
				else
				{
					SetSelected(path, false);
				}
			}

			if (ImGui::IsItemHovered())
			{
				bHoveredAnyItem = true;
				UI::Tooltip(bHintFullPath ? entry.FullPathString : entry.Filename);
			}

			return;
		}

		const Ref<Asset>& asset = entry.AssetRef;
		if (!asset)
			return;

		const AssetType assetType = entry.Type;
		Ref<Image> image;
		Ref<Sampler> sampler = Sampler::BilinearSampler;

		if (assetType == AssetType::Texture2D)
		{
			const auto& texture = Cast<AssetTexture2D>(asset)->GetTexture();
			image = texture->GetImage();
			sampler = texture->GetSampler();
		}
		else if (assetType == AssetType::TextureCube)
		{
			const auto& texture = Cast<AssetTextureCube>(asset)->GetTexture()->GetTexture2D();
			image = texture->GetImage();
			sampler = texture->GetSampler();
		}
		else if (ThumbnailCache::IsRenderableAssetType(assetType))
		{
			image = ThumbnailCache::Get(asset);
		}

		if (!image)
			image = EditorResources::GetAssetIconTexture(assetType)->GetImage();

		bool bClicked = false;
		ImVec2 p = ImGui::GetCursorScreenPos();

		{
			if (bFillBg)
				UI::PushButtonSelectedStyleColors();

			if (entry.bHasBorderColor)
				ImGui::PushStyleColor(ImGuiCol_Border, entry.BorderColor);

			UI::ImageButtonWithText(image, sampler, entry.Filename, thumbnailSize, bFillBg, 2.0f);

			if (bSelected && m_ScrollToSelected)
			{
				ImGui::SetScrollHereY(0);
				m_ScrollToSelected = false;
			}

			if (entry.bHasBorderColor)
				ImGui::PopStyleColor();

			if (bFillBg)
				UI::PopButtonSelectedStyleColors();
		}

		if (asset->IsDirty())
		{
			// Setting asterisk's color to be the inverse of window background color
			ImVec4 invWindowBg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
			invWindowBg.x = 1.f - invWindowBg.x;
			invWindowBg.y = 1.f - invWindowBg.y;
			invWindowBg.z = 1.f - invWindowBg.z;
			const uint32_t color = IM_COL32(uint32_t(invWindowBg.x * 255.f), uint32_t(invWindowBg.y * 255.f), uint32_t(invWindowBg.z * 255.f), 255u);

			constexpr ImVec2 asteriskDrawOffset = ImVec2(36.f, 36.f);
			UI::AddImage(m_AsteriskIcon, p + thumbnailSize - asteriskDrawOffset, p + thumbnailSize, ImVec2(0, 0), ImVec2(1, 1), color);
		}
		DrawItemPopupMenu(path, entry.FullPathString, false);

		//Handling Drag Event.
		{
			if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
			{
				const char* cellTag = GetAssetDragDropCellTag(assetType);
				std::wstring wide = path.wstring();
				const wchar_t* tt = wide.c_str();
				ImGui::SetDragDropPayload(cellTag, tt, (wide.size() + 1) * sizeof(wchar_t));
				ImGui::Text(entry.Filename.c_str());

				ImGui::EndDragDropSource();
			}
		}

		bHoveredAnyItem |= ImGui::IsItemHovered();
		bClicked |= ImGui::IsItemClicked();
		if (bClicked)
		{
			if (!ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
				SetSelected(path, false);
		}
		bClicked = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && bClicked;

		// Open asset editor
		if (bClicked)
		{
			OpenAssetEditor(asset);
		}

		if (ImGui::IsItemHovered())
		{
			bHoveredAnyItem = true;
			std::string tooltip = "Asset Type: " + UI::GetEnumDisplayName(assetType) + '\n';
			tooltip += bHintFullPath ? entry.FullPathString : entry.Filename;
			UI::Tooltip(tooltip);
		}
	}

	void ContentBrowserPanel::DrawPathHistory()
	{
		bool bEmptyBackHistory = m_BackHistory.empty();
		bool bEmptyForwardHistory = m_ForwardHistory.empty();

		ImGui::PushItemFlag(ImGuiItemFlags_Disabled, bEmptyBackHistory);
		if (bEmptyBackHistory)
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{ 0.5f, 0.5f, 0.5f, 1.f });

		if (ImGui::Button("<-"))
			GoBack();
		ImGui::PopItemFlag();
		if (bEmptyBackHistory)
			ImGui::PopStyleColor(1);

		ImGui::SameLine();

		ImGui::PushItemFlag(ImGuiItemFlags_Disabled, bEmptyForwardHistory);
		if (bEmptyForwardHistory)
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{ 0.5f, 0.5f, 0.5f, 1.f });

		if (ImGui::Button("->"))
			GoForward();
		ImGui::PopItemFlag();
		if (bEmptyForwardHistory)
			ImGui::PopStyleColor(1);

		ImGui::SameLine();

		Path temp = m_CurrentDirectoryRelative;
		static std::vector<Path> paths;
		paths.clear();
		paths.push_back(temp); //Current dir
		while (!temp.empty()) //Saving all dir names separatly in vector
		{
			auto parent = temp.parent_path();
			if (parent.empty())
				break;
			paths.push_back(parent);
			temp = temp.parent_path();
		}

		temp = m_ProjectPath;

		for (auto it = paths.rbegin(); it != paths.rend(); ++it) //Drawing buttons
		{
			Path filename = it->filename();
			temp /= filename;
			if (ImGui::Button(Utils::AsString(filename).c_str()))
			{
				SetSelected("", false);
				auto prevPath = m_CurrentDirectory;
				m_CurrentDirectory = temp;
				m_CurrentDirectoryRelative = std::filesystem::relative(m_CurrentDirectory, m_ProjectPath);
				OnDirectoryOpened(prevPath);
			}

			if ((*it) != m_CurrentDirectory) // Don't move to the current dir
				HandleDragDropOnFolder(*it);

			auto tempIT = it;
			++tempIT;
			if (tempIT != paths.rend())
			{
				ImGui::SameLine();
				ImGui::Text("%s", ">>");
				ImGui::SameLine();
			}
		}
	}

	void ContentBrowserPanel::GetSearchingContent(const std::string& search, std::vector<ContentEntry>& outEntries)
	{
		const Path& projectPath = Project::GetProjectPath();
		ContentEntry entry;
		for (auto it = std::filesystem::recursive_directory_iterator(m_CurrentDirectory); it != std::filesystem::recursive_directory_iterator(); ++it)
		{
			const auto& dirEntry = *it;
			if (dirEntry.is_directory())
			{
				if (!m_bSearchSubfolders)
					it.disable_recursion_pending();
				continue;
			}

			const Path path = dirEntry.path();
			const std::string filename = Utils::AsString(path.stem());

			// Search can be empty if only filtering by asset type
			if (search.empty() || Utils::FindSubstringI(filename, search) != std::string::npos)
			{
				if (MakeFileEntry(std::filesystem::relative(path, projectPath), entry) && PassesAssetTypeFilter(entry.Type)) // Non-assets are ignored
					outEntries.push_back(entry);
			}
		}
	}

	void ContentBrowserPanel::DrawAssetTypeFilter()
	{
		const bool bFilterActive = m_AssetTypeFilter != 0u;
		if (bFilterActive)
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));

		if (ImGui::Button(s_AssetTypeFilterLabel))
			ImGui::OpenPopup(s_AssetTypeFilterPopupID);

		if (bFilterActive)
			ImGui::PopStyleColor();
		UI::Tooltip("Filter by asset type. If any type is selected, assets of the selected types are searched in the current folder (and its subfolders, if 'Include Subfolders' is checked)");

		if (ImGui::BeginPopup(s_AssetTypeFilterPopupID))
		{
			if (ImGui::MenuItem("Clear", nullptr, false, bFilterActive))
			{
				m_AssetTypeFilter = 0u;
				m_RefreshBrowser = true;
			}
			if (ImGui::Checkbox("Include Subfolders", &m_bSearchSubfolders))
				m_RefreshBrowser = true;
			UI::Tooltip("If checked, the search and the asset type filter also look in the subfolders of the current folder");
			ImGui::Separator();

			for (AssetType type : magic_enum::enum_values<AssetType>())
			{
				if (type == AssetType::None)
					continue;

				const uint64_t typeBit = 1ull << uint64_t(type);
				bool bChecked = (m_AssetTypeFilter & typeBit) != 0u;
				if (ImGui::Checkbox(UI::GetEnumDisplayName(type).c_str(), &bChecked))
				{
					m_AssetTypeFilter ^= typeBit;
					m_RefreshBrowser = true;
				}
			}
			ImGui::EndPopup();
		}
	}

	void ContentBrowserPanel::DrawItemPopupMenu(const Path& path, const std::string& pathString, bool bDirectory)
	{
		static bool bDoneOnce = false;
		if (ImGui::BeginPopupContextItem(pathString.c_str()))
		{
			if (!bDoneOnce)
			{
				SetSelected(path, false);
				bDoneOnce = true;
			}

			if (ImGui::MenuItem("Show In Explorer"))
				Utils::ShowInExplorer(path);

			if (bDirectory)
			{
				ImGui::Separator();
				if (ImGui::MenuItem("Delete"))
					OnDeleteFolder(path);
			}
			else
			{
				if (ImGui::MenuItem("Show In Folder View"))
					NavigateToFile(path);

				ImGui::Separator();

				// Reload an asset
				{
					Ref<Asset> asset;
					if (AssetManager::Get(path, &asset))
					{
						if (IsReloadableAsset(asset->GetAssetType()) && ImGui::MenuItem("Reload the asset"))
							Asset::Reload(asset, true);

						if (ImGui::MenuItem("Save the asset"))
							OnSaveAsset(asset);

						ImGui::Separator();

						if (ImGui::MenuItem("Duplicate"))
							DuplicateAsset(asset);
						if (ImGui::MenuItem("Copy"))
							OnCopyAsset(path);
						if (ImGui::MenuItem("Cut"))
							OnCutAsset(path);
						if (ImGui::MenuItem("Rename"))
							OnRenameAsset(asset);
						if (ImGui::MenuItem("Delete"))
							OnDeleteAsset(asset);
					}
				}
			}

			ImGui::EndPopup();
		}
		else
			bDoneOnce = false;
	}

	void ContentBrowserPanel::DrawContentBrowserPopupMenu()
	{
		if (ImGui::BeginPopupContextWindow("ContentBrowserPopup", ImGuiPopupFlags_MouseButtonRight))
		{
			if (ImGui::MenuItem("Import..."))
			{
				if (HandleImport())
					m_RefreshBrowser = true;
			}

			if (ImGui::BeginMenu("Create"))
			{
				if (ImGui::MenuItem("Entity"))
					SetSelected(AssetImporter::CreateEntity(m_CurrentDirectoryRelative), true);
				if (ImGui::MenuItem("Material"))
					SetSelected(AssetImporter::CreateMaterial(m_CurrentDirectoryRelative), true);
				if (ImGui::MenuItem("Physics Material"))
					SetSelected(AssetImporter::CreatePhysicsMaterial(m_CurrentDirectoryRelative), true);
				if (ImGui::MenuItem("Sound Group"))
					SetSelected(AssetImporter::CreateSoundGroup(m_CurrentDirectoryRelative), true);
				if (ImGui::MenuItem("Particle System"))
					SetSelected(AssetImporter::CreateParticleSystem(m_CurrentDirectoryRelative), true);
				if (ImGui::MenuItem("Animation Graph"))
				{
					m_AnimationGraphImporter = AnimationGraphImporterPanel(m_CurrentDirectoryRelative);
					m_DrawAnimationGraphImporter = true;
				}
				if (ImGui::MenuItem("Animation Blend Space"))
				{
					m_AnimationBlendSpaceImporter = AnimationBlendSpaceImporterPanel(m_CurrentDirectoryRelative);
					m_DrawAnimationBlendSpaceImporter = true;
				}
				if (ImGui::MenuItem("Behavior Graph"))
				{
					SetSelected(AssetImporter::CreateBehaviorGraph(m_CurrentDirectoryRelative), true);
				}
				if (ImGui::MenuItem("Scene Sequence"))
				{
					SetSelected(AssetImporter::CreateSceneSequence(m_CurrentDirectoryRelative), true);
				}
				if (ImGui::MenuItem("Scene"))
				{
					SetSelected(AssetImporter::CreateScene(m_CurrentDirectoryRelative), true);
				}

				ImGui::EndMenu();
			}

			ImGui::Separator();

			if (ImGui::MenuItem("New Folder"))
			{
				m_bShowInputName = true;
				m_InputState = InputNameState::NewFolder;
			}

			ImGui::Separator();

			const bool bDisablePaste = m_CopiedPath.empty();
			if (bDisablePaste)
				UI::PushItemDisabled();

			if (ImGui::MenuItem("Paste"))
			{
				if (Path path = OnPasteAsset(m_CopiedPath, m_CurrentDirectoryRelative, m_bCopy); !path.empty())
				{
					SetSelected(path, true);
				}
				m_CopiedPath.clear();
			}

			if (bDisablePaste)
				UI::PopItemDisabled();

			ImGui::EndPopup();
		}
	}

	void ContentBrowserPanel::GoBack()
	{
		if (m_BackHistory.size())
		{
			auto& backPath = m_BackHistory.back();
			m_ForwardHistory.push_back(m_CurrentDirectory);
			m_CurrentDirectory = backPath;
			m_CurrentDirectoryRelative = std::filesystem::relative(m_CurrentDirectory, m_ProjectPath);
			m_BackHistory.pop_back();
			m_RefreshBrowser = true;
		}
	}

	void ContentBrowserPanel::GoForward()
	{
		if (m_ForwardHistory.size())
		{
			auto& forwardPath = m_ForwardHistory.back();
			m_BackHistory.push_back(m_CurrentDirectory);
			m_CurrentDirectory = forwardPath;
			m_CurrentDirectoryRelative = std::filesystem::relative(m_CurrentDirectory, m_ProjectPath);
			m_ForwardHistory.pop_back();
			m_RefreshBrowser = true;
		}
	}

	void ContentBrowserPanel::OnCopyAsset(const Path& path)
	{
		m_CopiedPath = path;
		m_bCopy = true;
	}

	void ContentBrowserPanel::OnCutAsset(const Path& path)
	{
		m_CopiedPath = path;
		m_bCopy = false;
	}

	void ContentBrowserPanel::OnRenameAsset(const Ref<Asset>& asset)
	{
		m_bShowInputName = true;
		m_InputState = InputNameState::AssetRename;
		m_AssetToRename = asset;
		m_PopupInput = asset ? Utils::AsString(asset->GetPath().filename().stem()) : "";
	}

	void ContentBrowserPanel::OnDeleteAsset(const Ref<Asset>& asset)
	{
		m_ShowDeleteConfirmation = true;
		m_AssetToDelete = asset;
		m_DeleteConfirmationMessage = "Are you sure you want to delete " + Utils::AsString(m_AssetToDelete->GetPath().stem())
			+ "?\nDeleting it won't remove it from the current scene,\nbut the next time it's opened, it will be replaced with an empty asset";
	}

	void ContentBrowserPanel::OnDeleteFolder(const Path& path)
	{
		m_ShowDeleteConfirmation = true;
		m_FolderToDelete = path;
		m_DeleteConfirmationMessage = "Are you sure you want to delete this folder and all of its content?\nFolder: " + Utils::AsString(m_FolderToDelete);
	}

	void ContentBrowserPanel::DuplicateAsset(const Ref<Asset>& asset)
	{
		const auto& path = asset->GetPath();
		Path newFilepath = Utils::GetUniqueAssetFilepath(path.parent_path(), Utils::AsString(path.stem()));
		if (!AssetManager::Duplicate(asset, newFilepath))
		{
			Application::Get().GetImGuiLayer()->AddMessage("Duplicate failed. See logs for more details");
		}
		else
		{
			m_RefreshBrowser = true;
			SetSelected(newFilepath, true);
		}
	}

	void ContentBrowserPanel::OnSaveAsset(const Ref<Asset>& asset)
	{
		if (asset->GetAssetType() == AssetType::Scene)
		{
			auto& editorLayer = *EditorLayer::Get();
			if (editorLayer.GetOpenedSceneAsset() == asset)
			{
				editorLayer.SaveScene();
				asset->SetDirty(false);
			}
		}
		else
			Asset::Save(asset);
	}

	// By user clicking in UI
	void ContentBrowserPanel::OnDirectoryOpened(const Path& previousPath)
	{
		m_BackHistory.push_back(previousPath);
		m_ForwardHistory.clear();
		m_RefreshBrowser = true;
	}

	void ContentBrowserPanel::ShowAsset(const Path& path)
	{
		NavigateToFile(path);
		ImGui::SetWindowFocus(GetWindowName());
	}

	void ContentBrowserPanel::NavigateToFile(const Path& path)
	{
		m_Search.clear();
		m_AssetTypeFilter = 0u;
		SetSelected(path, true);
		m_CurrentDirectory = path.parent_path();
		m_CurrentDirectoryRelative = std::filesystem::relative(m_CurrentDirectory, m_ProjectPath);
	}

	void ContentBrowserPanel::SetSelected(const Path& path, bool bScrollToIt)
	{
		m_SelectedFile = path;
		m_ScrollToSelected = bScrollToIt;
	}

	bool ContentBrowserPanel::OnKeyPressed(KeyPressedEvent& e)
	{
		KeyPressedEvent& keyEvent = (KeyPressedEvent&)e;
		const Key pressedKey = keyEvent.GetKey();
		const bool control = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
		bool bHandled = false;

		if (!std::filesystem::is_directory(m_SelectedFile))
		{
			Ref<Asset> asset;
			if (AssetManager::Get(m_SelectedFile, &asset))
			{
				//Shortcuts
				if (keyEvent.GetRepeatCount() > 0)
					return false;

				switch (pressedKey)
				{
				case Key::S:
					if (control)
					{
						OnSaveAsset(asset);
						bHandled = true;
					}
					break;
				case Key::X:
					if (control)
					{
						OnCutAsset(m_SelectedFile);
						bHandled = true;
					}
					break;
				case Key::C:
					if (control)
					{
						OnCopyAsset(m_SelectedFile);
						bHandled = true;
					}
					break;
				case Key::F2:
					OnRenameAsset(asset);
					bHandled = true;
					break;
				case Key::Delete:
					OnDeleteAsset(asset);
					bHandled = true;
					break;
				case Key::W:
					DuplicateAsset(asset);
					bHandled = true;
					break;
				}
			}
		}
		else
		{
			// Shortcuts
			if (keyEvent.GetRepeatCount() == 0)
			{
				switch (pressedKey)
				{
				case Key::Delete:
					OnDeleteFolder(m_SelectedFile);
					bHandled = true;
					break;
				}
			}
		}

		if (pressedKey == Key::V && control)
		{
			if (Path path = OnPasteAsset(m_CopiedPath, m_CurrentDirectoryRelative, m_bCopy); !path.empty())
				m_SelectedFile = path;
			m_CopiedPath.clear();
			bHandled = true;
		}

		return bHandled;
	}

	bool ContentBrowserPanel::OnMousePressedEvent(MouseButtonPressedEvent& e)
	{
		Mouse button = e.GetMouseCode();
		if (button == Mouse::Button3)
		{
			GoBack();
			return true;
		}
		else if (button == Mouse::Button4)
		{
			GoForward();
			return true;
		}

		return false;
	}
}
