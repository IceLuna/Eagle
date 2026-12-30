#include "egpch.h"
#include "SelectionVisuals.h"

#include "Eagle/Core/Scene.h"
#include "Eagle/Core/Entity.h"
#include "Eagle/Components/Components.h"

namespace Eagle
{
	static constexpr uint64_t s_MaxWaitFrames = 60;

	void SelectionOutline::Update(const std::vector<Entity>& selectedEntities, const Ref<Scene>& scene, const OutlineSettings& settings, bool bEnabled)
	{
		m_SelectedGUIDsTemp.clear();
		if (bEnabled && scene)
		{
			m_SelectedGUIDsTemp.reserve(selectedEntities.size());
			for (const Entity& selectedEntity : selectedEntities)
			{
				if (selectedEntity.IsValid() && selectedEntity.GetScene() == scene.get())
					m_SelectedGUIDsTemp.push_back(selectedEntity.GetGUID());
			}
		}

		const Ref<Scene> appliedScene = m_Scene.lock();
		const bool bUpToDate = appliedScene == scene && m_EntityGUIDs == m_SelectedGUIDsTemp && m_Settings == settings;
		if (bUpToDate)
			return;

		Clear();

		if (scene)
		{
			for (const GUID& guid : m_SelectedGUIDsTemp)
			{
				if (Entity entity = scene->GetEntityByGUID(guid))
					scene->SetEntityOutline(entity, settings, OutlineLayer::Editor);
			}
		}

		m_Scene = scene;
		m_EntityGUIDs.swap(m_SelectedGUIDsTemp);
		m_Settings = settings;
	}

	void SelectionOutline::Clear()
	{
		if (const Ref<Scene> appliedScene = m_Scene.lock())
		{
			for (const GUID& guid : m_EntityGUIDs)
			{
				if (Entity entity = appliedScene->GetEntityByGUID(guid))
					appliedScene->RemoveEntityOutline(entity, OutlineLayer::Editor);
			}
		}

		m_Scene.reset();
		m_EntityGUIDs.clear();
	}

	void ViewportClickSelection::Update(const Ref<Scene>& scene, const glm::vec2& viewportMin, const glm::vec2& viewportMax, bool bCanClick,
		const std::function<void(Entity, bool)>& onClicked)
	{
		const uint64_t frame = RenderManager::GetFrameNumber_CPU();
		if (bCanClick && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			// Where the click happened, not where the mouse is now
			const ImGuiIO& io = ImGui::GetIO();
			const glm::vec2 pos = glm::vec2(io.MouseClickedPos[ImGuiMouseButton_Left].x, io.MouseClickedPos[ImGuiMouseButton_Left].y);

			if (pos.x >= viewportMin.x && pos.y >= viewportMin.y && pos.x < viewportMax.x && pos.y < viewportMax.y)
				m_Click = ClickData{ scene, glm::ivec2(pos - viewportMin), frame, io.KeyCtrl };
		}

		if (!m_Click)
			return;

		const Ref<Scene> clickedScene = m_Click->ClickedScene.lock();
		if (clickedScene != scene || !scene || !scene->GetSceneRenderer() || (frame - m_Click->Frame > s_MaxWaitFrames))
		{
			m_Click.reset();
			return;
		}

		int32_t objectID = -1;
		if (!scene->GetSceneRenderer()->GetObjectIDAtSince(m_Click->Coord, m_Click->Frame, objectID))
			return;

		const bool bCtrl = m_Click->bCtrl;
		m_Click.reset();

		Entity entity = objectID >= 0 ? Entity{ (entt::entity)objectID, scene.get() } : Entity::Null;
		if (!entity.IsValid())
			entity = Entity::Null;

		onClicked(entity, bCtrl);
	}
}

namespace Eagle::EditorUtils
{
	void DrawSelectedComponentHelpers(Scene& scene, const SceneComponent* component)
	{
		if (const DecalComponent* decal = dynamic_cast<const DecalComponent*>(component))
		{
			const AABB aabb(glm::vec3(-0.5f), glm::vec3(0.5f));
			scene.DrawBox(aabb, decal->GetWorldTransform());
			const auto& start = decal->GetWorldTransform().Location;
			scene.DrawArrow(start, start + decal->GetForwardVector() * 0.25f, decal->GetUpVector());
		}
		else if (const CameraComponent* camera = dynamic_cast<const CameraComponent*>(component))
		{
			scene.DrawFrustum(*camera);
		}
	}

	void SetSelectedLightsVisualized(Scene& scene, const std::vector<Entity>& selectedEntities, bool bEnabled)
	{
		scene.LightsDebugSelectedEntities.clear();
		if (!bEnabled)
			return;

		for (const Entity& entity : selectedEntities)
		{
			if (entity.IsValid() && entity.GetScene() == &scene)
				scene.LightsDebugSelectedEntities.push_back(entity.GetGUID());
		}
	}

	void DrawCenterOfMass(const Entity& entity, const glm::mat4& viewProjection, const glm::vec2& viewportMin, const glm::vec2& viewportMax)
	{
		if (!entity || !entity.HasComponent<RigidBodyComponent>())
			return;

		const auto& rigidBody = entity.GetComponent<RigidBodyComponent>();
		if (rigidBody.GetBodyType() != PhysicsBodyType::Dynamic)
			return;

		const glm::vec2 viewportSize = viewportMax - viewportMin;
		auto worldToScreen = [&](const glm::vec3& location, ImVec2& outScreenPos)
		{
			const glm::vec4 clipPos = viewProjection * glm::vec4(location, 1.f);
			if (clipPos.w <= 0.f)
				return false; // Behind the camera

			const glm::vec2 ndc = glm::vec2(clipPos) / clipPos.w;
			outScreenPos = ImVec2(viewportMin.x + (ndc.x * 0.5f + 0.5f) * viewportSize.x, viewportMin.y + (0.5f - ndc.y * 0.5f) * viewportSize.y);
			return true;
		};

		// The physics actor's space is not scaled
		const Transform& transform = entity.GetWorldTransform();
		const glm::vec3 centerOfMass = transform.Location + glm::rotate(transform.Rotation.GetQuat(), rigidBody.GetCenterOfMass());

		ImVec2 centerOfMassScreen;
		if (!worldToScreen(centerOfMass, centerOfMassScreen))
			return;

		constexpr ImU32 white = IM_COL32(255, 255, 255, 255);
		constexpr ImU32 black = IM_COL32(0, 0, 0, 255);
		ImDrawList* drawList = ImGui::GetWindowDrawList();

		// A line from the entity's origin, so that the offset is clearly visible
		ImVec2 originScreen;
		if (worldToScreen(transform.Location, originScreen))
			drawList->AddLine(originScreen, centerOfMassScreen, white, 1.5f);

		// A circle with alternating white and black quarters
		constexpr float radius = 7.f;
		for (int i = 0; i < 4; ++i)
		{
			const float startAngle = IM_PI * 0.5f * float(i);
			drawList->PathLineTo(centerOfMassScreen);
			drawList->PathArcTo(centerOfMassScreen, radius, startAngle, startAngle + IM_PI * 0.5f);
			drawList->PathFillConvex(i % 2 ? black : white);
		}
		drawList->AddCircle(centerOfMassScreen, radius, black, 0, 1.5f);
	}
}
