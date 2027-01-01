#include "EditorLayer.h"
#include "ProjectLayer.h"
#include "EditorResources.h"
#include "Frames/TitleBar.h"
#include "Undo/UndoUI.h"
#include "Widgets/EditorNotifications.h"
#include "Widgets/ProjectFileAssociation.h"

#include "Eagle/Asset/Asset.h"
#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Asset/AssetImporter.h"
#include "Eagle/Core/SceneSerializer.h"
#include "Eagle/Utils/PlatformUtils.h"
#include "Eagle/Script/ScriptEngine.h"
#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Core/AsyncTask.h"
#include "Eagle/Core/AsyncSceneLoader.h"
#include "Eagle/Renderer/Screenshot.h"
#include "ImOGuizmo.h"

#include <glm/gtc/type_ptr.hpp>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <ImGuizmo.h>
#include <implot.h>
#include <magic_enum.hpp>

namespace Eagle
{
	static const char* s_SkyLightUpdateFramesHelpMsg = "When the sky changes, the lighting from it is regenerated across this many frames.\n"
		"Higher - cheaper frames, but the lighting takes longer to update. Doesn't affect the quality";
	static const char* s_SkyLightUpdateIntervalHelpMsg = "How often moving clouds update the lighting from the sky. In seconds. 0 - all the time.\n"
		"Other changes of the sky update it right away";
	static const char* s_EnableVolumetricLightsHelpMsg = "Note that this just notifies the engine that volumetric lights can be used! To use volumetric lights, you'll need to check `Is Volumetric` of a particular light";
	static const char* s_MaxShadowDistHelpMsg = "If a light source is beyond this distance from the camera, its shadows won't be rendered (doesn't affect a directional light since it doesn't really have a position)";
	static const char* s_CascadesSplitAlphaHelpMsg = "It's used to determine how to split cascades for directional light shadows";
	static const char* s_CascadesSmoothTransitionAlphaHelpMsg = "The blend amount between cascades of directional light shadows (if smooth transition is enabled). Try to keep it as low as possible";
	static const char* s_TransparencyLayersHelpMsg = "More layers - better quality. But be careful when increasing this value since it requires a lot of memory. "
		"Memory consumption: `width * height * layers * 12` bytes";
	static const char* s_LODDistanceScaleHelpMsg = "Scales the distances at which meshes switch to less detailed LODs: 2 - twice as far (higher quality), 0.5 - twice as close (faster). "
		"0 - the less detailed LODs are always used. Doesn't affect `Force LOD`";
	static const char* s_OcclusionCullingHelpMsg = "Note: particles use occlusion culling regadless of this feature, since it's easy to do it for them";
	static const char* s_PhysicsDebugTypeHelpMsg = "When `Live` is selected, the data will be sent directly to PhysX Visual Debugger at runtime. Otherwise, it'll be saved to a file which can be opened later. "
		"The file is saved into `Saved` folder inside your project";
	static const char* s_VisualizeTilesHelpMsg = "Visualize which pixels are affected by lights. No color or green indicates low number of lights (low shading complexity). The more red, the higher the number (higher shading complexity)";
	static const char* s_ScreenSpaceShadowsIgnoreEdgePixelsHelpMsg = "If an edge is detected, the edge pixel will not contribute to the shadow. "
		"If a very flat surface is being lit and rendered at an grazing angles, the edge detect may incorrectly detect multiple 'edge' pixels along that flat surface. "
		"In these cases, the grazing angle of the light may subsequently produce aliasing artefacts in the shadow where these incorrect edges were detected. "
		"Setting this value to true would mean that those pixels would not cast a shadow, however it can also thin out otherwise valid shadows, especially on foliage edges.";
	static const char* s_ScreenSpaceShadowsBilinearSamplingOffsetModeHelpMsg = "There are two modes to compute bilinear samples for shadow depth:\n"
		"enabled = sampling points for pixels are offset to the wavefront shared ray, shadow depths and starting depths are the same. Can project more jagged/aliased shadow lines in some cases.\n"
		"disabled = sampling points for pixels are not offset and start from pixel centers. Shadow depths are biased based on depth gradient across the current pixel bilinear sample. Has more issues in back-face / grazing areas.\n"
		"Both modes have subtle visual differences, which may / may not exaggerate depth buffer aliasing that gets projected in to the shadow.";
	static const char* s_ScreenSpaceShadowsEarlyOutHelpMsg = "Set to true to early-out when depth values are not within depth bounds. "
		"This can dramatically reduce cost when only a small portion of the pixels need a shadow term (e.g., cull out sky pixels), however it does have some overhead (~15%) in worst-case where nothing early-outs";
	static const char* s_ScreenSpaceShadowsBilinearThresholdHelpMsg = "Percentage threshold for determining if the difference between two depth values represents an edge, and should not perform interpolation. "
		"To tune this value, set 'Debug Output Edge Mask' to true to visualize where edges are being detected.";
	static const char* s_GTAOBentNormalHelpMsg = "If enabled, bent normal will be used for diffuse shading from IBL. Surface's normals is bent to face the direction where ambient light is coming from to provide a better estimate for lighting";
	static const char* s_AlwaysIncludeInGameBuildsHelpMsg = "Game builds only include the assets that the game uses: the startup scene, the assets it references, the assets they reference, and so on.\n"
		"Assets whose paths are written in C# scripts (Asset.Get(\"Content/...\")) are included as well.\n"
		"Enable it if the game loads this asset in a way that can't be detected. "
		"For example, if a script loads it by a path that's built at runtime: Asset.Get(\"Content/Levels/\" + name + \".egasset\").\n"
		"The assets that this asset references are included too";

	static std::mutex s_DeferredCallsMutex;

	static const glm::uvec2 s_ProjectThumbnailSize = glm::uvec2(480u, 270u);
	static constexpr uint32_t s_MaxScreenshotWarmupFrames = 8u;
	static constexpr uint32_t s_MaxScreenshotScale = 4u;
	static constexpr uint32_t s_MaxScreenshotSize = 8192u;
	
	static EditorLayer* s_EditorLayer = nullptr;

	static void DrawShortcutsWindow(bool* p_open = nullptr);
	static void DrawAboutWindow(bool* p_open = nullptr);

	static void AddDefaultEntities(const Ref<Scene>& scene)
	{
		auto& skyLight = scene->CreateEntity("Sky Light").AddComponent<SkyLightComponent>();
		SkyLightSettings skyLightSettings = skyLight.GetSettings();
		skyLightSettings.Type = SkyLightType::Sky;
		skyLight.SetSettings(skyLightSettings);
	}

#ifdef EG_GPU_TIMINGS
	static void DisplayTiming(const GPUTimingData& data, size_t i = 0)
	{
		ImGuiTreeNodeFlags treeFlags = ImGuiTreeNodeFlags_SpanAvailWidth | (i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None);
		constexpr float spacing = 10.f;
		
		const std::string timingStr = std::to_string(data.Timing);
		if (data.Children.empty())
		{
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + spacing * float(i));
			UI::Text(data.Name, timingStr.c_str());
			return;
		}

		// Calculate `collapser arrow width + Spacing` offset
		// in order to move a tree to the left so that children names are all aligned vertically
		float treeOffsetX = 0.f;
		if (i != 0)
		{
			ImGuiContext& g = *GImGui;
			const ImGuiStyle& style = g.Style;
			const bool display_frame = (treeFlags & ImGuiTreeNodeFlags_Framed) != 0;
			ImGuiWindow* window = ImGui::GetCurrentWindow();
			const ImVec2 padding = (display_frame || (treeFlags & ImGuiTreeNodeFlags_FramePadding)) ? style.FramePadding : ImVec2(style.FramePadding.x, ImMin(window->DC.CurrLineTextBaseOffset, style.FramePadding.y));
			treeOffsetX = g.FontSize + (display_frame ? padding.x * 3 : padding.x * 2);
		}

		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + spacing * float(i) - treeOffsetX);

		UI::UpdateIDBuffer(data.Name);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		bool entityTreeOpened = ImGui::TreeNodeEx(data.Name.data(), treeFlags, data.Name.data());
		ImGui::NextColumn();
		ImGui::PushItemWidth(-1);
		ImGui::Text(timingStr.data());
		ImGui::PopItemWidth();
		ImGui::NextColumn();

		if (entityTreeOpened)
		{
			for (auto& child : data.Children)
				DisplayTiming(child, i + 1);

			ImGui::TreePop();
		}
	};
#endif

#ifdef EG_CPU_TIMINGS
	static void DisplayTiming(const CPUTiming::Data& data, size_t i = 0)
	{
		ImGuiTreeNodeFlags treeFlags = ImGuiTreeNodeFlags_SpanAvailWidth | (i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None);
		constexpr float spacing = 10.f;
		
		const std::string timingStr = std::to_string(data.Timing);
		if (data.Children.empty())
		{
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + spacing * float(i));
			UI::Text(data.Name, timingStr.c_str());
			return;
		}

		// Calculate `collapser arrow width + Spacing` offset
		// in order to move a tree to the left so that children names are all aligned vertically
		float treeOffsetX = 0.f;
		{
			ImGuiContext& g = *GImGui;
			const ImGuiStyle& style = g.Style;
			const bool display_frame = (treeFlags & ImGuiTreeNodeFlags_Framed) != 0;
			ImGuiWindow* window = ImGui::GetCurrentWindow();
			const ImVec2 padding = (display_frame || (treeFlags & ImGuiTreeNodeFlags_FramePadding)) ? style.FramePadding : ImVec2(style.FramePadding.x, ImMin(window->DC.CurrLineTextBaseOffset, style.FramePadding.y));
			treeOffsetX = g.FontSize + (display_frame ? padding.x * 3 : padding.x * 2);
		}
		if (i == 0)
			treeOffsetX *= 0.5f;

		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + spacing * float(i) - treeOffsetX);

		UI::UpdateIDBuffer(data.Name);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3.f);
		bool entityTreeOpened = ImGui::TreeNodeEx(data.Name.data(), treeFlags, data.Name.data());
		ImGui::NextColumn();
		ImGui::PushItemWidth(-1);
		ImGui::Text(timingStr.data());
		ImGui::PopItemWidth();
		ImGui::NextColumn();

		if (entityTreeOpened)
		{
			for (auto& child : data.Children)
				DisplayTiming(child, i + 1);

			ImGui::TreePop();
		}
	};
