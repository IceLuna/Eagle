#include "ProjectLayer.h"
#include "EditorLayer.h"
#include "Frames/TitleBar.h"
#include "Widgets/ProjectFileAssociation.h"

#include "Eagle/Utils/PlatformUtils.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace Eagle
{
	namespace
	{
		constexpr ImVec4 s_AccentColor        = ImVec4(0.16f, 0.40f, 0.75f, 1.f);
		constexpr ImVec4 s_AccentColorHovered = ImVec4(0.22f, 0.48f, 0.85f, 1.f);
		constexpr ImVec4 s_AccentColorActive  = ImVec4(0.12f, 0.33f, 0.64f, 1.f);

		void PushAccentButtonColors()
		{
			ImGui::PushStyleColor(ImGuiCol_Button, s_AccentColor);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, s_AccentColorHovered);
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, s_AccentColorActive);
		}

		void PopAccentButtonColors()
		{
			ImGui::PopStyleColor(3);
		}

		// A full width button with an icon on the left
		bool SidebarButton(const Ref<Texture2D>& icon, const char* text, bool bAccent)
		{
			const ImGuiStyle& style = ImGui::GetStyle();
			const float height = ImGui::GetFrameHeight() * 1.75f;
			const ImVec2 min = ImGui::GetCursorScreenPos();
			const ImVec2 max(min.x + ImGui::GetContentRegionAvail().x, min.y + height);

			const bool bPressed = ImGui::InvisibleButton(text, ImVec2(max.x - min.x, height));
			const ImGuiCol color = ImGui::IsItemActive() ? ImGuiCol_ButtonActive : ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered : ImGuiCol_Button;

			if (bAccent)
				PushAccentButtonColors();
			ImDrawList* drawList = ImGui::GetWindowDrawList();
			drawList->AddRectFilled(min, max, ImGui::GetColorU32(color), style.FrameRounding);
			if (bAccent)
				PopAccentButtonColors();

			const float padding = style.FramePadding.y * 1.5f;
			const float iconSize = height - padding * 2.f;
			const ImVec2 iconMin(min.x + padding * 2.f, min.y + padding);
			UI::AddImage(icon, iconMin, ImVec2(iconMin.x + iconSize, iconMin.y + iconSize));
			drawList->AddText(ImVec2(iconMin.x + iconSize + padding * 2.f, min.y + (height - ImGui::GetFontSize()) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), text);

			return bPressed;
		}
	}

	void ProjectLayer::OnAttach()
	{
		// Enable VSync during `ProjectLayer`
		Application& app = Application::Get();
		Window& window = app.GetWindow();
		window.SetWindowTitle("Eagle Projects");
		bWasVSync = window.IsVSync();
		if (!bWasVSync)
			window.SetVSync(true);

		// The window draws its own title bar
		window.SetTitleBarHitTestCallback(TitleBar::MakeHitTestCallback(ImGui::GetMainViewport()->ID));
		
		const auto& corePath = app.GetCorePath();
		const auto basePath = corePath / "assets/textures/Editor";

		Texture2DSpecifications iconSpecs;
		iconSpecs.FilterMode = FilterMode::Trilinear;
		iconSpecs.MipsCount = UINT_MAX;
		m_OpenProjectIcon = Texture2D::Create(basePath / "openproject.png", "Icons/", iconSpecs);
		m_CreateProjectIcon = Texture2D::Create(basePath / "newproject.png", "Icons/", iconSpecs);
		m_UserProjectIcon = Texture2D::Create(basePath / "userproject.png", "Icons/", iconSpecs);
		m_EditorIcon = Texture2D::Create(basePath / "icon.png", "Icons/", iconSpecs);

		const Path recentProjectsFile = corePath / "Saved/RecentProjects";
		if (std::filesystem::exists(recentProjectsFile))
		{
			YAML::Node node = YAML::Load(FileSystem::ReadText(recentProjectsFile));
			if (auto recentProjectsNode = node["RecentProjects"])
			{
				for (const auto& projectNode : recentProjectsNode)
					AddRecentProject(projectNode.as<std::string>());
			}
		}

		for (const Path& project : m_RecentProjects)
		{
			std::error_code error;
			const Path thumbnailPath = project.parent_path() / Project::GetThumbnailRelativePath();
			if (std::filesystem::is_regular_file(thumbnailPath, error))
			{
				if (Ref<Texture2D> thumbnail = Texture2D::Create(thumbnailPath, "Thumbnails/", iconSpecs))
					m_Thumbnails[Utils::AsString(project)] = std::move(thumbnail);
			}
		}
	}
	
	void ProjectLayer::OnDetach()
	{
		auto& app = Application::Get();
		if (!bWasVSync)
			app.GetWindow().SetVSync(bWasVSync);
		app.GetWindow().SetTitleBarHitTestCallback(nullptr);

		const auto savedDir = app.GetCorePath() / "Saved";
		if (!std::filesystem::exists(savedDir))
			std::filesystem::create_directories(savedDir);

		YAML::Emitter out;
		out << YAML::BeginMap;
		out << YAML::Key << "RecentProjects" << YAML::Value << YAML::BeginSeq;

		for (const auto& recentProject : m_RecentProjects)
			out << Utils::AsString(recentProject);

		out << YAML::EndSeq;
		out << YAML::EndMap;

		std::ofstream fout(savedDir / "RecentProjects");
		fout << out.c_str();
		fout.close();
	}
	
	void ProjectLayer::OnUpdate(Timestep ts)
	{
	}
	
	void ProjectLayer::OnEvent(Event& e)
	{
	}
	
	void ProjectLayer::OnImGuiRender()
	{
		EG_CPU_TIMING_SCOPED("ProjectLayer. UI");

		TitleBar::NewFrame();

		// A window that covers the main window: the title bar, and the project selector below it
		const ImGuiViewport* viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(viewport->Pos);
		ImGui::SetNextWindowSize(viewport->Size);
		ImGui::SetNextWindowViewport(viewport->ID);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
		ImGui::PushStyleColor(ImGuiCol_WindowBg, TitleBar::GetBackgroundColor()); // The edges around the content are a part of the frame
		ImGui::Begin("##ProjectsFrame", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleColor();
		ImGui::PopStyleVar(3);

		ImGuiWindow* frame = ImGui::GetCurrentWindow();
		const Window& window = Application::Get().GetWindow();
		float titleBarHeight = 0.f;
		if (window.HasCustomTitleBar() && !window.IsFullscreen())
		{
			TitleBarDesc titleBar;
			titleBar.Title = window.GetWindowTitle();
			titleBar.Icon = m_EditorIcon;
			titleBar.OnClose = &TitleBar::RequestAppClose;
			TitleBar::Draw(titleBar);
			titleBarHeight = TitleBar::GetHeight();
		}

		// The edges of the window resize it, so the content is inset by them
		const float border = TitleBar::GetResizeBorder(viewport);
		ImGui::SetCursorScreenPos(ImVec2(frame->Pos.x + border, frame->Pos.y + titleBarHeight));
		const ImVec2 contentSize(ImMax(1.f, frame->Size.x - border * 2.f), ImMax(1.f, frame->Size.y - titleBarHeight - border));

		// Small windows scale the content down instead of cutting it off
		ImGuiStyle& style = ImGui::GetStyle();
		const float fontScale = style.FontScaleMain;
		const float scale = ImClamp(ImMin(contentSize.x / (ImGui::GetFontSize() * 48.f), contentSize.y / (ImGui::GetFontSize() * 20.f)), 0.6f, 1.f);
		style.FontScaleMain *= scale;

		const float fontSize = ImGui::GetFontSize() * scale;
		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fontSize, fontSize));
		const bool bContentVisible = ImGui::BeginChild("Project Selector", contentSize, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
		if (bContentVisible)
		{
			if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
			{
				if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_N))
					m_DrawCreateProjectPopup = true;
				else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_O))
					BrowseProject();
			}

			DrawSidebar();
			ImGui::SameLine(0.f, fontSize);
			ImGui::BeginGroup();
			DrawRecentProjects();
			ImGui::EndGroup();

			if (m_DrawCreateProjectPopup)
			{
				if (auto button = DrawCreateProjectPopup("New project"); button != UI::ButtonType::None)
				{
					if (button == UI::ButtonType::OK)
					{
						ProjectInfo info;
						info.BasePath = m_NewProjectPath;
						info.Name = m_NewProjectName;

						Project::Create(info);
						OpenProject(m_NewProjectPath / (m_NewProjectName + Project::GetExtension()));
						m_DrawCreateProjectPopup = false;
					}
					else if (button == UI::ButtonType::Cancel)
					{
						m_DrawCreateProjectPopup = false;
					}
				}
			}
		}
		ImGui::EndChild();
		style.FontScaleMain = fontScale;

		ImGui::End();

		ProjectFileAssociationWidget::Draw();
	}

	void ProjectLayer::OpenProject(const Path& path)
	{
		if (Project::Open(path))
			OpenEditor();
	}

	void ProjectLayer::BrowseProject()
	{
		const Path filepath = FileDialog::OpenFile(FileDialog::PROJECT_FILTER);
		if (!filepath.empty())
			OpenProject(filepath);
	}

	void ProjectLayer::OpenEditor()
	{
		const auto path = Project::GetProjectFilePath();
		AddRecentProject(std::filesystem::absolute(path));

		Application& app = Application::Get();
		SplashScreenDesc splashScreen = app.GetSplashScreenDesc();
		splashScreen.Subtitle = Project::GetProjectInfo().Name;
		app.ShowSplashScreen(splashScreen);

		Application::Get().CallNextFrame([projectLayer = shared_from_this()]()
		{
			Application& app = Application::Get();
			app.PopLayer(projectLayer);
			app.PushLayer(MakeRef<EditorLayer>());
		});
	}

	UI::ButtonType ProjectLayer::DrawCreateProjectPopup(const std::string_view title)
	{
		UI::ButtonType pressedButton = UI::ButtonType::None;
		if (!UI::OpenModalPopup(title.data()))
			return pressedButton;

		const float fontSize = ImGui::GetFontSize();
		const float width = fontSize * 26.f;

		// Always center this window when appearing
		ImVec2 center = ImGui::GetMainViewport()->GetCenter();
		ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fontSize, fontSize));
		const bool bOpen = ImGui::BeginPopupModal(title.data(), NULL, ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::PopStyleVar();
		if (bOpen)
		{
			const ImGuiStyle& style = ImGui::GetStyle();

			ImGui::TextUnformatted("Name");
			if (ImGui::IsWindowAppearing())
				ImGui::SetKeyboardFocusHere();
			ImGui::SetNextItemWidth(width);
			const bool bEnterPressed = UI::InputTextWithHint("##Name", m_NewProjectName, "My project", ImGuiInputTextFlags_EnterReturnsTrue);

			ImGui::Spacing();
			ImGui::TextUnformatted("Location");
			ImGui::SameLine();
			UI::HelpMarker("Project files will be put into this folder");

			const char* browseText = "Browse...";
			const float browseWidth = ImGui::CalcTextSize(browseText).x + style.FramePadding.x * 2.f;
			std::string location = Utils::AsString(m_NewProjectPath);
			ImGui::SetNextItemWidth(width - browseWidth - style.ItemSpacing.x);
			UI::InputTextWithHint("##Location", location, "Choose a folder", ImGuiInputTextFlags_ReadOnly);
			ImGui::SameLine();
			if (ImGui::Button(browseText))
			{
				if (Path folder = FileDialog::OpenFolder(); !folder.empty())
					m_NewProjectPath = std::move(folder);
			}

			const Path projectFile = m_NewProjectPath / (m_NewProjectName + Project::GetExtension());
			const char* error = nullptr;
			if (m_NewProjectName.find_first_of("\\/:*?\"<>|") != std::string::npos)
				error = "The name can't contain \\ / : * ? \" < > |";
			else if (!m_NewProjectPath.empty() && !std::filesystem::exists(m_NewProjectPath))
				error = "The folder doesn't exist";
			else if (!m_NewProjectName.empty() && std::filesystem::exists(projectFile))
				error = "A project with this name already exists in this folder";
			const bool bValid = !error && !m_NewProjectName.empty() && !m_NewProjectPath.empty();

			ImGui::Spacing();
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
			if (error)
				ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.f), "%s", error);
			else if (bValid)
				ImGui::TextDisabled("%s", Utils::AsString(projectFile).c_str());
			else
				ImGui::TextDisabled("Enter a name and choose a folder");
			ImGui::PopTextWrapPos();

			ImGui::Spacing();
			ImGui::Separator();
			ImGui::Spacing();

			const float buttonWidth = fontSize * 6.f;
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + width - buttonWidth * 2.f - style.ItemSpacing.x);
			if (ImGui::Button("Cancel", ImVec2(buttonWidth, 0.f)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
				pressedButton = UI::ButtonType::Cancel;

			ImGui::SameLine();
			if (!bValid)
				UI::PushItemDisabled();
			PushAccentButtonColors();
			if (ImGui::Button("Create", ImVec2(buttonWidth, 0.f)) || (bEnterPressed && bValid))
				pressedButton = UI::ButtonType::OK;
			PopAccentButtonColors();
			if (!bValid)
				UI::PopItemDisabled();

			if (pressedButton != UI::ButtonType::None)
				ImGui::CloseCurrentPopup();

			ImGui::EndPopup();
		}

		return pressedButton;
	}

	void ProjectLayer::DrawSidebar()
	{
		const float fontSize = ImGui::GetFontSize();

		ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetColorU32(ImGuiCol_FrameBg, 0.5f));
		ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ImGui::GetStyle().FrameRounding);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(fontSize, fontSize));
		const bool bVisible = ImGui::BeginChild("Sidebar", ImVec2(fontSize * 15.f, 0.f), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleVar(2);
		ImGui::PopStyleColor();

		if (bVisible)
		{
			const float logoSize = fontSize * 2.5f;
			UI::Image(m_EditorIcon, ImVec2(logoSize, logoSize));
			ImGui::SameLine();
			UI::PushFontHeader2();
			ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (logoSize - ImGui::GetTextLineHeight()) * 0.5f);
			ImGui::TextUnformatted("Eagle Engine");
			UI::PopFont();

			ImGui::Dummy(ImVec2(0.f, fontSize));

			if (SidebarButton(m_CreateProjectIcon, "New project", true))
				m_DrawCreateProjectPopup = true;
			ImGui::SetItemTooltip("Ctrl+N");

			if (SidebarButton(m_OpenProjectIcon, "Open project...", false))
				BrowseProject();
			ImGui::SetItemTooltip("Ctrl+O");

			const float bottom = ImGui::GetWindowHeight() - ImGui::GetCurrentWindow()->WindowPadding.y - ImGui::GetTextLineHeight();
			ImGui::SetCursorPosY(ImMax(ImGui::GetCursorPosY(), bottom));
			ImGui::TextDisabled("v" EG_VERSION);
		}
		ImGui::EndChild();
	}

	void ProjectLayer::DrawRecentProjects()
	{
		const ImGuiStyle& style = ImGui::GetStyle();
		const float fontSize = ImGui::GetFontSize();

		// The title, and the search on the right
		UI::PushFontHeader2();
		const float titleHeight = ImGui::GetTextLineHeight();
		ImGui::TextUnformatted("Recent projects");
		UI::PopFont();

		ImGui::SameLine();
		const float searchWidth = ImMin(fontSize * 16.f, ImGui::GetContentRegionAvail().x);
		ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - searchWidth,
			ImGui::GetCursorPosY() + (titleHeight - ImGui::GetFrameHeight()) * 0.5f));

		if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
			ImGui::SetKeyboardFocusHere();
		ImGui::SetNextItemWidth(searchWidth);
		UI::InputTextWithHint("##Search", m_Search, "Search (Ctrl+F)", ImGuiInputTextFlags_EscapeClearsAll);

		ImGui::Spacing();
		ImGui::BeginChild("Recent projects list");

		// A grid of cards: a thumbnail, the name, and the folder. The cards stretch to fill the width
		const float spacing = fontSize * 0.75f;
		const float padding = fontSize * 0.5f;
		const float gridWidth = ImMax(1.f, ImGui::GetContentRegionAvail().x - style.ScrollbarSize); // The space for the scrollbar is kept, so that it appearing doesn't change the layout
		const int columns = ImMax(1, int((gridWidth + spacing) / (fontSize * 13.f + spacing)));
		const float cardWidth = (gridWidth - spacing * float(columns - 1)) / float(columns);
		const ImVec2 thumbnailSize(cardWidth - padding * 2.f, (cardWidth - padding * 2.f) * 9.f / 16.f);
		UI::PushFontBold();
		const float nameHeight = ImGui::GetTextLineHeight();
		UI::PopFont();
		const float cardHeight = padding + thumbnailSize.y + padding + nameHeight + style.ItemSpacing.y + ImGui::GetTextLineHeight() + padding;
		const float removeWidth = ImGui::CalcTextSize("Remove").x + style.FramePadding.x * 2.f;

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		const ImVec2 gridMin = ImGui::GetCursorScreenPos();
		int64_t pathToRemoveIndex = -1;
		Path pathToOpen;
		int drawnCount = 0;
		for (size_t i = m_RecentProjects.size(); i-- > 0;) // Newest first
		{
			const Path& path = m_RecentProjects[i];
			const std::string name = Utils::AsString(path.stem());
			const std::string folder = Utils::AsString(path.parent_path());
			if (!m_Search.empty() && Utils::FindSubstringI(name, m_Search) == std::string::npos && Utils::FindSubstringI(folder, m_Search) == std::string::npos)
				continue;

			const bool bExists = std::filesystem::exists(path);
			const std::string fullPath = Utils::AsString(path);
			ImGui::PushID(fullPath.c_str());

			const int column = drawnCount % columns;
			const int row = drawnCount / columns;
			++drawnCount;
			const ImVec2 cardMin(gridMin.x + float(column) * (cardWidth + spacing), gridMin.y + float(row) * (cardHeight + spacing));
			const ImVec2 cardMax(cardMin.x + cardWidth, cardMin.y + cardHeight);
			ImGui::SetCursorScreenPos(cardMin);
			ImGui::SetNextItemAllowOverlap();
			if (ImGui::InvisibleButton("##Project", ImVec2(cardWidth, cardHeight)) && bExists)
				pathToOpen = path;
			const bool bHovered = ImGui::IsItemHovered();
			const ImGuiCol cardColor = (ImGui::IsItemActive() && bExists) ? ImGuiCol_HeaderActive : bHovered ? ImGuiCol_HeaderHovered : ImGuiCol_Header;
			ImGui::SetItemTooltip("%s", bExists ? fullPath.c_str() : "The project wasn't found");

			if (ImGui::BeginPopupContextItem("##Context"))
			{
				if (ImGui::MenuItem("Open", nullptr, false, bExists))
					pathToOpen = path;
				if (ImGui::MenuItem("Show in Explorer", nullptr, false, bExists))
					Utils::ShowInExplorer(path);
				ImGui::Separator();
				if (ImGui::MenuItem("Remove from recents"))
					pathToRemoveIndex = int64_t(i);
				ImGui::EndPopup();
			}

			drawList->AddRectFilled(cardMin, cardMax, ImGui::GetColorU32(cardColor), style.FrameRounding);
			if (bHovered && bExists)
				drawList->AddRect(cardMin, cardMax, ImGui::GetColorU32(s_AccentColorHovered), style.FrameRounding, 0, 1.5f);

			if (!bExists)
				ImGui::PushStyleVar(ImGuiStyleVar_Alpha, style.DisabledAlpha);

			// The thumbnail, or the default icon if the project doesn't have one
			const ImVec2 thumbnailMin(cardMin.x + padding, cardMin.y + padding);
			const ImVec2 thumbnailMax(thumbnailMin.x + thumbnailSize.x, thumbnailMin.y + thumbnailSize.y);
			const ImU32 tint = ImGui::GetColorU32(ImVec4(1.f, 1.f, 1.f, 1.f));
			auto thumbnail = m_Thumbnails.find(fullPath);
			const ImTextureID thumbnailID = thumbnail != m_Thumbnails.end() ? UI::GetTextureID(thumbnail->second) : ImTextureID(0);
			if (thumbnailID)
			{
				drawList->AddImageRounded(thumbnailID, thumbnailMin, thumbnailMax, ImVec2(0, 0), ImVec2(1, 1), tint, style.FrameRounding);
			}
			else
			{
				drawList->AddRectFilled(thumbnailMin, thumbnailMax, ImGui::GetColorU32(ImGuiCol_WindowBg), style.FrameRounding);
				const float iconSize = thumbnailSize.y * 0.6f;
				const ImVec2 iconMin((thumbnailMin.x + thumbnailMax.x - iconSize) * 0.5f, (thumbnailMin.y + thumbnailMax.y - iconSize) * 0.5f);
				UI::AddImage(m_UserProjectIcon, iconMin, ImVec2(iconMin.x + iconSize, iconMin.y + iconSize), ImVec2(0, 0), ImVec2(1, 1), tint);
			}

			// The name and the folder
			const float textMinX = cardMin.x + padding;
			const float textMaxX = cardMax.x - padding;
			const float nameY = thumbnailMax.y + padding;
			UI::PushFontBold();
			ImGui::RenderTextClipped(ImVec2(textMinX, nameY), ImVec2(textMaxX, nameY + nameHeight), name.c_str(), nullptr, nullptr);
			UI::PopFont();

			const float folderY = nameY + nameHeight + style.ItemSpacing.y;
			const float folderMaxX = bExists ? textMaxX : textMaxX - removeWidth - padding;
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
			ImGui::RenderTextClipped(ImVec2(textMinX, folderY), ImVec2(folderMaxX, folderY + ImGui::GetTextLineHeight()), folder.c_str(), nullptr, nullptr);
			ImGui::PopStyleColor();

			if (!bExists)
			{
				ImGui::PopStyleVar();

				// A badge on the thumbnail
				const char* badgeText = "Not found";
				const ImVec2 badgeTextSize = ImGui::CalcTextSize(badgeText);
				const ImVec2 badgeMin(thumbnailMin.x + padding * 0.5f, thumbnailMin.y + padding * 0.5f);
				const ImVec2 badgeMax(badgeMin.x + badgeTextSize.x + padding, badgeMin.y + badgeTextSize.y + padding * 0.5f);
				drawList->AddRectFilled(badgeMin, badgeMax, ImGui::GetColorU32(ImVec4(0.65f, 0.15f, 0.15f, 0.95f)), style.FrameRounding);
				drawList->AddText(ImVec2(badgeMin.x + padding * 0.5f, badgeMin.y + padding * 0.25f), ImGui::GetColorU32(ImGuiCol_Text), badgeText);

				ImGui::SetCursorScreenPos(ImVec2(textMaxX - removeWidth, folderY));
				if (ImGui::SmallButton("Remove"))
					pathToRemoveIndex = int64_t(i);
			}

			ImGui::PopID();
		}

		const bool bAnyDrawn = drawnCount > 0;
		if (bAnyDrawn)
		{
			// The grid's size, for scrolling
			const int rows = (drawnCount + columns - 1) / columns;
			ImGui::SetCursorScreenPos(gridMin);
			ImGui::Dummy(ImVec2(gridWidth, float(rows) * (cardHeight + spacing) - spacing));
		}

		if (!bAnyDrawn)
		{
			const char* text = m_RecentProjects.empty() ? "No recent projects. Create a new one or open an existing one" : "No projects match the search";
			const ImVec2 avail = ImGui::GetContentRegionAvail();
			ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX() + ImMax(0.f, (avail.x - ImGui::CalcTextSize(text).x) * 0.5f), ImGui::GetCursorPosY() + avail.y * 0.4f));
			ImGui::TextDisabled("%s", text);
		}

		ImGui::EndChild();

		if (pathToRemoveIndex >= 0)
			m_RecentProjects.erase(m_RecentProjects.begin() + pathToRemoveIndex);

		// Opened after the loop since it changes `m_RecentProjects`
		if (!pathToOpen.empty())
			OpenProject(pathToOpen);
	}

	void ProjectLayer::AddRecentProject(const Path& path)
	{
		// Remove existing and push again so that the more recent project is at the end
		auto it = std::find(m_RecentProjects.begin(), m_RecentProjects.end(), path);
		if (it != m_RecentProjects.end())
			m_RecentProjects.erase(it);

		m_RecentProjects.emplace_back(path);
	}
}
