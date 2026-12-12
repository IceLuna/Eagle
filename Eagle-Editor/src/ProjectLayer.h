#pragma once

#include "Eagle.h"

namespace Eagle
{
	class ProjectLayer : public Layer
	{
	public:
		ProjectLayer() : Layer("Project Layer") {}

		void OnAttach() override;
		void OnDetach() override;
		void OnUpdate(Timestep ts) override;
		void OnEvent(Event& e) override;
		void OnImGuiRender() override;

	private:
		void OpenProject(const Path& path);
		void BrowseProject();
		void OpenEditor();
		UI::ButtonType DrawCreateProjectPopup(const std::string_view title);
		void DrawSidebar();
		void DrawRecentProjects();

		void AddRecentProject(const Path& path);

	private:
		bool bWasVSync = false;

		Ref<Texture2D> m_EditorIcon;
		Ref<Texture2D> m_OpenProjectIcon;
		Ref<Texture2D> m_CreateProjectIcon;
		Ref<Texture2D> m_UserProjectIcon;
		std::vector<Path> m_RecentProjects; // Absolute path to recently opened projects
		std::unordered_map<std::string, Ref<Texture2D>> m_Thumbnails; // Path to a recent project -> its thumbnail
		std::string m_Search;

		std::string m_NewProjectName;
		Path m_NewProjectPath;
		bool m_DrawCreateProjectPopup = false;
	};
}
