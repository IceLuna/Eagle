#include "GameLayer.h"

#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Utils/PlatformUtils.h"
#include "Eagle/Core/Serializer.h"
#include "Eagle/Core/SceneSerializer.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace Eagle
{
	void GameLayer::OnAttach()
	{
		SplashScreen::SetStatus("Loading scripts");
		SplashScreen::SetProgress(-1.f);
		ScriptEngine::LoadAppAssembly(Project::GetProjectInfo().Name + ".dll");
		SplashScreen::SetStatus("Loading the startup scene");

		auto& window = Application::Get().GetWindow();

		LoadRendererSettings();
		Ref<SceneRenderer> sceneRenderer = MakeRef<SceneRenderer>(glm::uvec2{ 1, 1 }, m_RendererSettings);
		
		const auto& projectInfo = Project::GetProjectInfo();
		const auto& startScene = projectInfo.GameStartupScene;
		if (startScene)
		{
			const auto& scenePath = startScene->GetPath();
			Ref<Scene> scene = MakeRef<Scene>(Utils::AsString(scenePath.filename()), sceneRenderer, true);
			Ref<ScopedDataBuffer> sceneData;
			if (AssetManager::GetRuntimeAssetData(scenePath, &sceneData))
			{
				SceneSerializer::Deserialize(scene, sceneData->GetDataBuffer());
			}
			m_CurrentScene = std::move(scene);
		}
		else
		{
			m_DummyScene = MakeRef<Scene>("Dummy scene", sceneRenderer);
			m_CurrentScene = m_DummyScene;
			m_CurrentScene->bDrawMiscellaneous = false;
		}

		window.SetVSync(m_VSync);
		window.SetWindowTitle(projectInfo.Name);
		window.SetFullscreen(m_Fullscreen);
		m_WindowSize = { window.GetWidth(), window.GetHeight() };

		m_CurrentScene->GetSceneRenderer()->SetOptions(m_RendererSettings);
		m_CurrentScene->OnViewportResize((uint32_t)m_WindowSize.x, (uint32_t)m_WindowSize.y);
		Scene::SetCurrentScene(m_CurrentScene);
		if (m_CurrentScene != m_DummyScene)
		{
			m_CurrentScene->OnRuntimeStart();
		}

		m_OpenedSceneCallbackID = Scene::AddOnSceneOpenedCallback([this](const Ref<Scene>& scene)
		{
			if (m_CurrentScene && (m_DummyScene != m_CurrentScene))
				m_CurrentScene->OnRuntimeStop();

			AssetManager::ResetRuntimeAsset();
			m_CurrentScene = scene;
			Scene::SetCurrentScene(m_CurrentScene);

			scene->OnViewportResize((uint32_t)m_WindowSize.x, (uint32_t)m_WindowSize.y);
			scene->OnRuntimeStart();

			EG_CORE_INFO("Opened a scene: {}", scene->GetDebugName());
		});
	}
	
	void GameLayer::OnDetach()
	{
		m_DummyScene.reset();
		m_CurrentScene.reset();
		Scene::SetCurrentScene(nullptr);
		Scene::RemoveOnSceneOpenedCallback(m_OpenedSceneCallbackID);
	}
	
	void GameLayer::OnUpdate(Timestep ts)
	{
		const auto& app = Application::Get();
		const auto& window = app.GetWindow();
		const glm::vec2 windowPos = window.GetWindowPos();
		m_CurrentScene->ViewportBounds[0] = windowPos;
		m_CurrentScene->ViewportBounds[1] = windowPos + glm::vec2(m_WindowSize);
		m_CurrentScene->bViewportHovered = true;

		m_CurrentScene->OnUpdate(ts, m_WindowFocused && !app.IsMinimized());
	}
	
	void GameLayer::OnEvent(Event& e)
	{
		if (e.GetEventType() == EventType::WindowFocused)
			m_WindowFocused = ((const WindowFocusedEvent&)e).IsFocused();
		else if (e.GetEventType() == EventType::WindowResize)
		{
			const WindowResizeEvent& resizeEvent = (const WindowResizeEvent&)e;
			glm::uvec2 windowSize = { resizeEvent.GetWidth(), resizeEvent.GetHeight() };
			if (windowSize.x != 0 && windowSize.y != 0)
			{
				m_WindowSize = windowSize;
				m_CurrentScene->OnViewportResize(m_WindowSize.x, m_WindowSize.y);
			}
		}

		Event::Dispatch<KeyPressedEvent>(e, EG_BIND_FN(GameLayer::OnKeyPressed));

		m_CurrentScene->OnEventRuntime(e);
	}
	
	void GameLayer::OnImGuiRender()
	{
	}
	
	bool GameLayer::OnKeyPressed(KeyPressedEvent& e)
	{
		//Shortcuts
		if (e.GetRepeatCount() > 0)
			return false;

		return false;
	}
	
	void GameLayer::LoadRendererSettings()
	{
		const char* configFilepath = "Config/RenderConfig.ini";
		if (!std::filesystem::exists(configFilepath))
			return;
		
		YAML::Node baseNode = YAML::LoadFile(configFilepath);
		if (auto node = baseNode["VSync"])
			m_VSync = node.as<bool>();
		if (auto node = baseNode["Fullscreen"])
			m_Fullscreen = node.as<bool>();
		Serializer::DeserializeRendererSettings(baseNode, m_RendererSettings);
	}
}