#endif

	EditorLayer::EditorLayer()
		: Layer("EditorLayer")
		, m_LevelTabWindowName("Level Editor###LevelEditor")
		, m_LevelTabTitle("Level Editor")
		, m_Window(Application::Get().GetWindow())
	{
		m_SimulatePanelSettings.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_AutoHideTabBar | ImGuiDockNodeFlags_NoTabBar
			| ImGuiDockNodeFlags_NoDockingOverMe | ImGuiDockNodeFlags_NoDockingSplit;
	}

	void EditorLayer::OnAttach()
	{
		EG_CORE_ASSERT(!s_EditorLayer);
		s_EditorLayer = this;

		EditorResources::Init();

		m_ImGuiLayer = Application::Get().GetImGuiLayer();

		m_EditorIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/icon.png", "Icons/");
		EditorFrames::Init(m_EditorIcon);
		m_Window.SetTitleBarHitTestCallback(TitleBar::MakeHitTestCallback(ImGui::GetMainViewport()->ID));

		CheckAppAssembly();

		m_GuizmoType = ImGuizmo::OPERATION::TRANSLATE;
		m_GuizmoMode = ImGuizmo::MODE::WORLD;

		m_SceneHierarchyPanel.SetUndoHistory(&m_UndoHistory);
		m_SceneHierarchyPanel.SetMultiSelectionEnabled(true);
		m_UndoHistory.SetOnAppliedCallback([this](const UndoTransaction& transaction, bool)
		{
			if (m_OpenedSceneAsset && m_EditorScene)
			{
				const bool bModifiesLevel = std::any_of(transaction.Commands.begin(), transaction.Commands.end(),
					[this](const Scope<UndoCommand>& command) { return command->ModifiesScene(*m_EditorScene); });

				if (bModifiesLevel)
					m_OpenedSceneAsset->SetDirty(true);
			}
			m_SceneHierarchyPanel.OnUndoApplied(transaction);
		});

		m_WindowTitle = "Eagle Editor";
		m_OpenedSceneCallbackID = Scene::AddOnSceneOpenedCallback([this](const Ref<Scene>& scene)
		{
			if (m_EditorState == EditorState::Edit)
			{
				// Reset the history of the previous scene
				m_SelectionGuizmo.Reset();
				m_SceneSettingsEditTracker.Reset();
				m_RendererSettingsEditTracker.Reset();
				m_UndoHistory.Clear();

				m_EditorScene = scene;
				Ref<Asset> asset;
				if (AssetManager::Get(m_EditorScene->GetGUID(), &asset))
					m_OpenedSceneAsset = Cast<AssetScene>(asset);
				if (!m_OpenedSceneAsset)
					AddDefaultEntities(m_EditorScene);

				UpdateEditorTitle(m_OpenedSceneAsset);
			}
			else if (m_EditorState == EditorState::Play)
			{
				if (m_SimulationScene)
					m_SimulationScene->OnRuntimeStop();
				m_SimulationScene = scene;
			}
			SetCurrentScene(scene);
			scene->OnViewportResize((uint32_t)m_CurrentViewportSize.x, (uint32_t)m_CurrentViewportSize.y);

			if (m_EditorState == EditorState::Play)
				scene->OnRuntimeStart();

			EG_CORE_INFO("Opened a scene: {}", !m_OpenedSceneAsset ? "<New Scene>" : scene->GetDebugName());
		});

		// If failed to deserialize, create EditorDefault.ini & open a new scene
		SplashScreen::SetStatus("Opening the scene");
		SplashScreen::SetProgress(-1.f);
		const Path editorIni = Project::GetConfigPath() / "EditorDefault.ini";
		if (EditorSerializer::Deserialize(this, editorIni) == false)
		{
			EditorSerializer::Serialize(this, editorIni);
			EditorSerializer::Deserialize(this, editorIni);
		}
	
		SoundSettings soundSettings;
		soundSettings.VolumeMultiplier = 0.25f;
		m_PlaySound = Sound2D::Create(Audio::Create(FileSystem::Read(Application::GetCorePath() / "assets/audio/playsound.wav")), soundSettings);

		m_PlayButtonIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/playbutton.png", "Icons/");
		m_StopButtonIcon = Texture2D::Create(Application::GetCorePath() / "assets/textures/Editor/stopbutton.png", "Icons/");
	}

	void EditorLayer::OnDetach()
	{
		if (m_SplashScreenPreviewEndTime > 0.0)
		{
			SplashScreen::Hide();
			m_SplashScreenPreviewEndTime = 0.0;
		}

		EditorSerializer::Serialize(this, Project::GetConfigPath() / "EditorDefault.ini");
		if (m_EditorState != EditorState::Edit && m_SimulationScene)
		{
			m_SimulationScene->OnRuntimeStop();
			m_SimulationScene.reset();
		}
		m_EditorScene.reset();
		m_SimulationScene.reset();
		m_CurrentScene.reset();
		Scene::SetCurrentScene(nullptr);
		Scene::RemoveOnSceneOpenedCallback(m_OpenedSceneCallbackID);
		m_Window.SetTitleBarHitTestCallback(nullptr);
		EditorFrames::RemoveTab(this);
		EditorFrames::Shutdown();
		m_EditorIcon.reset();
		EditorResources::Release();
		EG_CORE_ASSERT(s_EditorLayer);
		s_EditorLayer = nullptr;
	}

	void EditorLayer::OnUpdate(Timestep ts)
	{
		EG_CPU_TIMING_SCOPED("EditorLayer. OnUpdate");

		m_Ts = ts;
		if (m_SplashScreenPreviewEndTime > 0.0 && Application::Get().GetTime() >= m_SplashScreenPreviewEndTime)
		{
			SplashScreen::Hide();
			m_SplashScreenPreviewEndTime = 0.0;
		}

		m_CurrentScene->bDrawMiscellaneous = m_bDrawEditorMisc;
		m_CurrentScene->bDrawNavMesh = bDrawNavMesh;
		m_CurrentScene->bColorNavMeshByArea = bColorNavMeshByArea;
		m_CurrentScene->NavMeshOpacity = NavMeshOpacity;
		m_CurrentScene->bDrawMeshAABBs = bDrawMeshAABBs;
		m_CurrentScene->PerceptionDebugDraw = PerceptionDebugDraw;
		{
			const Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
			const bool bSelectedInScene = selectedEntity && selectedEntity.GetScene() == m_CurrentScene.get();
			m_CurrentScene->NavMeshDebugSelectedEntity = bSelectedInScene ? selectedEntity.GetGUID() : GUID(0, 0);
			m_CurrentScene->PerceptionDebugSelectedEntity = bSelectedInScene ? selectedEntity.GetGUID() : GUID(0, 0);
		}

		{
			std::scoped_lock lock(s_DeferredCallsMutex);
			for (auto& func : m_DeferredCalls)
				func();
			m_DeferredCalls.clear();
		}

		// We shouldn't render if window is unfocused, and the user requested not to do it in that case.
		const bool bShouldRenderBasedOnFocus = !bRenderOnlyWhenFocused || IsAnyEditorWindowFocused();
		const bool bRender = (m_bViewportVisible && bShouldRenderBasedOnFocus && !Application::Get().IsMinimized()) || m_ScreenshotFramesLeft > 0;
		ReloadScriptsIfNecessary();
		HandleResize();
		UpdateHighResScreenshot();
		UpdateSelectionVisuals();
		UpdateTextUIBounds();
		m_CurrentScene->OnUpdate(ts, bRender, bUpdateAnimationsInEditor);

		if (m_EditorState == EditorState::Edit)
		{
			m_Camera = m_CurrentScene->EditorCamera;
		}
	}

	bool EditorLayer::IsAnyEditorWindowFocused() const
	{
		// Without viewports, the main window is the only one. ImGui doesn't track the focus of platform windows then
		if (!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable))
			return m_WindowFocused;

		// Includes the main window
		for (const ImGuiViewport* viewport : ImGui::GetPlatformIO().Viewports)
		{
			if (viewport->Flags & ImGuiViewportFlags_IsFocused)
				return true;
		}
		return false;
	}

	void EditorLayer::OnEvent(Event& e)
	{
		if (m_SceneHierarchyPanel.OnEvent(m_CurrentScene, e, IsViewportFocused()))
		{
			if (m_EditorState == EditorState::Edit && m_OpenedSceneAsset)
				m_OpenedSceneAsset->SetDirty(true);
		}

		m_ContentBrowserPanel.OnEvent(e);

		if (!m_ViewportHidden)
		{
			if (m_EditorState == EditorState::Edit && IsViewportFocused() && IsViewportHovered())
				m_EditorScene->OnEventEditor(e);
			else if (m_EditorState == EditorState::Play)
				m_SimulationScene->OnEventRuntime(e);
		}

		if (e.GetEventType() == EventType::WindowFocused)
			m_WindowFocused = ((WindowFocusedEvent&)e).IsFocused();

		Event::Dispatch<WindowCloseEvent>(e, EG_BIND_FN(EditorLayer::OnWindowClose));
		Event::Dispatch<KeyPressedEvent>(e, EG_BIND_FN(EditorLayer::OnKeyPressed));
	}

	void EditorLayer::OnImGuiRender()
	{
		EG_CPU_TIMING_SCOPED("EditorLayer. UI");

		const auto& sceneRenderer = m_CurrentScene->GetSceneRenderer();
		const GBuffer& gBuffers = sceneRenderer->GetGBuffer();
		if (!IsVisualizingBufferTypeAvailable(m_VisualizingGBufferType))
			SetVisualizingBufferType(GBufferVisualizingType::Final);
		m_ViewportImage = GetRequiredGBufferImage(sceneRenderer, gBuffers);

		// The frames (the main window and the floating ones), then the major tabs: the level editor with its panels, and the asset editors
		EditorFrames::BeginFrame();
		UndoUI::HandleShortcuts(); // For the focused tab, which might be an asset editor, and might be in a floating window

		// The level editor's window and its panels
		std::optional<EditorFrames::TabContentScope> levelTabScope(std::in_place, this);
		DrawLevelEditorTab();
		DrawDebugWindows();

		if (!m_bFullScreen)
		{
			DrawSceneSettings();
			DrawRendererSettings();
			DrawEditorPreferences();
			DrawStats();
		}
		m_SceneSettingsEditTracker.EndFrame();
		m_RendererSettingsEditTracker.EndFrame();

		DrawViewport();
		
		if (!m_bFullScreen)
		{
			DrawSimulatePanel();
			if (m_SceneHierarchyPanel.OnImGuiRender(m_CurrentScene, m_EditorState == EditorState::Play))
			{
				if (m_EditorState == EditorState::Edit && m_OpenedSceneAsset)
					m_OpenedSceneAsset->SetDirty(true);
			}
			m_ContentBrowserPanel.OnImGuiRender();
			m_ConsolePanel.OnImGuiRender();
			m_AssetUsagePanel.OnImGuiRender();
			HandleDirtyAssetsPopup();

			if (m_bFirstContentBrowserRender)
			{
				ImGui::SetWindowFocus(m_ContentBrowserPanel.GetWindowName());
				m_bFirstContentBrowserRender = false;
			}
		}

		if (m_ShowSaveScenePopupForNewScene)
		{
			if (!m_OpenedSceneAsset || m_OpenedSceneAsset->IsDirty())
			{
				UI::ButtonType result = UI::ShowMessage("Eagle Editor", "Do you want to save the current scene?", UI::ButtonType::YesNoCancel);
				if (result == UI::ButtonType::Yes)
				{
					if (SaveScene()) // Open a new scene only if the old scene was successfully saved
						NewScene();
					m_ShowSaveScenePopupForNewScene = false;
				}
				else if (result == UI::ButtonType::No)
				{
					NewScene();
					m_ShowSaveScenePopupForNewScene = false;
				}
				else if (result == UI::ButtonType::Cancel)
					m_ShowSaveScenePopupForNewScene = false;
			}
			else
			{
				NewScene();
				m_ShowSaveScenePopupForNewScene = false;
			}

			if (!m_ShowSaveScenePopupForNewScene && m_HandlingCloseRequest)
			{
				ProcessCloseRequest();
			}
		}

		levelTabScope.reset();

		m_ContentBrowserPanel.DrawAssetEditors();
		if (m_ProjectSettingsTab && !m_ProjectSettingsTab->OnImGuiRender())
			m_ProjectSettingsTab.reset();

		EditorFrames::EndFrame();
		ProjectFileAssociationWidget::Draw();
		EditorNotifications::Draw();

		//ImGui::ShowStyleEditor();
		//ImGui::ShowDemoWindow();
		//ImPlot::ShowDemoWindow();
	}

	EditorLayer* EditorLayer::Get()
	{
		return s_EditorLayer;
	}

	bool EditorLayer::OnKeyPressed(KeyPressedEvent& e)
	{
		if (Input::IsMouseButtonPressed(Mouse::ButtonRight))
			return false;

		// A modal background task is running. Shortcuts could open popups that would fight with its progress popup
		if (AsyncTaskManager::IsModalTaskActive())
			return false;

		//Shortcuts
		if (e.GetRepeatCount() > 0)
			return false;

		bool bHandled = false;
		const bool control = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
		const bool leftShift = Input::IsKeyPressed(Key::LeftShift);
		const bool rightShift = Input::IsKeyPressed(Key::RightShift);
		const bool shift = leftShift || rightShift;
		const bool leftAlt = Input::IsKeyPressed(Key::LeftAlt);

		const Key pressedKey = e.GetKey();
		switch (pressedKey)
		{
			case Key::F5:
				ShaderManager::ReloadAllShaders();
				bHandled = true;
				break;

			case Key::N:
				if (control)
				{
					m_ShowSaveScenePopupForNewScene = true;
					bHandled = true;
				}
				break;

			case Key::S:
				if (control && shift)
				{
					SaveSceneAs();
					bHandled = true;
				}
				else if (control)
				{
					SaveScene();
					bHandled = true;
				}
				break;

			case Key::G:
				if (m_ViewportFocused)
				{
					m_bDrawEditorMisc = !m_bDrawEditorMisc;
					bHandled = true;
				}
				break;

			case Key::P:
				if (leftAlt)
				{
					HandleOnSimulationButton();
					bHandled = true;
				}
				break;

			case Key::Apostrophe:
				if (leftAlt)
				{
					TogglePerceptionDebugDraw();
					bHandled = true;
				}
				break;

			case Key::F11:
			{
				if (shift)
				{
					ToggleWindowFullscreenState();
					bHandled = true;
				}
				else
				{
					m_bFullScreen = !m_bFullScreen;
					bHandled = true;
				}
				break;
			}
		}

		if (pressedKey == m_StopSimulationKey && m_EditorState == EditorState::Play)
		{
			HandleOnSimulationButton();
			bHandled = true;
		}

		// Gizmos
		if (m_ViewportHovered && !ImGuizmo::IsUsing() && !ImGui::GetIO().WantTextInput)
		{
			switch (pressedKey)
			{
			case Key::Q:
				m_GuizmoType = -1;
				bHandled = true;
				break;
			case Key::W:
				m_GuizmoType = ImGuizmo::OPERATION::TRANSLATE;
				bHandled = true;
				break;
			case Key::E:
				m_GuizmoType = ImGuizmo::OPERATION::ROTATE;
				bHandled = true;
				break;
			case Key::R:
				m_GuizmoType = ImGuizmo::OPERATION::SCALE;
				bHandled = true;
				break;
			}
		}

		return bHandled;
	}

	bool EditorLayer::OnWindowClose(WindowCloseEvent& e)
	{
		if (e.IsQuitGame() && m_EditorState == EditorState::Play)
		{
			// Quit game was requested from C# scripts.
			// But since we're in the editor, we just need to stop the simulation.
			// But do it when the next frame starts to avoid corrupting the current frame logic
			Submit([this]()
			{
				StopPlayingScene();
			});
		}
		else
		{
			HandleCloseRequest(true);
		}

		return true;
	}

	void EditorLayer::LoadAppAssembly()
	{
		const auto& project = Project::GetProjectInfo();
		if (!ScriptEngine::LoadAppAssembly(Project::GetBinariesPath() / (project.Name + ".dll")))
		{
			const std::string error = std::string("Open VS solution (") +
				Utils::AsString(project.BasePath / (project.Name + ".sln")) + " or \"File > Open VS Solution\") and compile the project.\nIf the solution is not there, try to generate it \"File > Generate VS Solution\"";
			m_ImGuiLayer->AddMessage(error);
			EG_CORE_WARN(error);
		}
	}

	void EditorLayer::CheckAppAssembly()
	{
		if (!ScriptEngine::IsValidAppAssembly())
		{
			const auto& project = Project::GetProjectInfo();
			const std::string error = std::string("Open VS solution (") +
				Utils::AsString(project.BasePath / (project.Name + ".sln")) + " or \"File > Open VS Solution\") and compile the project.\nIf the solution is not there, try to generate it \"File > Generate VS Solution\"";
			m_ImGuiLayer->AddMessage(error);
		}
	}

	void EditorLayer::ReloadScriptsIfNecessary()
	{
		static bool bRequiresScriptsRebuild = false;
		if (bRequiresScriptsRebuild || Utils::WereScriptsRebuild())
		{
			if (m_EditorState == EditorState::Edit && !AsyncSceneLoader::IsBusy())
			{
				bRequiresScriptsRebuild = false;
				LoadAppAssembly();
			}
			else
				bRequiresScriptsRebuild = true; // Set it to true since it might be false and `Utils::WereScriptsRebuild()` is triggered only once
		}
	}

	void EditorLayer::HandleResize()
	{
		// While a high resolution screenshot is rendered, the resize waits for it
		if (m_NewViewportSize != m_CurrentViewportSize && m_ScreenshotFramesLeft == 0)
		{
			EG_CORE_TRACE("Viewport was resized: {}x{}", m_NewViewportSize.x, m_NewViewportSize.y);
			m_CurrentViewportSize = m_NewViewportSize;
			ResizeViewportScenes(glm::uvec2(m_CurrentViewportSize));
		}
	}

	void EditorLayer::ResizeViewportScenes(glm::uvec2 size)
	{
		m_EditorScene->OnViewportResize(size.x, size.y);
		if (m_SimulationScene)
			m_SimulationScene->OnViewportResize(size.x, size.y);
	}

	void EditorLayer::UpdateHighResScreenshot()
	{
		if (m_ScreenshotFramesLeft == 0)
			return;

		const glm::uvec2 viewportSize = glm::uvec2(m_CurrentViewportSize);
		if (m_ScreenshotFramesLeft == m_ScreenshotWarmupFrames + 1u)
			ResizeViewportScenes(viewportSize * m_ScreenshotScale);

		if (--m_ScreenshotFramesLeft > 0)
			return;

		SaveHighResScreenshot();
		ResizeViewportScenes(viewportSize);
	}

	void EditorLayer::SaveHighResScreenshot()
	{
		const Ref<Image>& image = m_CurrentScene->GetSceneRenderer()->GetOutput();
		auto pixels = MakeRef<ScopedDataBuffer>(Screenshot::Read(image));
		if (!*pixels)
		{
			m_ImGuiLayer->AddMessage("Failed to take a screenshot. See logs for more details");
			return;
		}

		const std::string baseName = Project::GetProjectInfo().Name + "_" + Utils::GetTimestamp();
		Path path = Project::GetScreenshotsPath() / (baseName + ".png");
		std::error_code error;
		for (uint32_t i = 2; std::filesystem::exists(path, error); ++i)
			path = Project::GetScreenshotsPath() / (baseName + "_" + std::to_string(i) + ".png");

		const glm::uvec2 size = glm::uvec2(image->GetSize());
		AsyncTaskDesc desc;
		desc.Name = "Saving a screenshot";
		desc.bCancelable = false;
		AsyncTaskManager::Submit(desc, [pixels, size, path](AsyncTaskContext&)
			{
				return Screenshot::SavePNG(path, pixels->GetDataBuffer(), size) ? AsyncTaskResult::Succeeded : AsyncTaskResult::Failed;
			},
			[path](AsyncTaskResult result)
			{
				if (result == AsyncTaskResult::Succeeded)
				{
					EG_CORE_INFO("Saved a screenshot: {}", path);
					EditorNotifications::Show("Saved " + Utils::AsString(path.filename()), "Open Containing Folder", [path]() { Utils::ShowInExplorer(path); });
				}
				else
					Application::Get().GetImGuiLayer()->AddMessage("Failed to save a screenshot. See logs for more details");
			}
		);
	}

	void EditorLayer::DrawScreenshotPopup()
	{
		const glm::uvec2 viewportSize = glm::max(glm::uvec2(m_CurrentViewportSize), glm::uvec2(1u));
		const uint32_t maxScale = glm::clamp(s_MaxScreenshotSize / glm::max(viewportSize.x, viewportSize.y), 1u, s_MaxScreenshotScale);
		m_ScreenshotScale = glm::min(m_ScreenshotScale, maxScale);

		ImGui::TextDisabled("High resolution screenshot");
		ImGui::Separator();

		// Can't be changed while a screenshot is rendered
		const bool bCapturing = m_ScreenshotFramesLeft > 0;
		if (bCapturing)
			UI::PushItemDisabled();

		int scale = int(m_ScreenshotScale);
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.f);
		if (ImGui::SliderInt("Size multiplier", &scale, 1, int(maxScale), "%dx", ImGuiSliderFlags_AlwaysClamp))
			m_ScreenshotScale = uint32_t(scale);
		const glm::uvec2 size = viewportSize * m_ScreenshotScale;
		ImGui::TextDisabled("%u x %u", size.x, size.y);

		int warmupFrames = int(m_ScreenshotWarmupFrames);
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.f);
		if (ImGui::SliderInt("Warmup frames", &warmupFrames, 1, int(s_MaxScreenshotWarmupFrames), "%d", ImGuiSliderFlags_AlwaysClamp))
			m_ScreenshotWarmupFrames = uint32_t(warmupFrames);
		ImGui::SameLine();
		UI::HelpMarker("Number of frames rendered at the high resolution before making a screenshot. More frames let temporal effects (such as TAA) settle");

		if (ImGui::Button("Capture"))
		{
			m_ScreenshotFramesLeft = m_ScreenshotWarmupFrames + 1u; // The last frame saves the previous one
			ImGui::CloseCurrentPopup();
		}
		if (bCapturing)
			UI::PopItemDisabled();

		ImGui::SameLine();
		if (ImGui::Button("Open Folder"))
		{
			std::error_code error;
			std::filesystem::create_directories(Project::GetScreenshotsPath(), error);
			Utils::OpenInExplorer(Project::GetScreenshotsPath());
		}
		ImGui::TextDisabled("Saved into Saved/Screenshots");
	}

	bool EditorLayer::SaveProjectThumbnail()
	{
		const Ref<Image>& image = m_CurrentScene->GetSceneRenderer()->GetOutput();
		const ScopedDataBuffer pixels = Screenshot::Read(image);
		if (!pixels)
			return false;

		ScopedDataBuffer thumbnail = Screenshot::Downscale(pixels.GetDataBuffer(), glm::uvec2(image->GetSize()), s_ProjectThumbnailSize);
		return Screenshot::SavePNG(Project::GetThumbnailPath(), thumbnail.GetDataBuffer(), s_ProjectThumbnailSize);
	}

	void EditorLayer::ToggleWindowFullscreenState()
	{
		Window& window = Application::Get().GetWindow();
		bool bFullscreen = window.IsFullscreen();
		if (!bFullscreen)
		{
			m_WindowPosBeforeFS = window.GetWindowPos();
			m_WindowSizeBeforeFS = window.GetWindowSize();
		}
		RenderManager::Wait();
		window.SetFullscreen(!window.IsFullscreen());
		bFullscreen = window.IsFullscreen();
		if (!bFullscreen)
		{
			window.SetWindowPos(int(m_WindowPosBeforeFS.x), int(m_WindowPosBeforeFS.y));
			window.SetWindowSize(int(m_WindowSizeBeforeFS.x), int(m_WindowSizeBeforeFS.y));
		}
	}

	void EditorLayer::HandleAssetDragDrop()
	{
		if (ImGui::BeginDragDropTarget())
		{
			auto HandleDrop = [editorLayer = this]<typename AssetT, typename Func>(AssetType assetType, Func&& func)
			{
				if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(GetAssetDragDropCellTag(assetType)))
				{
					const wchar_t* payload_n = (const wchar_t*)payload->Data;
					Path filepath(payload_n);

					Ref<Asset> asset;
					if (AssetManager::Get(filepath, &asset))
					{
						Ref<AssetT> castedAsset = Cast<AssetT>(asset);

						const glm::vec2 viewportSize = editorLayer->m_ViewportBounds[1] - editorLayer->m_ViewportBounds[0];
						const glm::ivec2 mouse = editorLayer->GetMousePosWithinViewport();

						if (mouse.x >= 0 && mouse.y >= 0 && mouse.x < (int)viewportSize.x && mouse.y < (int)viewportSize.y)
						{
							RenderManager::Submit([editorLayer, mouse, castedAsset, func](const Ref<CommandBuffer>&)
							{
								Ref<Image>& depthBuffer = editorLayer->m_CurrentScene->GetSceneRenderer()->GetGBuffer().Depth;
								float depth = 0.f;
								const ImageLayout depthLayout = depthBuffer->GetLayout();
								depthBuffer->Read(&depth, sizeof(float), glm::ivec3{ mouse.x, mouse.y, 0 }, glm::uvec3{ 1 }, depthLayout, depthLayout);

								const glm::vec2 uv = glm::vec2(mouse.x, mouse.y) / glm::vec2(depthBuffer->GetSize());

								editorLayer->Submit([editorLayer, depth, castedAsset, uv, func]()
								{
									SceneTransaction transaction(editorLayer->GetUndoHistory(), editorLayer->m_EditorScene, "Place " + Utils::AsString(castedAsset->GetPath().stem()));
									Entity createdEntity = func(castedAsset);
									editorLayer->SpawnEntityAtDepth(createdEntity, uv, depth);
									transaction.TrackCreated(createdEntity);
								});
							});
						}
					}
				}
			};

			HandleDrop.template operator()<AssetEntity>(AssetType::Entity, [this](const Ref<AssetEntity>& asset)
			{
				return m_EditorScene->CreateFromEntityAsset(asset);
			});
			HandleDrop.template operator()<AssetStaticMesh>(AssetType::StaticMesh, [this](const Ref<AssetStaticMesh>& asset)
			{
				Entity entity = m_EditorScene->CreateEntity(Utils::AsString(asset->GetPath().stem()));
				auto& comp = entity.AddComponent<StaticMeshComponent>();
				comp.SetMeshAsset(asset);
				return entity;
			});
			HandleDrop.template operator()<AssetSkeletalMesh>(AssetType::SkeletalMesh, [this](const Ref<AssetSkeletalMesh>& asset)
			{
				Entity entity = m_EditorScene->CreateEntity(Utils::AsString(asset->GetPath().stem()));
				auto& comp = entity.AddComponent<SkeletalMeshComponent>();
				comp.SetMeshAsset(asset);
				return entity;
			});
			HandleDrop.template operator()<AssetParticleSystem>(AssetType::ParticleSystem, [this](const Ref<AssetParticleSystem>& asset)
			{
				Entity entity = m_EditorScene->CreateEntity(Utils::AsString(asset->GetPath().stem()));
				auto& comp = entity.AddComponent<ParticleSystemComponent>();
				comp.SetAsset(asset);
				return entity;
			});
			HandleDrop.template operator()<AssetSceneSequence>(AssetType::SceneSequence, [this](const Ref<AssetSceneSequence>& asset)
			{
				Entity entity = m_EditorScene->CreateEntity(Utils::AsString(asset->GetPath().stem()));
				auto& comp = entity.AddComponent<SceneSequenceComponent>();
				comp.SetAsset(asset);
				return entity;
			});

			ImGui::EndDragDropTarget();
		}
	}

	void EditorLayer::SpawnEntityAtDepth(Entity entity, glm::vec2 uv, float depth)
	{
		const auto& editorCamera = m_EditorScene->EditorCamera;
		glm::vec3 worldPos = Math::WorldPosFromDepth(glm::inverse(editorCamera.GetViewProjection()), uv, depth);
		
		if (depth == 0.f)
		{
			const auto& cameraPos = editorCamera.GetLocation();
			worldPos = cameraPos + glm::normalize(worldPos - cameraPos);
		}

		entity.SetWorldLocation(worldPos);
		m_SceneHierarchyPanel.SetEntitySelected(entity);
		if (m_OpenedSceneAsset)
			m_OpenedSceneAsset->SetDirty(true);
	}

	glm::ivec2 EditorLayer::GetMousePosWithinViewport() const
	{
		auto [mx, my] = ImGui::GetMousePos();
		mx -= m_ViewportBounds[0].x;
		my -= m_ViewportBounds[0].y;

		return glm::ivec2(mx, my);
	}

	void EditorLayer::NewScene()
	{
		// We're opening a new scene, so there would be no way to save the old one, so unmark dirty flag
		if (m_OpenedSceneAsset)
			m_OpenedSceneAsset->SetDirty(false);

		if (m_EditorState == EditorState::Edit)
		{
			m_OpenedSceneAsset.reset();
			Scene::OpenScene(nullptr);
		}
	}

	void EditorLayer::OpenScene(const Ref<AssetScene>& sceneAsset)
	{
		if (m_EditorState == EditorState::Edit)
		{
			// We're opening a new scene, so there would be no way to save the old one, so unmark dirty flag
			if (m_OpenedSceneAsset)
				m_OpenedSceneAsset->SetDirty(false);

			Scene::OpenScene(sceneAsset);
		}
	}

	// TODO: Don't use file dialog because user can save it outside of Content folder
	bool EditorLayer::SaveScene()
	{
		if (m_EditorState != EditorState::Edit)
			return false;

		if (!m_OpenedSceneAsset)
		{
			Path filepath = FileDialog::SaveFile(FileDialog::ASSET_FILTER, Project::GetContentPath());
			if (!filepath.empty())
			{
				const Path currentPath = Project::GetProjectPath();
				filepath = std::filesystem::relative(filepath, currentPath);
				const bool bDir = std::filesystem::is_directory(filepath);
				Path assetPath = AssetImporter::CreateScene(bDir ? filepath : filepath.parent_path(), bDir ? "NewScene" : Utils::AsString(filepath.stem()));

				Ref<Asset> asset;
				if (AssetManager::Get(assetPath, &asset) == false)
				{
					m_ImGuiLayer->AddMessage("Error opening a scene. It's not a scene asset");
					EG_CORE_ERROR("Error opening a scene. It's not a scene asset {0}", assetPath);
					return false;
				}

				Ref<AssetScene> sceneAsset = Cast<AssetScene>(asset);
				if (!sceneAsset)
				{
					m_ImGuiLayer->AddMessage("Error opening a scene. It's not a scene asset");
					EG_CORE_ERROR("Error opening a scene. It's not a scene asset {0}", assetPath);
					return false;
				}
				
				m_EditorScene->SetGUID(sceneAsset->GetGUID());
				SceneSerializer::Serialize(m_EditorScene, assetPath);

				m_OpenedSceneAsset = sceneAsset;
				UpdateEditorTitle(m_OpenedSceneAsset);
			}
			else
			{
				return false;
			}
		}
		else
		{
			if (SceneSerializer::Serialize(m_EditorScene, m_OpenedSceneAsset->GetPath()))
				m_OpenedSceneAsset->SetDirty(false);
		}
		return true;
	}

	bool EditorLayer::SaveSceneAs()
	{
		if (m_EditorState != EditorState::Edit)
			return false;

		Path filepath = FileDialog::SaveFile(FileDialog::ASSET_FILTER, Project::GetContentPath());
		if (!filepath.empty())
		{
			const Path currentPath = Project::GetProjectPath();
			filepath = std::filesystem::relative(filepath, currentPath);
			const bool bDir = std::filesystem::is_directory(filepath);
			Path assetPath = AssetImporter::CreateScene(bDir ? filepath : filepath.parent_path(), bDir ? "NewScene" : Utils::AsString(filepath.stem()));

			Ref<Asset> asset;
			if (AssetManager::Get(assetPath, &asset) == false)
			{
				m_ImGuiLayer->AddMessage("Error opening a scene. It's not a scene asset");
				EG_CORE_ERROR("Error opening a scene. It's not a scene asset {0}", assetPath);
				return false;
			}

			Ref<AssetScene> sceneAsset = Cast<AssetScene>(asset);
			if (!sceneAsset)
			{
				m_ImGuiLayer->AddMessage("Error opening a scene. It's not a scene asset");
				EG_CORE_ERROR("Error opening a scene. It's not a scene asset {0}", assetPath);
				return false;
			}

			m_EditorScene->SetGUID(sceneAsset->GetGUID());
			SceneSerializer::Serialize(m_EditorScene, assetPath);

			m_OpenedSceneAsset = sceneAsset;
			UpdateEditorTitle(m_OpenedSceneAsset);
			return true;
		}

		return false;
	}

	void EditorLayer::UpdateEditorTitle(const Ref<AssetScene>& scene)
	{
		// The level editor's tab is named after the scene
		m_LevelTabTitle = scene ? Utils::AsString(scene->GetPath().stem()) : std::string("Untitled");
		m_LevelTabWindowName = m_LevelTabTitle + "###LevelEditor";

		if (!scene)
		{
			m_Window.SetWindowTitle(m_WindowTitle + std::string(" - <New Scene>"));
			return;
		}

		std::string displayName = Utils::AsString(scene->GetPath());
		const size_t contentPos = displayName.find("Content");
		if (contentPos != std::string::npos)
			displayName = displayName.substr(contentPos);

		m_Window.SetWindowTitle(m_WindowTitle + std::string(" - ") + displayName);
	}

	void EditorLayer::OnDeserialized(const EditorCamera& camera, const WindowPlacement& windowPlacement, const SceneRendererSettings& settings, bool bVSync,
		bool bRenderOnlyWhenFocused, bool bDrawNavMesh, bool bDrawMeshAABBs, bool bDrawAxisGuizmo, bool bForceDrawGuizmo, Key stopSimulationKey, bool bUpdateAnimationsInEditor, int guizmoMode)
	{
		m_Camera = camera;

		// Scene creation needs to go through this way of setting it up since we need to get Ref<Scene> immediately
		m_EditorScene = MakeRef<Scene>("Editor Scene", MakeRef<SceneRenderer>(glm::uvec2{ 1, 1 }, settings));
		SetCurrentScene(m_EditorScene);
		if (m_OpenedSceneAsset)
		{
			EG_CORE_TRACE("Loading scene '{0}'", m_OpenedSceneAsset->GetPath());

			if (SceneSerializer::Deserialize(m_EditorScene, m_OpenedSceneAsset->GetPath()))
				EG_CORE_TRACE("Loaded scene '{0}'", m_OpenedSceneAsset->GetPath());
			UpdateEditorTitle(m_OpenedSceneAsset);
		}
		else
		{
			m_OpenedSceneAsset.reset();
			AddDefaultEntities(m_EditorScene);
			UpdateEditorTitle(nullptr);
		}
		m_EditorScene->OnViewportResize((uint32_t)m_CurrentViewportSize.x, (uint32_t)m_CurrentViewportSize.y);

		Window& window = Application::Get().GetWindow();
		window.SetVSync(bVSync);
		ImGuiLayer::SelectStyle(m_EditorStyle);
		this->bRenderOnlyWhenFocused = bRenderOnlyWhenFocused;
		this->bUpdateAnimationsInEditor = bUpdateAnimationsInEditor;
		this->bDrawNavMesh = bDrawNavMesh;
		this->bDrawMeshAABBs = bDrawMeshAABBs;
		this->bDrawAxisGuizmo = bDrawAxisGuizmo;
		this->bForceDrawGuizmo = bForceDrawGuizmo;
		m_GuizmoMode = guizmoMode;
		m_StopSimulationKey = stopSimulationKey;

		window.SetWindowPlacement(windowPlacement);
		
		auto& sceneRenderer = m_CurrentScene->GetSceneRenderer();
		sceneRenderer->SetOptions(settings);
	}

	void EditorLayer::SetCurrentScene(const Ref<Scene>& scene)
	{
		m_CurrentScene = scene;
		Scene::SetCurrentScene(m_CurrentScene);
		if (scene)
			UpdateSceneEditorCamera(scene);
	}

	void EditorLayer::UpdateSceneEditorCamera(const Ref<Scene>& scene, bool bUpdateTransform)
	{
		// Save transform to restore
		const Transform oldTransform = scene->EditorCamera.GetTransform();
		scene->EditorCamera = m_Camera; // Copy camera settings

		// Reset transform back
		if (!bUpdateTransform)
			scene->EditorCamera.SetTransform(oldTransform);
	}

	void EditorLayer::UpdateSelectionVisuals()
	{
		const bool bPlaying = m_EditorState == EditorState::Play;
		m_AppliedSelectionOutline.Update(m_SceneHierarchyPanel.GetSelectedEntities(), m_CurrentScene, m_SelectionOutline, bDrawSelectionOutline && !bPlaying);
		EditorUtils::SetSelectedLightsVisualized(*m_CurrentScene, m_SceneHierarchyPanel.GetSelectedEntities(), !bPlaying);

		const Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
		if (!bPlaying && selectedEntity && selectedEntity.GetScene() == m_CurrentScene.get())
			EditorUtils::DrawSelectedComponentHelpers(*m_CurrentScene, m_SceneHierarchyPanel.GetSelectedComponent());
	}

	void EditorLayer::UpdateTextUIBounds()
	{
		const bool bPlaying = m_EditorState == EditorState::Play;
		Entity selectedEntity = m_SceneHierarchyPanel.GetSelectedEntity();
		const bool bSelectedInScene = selectedEntity && selectedEntity.GetScene() == m_CurrentScene.get();

		m_CurrentScene->TextUIDebugSelectedEntity = (!bPlaying && bSelectedInScene) ? selectedEntity.GetGUID() : GUID(0, 0);
		m_CurrentScene->bDrawAllTextUIBounds = !bPlaying && bDrawAllTextUIBounds;
	}

	void EditorLayer::UpdateGuizmo()
	{
		{
			// Camera
			const auto& editorCamera = m_EditorScene->EditorCamera;
			const auto runtimeCamera = m_CurrentScene->GetRuntimeCamera();
			const bool bEditing = m_EditorState == EditorState::Edit;
			const bool bOverriddenCamera = m_CurrentScene->IsCameraOverridden();
			if (!bOverriddenCamera && !bEditing && !runtimeCamera)
				return;

			const Camera* camera = bOverriddenCamera ? &m_CurrentScene->GetOverrideCamera()
				: bEditing ? &editorCamera : &runtimeCamera->Camera;

			SelectionGuizmo::Viewport viewport;
			viewport.Min = m_ViewportBounds[0];
			viewport.Max = m_ViewportBounds[1];
			viewport.View = bOverriddenCamera ? m_CurrentScene->GetOverrideCameraViewMatrix()
				: bEditing ? editorCamera.GetViewMatrix() : runtimeCamera->GetViewMatrix();
			viewport.Projection = camera->GetUnreversedProjection();
			if (camera->IsProjectionFlipped())
				viewport.Projection[1][1] *= -1.f; // Since in Vulkan [1][1] of Projection is flipped, we need to flip it back for Guizmo

			SelectionGuizmo::Settings settings;
			settings.Operation = m_GuizmoType;
			settings.Mode = m_GuizmoMode;
			settings.Pivot = m_GuizmoPivot;
			settings.GroupTransform = m_GuizmoGroupTransform;
			settings.Snap = &m_SnapSettings;

			SelectionGuizmo::Selection selection;
			selection.Active = m_SceneHierarchyPanel.GetSelectedEntity();
			selection.Entities = m_SceneHierarchyPanel.GetSelectedEntities();
			selection.Component = m_SceneHierarchyPanel.GetSelectedComponent();

			EditorUtils::DrawCenterOfMass(selection.Active, viewport.Projection * viewport.View, viewport.Min, viewport.Max);

			const bool bChanged = m_SelectionGuizmo.Update(selection, m_CurrentScene, viewport, settings, bEditing ? GetUndoHistory() : nullptr, m_EditorScene);
			if (bChanged && m_OpenedSceneAsset)
				m_OpenedSceneAsset->SetDirty(true);
		}

		// ImOGuizmo
		if (m_EditorState == EditorState::Edit && bDrawAxisGuizmo)
		{
			const bool bOverridenCamera = m_EditorScene->IsCameraOverridden();

			auto& editorCamera = m_EditorScene->EditorCamera;
			glm::mat4 cameraProjection = bOverridenCamera ? m_EditorScene->GetOverrideCamera().GetProjection() : editorCamera.GetProjection();
			glm::mat4 cameraViewMatrix = bOverridenCamera ? m_EditorScene->GetOverrideCameraViewMatrix() : editorCamera.GetViewMatrix();
			const bool bProjectionFlipped = editorCamera.IsProjectionFlipped();
			if (bProjectionFlipped)
				cameraProjection[1][1] *= -1.f; // Since in Vulkan [1][1] of Projection is flipped, we need to flip it back for Guizmo

			const float shortestSide = glm::min(m_ViewportBounds[1].x - m_ViewportBounds[0].x, m_ViewportBounds[1].y - m_ViewportBounds[0].y);
			const float size = shortestSide * 0.1f; // Size is ~100 per 1000pixels
			const float halfSize = size * 0.5f;

			const float x = m_ViewportBounds[0].x + halfSize;
			const float y = m_ViewportBounds[1].y - size * 1.5f;
			if (ImOGuizmo::Render(x, y, size, glm::value_ptr(cameraViewMatrix), glm::value_ptr(cameraProjection)))
			{
				if (!bOverridenCamera)
				{
					editorCamera.SetTransform(Math::DecomposeTransformMatrix(glm::inverse(cameraViewMatrix)));
				}
			}
		}
	}

	void EditorLayer::DrawMenus()
	{
		auto& sceneRenderer = m_CurrentScene->GetSceneRenderer();

		if (ImGui::BeginMenu("File"))
		{
			if (ImGui::MenuItem("New Scene", "Ctrl+N"))
			{
				m_ShowSaveScenePopupForNewScene = true;
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Save", "Ctrl+S"))
			{
				SaveScene();
			}
			if (ImGui::MenuItem("Save as...", "Ctrl+Shift+S"))
			{
				SaveSceneAs();
			}
			ImGui::Separator();

			if (ImGui::MenuItem("Open VS Solution"))
			{
				const auto& projectInfo = Project::GetProjectInfo();
				Path solutionFile = projectInfo.BasePath / (projectInfo.Name + ".sln");
				if (std::filesystem::exists(solutionFile))
				{
					Utils::OpenInExplorer(solutionFile);
				}
				else
				{
					solutionFile = projectInfo.BasePath / (projectInfo.Name + ".slnx");
					if (std::filesystem::exists(solutionFile))
					{
						Utils::OpenInExplorer(solutionFile);
					}
				}
			}
			if (ImGui::MenuItem("Generate VS Solution"))
			{
				Project::GenerateSolution(Project::GetProjectInfo());
			}
			ImGui::Separator();

			if (ImGui::MenuItem("Build the game"))
			{
				if (!Project::GetProjectInfo().GameStartupScene)
				{
					m_ImGuiLayer->AddMessage("Please set a game startup scene in Edit -> Project Settings");
				}
				else
				{
					PrepareDirtyAssets(DirtyAssetsReason::ProjectBuild);
					if (!m_ShowDirtyAssetMessage) // No unsaved assets, build.
					{
						m_AssetUsagePanel.BuildGame();
					}
				}
			}
			ImGui::Separator();

			if (ImGui::MenuItem("Close the project"))
			{
				HandleCloseRequest(false);
			}
			ImGui::Separator();

			if (ImGui::MenuItem("Exit"))
				HandleCloseRequest(true);

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Edit"))
		{
			UndoUI::DrawMenuItems(*this);
			ImGui::Separator();
			if (ImGui::MenuItem("Project Settings"))
				OpenProjectSettings();
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Windows"))
		{
			bool bConsoleOpened = m_ConsolePanel.IsOpened();
			bool bFullscreen = Application::Get().GetWindow().IsFullscreen();

			if (ImGui::Checkbox("Console", &bConsoleOpened))
				m_ConsolePanel.SetOpened(bConsoleOpened);

			bool bUnusedAssetsOpened = m_AssetUsagePanel.IsOpened();
			if (ImGui::Checkbox(AssetUsagePanel::GetWindowName(), &bUnusedAssetsOpened))
				m_AssetUsagePanel.SetOpened(bUnusedAssetsOpened);
			if (ImGui::Checkbox("Fullscreen (Shift + F11)", &bFullscreen))
				ToggleWindowFullscreenState();

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Debug"))
		{
			if (ImGui::BeginMenu("GPU Buffers"))
			{
				DrawViewModeMenuItems();
				ImGui::EndMenu();
			}

#ifdef EG_CPU_TIMINGS
			UI::Property("Show CPU timings", m_bShowCPUTimings);
#endif
#ifdef EG_GPU_TIMINGS
			UI::Property("Show GPU timings", m_bShowGPUTimings);
#endif
			bool bShowGPUMemory = m_GPUMemoryPanel.IsOpened();
			if (UI::Property("Show GPU memory usage", bShowGPUMemory))
				m_GPUMemoryPanel.SetOpened(bShowGPUMemory);

			SceneRendererSettings options = sceneRenderer->GetOptions();
			if (UI::Property("Visualize CSM", options.bVisualizeCascades, "Red, green, blue, purple. Doesn't work if there's no directional light"))
				sceneRenderer->SetOptions(options);
			if (UI::Property("Visualize Light Tiles", options.bVisualizeLightTiles, s_VisualizeTilesHelpMsg))
				sceneRenderer->SetOptions(options);

			int forcedLOD = sceneRenderer->GetForcedLOD();
			if (UI::PropertySlider("Force LOD", forcedLOD, -1, int(MeshLOD::MaxCount) - 1, "Forces meshes to be rendered using this LOD (or their last one, if they have less LODs). -1 - LODs are selected based on their size on the screen"))
				sceneRenderer->SetForcedLOD(forcedLOD);

			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Help"))
		{
			if (ImGui::MenuItem("Shortcuts"))
				m_bShowShortcuts = true;

			if (ImGui::MenuItem("Open Projects with this Editor..."))
				ProjectFileAssociationWidget::Open();
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("Shows which program opens project files (%s) when they're double-clicked, and lets you register this editor", Project::GetExtension());

			ImGui::Separator();

			if (ImGui::MenuItem("About"))
				m_bShowAbout = true;

			ImGui::EndMenu();
		}
	}

	void EditorLayer::DrawDebugWindows()
	{
		if (m_bShowShortcuts)
			DrawShortcutsWindow(&m_bShowShortcuts);

		if (m_bShowAbout)
			DrawAboutWindow(&m_bShowAbout);

#ifdef EG_GPU_TIMINGS
		if (m_bShowGPUTimings)
		{
			static GPUTimingsContainer timings;
			static bool bPaused = false;

			// Reserve enough left-over height for 1 separator + 1 property text
			const float footer_height_to_reserve = ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeightWithSpacing() + 3.f;

			if (!bPaused)
				timings = RenderManager::GetTimings();

			ImGui::Begin("GPU Timings", &m_bShowGPUTimings);

			if (ImGui::BeginChild("ScrollingRegion", ImVec2(0, -footer_height_to_reserve), false, ImGuiWindowFlags_HorizontalScrollbar))
			{
				UI::BeginPropertyGrid("GPUTimings");

				UI::Text("Pass name", "Time (ms)", "Timings will probably display incorrect data if two or more viewports are rendered (e.g., asset visualization)");
				ImGui::Separator();

				for (auto& data : timings)
					DisplayTiming(data);

				UI::EndPropertyGrid();
			}
			ImGui::EndChild();
			ImGui::Separator();

			UI::BeginPropertyGrid("GPUTimings");
			UI::Property("Pause", bPaused);
			UI::EndPropertyGrid();

			ImGui::End();
		}
#endif

#ifdef EG_CPU_TIMINGS
		if (m_bShowCPUTimings)
		{
			static CPUTimingsContainer timingsPerThread;
			static bool bPaused = false;

			if (!bPaused)
				timingsPerThread = Application::Get().GetCPUTimings();

			ImGui::Begin("CPU Timings", &m_bShowCPUTimings);

			// Reserve enough left-over height for 1 separator + 1 property text
			const float footer_height_to_reserve = ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeightWithSpacing() + 3.f;
			if (ImGui::BeginChild("CPUTimingsPerThread", ImVec2(0, -footer_height_to_reserve), false, ImGuiWindowFlags_HorizontalScrollbar))
			{
				for (auto& [threadID, timings] : timingsPerThread)
				{
					const std::string_view threadName = Application::Get().GetThreadName(threadID);
					ImGui::PushID(threadName.data());
					ImGui::Separator();
					if (UI::PushTreeNode(threadName, true))
					{
						UI::BeginPropertyGrid("CPUTimings");

						UI::Text("Name", "Time (ms)", "Timings will probably display incorrect data if two or more viewports are rendered (e.g., asset visualization)");
						ImGui::Separator();

						for (auto& timing : timings)
							DisplayTiming(timing);

						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}
					ImGui::PopID();
				}
			}
			ImGui::EndChild();

			ImGui::Separator();

			UI::BeginPropertyGrid("CPUTimings");
			UI::Property("Pause", bPaused);
			UI::EndPropertyGrid();

			ImGui::End();
		}
#endif

		m_GPUMemoryPanel.OnImGuiRender();
	}

	void EditorLayer::DrawSceneSettings()
	{
		auto& sceneRenderer = m_CurrentScene->GetSceneRenderer();
		bool bChanged = false;

		ImGui::PushID("SceneSettings");
		ImGui::Begin("Scene Settings");
		m_SceneSettingsEditTracker.BeginFrame(GetUndoHistory(), m_CurrentScene);

		if (m_OpenedSceneAsset)
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Scene Asset", true))
			{
				const bool bSimulating = m_EditorState != EditorState::Edit;
				if (bSimulating)
					UI::PushItemDisabled();

				UI::BeginPropertyGrid("SceneAssetSettings");
				const bool bWasAlwaysIncluded = m_OpenedSceneAsset->IsAlwaysIncludedInGameBuilds();
				bool bAlwaysInclude = bWasAlwaysIncluded;
				if (UI::Property("Always build", bAlwaysInclude, s_AlwaysIncludeInGameBuildsHelpMsg))
				{
					// It's recorded directly, so the edits in progress (of this panel and the others) are recorded first
					UndoHistory* history = GetUndoHistory();
					if (history)
						history->FlushPendingEdits();

					m_OpenedSceneAsset->SetAlwaysIncludedInGameBuilds(bAlwaysInclude);

					// It's saved with the scene, so it's a part of the scene's history
					if (history)
					{
						const Weak<AssetScene> weakAsset = m_OpenedSceneAsset;
						history->Record("Edit Always Build", MakeScope<ValueCommand<bool>>(bWasAlwaysIncluded, bAlwaysInclude,
							[weakAsset](const bool& bValue)
							{
								if (const Ref<AssetScene> asset = weakAsset.lock())
									asset->SetAlwaysIncludedInGameBuilds(bValue);
							},
							[weakAsset]() { return !weakAsset.expired(); }));
					}
				}
				UI::EndPropertyGrid();

				if (bSimulating)
					UI::PopItemDisabled();
				UI::PopTreeNode();
			}
		}

		{
			ImGui::Separator();
			if (UI::PushTreeNode("Physics Settings", true))
			{
				UI::BeginPropertyGrid("PhysicsSceneSettings");

				const bool bSimulating = m_EditorState != EditorState::Edit;
				glm::vec3 gravity = m_CurrentScene->GetGravity();
				uint32_t updateRate = m_CurrentScene->GetPhysicsUpdateRate();
				bool bDebugOnPlay = m_CurrentScene->IsPhysicsDebugOnPlayEnabled();
				DebugType debugType = m_CurrentScene->GetPhysicsDebugType();

				if (UI::PropertyDrag("Gravity", gravity, 0.1f))
				{
					m_CurrentScene->SetGravity(gravity);
					bChanged = true;
				}
				if (UI::PropertyDrag("Update Rate", updateRate, 15, 30, 360, "Defines physics update rate (fps)"))
				{
					m_CurrentScene->SetPhysicsUpdateRate(updateRate);
					bChanged = true;
				}

				if (PhysicsEngine::IsVisualDebuggingSupported())
				{
					if (bSimulating)
						UI::PushItemDisabled();

					if (UI::Property("Debug on Play", bDebugOnPlay, "If enabled, debugging session will start when game simulation starts. You need to use PhysX Visual Debugger"))
					{
						m_CurrentScene->SetPhysicsDebugOnPlay(bDebugOnPlay);
						bChanged = true;
					}
					if (UI::ComboEnum("Debug Type", debugType, s_PhysicsDebugTypeHelpMsg))
					{
						m_CurrentScene->SetPhysicsDebugType(debugType);
						bChanged = true;
					}

					if (bSimulating)
						UI::PopItemDisabled();
				}


				UI::EndPropertyGrid();
				UI::PopTreeNode();
			}
		}

		ImGui::End();
		ImGui::PopID();

		if (bChanged && m_OpenedSceneAsset)
			m_OpenedSceneAsset->SetDirty(true);
	}

	void EditorLayer::DrawRendererSettings()
	{
		ImGui::Begin("Renderer Settings");
		m_RendererSettingsEditTracker.BeginFrame(GetUndoHistory(), m_CurrentScene);

		// A scene sequence can override some of these while it plays or is previewed. The values
		// shown here are always the scene's own ones, so editing some of them might have no effect.
		if (m_CurrentScene->IsPostProcessOverridden())
			ImGui::TextColored(ImVec4(0.9f, 0.75f, 0.25f, 1.f), "Some settings are currently overridden by a Scene Sequence");

		UI::BeginPropertyGrid("RendererSettingsPanel");

		auto& sceneRenderer = m_CurrentScene->GetSceneRenderer();
		SceneRendererSettings options = sceneRenderer->GetOptions();
		bool bSettingsChanged = false;

		bool bVSync = Application::Get().GetWindow().IsVSync();
		if (UI::Property("VSync", bVSync))
		{
			EG_CORE_TRACE("Changed VSync to: {}", bVSync);
			Application::Get().GetWindow().SetVSync(bVSync);
		}

		UI::EndPropertyGrid();

		// Tonemapping & Exposure
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Tonemapping & Exposure", true))
			{
				UI::BeginPropertyGrid("Tonemapping Settings");

				bSettingsChanged |= UI::ComboEnum<TonemappingMethod>("Tonemapping", options.Tonemapping);

				if (options.AutoExposure.bEnable)
					UI::PushItemDisabled();
				bSettingsChanged |= UI::PropertyDrag("Exposure", options.Exposure, 0.1f, 0.0f, 100.f, "Disabled, if Auto Exposure is used");
				if (options.AutoExposure.bEnable)
					UI::PopItemDisabled();

				bSettingsChanged |= UI::PropertyDrag("Gamma", options.Gamma, 0.1f, 0.0f, 10.f);
				bSettingsChanged |= UI::Property("Dithering", options.bDithering, "Hides the banding of smooth gradients by adding a bit of blue noise");

				UI::EndPropertyGrid();

				// Photo Linear Tonemapping Settings
				if (options.Tonemapping == TonemappingMethod::PhotoLinear)
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Photo Linear tonemapping", true))
					{
						UI::BeginPropertyGrid("PhotoSettings");

						auto params = options.PhotoLinearTonemappingParams;
						bool bChanged = false;
						if (UI::PropertyDrag("Sensitivity", params.Sensitivity, 0.01f))
						{
							EG_CORE_TRACE("Changed Photo Linear sensitivity to: {}", params.Sensitivity);
							bChanged = true;
						}
						if (UI::PropertyDrag("Exposure time (sec)", params.ExposureTime, 0.01f))
						{
							EG_CORE_TRACE("Changed Photo Linear Exposure time to: {}", params.ExposureTime);
							bChanged = true;
						}
						if (UI::PropertyDrag("F-Stop", params.FStop, 0.01f))
						{
							EG_CORE_TRACE("Changed Photo Linear F-Stop to: {}", params.FStop);
							bChanged = true;
						}

						if (bChanged)
							options.PhotoLinearTonemappingParams = params;

						bSettingsChanged |= bChanged;

						UI::PopTreeNode();
						UI::EndPropertyGrid();
					}
				}

				// Filmic Tonemapping settings
				if (options.Tonemapping == TonemappingMethod::Filmic)
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Filmic tonemapping", true))
					{
						UI::BeginPropertyGrid("FilmicSettings");

						if (UI::PropertyDrag("White Point", options.FilmicTonemappingParams.WhitePoint, 0.05f))
						{
							EG_CORE_TRACE("Changed Filmic White Point to: {}", options.FilmicTonemappingParams.WhitePoint);
							bSettingsChanged = true;
						}
						UI::PopTreeNode();

						UI::EndPropertyGrid();
					}
				}

				// AgX Tonemapping settings
				if (options.Tonemapping == TonemappingMethod::AgX)
				{
					ImGui::Separator();
					if (UI::PushTreeNode("AgX tonemapping", true))
					{
						auto& agx = options.AgXTonemappingParams;

						UI::BeginPropertyGrid("AgXSettings");

						if (UI::PropertyDrag("Slope", agx.Slope, 0.01f))
						{
							EG_CORE_TRACE("Changed AgX Slope to: {}", agx.Slope);
							bSettingsChanged = true;
						}

						if (UI::PropertyDrag("Power", agx.Power, 0.01f))
						{
							EG_CORE_TRACE("Changed AgX Power to: {}", agx.Power);
							bSettingsChanged = true;
						}

						if (UI::PropertyDrag("Offset", agx.Offset, 0.01f))
						{
							EG_CORE_TRACE("Changed AgX Offset to: {}", agx.Offset);
							bSettingsChanged = true;
						}

						if (UI::PropertyDrag("Saturation", agx.Saturation, 0.01f))
						{
							EG_CORE_TRACE("Changed AgX Saturation to: {}", agx.Saturation);
							bSettingsChanged = true;
						}
						UI::EndPropertyGrid();

						ImGui::Separator();

						// Buttons to reset AgX settings
						{
							constexpr int buttonCount = 3;
							const float totalWidth = ImGui::GetContentRegionAvail().x;
							const float spacing = ImGui::GetStyle().ItemSpacing.x;
							const float buttonWidth = (totalWidth - spacing * (buttonCount - 1)) / buttonCount;

							if (ImGui::Button("Default", ImVec2(buttonWidth, 0)))
							{
								agx = AgXTonemappingSettings::GetDefaultLook();
								bSettingsChanged = true;
							}
							ImGui::SameLine();

							if (ImGui::Button("Punchy Look", ImVec2(buttonWidth, 0)))
							{
								agx = AgXTonemappingSettings::GetPunchyLook();
								bSettingsChanged = true;
							}
							ImGui::SameLine();

							if (ImGui::Button("Golden Look", ImVec2(buttonWidth, 0)))
							{
								agx = AgXTonemappingSettings::GetGoldenLook();
								bSettingsChanged = true;
							}
						}

						UI::PopTreeNode();
					}
				}

				// Auto Exposure settings
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Auto Exposure"))
					{
						UI::BeginPropertyGrid("Auto Exposure Settings");

						auto& settings = options.AutoExposure;

						bSettingsChanged |= UI::Property("Enable", settings.bEnable);
						bSettingsChanged |= UI::Property("Half Resolution", settings.bHalfResolution, "If set to true, histogram calculation are performed in half-res, hence improving performance by the cost of the quality.");
						bSettingsChanged |= UI::PropertyDrag("Min Luminance (log)", settings.MinLogLum, 0.1f, 0.f, 0.f, "Logarithmic value");
						bSettingsChanged |= UI::PropertyDrag("Max Luminance (log)", settings.MaxLogLum, 0.1f, 0.f, 0.f, "Logarithmic value");
						if (UI::PropertyDrag("Adaptation Speed", settings.AdaptationSpeed, 0.05f, 0.f, 0.f, "Controls how fast Auto Exposure reacts to changes"))
						{
							settings.AdaptationSpeed = glm::max(settings.AdaptationSpeed, 0.f);
							bSettingsChanged = true;
						}
						if (UI::PropertyDrag("Adaptation Key", settings.AdaptationKey, 0.01f, 0.f, 0.f, "Controls the final Exposure"))
						{
							settings.AdaptationKey = glm::max(settings.AdaptationKey, 0.f);
							bSettingsChanged = true;
						}

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				UI::PopTreeNode();
			}
		}

		// Anti-Aliasing
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Anti-Aliasing"))
			{
				UI::BeginPropertyGrid("Anti-Aliasing Settings");

				if (UI::ComboEnum<AAMethod>("Anti-Aliasing", options.AA))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed AA to: {}", magic_enum::enum_name(options.AA));
				}

				if (UI::Property("Geometric Specular Anti-Aliasing", options.bGeometricSpecularAA))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Geometric Specular Anti-aliasing to: {}", options.bGeometricSpecularAA);
				}

				UI::EndPropertyGrid();

				// MSAA settings
				if (options.AA == AAMethod::MSAA)
				{
					ImGui::Separator();
					if (UI::PushTreeNode("MSAA", true))
					{
						UI::BeginPropertyGrid("MSAA Settings");

						MSAASettings& settings = options.MSAAParams;

						if (UI::ComboEnum("Samples", settings.Samples))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed MSAA samples to: {}", Utils::GetEnumName(settings.Samples));
						}

						if (UI::PropertySlider("Edge Threshold", settings.EdgeThreshold, 0.0f, 1.0f))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed MSAA Edge Threshold to: {}", settings.EdgeThreshold);
						}

						if (UI::Property("Visualize Edges", settings.bVisualizeEdges))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed MSAA Visualize Edges to: {}", settings.bVisualizeEdges);
						}

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				UI::PopTreeNode();
			}
		}

		// Ambient Occlusion
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Ambient Occlusion"))
			{
				UI::BeginPropertyGrid("Ambient Occlusion Settings");

				// Ambient Occlusion method
				{
					const AmbientOcclusion oldAO = options.AO;
					if (UI::ComboEnum<AmbientOcclusion>("Ambient Occlusion", options.AO))
					{
						bSettingsChanged = true;
						EG_CORE_TRACE("Changed AO to: {}", magic_enum::enum_name(options.AO));

						if (options.AO == AmbientOcclusion::None)
						{
							if (m_VisualizingGBufferType == GBufferVisualizingType::AO)
							{
								SetVisualizingBufferType(GBufferVisualizingType::Final);
								m_ViewportImage = sceneRenderer->GetOutput();
							}
						}
					}
				}

				UI::EndPropertyGrid();

				// SSAO settings
				if (options.AO == AmbientOcclusion::SSAO)
				{
					ImGui::Separator();
					if (UI::PushTreeNode("SSAO", true))
					{
						UI::BeginPropertyGrid("SSAO Settings");

						SSAOSettings& settings = options.SSAOSettings;
						int samples = (int)settings.GetNumberOfSamples();
						float radius = settings.GetRadius();
						float bias = settings.GetBias();

						if (UI::PropertyDrag("Samples", samples, 2, 2, INT_MAX))
						{
							settings.SetNumberOfSamples(uint32_t(samples));
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed SSAO Samples Number to: {}", settings.GetNumberOfSamples());
						}
						if (UI::PropertyDrag("Radius", radius, 0.01f))
						{
							settings.SetRadius(radius);
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed SSAO Radius to: {}", settings.GetRadius());
						}
						if (UI::PropertyDrag("Bias", bias, 0.01f))
						{
							settings.SetBias(bias);
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed SSAO Bias to: {}", settings.GetBias());
						}

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				// GTAO settings
				if (options.AO == AmbientOcclusion::GTAO)
				{
					ImGui::Separator();
					if (UI::PushTreeNode("GTAO", true))
					{
						UI::BeginPropertyGrid("GTAO Settings");

						GTAOSettings& settings = options.GTAOSettings;
						if (UI::PropertyDrag("Samples", settings.Quality.NumberOfSamples, 1, 1, 12))
						{
							settings.Quality.NumberOfSamples = glm::min(12u, settings.Quality.NumberOfSamples);

							bSettingsChanged = true;
							EG_CORE_TRACE("Changed GTAO Samples Number to: {}", settings.Quality.NumberOfSamples);
						}
						if (UI::PropertyDrag("Steps per Sample", settings.Quality.StepsPerSample, 1, 1, 6))
						{
							settings.Quality.StepsPerSample = glm::min(6u, settings.Quality.StepsPerSample);

							bSettingsChanged = true;
							EG_CORE_TRACE("Changed GTAO Steps per Sample to: {}", settings.Quality.StepsPerSample);
						}
						if (UI::PropertyDrag("Number of Blur Passes", settings.Quality.NumberOfBlurPasses, 1, 1, 10))
						{
							settings.Quality.NumberOfBlurPasses = glm::max(1u, settings.Quality.NumberOfBlurPasses);

							bSettingsChanged = true;
							EG_CORE_TRACE("Changed GTAO Number of Blur Passes to: {}", settings.Quality.NumberOfBlurPasses);
						}
						if (UI::PropertyDrag("Radius", settings.Radius, 0.01f))
						{
							settings.Radius = glm::max(0.0f, settings.Radius);

							bSettingsChanged = true;
							EG_CORE_TRACE("Changed GTAO Radius to: {}", settings.Radius);
						}
						if (UI::PropertyDrag("Falloff Range", settings.FalloffRange, 0.01f, 0.0f, FLT_MAX, "Distant samples contribute less"))
						{
							settings.FalloffRange = glm::max(0.0f, settings.FalloffRange);

							bSettingsChanged = true;
							EG_CORE_TRACE("Changed GTAO Falloff Range to: {}", settings.FalloffRange);
						}
						if (UI::Property("Generate Bent Normals", settings.bGenerateBentNormals, s_GTAOBentNormalHelpMsg))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed GTAO `bGenerateBentNormals` to: {}", settings.bGenerateBentNormals);
						}
						if (UI::Property("Half Res", settings.bHalfRes, "If enabled, GTAO will be computed in half resolution"))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed GTAO HalfRes to: {}", settings.bHalfRes);
						}

						UI::EndPropertyGrid();

						ImGui::Separator();

						// Buttons to reset GTAO settings
						{
							constexpr int buttonCount = 4;
							const float totalWidth = ImGui::GetContentRegionAvail().x;
							const float spacing = ImGui::GetStyle().ItemSpacing.x;
							const float buttonWidth = (totalWidth - spacing * (buttonCount - 1)) / buttonCount;

							if (ImGui::Button("Low", ImVec2(buttonWidth, 0)))
							{
								settings.Quality = GTAOSettings::GetLowQuality();
								bSettingsChanged = true;
							}
							ImGui::SameLine();

							if (ImGui::Button("Medium", ImVec2(buttonWidth, 0)))
							{
								settings.Quality = GTAOSettings::GetMediumQuality();
								bSettingsChanged = true;
							}
							ImGui::SameLine();

							if (ImGui::Button("High", ImVec2(buttonWidth, 0)))
							{
								settings.Quality = GTAOSettings::GetHighQuality();
								bSettingsChanged = true;
							}
							ImGui::SameLine();

							if (ImGui::Button("Ultra", ImVec2(buttonWidth, 0)))
							{
								settings.Quality = GTAOSettings::GetUltraQuality();
								bSettingsChanged = true;
							}
						}

						UI::PopTreeNode();
					}
				}

				UI::PopTreeNode();
			}
		}

		// Shadow Resolutions settings
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Shadows"))
			{
				UI::BeginPropertyGrid("Shadow Settings");

				bSettingsChanged |= UI::Property("Enable Translucent Shadows", options.bTranslucentShadows);
				bSettingsChanged |= UI::Property("Enable Soft Shadows", options.bEnablePCSS, "Percentage-Closer Soft Shadows (PCSS). Shadows get softer the farther they are from what casts them, and the bigger the light's source is.\nWhen disabled, shadows are hard, filtered using a 3x3 PCF filter");
				bSettingsChanged |= UI::Property("Enable CSM smooth transition", options.bEnableCSMSmoothTransition, "Enable smooth transition of cascaded shadows (affects shadows that are casted by directional light)");

				ImGui::Separator();

				ShadowMapsSettings& settings = options.ShadowsSettings;
				bSettingsChanged |= UI::Property("Use 16-bit Depth", settings.bUse16BitDepth, "16-bit shadow maps instead of 32-bit ones. Half the memory & bandwidth. Point, spot & rect lights use larger near planes for precision, and casters closer than them still cast shadows");
				if (UI::PropertyDrag("Point Light ShadowMap Size", settings.PointLightShadowMapSize, 32.f, 0, 4096))
				{
					settings.PointLightShadowMapSize = glm::max(settings.PointLightShadowMapSize, ShadowMapsSettings::MinPointLightShadowMapSize);
					EG_CORE_TRACE("Point Light ShadowMap Size changed to: {}", settings.PointLightShadowMapSize);
					bSettingsChanged = true;
				}

				if (UI::PropertyDrag("Spot Light ShadowMap Size", settings.SpotLightShadowMapSize, 32.f, 0, 4096))
				{
					settings.SpotLightShadowMapSize = glm::max(settings.SpotLightShadowMapSize, ShadowMapsSettings::MinSpotLightShadowMapSize);
					EG_CORE_TRACE("Spot Light ShadowMap Size changed to: {}", settings.SpotLightShadowMapSize);
					bSettingsChanged = true;
				}

				if (UI::PropertyDrag("Rect Light ShadowMap Size", settings.RectLightShadowMapSize, 32.f, 0, 4096))
				{
					settings.RectLightShadowMapSize = glm::max(settings.RectLightShadowMapSize, ShadowMapsSettings::MinRectLightShadowMapSize);
					EG_CORE_TRACE("Rect Light ShadowMap Size changed to: {}", settings.RectLightShadowMapSize);
					bSettingsChanged = true;
				}

				ImGui::Separator();

				for (uint32_t i = 0; i < RendererConfig::CascadesCount; ++i)
				{
					const std::string name = std::string("Dir Light ShadowMap Size #") + std::to_string(i + 1);
					if (UI::PropertyDrag(name, settings.DirLightShadowMapSizes[i], 32.f, 0, 16384))
					{
						settings.DirLightShadowMapSizes[i] = glm::max(settings.DirLightShadowMapSizes[i], ShadowMapsSettings::MinDirLightShadowMapSize);
						EG_CORE_TRACE("{} changed to: {}", name, settings.DirLightShadowMapSizes[i]);
						bSettingsChanged = true;
					}
				}

				UI::EndPropertyGrid();

				// Screen Space Shadow settings
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Screen Space Shadows"))
					{
						UI::BeginPropertyGrid("ScreenSpaceSettings");

						auto& settings = options.ScreenSpaceShadows;
						bSettingsChanged |= UI::PropertyDrag("Samples", settings.Samples, 1, 1, int(ScreenSpaceShadowsSettings::MaxSamples), "Number of shadow samples per-pixel. Determines overall cost, as this value controls the length of the shadow (in pixels)");
						bSettingsChanged |= UI::PropertyDrag("Hard Shadow Samples", settings.HardShadowSamples, 1, 0, int(ScreenSpaceShadowsSettings::MaxSamples), "Number of initial shadow samples that will produce a hard shadow, and not perform sample-averaging. This trades aliasing for grounding pixels very close to the shadow caster.");
						bSettingsChanged |= UI::PropertyDrag("Fade Out Samples", settings.FadeOutSamples, 1, 0, int(ScreenSpaceShadowsSettings::MaxSamples), "Number of samples that will fade out at the end of the shadow (for a minor cost).");
						bSettingsChanged |= UI::PropertyDrag("Surface Thickness", settings.SurfaceThickness, 0.005f, 0, 1.0, "This is the assumed thickness of each pixel for shadow-casting, measured as a percentage of the difference in non-linear depth between the sample and FarDepthValue (which is 1.0).");
						bSettingsChanged |= UI::PropertyDrag("Bilinear Threshold", settings.BilinearThreshold, 0.005f, 0, 1.0, s_ScreenSpaceShadowsBilinearThresholdHelpMsg);
						bSettingsChanged |= UI::PropertyDrag("Shadow Contrast", settings.ShadowContrast, 0.01f, 1.0f, FLT_MAX, "A contrast boost is applied to the transition in/out of shadow. Must be >= 1.0");
						bSettingsChanged |= UI::Property("Ignore Edge Pixels", settings.bIgnoreEdgePixels, s_ScreenSpaceShadowsIgnoreEdgePixelsHelpMsg);
						bSettingsChanged |= UI::Property("Use Precision Offset", settings.bUsePrecisionOffset, "A small offset is applied to account for an imprecise depth buffer");
						bSettingsChanged |= UI::Property("Offset samples", settings.bBilinearSamplingOffsetMode, s_ScreenSpaceShadowsBilinearSamplingOffsetModeHelpMsg);
						bSettingsChanged |= UI::Property("Use Early Out", settings.bUseEarlyOut, s_ScreenSpaceShadowsEarlyOutHelpMsg);
						bSettingsChanged |= UI::Property("Debug Output Edge Mask", settings.bDebugOutputEdgeMask);

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				UI::PopTreeNode();
			}
		}

		// Screen Space Reflections settings
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Screen Space Reflections"))
			{
				UI::BeginPropertyGrid("ScreenSpaceReflectionsSettings");

				auto& settings = options.ScreenSpaceReflections;

				bSettingsChanged |= UI::Property("Enable", settings.bEnable);
				bSettingsChanged |= UI::Property("Temporal Variance Guided Tracing", settings.bTemporalVarianceGuidedTracing, "Controls whether a ray should be spawned on pixels where a temporal variance is detected or not.");
				bSettingsChanged |= UI::PropertySlider("Variance Threshold", settings.VarianceThreshold, 0.f, 1.f, "Luminance differences between history results will trigger an additional ray if they are greater than this threshold value.");
				bSettingsChanged |= UI::PropertyDrag("Depth Buffer Thickness", settings.DepthBufferThickness, 0.001f, 0.f, 1.f, "A bias for accepting hits. Larger values can cause streaks, lower values can cause holes.");
				bSettingsChanged |= UI::Property("Adaptive Depth Thickness", settings.bAdaptiveDepthThickness, "Accept hits within the depth change of the hit texel itself, and fade out only hits behind it over the depth buffer thickness (how thick surfaces are assumed to be). Avoids holes on surfaces seen at grazing angles with a small thickness. Off: the thickness fades out all hits.");
				bSettingsChanged |= UI::PropertySlider("Temporal Stability Factor", settings.TemporalStabilityFactor, 0.f, 1.f, "A factor to control the accmulation of history values. Higher values reduce noise, but are more likely to exhibit ghosting artefacts.");
				bSettingsChanged |= UI::PropertySlider("Roughness Threshold", settings.RoughnessThreshold, 0.f, 1.f, "Regions with a roughness value greater than this threshold won't spawn rays.");
				if (UI::PropertySlider("Samples Per Quad", settings.SamplesPerQuad, 1, 4, "The minimum number of rays per quad. Variance guided tracing can increase this up to a maximum of 4."))
				{
					if (settings.SamplesPerQuad == 3)
						settings.SamplesPerQuad = 4;
					bSettingsChanged = true;
				}
				bSettingsChanged |= UI::PropertyDrag("Max Traversal Iterations", settings.MaxTraversalIterations, 1, 1, 256, "Caps the maximum number of lookups that are performed from the depth buffer hierarchy. Most rays should terminate after approximately 20 lookups.");
				bSettingsChanged |= UI::PropertyDrag("Min Traversal Occupancy", settings.MinTraversalOccupancy, 1, 1, 32, "Exit the core loop early if less than this number of threads are running.");
				bSettingsChanged |= UI::Property("Infinite Miss Ray Length", settings.bInfiniteMissRayLength, "Reproject reflections of rays that fall back to the environment map as infinitely far away (like the environment map), instead of as far as the ray march went. Reduces their smearing when the camera moves.");
				bSettingsChanged |= UI::Property("Visualize Reflection", settings.bVisualizeReflections);

				UI::EndPropertyGrid();
				UI::PopTreeNode();
			}
		}

		// Sky Light
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Sky Light"))
			{
				UI::BeginPropertyGrid("Sky Light Settings");

				if (UI::PropertyDrag("Sky Light Update Frames", options.SkyLightUpdateFrames, 0.1f, 1, 16, s_SkyLightUpdateFramesHelpMsg))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Sky Light Update Frames to: {}", options.SkyLightUpdateFrames);
				}

				if (UI::PropertyDrag("Sky Light Update Interval", options.SkyLightUpdateInterval, 0.1f, 0.f, FLT_MAX, s_SkyLightUpdateIntervalHelpMsg))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Sky Light Update Interval to: {}", options.SkyLightUpdateInterval);
				}

				UI::EndPropertyGrid();
				UI::PopTreeNode();
			}
		}

		// Volumetric settings
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Volumetric Lights"))
			{
				UI::BeginPropertyGrid("Volumetric Lights Settings");

				VolumetricLightsSettings& settings = options.VolumetricSettings;
				if (UI::Property("Enable Volumetric Lights", settings.bEnable, s_EnableVolumetricLightsHelpMsg))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Enabled Volumetric Lights: {}", settings.bEnable);
				}

				if (UI::Property("Enable Volumetric Fog", settings.bFogEnable))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Enabled Volumetric Fog: {}", settings.bFogEnable);
				}

				if (UI::ComboEnum("Resolution", settings.EvalResolution, "Resolution at which volumetrics will be computed"))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Volumetric Lights Resolution changed to: {}", Utils::GetEnumName(settings.EvalResolution));
				}

				if (UI::PropertyDrag("Samples", settings.Samples, 1.f, 1, 0, "Use with caution! Making it to high might kill the performance. Especially if the light casts shadows"))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Samples to: {}", settings.Samples);
				}
				if (UI::PropertyDrag("Max Scattering Distance", settings.MaxScatteringDistance, 1.f, 0.f, FLT_MAX))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Max Scattering Distance to: {}", settings.MaxScatteringDistance);
				}
				if (UI::PropertyDrag("Density", settings.Density, 0.001f, 0.f, FLT_MAX, "Extinction coefficient. Higher values make the light scatter more, and the scene behind the medium fade out faster"))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Density to: {}", settings.Density);
				}
				if (UI::PropertyDrag("Fog Speed", settings.FogSpeed, 0.01f))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Fog Speed to: {}", settings.FogSpeed);
				}
				if (UI::PropertyDrag("Fog Scale", settings.FogScale, 0.1f, VolumetricLightsSettings::MinFogScale, FLT_MAX, "World units covered by one tile of the fog noise. Bigger values make bigger fog shapes"))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Fog Scale to: {}", settings.FogScale);
				}
				if (UI::PropertyDrag("Wind Direction", settings.WindDirection, 0.01f, 0.f, 0.f, "Direction in which the volumetric fog moves"))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Wind Direction to: {}", settings.WindDirection);
				}
				if (UI::PropertyColor("Albedo", settings.Albedo, false))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Albedo to: {}", settings.Albedo);
				}
				if (UI::PropertyDrag("Anisotropy", settings.Anisotropy, 0.05f, -1.f, 1.f))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Volumetric Anisotropy to: {}", settings.Anisotropy);
				}

				UI::EndPropertyGrid();
				UI::PopTreeNode();
			}
		}

		// Fog settings
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Fog"))
			{
				UI::BeginPropertyGrid("Fog Settings");

				FogSettings& settings = options.FogSettings;
				if (UI::Property("Enable Fog", settings.bEnable))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Enabled Fog: {}", settings.bEnable);
				}

				bSettingsChanged |= UI::ComboEnum<FogEquation>("Equation", settings.Equation);
				bSettingsChanged |= UI::PropertyColor("Color", settings.Color);
				bSettingsChanged |= UI::PropertyDrag("Min Distance", settings.MinDistance, 0.5f, 0.f, 0.f, "Everything closer won't be affected by the fog. Used by Linear equation");
				bSettingsChanged |= UI::PropertyDrag("Max Distance", settings.MaxDistance, 0.5f, 0.f, 0.f, "Everything after this distance is fog. Used by Linear equation");
				bSettingsChanged |= UI::PropertyDrag("Density", settings.Density, 0.001f, 0.f, 0.f, "Used by Exponential equations");

				UI::EndPropertyGrid();
				UI::PopTreeNode();
			}
		}

		// Post Effects
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Post Effects"))
			{
				UI::BeginPropertyGrid("Post Effects Settings");
				bSettingsChanged |= UI::PropertySlider("Black-out", options.BlackOut, 0.f, 1.f, "0 - no effect, 1 - the scene is fully black. Doesn't affect 2D UI");
				UI::EndPropertyGrid();

				// Bloom settings
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Bloom"))
					{
						UI::BeginPropertyGrid("Bloom Settings");

						BloomSettings& settings = options.BloomSettings;
						if (UI::Property("Enable Bloom", settings.bEnable))
						{
							EG_CORE_TRACE("Enabled Bloom: {}", settings.bEnable);
							bSettingsChanged = true;
						}

						if (UI::PropertyDrag("Threshold", settings.Threshold, 0.05f))
						{
							settings.Threshold = std::max(0.f, settings.Threshold);
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed Bloom Threshold to: {}", settings.Threshold);
						}
						if (UI::PropertyDrag("Intensity", settings.Intensity, 0.05f))
						{
							settings.Intensity = std::max(0.f, settings.Intensity);
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed Bloom Intensity to: {}", settings.Intensity);
						}
						if (UI::PropertyDrag("Dirt Intensity", settings.DirtIntensity, 0.05f))
						{
							settings.DirtIntensity = std::max(0.f, settings.DirtIntensity);
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed Bloom Dirt Intensity to: {}", settings.DirtIntensity);
						}
						if (UI::PropertyDrag("Knee", settings.Knee, 0.01f))
						{
							settings.Knee = std::max(0.f, settings.Knee);
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed Bloom Knee to: {}", settings.Knee);
						}
						if (EditorResources::DrawAssetSelection("Dirt", settings.Dirt))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed Bloom Dirt Texture to: {}", settings.Dirt ? settings.Dirt->GetPath() : "None");
						}

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				// DOF settings
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Depth of Field"))
					{
						UI::BeginPropertyGrid("DOF Settings");

						auto& settings = options.DOFSettings;

						bSettingsChanged |= UI::PropertyDrag("Aperture Shape X", settings.ApertureShape.x, 0.1f, 0.f, 2.f);
						bSettingsChanged |= UI::PropertyDrag("Aperture Shape Y", settings.ApertureShape.y, 0.1f, 0.f, 2.f);
						bSettingsChanged |= UI::PropertyDrag("Aperture Size", settings.ApertureSize, 0.01f, 0.f, FLT_MAX, "Set to 0 to disable DoF");
						bSettingsChanged |= UI::PropertyDrag("Focal Length", settings.FocalLength, 0.01f);
						bSettingsChanged |= UI::PropertyDrag("COC Scale", settings.COCScale, 0.1f, 0.f, FLT_MAX, "Circle of Confusion scale");
						bSettingsChanged |= UI::PropertyDrag("Max COC", settings.MaxCOC, 0.1f, 0.f, FLT_MAX, "Max Circle of Confusion");
						bSettingsChanged |= UI::Property("Debug Output", settings.bDebugOutput);

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				// Motion Blur settings
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Motion Blur"))
					{
						UI::BeginPropertyGrid("Motion Blur Settings");

						auto& settings = options.MotionBlur;

						bSettingsChanged |= UI::Property("Enable", settings.bEnable);
						bSettingsChanged |= UI::PropertySlider("Num Samples", settings.NumSamples, 1u, 64u);
						bSettingsChanged |= UI::PropertySlider("Strength", settings.Strength, 0.f, 2.f);
						bSettingsChanged |= UI::Property("Use cheap on low motion", settings.bUseCheapOnLowMotion, "Whether to apply cheaper motion blur. If disabled, more computationally expensive blur is applied instead.");
						bSettingsChanged |= UI::PropertyDrag("No Motion Blur threshold", settings.NoMotionBlurThreshold, 0.001f, 0.f, 1.f, "If a motion vector's magnitude is lower then this value, no motion blur is applied.");
						bSettingsChanged |= UI::PropertyDrag("Low Motion Blur threshold", settings.LowMotionThreshold, 0.001f, 0.f, 1.f, "If a motion vector's magnitude is lower then this value, cheaper motion blur is applied.");
						bSettingsChanged |= UI::Property("Debug Output", settings.bDebugOutput, "Blue - no motion blur; Green - cheaper quality; Red - higher quality");

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				// Chromatic Aberration
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Chromatic Aberration"))
					{
						UI::BeginPropertyGrid("ChromaticAbSettings");

						if (UI::Property("Enable", options.Lens.bEnableChromaticAberration))
						{
							EG_CORE_TRACE("Changed Chromatic Aberration state to: {}", options.Lens.bEnableChromaticAberration);
							bSettingsChanged = true;
						}
						if (UI::PropertyDrag("Intensity", options.Lens.ChromaticIntensity, 0.01f))
						{
							EG_CORE_TRACE("Changed Chromatic Aberration Intensity to: {}", options.Lens.ChromaticIntensity);
							bSettingsChanged = true;
						}
						UI::PopTreeNode();

						UI::EndPropertyGrid();
					}
				}

				// Vignette
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Vignette"))
					{
						UI::BeginPropertyGrid("VignetteSettings");

						if (UI::Property("Enable", options.Lens.bEnableVignette))
						{
							EG_CORE_TRACE("Changed Vignette state to: {}", options.Lens.bEnableVignette);
							bSettingsChanged = true;
						}
						if (UI::PropertyDrag("Intensity", options.Lens.VignetteIntensity, 0.01f, 0.f, 10.f))
						{
							EG_CORE_TRACE("Changed Vignette Intensity to: {}", options.Lens.VignetteIntensity);
							bSettingsChanged = true;
						}
						UI::PopTreeNode();

						UI::EndPropertyGrid();
					}
				}

				// Film Grain
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Film Grain"))
					{
						UI::BeginPropertyGrid("FilmGrainSettings");

						if (UI::Property("Enable", options.Lens.bEnableFilmGrain))
						{
							EG_CORE_TRACE("Changed Film Grain state to: {}", options.Lens.bEnableFilmGrain);
							bSettingsChanged = true;
						}
						if (UI::PropertyDrag("Scale", options.Lens.FilmGrainScale, 0.01f))
						{
							EG_CORE_TRACE("Changed Film Grain Scale to: {}", options.Lens.FilmGrainScale);
							bSettingsChanged = true;
						}
						if (UI::PropertyDrag("Amount", options.Lens.FilmGrainAmount, 0.01f))
						{
							EG_CORE_TRACE("Changed Film Grain Amount to: {}", options.Lens.FilmGrainAmount);
							bSettingsChanged = true;
						}
						if (UI::PropertyDrag("Seed Update Rate", options.Lens.FilmGrainSeedUpdateRate, 0.005f, 0.0f, 0.0f, "Seed will update every X seconds"))
						{
							EG_CORE_TRACE("Changed Film Grain Rate to: {}", options.Lens.FilmGrainSeedUpdateRate);
							bSettingsChanged = true;
						}
						UI::PopTreeNode();

						UI::EndPropertyGrid();
					}
				}

				UI::PopTreeNode();
			}
		}

		// Geometry
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Geometry"))
			{
				UI::BeginPropertyGrid("Geometry Settings");

				if (UI::PropertyDrag("LOD Distance Scale", options.LODDistanceScale, 0.05f, 0.f, 0.f, s_LODDistanceScaleHelpMsg))
				{
					options.LODDistanceScale = glm::max(options.LODDistanceScale, 0.f);
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed LOD Distance Scale to: {}", options.LODDistanceScale);
				}

				if (UI::Property("Occlusion Culling", options.bOcclusionCulling, s_OcclusionCullingHelpMsg))
				{
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Occlusion Culling to: {}", options.bOcclusionCulling);
				}

				int transparencyLayers = options.TransparencyLayers;
				if (UI::PropertyDrag("Transparency Layers", transparencyLayers, 1.f, 1, 16, s_TransparencyLayersHelpMsg))
				{
					options.TransparencyLayers = uint32_t(transparencyLayers);
					bSettingsChanged = true;
					EG_CORE_TRACE("Changed Transparency Layers to: {}", options.TransparencyLayers);
				}

				UI::EndPropertyGrid();

				// Depth prepass settings
				{
					ImGui::Separator();
					if (UI::PushTreeNode("Depth Prepass"))
					{
						UI::BeginPropertyGrid("Depth Prepass Settings");

						DepthPrepassSettings& settings = options.DepthPrepass;

						if (UI::Property("Enable", settings.bEnable, "Renders the depth of opaque meshes before the base pass, so that the base pass shades only the visible fragments"))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed Depth Prepass to: {}", settings.bEnable);
						}

						if (!settings.bEnable)
							UI::PushItemDisabled();
						if (UI::Property("Include Masked", settings.bIncludeMasked, "Masked meshes are alpha tested in the prepass, so that the base pass doesn't have to"))
						{
							bSettingsChanged = true;
							EG_CORE_TRACE("Changed Depth Prepass Include Masked to: {}", settings.bIncludeMasked);
						}
						if (!settings.bEnable)
							UI::PopItemDisabled();

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				}

				UI::PopTreeNode();
			}
		}

		// Particles
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Particles"))
			{
				UI::BeginPropertyGrid("Particles Settings");

				if (UI::PropertyDrag("Max particles budget", options.MaxParticlesBudget, 1024.f, int(SceneRendererSettings::MinParticlesBudget), INT_MAX,
					"Max number of particles that can be alive at once, across all emitters. Particle buffers grow on demand up to this limit. "
					"Lowering it below the currently allocated amount kills all alive particles"))
				{
					EG_CORE_TRACE("Changed `Max particles budget` to: {}", options.MaxParticlesBudget);
					bSettingsChanged = true;
				}

				if (UI::Property("Sort opaque particles", options.bSortOpaqueParticles))
				{
					EG_CORE_TRACE("Changed `Sort opaque particles` to: {}", options.bSortOpaqueParticles);
					bSettingsChanged = true;
				}

				UI::EndPropertyGrid();
				UI::PopTreeNode();
			}
		}

		// Object Picking
		{
			ImGui::Separator();
			if (UI::PushTreeNode("Object Picking"))
			{
				UI::BeginPropertyGrid("Object Picking Settings");

				if (UI::Property("In-game object picking", options.bEnableObjectPicking, "You can disable it through C# when it's not needed to improve performance and reduce memory usage"))
				{
					EG_CORE_TRACE("Changed Object Picking to: {}", options.bEnableObjectPicking);
					bSettingsChanged = true;
				}

				if (UI::Property("In-game 2D object picking", options.bEnable2DObjectPicking, "If set to false, 2D objects will be ignored (for example, Text2D and Image2D components)"))
				{
					EG_CORE_TRACE("Changed 2D Object Picking to: {}", options.bEnable2DObjectPicking);
					bSettingsChanged = true;
				}

				UI::EndPropertyGrid();
				UI::PopTreeNode();
			}
		}

		if (bSettingsChanged)
			sceneRenderer->SetOptions(options);

		ImGui::End(); //Settings
	}

	void EditorLayer::OpenProjectSettings()
	{
		if (m_ProjectSettingsTab)
			EditorFrames::FocusTab(m_ProjectSettingsTab.get());
		else
			m_ProjectSettingsTab = MakeScope<ProjectSettingsTab>();
	}

	void EditorLayer::OnCollisionGroupsChanged()
	{
		// The entities of the level lose the groups that no longer exist (the engine updates the assets).
		// The scene is saved with the groups of the project, see `Serializer::SerializeProjectCollisionGroupGUIDs()`
		m_EditorScene->InvalidateCollisionGroups(Project::GetValidCollisionGroupsMask());
		if (m_OpenedSceneAsset)
			m_OpenedSceneAsset->SetDirty(true);
	}

	void EditorLayer::OnNavAgentTypesChanged()
	{
		AssetEntity::OnNavAgentTypesChanged();
		if (m_EditorScene->OnNavAgentTypesChanged() && m_OpenedSceneAsset)
			m_OpenedSceneAsset->SetDirty(true);
	}

	void EditorLayer::OnNavAreasChanged()
	{
		AssetEntity::OnNavAreasChanged();
		m_EditorScene->OnNavAreasChanged();
	}

	void EditorLayer::PreviewSplashScreen()
	{
		// The same description the game build makes, so that the preview matches it
		SplashScreenDesc desc = Project::GetGameSplashScreenDesc();
		desc.NearWindow = m_Window.GetNativeWindow();

		SplashScreen::Show(desc);
		SplashScreen::SetStatus("Preview");
		SplashScreen::SetProgress(-1.f);
		m_SplashScreenPreviewEndTime = Application::Get().GetTime() + 3.0;
	}

	void EditorLayer::DrawEditorPreferences()
	{
		glm::vec3 tempSnappingValues = m_SnapSettings.Values;
		ImGuizmo::MODE guizmoMode = (ImGuizmo::MODE)m_GuizmoMode;
		ImGui::Begin("Editor Preferences");

		if (UI::PushTreeNode("Snapping"))
		{
			UI::BeginPropertyGrid("EditorPreferences_Snapping");
			if (UI::InputFloat("Location", tempSnappingValues[0], 0.1f, 1.f))
			{
				if (tempSnappingValues[0] >= 0.f)
					m_SnapSettings.Values[0] = tempSnappingValues[0];
			}
			if (UI::InputFloat("Rotation", tempSnappingValues[1], 1.f, 5.f))
			{
				if (tempSnappingValues[1] >= 0.f)
					m_SnapSettings.Values[1] = tempSnappingValues[1];
			}
			if (UI::InputFloat("Scale", tempSnappingValues[2], 0.1f, 1.f))
			{
				if (tempSnappingValues[2] >= 0.f)
					m_SnapSettings.Values[2] = tempSnappingValues[2];
			}
			UI::EndPropertyGrid();
			UI::PopTreeNode();
		}
		ImGui::Separator();

		if (UI::PushTreeNode("Camera"))
		{
			bool bCameraChanged = false;
			bool bCameraTransformChanged = false;

			UI::BeginPropertyGrid("EditorPreferences_Camera");

			float moveSpeed = m_Camera.GetMoveSpeed();
			if (UI::PropertyDrag("Move speed", moveSpeed))
			{
				m_Camera.SetMoveSpeed(moveSpeed);
				bCameraChanged = true;
			}

			float rotationSpeed = m_Camera.GetRotationSpeed();
			if (UI::PropertyDrag("Rotation speed", rotationSpeed))
			{
				m_Camera.SetRotationSpeed(rotationSpeed);
				bCameraChanged = true;
			}

			float verticalFov = glm::degrees(m_Camera.GetPerspectiveVerticalFOV());
			if (UI::PropertyDrag("Vertical FOV", verticalFov))
			{
				m_Camera.SetPerspectiveVerticalFOV(glm::radians(verticalFov));
				bCameraChanged = true;
			}

			float perspectiveNear = m_Camera.GetPerspectiveNearClip();
			if (UI::PropertyDrag("Near Clip", perspectiveNear))
			{
				m_Camera.SetPerspectiveNearClip(perspectiveNear);
				bCameraChanged = true;
			}

			float perspectiveFar = m_Camera.GetPerspectiveFarClip();
			if (UI::PropertyDrag("Far Clip", perspectiveFar))
			{
				m_Camera.SetPerspectiveFarClip(perspectiveFar);
				bCameraChanged = true;
			}

			float shadowFar = m_Camera.GetShadowFarClip();
			if (UI::PropertyDrag("Shadow Far Clip", shadowFar, 1.f, 0.f, FLT_MAX, s_MaxShadowDistHelpMsg))
			{
				m_Camera.SetShadowFarClip(shadowFar);
				bCameraChanged = true;
			}

			float dirLightShadowFar = m_Camera.GetDirLightShadowFarClip();
			if (UI::PropertyDrag("Dir Light Shadow Far Clip", dirLightShadowFar, 1.f, 0.f, FLT_MAX, "Pixels beyond this distance from the camera won't receive shadows from a directional light"))
			{
				m_Camera.SetDirLightShadowFarClip(dirLightShadowFar);
				bCameraChanged = true;
			}

			float cascadesSplitAlpha = m_Camera.GetCascadesSplitAlpha();
			if (UI::PropertySlider("Cascades Split Alpha", cascadesSplitAlpha, 0.f, 1.f, s_CascadesSplitAlphaHelpMsg))
			{
				m_Camera.SetCascadesSplitAlpha(cascadesSplitAlpha);
				bCameraChanged = true;
			}

			float cascadesTransitionAlpha = m_Camera.GetCascadesSmoothTransitionAlpha();
			if (UI::PropertySlider("Cascades Smooth Transition Alpha", cascadesTransitionAlpha, 0.f, 1.f, s_CascadesSmoothTransitionAlphaHelpMsg))
			{
				m_Camera.SetCascadesSmoothTransitionAlpha(cascadesTransitionAlpha);
				bCameraChanged = true;
			}
			UI::EndPropertyGrid();

			ImGui::Separator();

			// Transform
			{
				Transform cameraTr = m_Camera.GetTransform();
				glm::quat quat = cameraTr.Rotation.GetQuat();

				bCameraTransformChanged |= UI::DrawVec3Control("Location", cameraTr.Location, glm::vec3{ 0.f });
				if (UI::DrawQuatControl("Rotation (Quat)", quat))
				{
					cameraTr.Rotation = quat;
					bCameraTransformChanged = true;
				}
				if (bCameraTransformChanged)
				{
					m_Camera.SetTransform(cameraTr);
				}
			}

			if (bCameraChanged || bCameraTransformChanged)
			{
				UpdateSceneEditorCamera(m_EditorScene, bCameraTransformChanged);
			}

			UI::PopTreeNode();
		}
		ImGui::Separator();

		if (UI::PushTreeNode("Misc"))
		{
			auto& sceneRenderer = m_CurrentScene->GetSceneRenderer();
			SceneRendererSettings options = sceneRenderer->GetOptions();

			UI::BeginPropertyGrid("EditorPreferences_Misc");

			if (UI::PropertyDrag("Grid Cell Size", options.GridCellSize, 0.1f, 0.f, 0.f, "World-space size of the smallest grid cell. Larger cells (x10, x100, ...) appear automatically when zooming out"))
			{
				options.GridCellSize = glm::max(options.GridCellSize, 0.001f);
				sceneRenderer->SetOptions(options);
				EG_CORE_TRACE("Changed Grid Cell Size to: {}", options.GridCellSize);
			}

			if (UI::ComboEnum("Guizmo Mode", guizmoMode))
				m_GuizmoMode = guizmoMode;
			UI::Property("Eco Rendering", bRenderOnlyWhenFocused, "If checked, the scene isn't rendered while none of the editor's windows is focused "
				"(the main window and the floating ones). The scene is never rendered while the viewport can't be seen");
			UI::Property("Update Animations", bUpdateAnimationsInEditor, "If checked, animations will be updated in the editor mode");
			UI::ComboEnum<Eagle::Key>("Stop simulation key", m_StopSimulationKey, "The editor will stop the game-simulation when this key is pressed. Set it to 'None' to disable");
			ImGuiLayer::ShowStyleSelector("Style", m_EditorStyle);

			UI::EndPropertyGrid();
			UI::PopTreeNode();
		}
		ImGui::Separator();

		if (UI::PushTreeNode("Selection Outline"))
		{
			UI::BeginPropertyGrid("EditorPreferences_SelectionOutline");

			UI::Property("Enabled", bDrawSelectionOutline, "Highlights the selected entities in the viewport");
			UI::PropertyColor("Color", m_SelectionOutline.Color, false, "Alpha controls the opacity of the outline");
			UI::ComboEnum("Mode", m_SelectionOutline.Mode,
				"Determines which parts of the silhouette are outlined.\n"
				"Visible Only - only the visible parts.\n"
				"Hidden Only - only the hidden parts.\n"
				"Dim Hidden - the whole silhouette, hidden parts are dimmed.\n"
				"Always - the whole silhouette, ignoring occlusion.");
			UI::PropertySlider("Thickness", m_SelectionOutline.Thickness, 0.f, OutlineSettings::MaxThickness, "In pixels");
			if (m_SelectionOutline.Mode == OutlineMode::DimHidden)
				UI::PropertySlider("Hidden Opacity", m_SelectionOutline.HiddenOpacity, 0.f, 1.f, "Opacity of the parts of the outline that are occluded by other objects");

			UI::EndPropertyGrid();
			UI::PopTreeNode();
		}
		ImGui::Separator();

		if (UI::PushTreeNode("Debug"))
		{
			auto& sceneRenderer = m_CurrentScene->GetSceneRenderer();
			SceneRendererSettings options = sceneRenderer->GetOptions();
			bool bForceShowCollision = m_CurrentScene->IsForcingShowCollision();
			bool bEnableDebugLinesDepthTest = options.bEnableDebugLinesDepthTest;

			UI::BeginPropertyGrid("EditorPreferences_Debug");

			UI::Property("Draw Guizmo in Runtime", bForceDrawGuizmo);
			UI::Property("Draw Axis Guizmo", bDrawAxisGuizmo);
			if (UI::Property("Draw All Colliders", bForceShowCollision))
				m_CurrentScene->SetForceShowCollision(bForceShowCollision);
			UI::Property("Draw Editor Miscellaneous", m_bDrawEditorMisc);
			UI::Property("Draw Nav Mesh", bDrawNavMesh);
			if (UI::PropertySlider("Nav Mesh Opacity", NavMeshOpacity, 0.f, 4.f, "Multiplies the opacity of the drawn nav meshes. At 1, polygons are 25% opaque. At 4, they're opaque"))
				NavMeshOpacity = glm::clamp(NavMeshOpacity, 0.f, 4.f);
			UI::Property("Color Nav Mesh by Area", bColorNavMeshByArea, "Polygons of nav areas other than Default are drawn in their area's color (see Project Settings > Navigation > Areas)");
			UI::Property("Draw AABBs of Meshes", bDrawMeshAABBs);
			UI::Property("Draw All Text & UI Bounds", bDrawAllTextUIBounds, "Outlines the boxes of all 2D/3D texts and 2D images");
			if (UI::PropertyDrag("Line width", options.LineWidth, 0.1f))
			{
				options.LineWidth = glm::max(options.LineWidth, 0.f);
				sceneRenderer->SetOptions(options);
				EG_CORE_TRACE("Changed Line Width to: {}", options.LineWidth);
			}
			if (UI::Property("Debug lines depth test", bEnableDebugLinesDepthTest, "If disabled, debug lines will be drawn over everything"))
			{
				options.bEnableDebugLinesDepthTest = bEnableDebugLinesDepthTest;
				sceneRenderer->SetOptions(options);
			}
			UI::EndPropertyGrid();
			UI::PopTreeNode();
		}
		ImGui::Separator();

		ImGui::End(); //Editor Preferences
	}
	
	void EditorLayer::DrawStats()
	{
		if (ImGui::Begin("Stats"))
		{
			ImGui::PushID("RendererStats");

			const auto& stats = m_CurrentScene->GetSceneRenderer()->GetStats_MT();

			ImGui::Text("Frame time: %.3fms (%d fps)", m_Ts * 1000.f, int(1.f / m_Ts));
			if (auto timings = RenderManager::GetTimings(); !timings.empty())
			{
				const auto& wholeFrame = *timings.begin();
				ImGui::Text("Render time: %.3fms", wholeFrame.Timing);
			}

			if (UI::PushTreeNode("Scene stats"))
			{
				const float spacing = ImGui::GetStyle().FramePadding.x;
				const size_t pointLightsCount = m_CurrentScene->GetPointLightsCount();
				const size_t spotLightsCount = m_CurrentScene->GetSpotLightsCount();
				const size_t rectLightsCount = m_CurrentScene->GetRectLightsCount();
				const size_t dirLightsCount = m_CurrentScene->GetDirLightsCount();
				const size_t shadowCastingPointLightsCount = m_CurrentScene->GetShadowCastingPointLightsCount();
				const size_t shadowCastingSpotLightsCount = m_CurrentScene->GetShadowCastingSpotLightsCount();
				const size_t shadowCastingDirLightsCount = m_CurrentScene->GetShadowCastingDirLightsCount();
				const size_t skyLightsCount = m_CurrentScene->GetSkyLightsCount();

				const size_t totalLights = pointLightsCount + spotLightsCount + rectLightsCount + dirLightsCount + skyLightsCount;
				const size_t totalShadowCastingLights = shadowCastingPointLightsCount + shadowCastingSpotLightsCount + shadowCastingDirLightsCount;

				ImGui::Text("CPU Draw Calls");
				ImGui::SameLine(0, spacing);
				UI::HelpMarker("Because of GPU driver rendering, GPU is responsible for generating work (draw calls) for itself. Hence, this doesn't reflect it");
				ImGui::SameLine(0, spacing);
				ImGui::Text(": %d", stats.DrawCalls);

				ImGui::Text("Compute Dispatches: %d", stats.Dispatches);
				ImGui::Separator();
				ImGui::Text("Static Meshes: %d", m_CurrentScene->GetStaticMeshesCount());
				ImGui::Text("Skeletal Meshes: %d", m_CurrentScene->GetSkeletalMeshesCount());
				ImGui::Text("Sprites: %d", m_CurrentScene->GetSpritesCount());
				ImGui::Separator();
				ImGui::Text("Point Lights: %d (%d shadow casting)", pointLightsCount, shadowCastingPointLightsCount);
				ImGui::Text("Spot Lights: %d (%d shadow casting)", spotLightsCount, shadowCastingSpotLightsCount);
				ImGui::Text("Rect Lights: %d", rectLightsCount);
				ImGui::Text("Directional Lights: %d (%d shadow casting)", dirLightsCount, shadowCastingDirLightsCount);
				ImGui::Text("Sky Lights: %d", skyLightsCount);
				ImGui::Separator();
				ImGui::Text("Total Lights: %d (%d shadow casting)", totalLights, totalShadowCastingLights);
				UI::PopTreeNode();
			}

			ImGui::PopID();
		}
		ImGui::End(); //Stats
	}
	
	void EditorLayer::DrawViewport()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{ 0, 0 });
		m_ViewportHidden = !ImGui::Begin("Viewport", nullptr, ImGuiWindowFlags_NoScrollbar);
		m_bViewportVisible = false;

		if (!m_ViewportHidden)
		{
			auto viewportMinRegion = ImGui::GetWindowContentRegionMin();
			auto viewportMaxRegion = ImGui::GetWindowContentRegionMax();
			auto viewportOffset = ImGui::GetWindowPos();

			m_ViewportBounds[0] = { viewportMinRegion.x + viewportOffset.x, viewportMinRegion.y + viewportOffset.y };
			m_ViewportBounds[1] = { viewportMaxRegion.x + viewportOffset.x, viewportMaxRegion.y + viewportOffset.y };
			m_CurrentScene->ViewportBounds[0] = m_ViewportBounds[0]; // TODO: Fix for game builds
			m_CurrentScene->ViewportBounds[1] = m_ViewportBounds[1];

			ImVec2 viewportPanelSize = ImGui::GetContentRegionAvail(); // Getting viewport size
			m_NewViewportSize = glm::vec2(viewportPanelSize.x, viewportPanelSize.y); //Converting it to glm::vec2

			const bool bViewportMinimized = (ImGui::GetWindowViewport()->Flags & ImGuiViewportFlags_IsMinimized) != 0;
			m_bViewportVisible = !bViewportMinimized && viewportPanelSize.x >= 1.f && viewportPanelSize.y >= 1.f;

			UI::Image(m_ViewportImage, ImVec2{ m_CurrentViewportSize.x, m_CurrentViewportSize.y });

			// Drop event
			if (m_EditorState == EditorState::Edit)
				HandleAssetDragDrop();

			if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
				ImGui::SetWindowFocus();

			// While the camera is moving, the mouse is hidden and ImGui doesn't get the mouse input, so the state is kept
			if (m_EditorState == EditorState::Edit)
			{
				ViewportToolbar toolbar;
				toolbar.GuizmoType = &m_GuizmoType;
				toolbar.GuizmoMode = &m_GuizmoMode;
				toolbar.Pivot = &m_GuizmoPivot;
				toolbar.GroupTransform = &m_GuizmoGroupTransform;
				toolbar.Snap = &m_SnapSettings;
				toolbar.Camera = &m_EditorScene->EditorCamera;
				toolbar.ShowMenu = [this]() { DrawShowFlagsMenuItems(); };
				toolbar.ViewModeName = GetVisualizingBufferTypeName(m_VisualizingGBufferType);
				toolbar.ViewModeMenu = [this]() { DrawViewModeMenuItems(); };
				toolbar.ScreenshotMenu = [this]() { DrawScreenshotPopup(); };
				const bool bToolbarHovered = toolbar.Draw("##ViewportToolbar", ImVec2(m_ViewportBounds[0].x, m_ViewportBounds[0].y), ImVec2(m_ViewportBounds[1].x, m_ViewportBounds[1].y));
				if (Input::IsMouseVisible())
					m_bViewportToolbarHovered = bToolbarHovered;
			}
			else
				m_bViewportToolbarHovered = false;

			// When we're moving the camera, we hide the mouse and disable ImGui mouse inputs, and `IsWindowHovered` starts returning false
			// which prevents us from changing the camera speed. So if the mouse is not visible, don't change the state
			if (Input::IsMouseVisible())
				m_ViewportHovered = ImGui::IsWindowHovered();
			m_ViewportFocused = ImGui::IsWindowFocused();
			m_CurrentScene->bViewportHovered = m_ViewportHovered;

			{
				const bool bUsingGuizmo = m_SceneHierarchyPanel.GetSelectedEntity() && m_SelectionGuizmo.IsUsingOrHovered();
				const bool bCanClick = m_EditorState != EditorState::Play && m_ViewportHovered && !m_bViewportToolbarHovered && !bUsingGuizmo;
				m_ViewportClickSelection.Update(m_CurrentScene, m_ViewportBounds[0], m_ViewportBounds[1], bCanClick, [this](Entity entity, bool bCtrl)
				{
					m_SceneHierarchyPanel.OnViewportEntityClicked(entity, bCtrl);
				});
			}

			if (m_EditorState == EditorState::Edit)
			{
				if (ImGui::IsMouseReleased(1) || !m_ViewportFocused)
					m_EditorScene->bCanUpdateEditorCamera = false;
				else if (m_EditorScene->bCanUpdateEditorCamera || (m_ViewportHovered && !m_bViewportToolbarHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right, true)))
					m_EditorScene->bCanUpdateEditorCamera = true;
			}
		}
		else
		{
			m_EditorScene->bCanUpdateEditorCamera = false;
			m_bViewportToolbarHovered = false;
		}

		if (m_EditorState == EditorState::Edit || bForceDrawGuizmo)
			UpdateGuizmo();
		m_SelectionGuizmo.EndFrame();

		ImGui::End(); //Viewport
		ImGui::PopStyleVar();
	}
	
	void EditorLayer::DrawSimulatePanel()
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 2));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(0, 0));
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.305f, 0.31f, 0.5f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.15f, 0.1505f, 0.151f, 0.5f));
		const Ref<Texture2D>& btnTexture = m_EditorState == EditorState::Edit ? m_PlayButtonIcon : m_StopButtonIcon;

		ImGui::SetNextWindowClass(&m_SimulatePanelSettings);
		ImGui::Begin("##tool_bar", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse);
		const float size = ImGui::GetWindowHeight() - 10.0f;
		ImGui::SameLine((ImGui::GetWindowContentRegionMax().x / 2.0f) - (1.5f * (ImGui::GetFontSize() + ImGui::GetStyle().ItemSpacing.x)) - (size / 2.0f));
		if (UI::ImageButton(btnTexture, { size, size }))
			HandleOnSimulationButton();

		ImGui::PopStyleColor(3);
		ImGui::PopStyleVar(2);
		ImGui::End();
	}

	UI::ButtonType EditorLayer::DrawDirtyAssetsPopup(std::string_view yesButtonText, std::string_view noButtonText)
	{
		UI::ButtonType result = UI::ButtonType::None;

		if (m_ShowDirtyAssetMessage)
		{
			if (!UI::OpenModalPopup("Unsaved assets"))
				return result;

			// Always center this window when appearing
			ImVec2 center = ImGui::GetMainViewport()->GetCenter();
			ImVec2 size = ImVec2(720.f, 560.f);
			ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
			ImGui::SetNextWindowSize(size, ImGuiCond_FirstUseEver);
		}

		if (ImGui::BeginPopupModal("Unsaved assets", &m_ShowDirtyAssetMessage))
		{
			ImGui::Text("You have unsaved assets. Select assets to save:");

			ImGui::Separator();

			const float footer_height_to_reserve = ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeightWithSpacing() + 3.f;
			if (ImGui::BeginChild("DirtyAssetsScrollingRegion", ImVec2(0, -footer_height_to_reserve), false, ImGuiWindowFlags_HorizontalScrollbar))
			{
				const size_t size = m_DirtyAssets.size();
				for (size_t i = 0; i < size; ++i)
				{
					const auto& asset = m_DirtyAssets[i];
					bool bChecked = m_DirtyAssetsChecked[i];
					if (ImGui::Checkbox(Utils::AsString(asset->GetPath()).c_str(), &bChecked))
					{
						m_DirtyAssetsChecked[i] = bChecked;
					}
				}
			}
			ImGui::EndChild();
			ImGui::Separator();

			if (ImGui::Button(yesButtonText.data()))
			{
				result = UI::ButtonType::Yes;
			}

			ImGui::SameLine();

			if (ImGui::Button(noButtonText.data()))
			{
				result = UI::ButtonType::No;
			}

			ImGui::EndPopup();
		}

		return result;
	}

	void EditorLayer::HandleDirtyAssetsPopup()
	{
		std::string_view yesBtnText;
		std::string_view noBtnText;

		if (m_DirtyAssetsReason == DirtyAssetsReason::ProjectClose)
		{
			yesBtnText = "Save and exit";
			noBtnText = "Ignore and exit";
		}
		else if (m_DirtyAssetsReason == DirtyAssetsReason::ProjectBuild)
		{
			yesBtnText = "Save and build";
			noBtnText = "Ignore and build";
		}

		UI::ButtonType button = DrawDirtyAssetsPopup(yesBtnText, noBtnText);
		if (button == UI::ButtonType::None)
			return;

		m_ShowDirtyAssetMessage = false;

		if (button == UI::ButtonType::Yes)
		{
			SaveDirtyAssets();
		}

		if (m_DirtyAssetsReason == DirtyAssetsReason::ProjectClose && !CanCloseProject())
		{
			m_CloseEngineRequested = false;
		}
		else if (m_DirtyAssetsReason == DirtyAssetsReason::ProjectClose)
		{
			CloseProject();
			m_CloseEngineRequested = false;
		}

		if (m_DirtyAssetsReason == DirtyAssetsReason::ProjectBuild)
		{
			m_AssetUsagePanel.BuildGame();
		}

		m_DirtyAssetsReason = DirtyAssetsReason::None;
	}

	void EditorLayer::SaveDirtyAssets()
	{
		const size_t size = m_DirtyAssets.size();
		for (size_t i = 0; i < size; ++i)
		{
			const bool bSave = m_DirtyAssetsChecked[i];
			if (bSave == false)
				continue;

			const auto& asset = m_DirtyAssets[i];
			if (asset->GetAssetType() == AssetType::Scene)
			{
				if (m_OpenedSceneAsset == asset)
				{
					SaveScene();
					asset->SetDirty(false);
				}
			}
			else
				Asset::Save(asset);
		}
	}

	void EditorLayer::PrepareDirtyAssets(DirtyAssetsReason reason)
	{
		m_DirtyAssetsChecked.clear();
		m_DirtyAssets = AssetManager::GetDirtyAssets();
		m_DirtyAssetsChecked.resize(m_DirtyAssets.size(), true);
		m_ShowDirtyAssetMessage = !m_DirtyAssets.empty();
		m_DirtyAssetsReason = reason;
	}

	void EditorLayer::OpenProjectSelector()
	{
		Application::Get().CallNextFrame([thisLayer = shared_from_this()]()
		{
			Application& app = Application::Get();
			app.PopLayer(thisLayer);
			app.PushLayer(MakeRef<ProjectLayer>());
		});

		Project::Close();
	}

	void EditorLayer::CloseProject()
	{
		// It's skipped if the viewport wasn't rendered, so that a good thumbnail isn't replaced by an empty image
		if (Project::GetProjectInfo().bAutoThumbnail && m_bViewportVisible)
			SaveProjectThumbnail();

		if (m_CloseEngineRequested)
			Application::Get().SetShouldClose(true);
		else
			OpenProjectSelector();
	}

	void EditorLayer::Submit(const std::function<void()>& func)
	{
		std::scoped_lock lock(s_DeferredCallsMutex);
		m_DeferredCalls.push_back(func);
	}

	void EditorLayer::PlayScene()
	{
		if (m_EditorState != EditorState::Edit)
			return;

		m_EditorState = EditorState::Play;

		// Save some renderer settings
		{
			const auto& sceneRenderer = m_EditorScene->GetSceneRenderer();
			m_BeforeSimulationData.RendererSettings = sceneRenderer->GetOptions();
		}

		EG_CORE_TRACE("Editor Play pressed");
		m_SimulationScene = MakeRef<Scene>(m_EditorScene, "Simulation Scene");
		SetCurrentScene(m_SimulationScene);
		m_SimulationScene->OnRuntimeStart();
		m_PlaySound->Play();
	}

	void EditorLayer::StopPlayingScene()
	{
		if (m_EditorState == EditorState::Edit)
			return;

		EG_CORE_TRACE("Editor Stop pressed");

		// To avoid the game request leaking into the editor
		AsyncSceneLoader::CancelAll(false);

		m_SimulationScene->OnRuntimeStop();
		m_EditorState = EditorState::Edit;
		m_SimulationScene.reset();
		AssetManager::ResetRuntimeAsset();
		SetCurrentScene(m_EditorScene);

		// Restore some renderer settings
		{
			auto& sceneRenderer = m_EditorScene->GetSceneRenderer();
			sceneRenderer->SetOptions(m_BeforeSimulationData.RendererSettings);
			sceneRenderer->SetUIScaleSettingsOverride(std::nullopt);
		}
		Input::SetShowMouse(true); // Just in case restore the mouse state.
	}

	void EditorLayer::HandleOnSimulationButton()
	{
		// To restore selection settings
		auto selectedComp = m_SceneHierarchyPanel.GetSelectedComponentType();
		std::vector<GUID> selectedEntityGUIDs;
		for (const Entity& selectedEntity : m_SceneHierarchyPanel.GetSelectedEntities())
		{
			if (selectedEntity.IsValid())
				selectedEntityGUIDs.push_back(selectedEntity.GetGUID());
		}

		if (m_EditorState == EditorState::Edit)
			PlayScene();
		else if (m_EditorState != EditorState::Edit)
			StopPlayingScene();

		if (!selectedEntityGUIDs.empty())
		{
			std::vector<Entity> selectedEntities;
			selectedEntities.reserve(selectedEntityGUIDs.size());
			for (const GUID& guid : selectedEntityGUIDs)
			{
				if (Entity selectedEntity = m_CurrentScene->GetEntityByGUID(guid))
					selectedEntities.push_back(selectedEntity);
			}
			m_SceneHierarchyPanel.SetEntitiesSelected(selectedEntities, selectedComp);
		}
	}

	bool EditorLayer::CanCloseProject() const
	{
		if (!AsyncTaskManager::IsBusy())
			return true;

		// Background tasks use the project's assets, so the project can't be closed under them
		const std::string taskName = AsyncTaskManager::GetActiveTaskName();
		EG_CORE_WARN("Can't close the project while `{}` is in progress", taskName);
		if (!AsyncTaskManager::IsModalTaskActive()) // A modal task already shows a popup with a Cancel button
			m_ImGuiLayer->AddMessage("`" + taskName + "` is in progress.\nPlease, wait for it to finish or cancel it before closing the project.");
		return false;
	}

	void EditorLayer::HandleCloseRequest(bool bCloseEngine)
	{
		if (!CanCloseProject())
			return;

		m_CloseEngineRequested = bCloseEngine;
		m_HandlingCloseRequest = true;
		if (!m_OpenedSceneAsset)
		{
			m_ShowSaveScenePopupForNewScene = true;
			return;
		}
		ProcessCloseRequest();
	}

	void EditorLayer::ProcessCloseRequest()
	{
		m_HandlingCloseRequest = false;

		if (!CanCloseProject())
		{
			m_CloseEngineRequested = false;
			return;
		}

		PrepareDirtyAssets(DirtyAssetsReason::ProjectClose);
		if (!m_ShowDirtyAssetMessage)
		{
			if (m_EditorState != EditorState::Edit && m_SimulationScene)
			{
				m_SimulationScene->OnRuntimeStop();
				m_SimulationScene.reset();
			}
			m_DirtyAssets.clear();
			CloseProject();
		}
	}

	Ref<Image> EditorLayer::GetRequiredGBufferImage(const Ref<SceneRenderer>& renderer, const GBuffer& gbuffer)
	{
		switch (m_VisualizingGBufferType)
		{
			case Eagle::EditorLayer::GBufferVisualizingType::Final: return renderer->GetOutput();
			case Eagle::EditorLayer::GBufferVisualizingType::Albedo: return gbuffer.Albedo;
			case Eagle::EditorLayer::GBufferVisualizingType::Emissive:  return gbuffer.Emissive;
			case Eagle::EditorLayer::GBufferVisualizingType::ScreenSpaceShadows:  return renderer->GetScreenSpaceShadows();
			case Eagle::EditorLayer::GBufferVisualizingType::AO:
			{
				const AmbientOcclusion ao = renderer->GetOptions().AO;
				if (ao == AmbientOcclusion::SSAO)
					return renderer->GetSSAOResult();
				else if (ao == AmbientOcclusion::GTAO)
					return renderer->GetGTAOResult();
				
				EG_CORE_ASSERT(false);
				return renderer->GetOutput();
			}
			case Eagle::EditorLayer::GBufferVisualizingType::Motion: return gbuffer.Motion ? gbuffer.Motion : renderer->GetOutput();
			default: return renderer->GetOutput();
		}
	}

	void EditorLayer::SetVisualizingBufferType(GBufferVisualizingType value)
	{
		EG_CORE_TRACE("Visualizing GPU Buffer: {}", magic_enum::enum_name(value));
		m_VisualizingGBufferType = value;
	}

	bool EditorLayer::IsVisualizingBufferTypeAvailable(GBufferVisualizingType value) const
	{
		const SceneRendererSettings& options = m_CurrentScene->GetSceneRenderer()->GetOptions();
		switch (value)
		{
			case GBufferVisualizingType::Motion: return options.InternalState.bMotionBuffer;
			case GBufferVisualizingType::AO: return options.AO != AmbientOcclusion::None;
			default: return true;
		}
	}

	const char* EditorLayer::GetVisualizingBufferTypeName(GBufferVisualizingType value)
	{
		switch (value)
		{
			case GBufferVisualizingType::Final: return "Final";
			case GBufferVisualizingType::Albedo: return "Albedo";
			case GBufferVisualizingType::Emissive: return "Emission";
			case GBufferVisualizingType::ScreenSpaceShadows: return "Screen Space Shadows";
			case GBufferVisualizingType::AO: return "AO";
			case GBufferVisualizingType::Motion: return "Motion";
			default:
				EG_CORE_ASSERT(false);
				return "";
		}
	}

	void EditorLayer::DrawViewModeMenuItems()
	{
		constexpr std::size_t count = magic_enum::enum_count<GBufferVisualizingType>();
		for (uint32_t i = 0; i < count; ++i)
		{
			GBufferVisualizingType type = magic_enum::enum_value<GBufferVisualizingType>(i);

			if (!IsVisualizingBufferTypeAvailable(type))
				continue;

			if (ImGui::MenuItem(GetVisualizingBufferTypeName(type), nullptr, m_VisualizingGBufferType == type))
				SetVisualizingBufferType(type);
		}
	}

	void EditorLayer::DrawShowFlagsMenuItems()
	{
		ImGui::MenuItem("Editor Helpers", "G", &m_bDrawEditorMisc);
		ImGui::MenuItem("Selection Outline", nullptr, &bDrawSelectionOutline);
		ImGui::MenuItem("Axis Gizmo", nullptr, &bDrawAxisGuizmo);
		ImGui::Separator();
		ImGui::MenuItem("Navigation Mesh", nullptr, &bDrawNavMesh);
		if (ImGui::BeginMenu("AI Perception"))
		{
			using Mode = AIPerception::DebugDrawMode;

			if (ImGui::MenuItem("Off", "Alt+'", PerceptionDebugDraw == Mode::Off))
				PerceptionDebugDraw = Mode::Off;
			UI::Tooltip("Nothing is drawn");

			if (ImGui::MenuItem("Selected", nullptr, PerceptionDebugDraw == Mode::Selected))
				PerceptionDebugDraw = PerceptionDebugDrawWhenOn = Mode::Selected;
			UI::Tooltip("The selected AI (its entity, a parent, or a child), and AIs with Draw Debug");

			if (ImGui::MenuItem("All", nullptr, PerceptionDebugDraw == Mode::All))
				PerceptionDebugDraw = PerceptionDebugDrawWhenOn = Mode::All;

			ImGui::EndMenu();
		}
		ImGui::MenuItem("Mesh Bounds", nullptr, &bDrawMeshAABBs);
		ImGui::MenuItem("Text UI Bounds", nullptr, &bDrawAllTextUIBounds);
	}

	void EditorLayer::TogglePerceptionDebugDraw()
	{
		using Mode = AIPerception::DebugDrawMode;
		PerceptionDebugDraw = PerceptionDebugDraw == Mode::Off ? PerceptionDebugDrawWhenOn : Mode::Off;
	}

	void EditorLayer::DrawLevelEditorTab()
	{
		// The level editor is the main tab of the editor, its panels are docked into its dockspace
		EditorFrames::PrepareTabWindow(this);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
		ImGui::Begin(m_LevelTabWindowName.c_str(), nullptr, EditorFrames::TabWindowFlags | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleVar();

		static const ImGuiID s_DockspaceID = ImHashStr("Eagle_Dockspace", 0, ImHashStr("Eagle_DockspaceWindow"));
		ImGui::DockSpace(s_DockspaceID, ImVec2(0.f, 0.f), ImGuiDockNodeFlags_NoCloseButton);

		ImGui::End();
	}

	static void DrawShortcutsWindow(bool* p_open)
	{
		if (!ImGui::Begin("Shortcuts", p_open))
		{
			ImGui::End();
			return;
		}
		ImGui::PushID("ShortcutsWindow");

		ImGui::BulletText("F5. Reloads the shaders if there were any changes.");
		ImGui::BulletText("Ctrl+N. Opens a new scene.");
		ImGui::BulletText("Ctrl+S. Saves the scene.");
		ImGui::BulletText("Ctrl+Shift+S. Opens up a dialogue to choose where to save the scene.");
		ImGui::BulletText("G. Toggles visibility of editor specific rendered elements (such as grid).");
		ImGui::BulletText("Alt+P. Toggles the simulation button.");
		ImGui::BulletText("Alt+'. Toggles AI perception debug drawing (see Show > AI Perception in the viewport).");
		ImGui::BulletText("Esc. Stops the simulation.");
		ImGui::BulletText("F11. Toggles viewport fullscreen mode.");
		ImGui::BulletText("Shift+F11. Toggles window fullscreen mode.");
		ImGui::BulletText("Q/W/E/R. Hidden/Location/Rotation/Scale gizmo modes.");
		ImGui::BulletText("Shift (hold). Inverts snapping while transforming with the gizmo (snapping is toggled in the viewport's toolbar).");
		ImGui::BulletText("Right mouse button + scroll. Changes the camera speed while moving.");

		ImGui::PopID();
		ImGui::End();
	}

	static void DrawAboutWindow(bool* p_open)
	{
		if (!ImGui::Begin("Help", p_open, ImGuiWindowFlags_AlwaysAutoResize))
		{
			ImGui::End();
			return;
		}
		ImGui::PushID("HelpWindow");

		UI::PushFontHeader();
		ImGui::Text("Eagle Engine v%s", EG_VERSION);
		UI::PopFont();
		ImGui::Separator();

		const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth
			| ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_AllowOverlap;

		ImGui::TextLinkOpenURL("GitHub", "https://github.com/iceluna/eagle");
		ImGui::SameLine();
		ImGui::TextLinkOpenURL("Docs", "https://eagledocs.readthedocs.io/en/latest");
		ImGui::SameLine();
		ImGui::TextLinkOpenURL("Issues", "https://github.com/IceLuna/Eagle/issues");
		ImGui::Separator();

		ImGui::Text("By Shikhali Shikhaliev.");
		ImGui::Text("Eagle Engine is licensed under the Apache-2.0 License, see LICENSE for more information.");

		if (ImGui::TreeNodeEx("Third party", flags, "Third party"))
		{
			ImVec2 child_size = ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 13);
			ImGui::BeginChild(ImGui::GetID("third_party_list"), child_size, 0);

			UI::BulletLink("assimp", "https://github.com/assimp/assimp");
			UI::BulletLink("EnTT", "https://github.com/skypjack/entt");
			UI::BulletLink("FMOD. FMOD Studio. Firelight Technologies Pty Ltd", "https://www.fmod.com/");
			UI::BulletLink("GLFW", "https://www.glfw.org/");
			UI::BulletLink("glm", "https://github.com/g-truc/glm");
			UI::BulletLink("ImGui", "https://github.com/ocornut/imgui");
			UI::BulletLink("ImGuizmo", "https://github.com/CedricGuillemet/ImGuizmo");
			UI::BulletLink("magic_enum", "https://github.com/Neargye/magic_enum");
			UI::BulletLink("mono", "https://github.com/mono/mono");
			UI::BulletLink("MSDF atlas generator", "https://github.com/Chlumsky/msdf-atlas-gen");
			UI::BulletLink("PhysX", "https://github.com/NVIDIAGameWorks/PhysX");
			UI::BulletLink("spdlog", "https://github.com/gabime/spdlog");
			UI::BulletLink("stb_image", "https://github.com/nothings/stb");
			UI::BulletLink("Thread pool", "https://github.com/bshoshany/thread-pool");
			UI::BulletLink("Vulkan memory allocator", "https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator");
			UI::BulletLink("yaml-cpp", "https://github.com/jbeder/yaml-cpp");

			ImGui::EndChild();
			ImGui::TreePop();
		}

		ImGui::PopID();
		ImGui::End();
	}
}
