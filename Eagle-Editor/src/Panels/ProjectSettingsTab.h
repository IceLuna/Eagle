#pragma once

#include "../Frames/EditorFrames.h"

namespace Eagle
{
	class Texture2D;

	class ProjectSettingsTab : public MajorTab
	{
	public:
		enum class Section
		{
			General, Thumbnail, CollisionGroups, NavAgents, NavAreas, UIScale, SplashScreen
		};

		ProjectSettingsTab() = default;
		~ProjectSettingsTab() override;

		ProjectSettingsTab(const ProjectSettingsTab&) = delete;
		ProjectSettingsTab& operator=(const ProjectSettingsTab&) = delete;

		const std::string& GetTabWindowName() const override { return m_WindowName; }
		std::string GetTabTitle() const override { return "Project Settings"; }
		void DrawTabMenus() override;
		void CloseTab() override { m_bCloseRequested = true; }

		// Returns false once it's closed
		bool OnImGuiRender();

	private:
		void DrawSectionList();
		void DrawSelectedSection();

		// They return whether a setting was changed
		bool DrawGeneralSection();
		bool DrawThumbnailSection();
		bool DrawCollisionGroupsSection();
		bool DrawNavAgentsSection();
		bool DrawNavAreasSection();
		bool DrawUIScaleSection();
		bool DrawSplashScreenSection();

	private:
		const std::string m_WindowName = "Project Settings###ProjectSettingsTab";
		Section m_SelectedSection = Section::General;
		std::unordered_map<uint32_t, std::string> m_PendingAgentTypeNames; // Agent type ID -> the name being typed
		std::unordered_map<uint32_t, std::string> m_PendingAreaNames; // Area ID -> the name being typed
		Ref<Texture2D> m_Thumbnail;
		bool m_bThumbnailLoaded = false;
		bool m_bCloseRequested = false;
	};
}
