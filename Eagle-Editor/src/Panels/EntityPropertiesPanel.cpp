#include "EntityPropertiesPanel.h"
#include "../EditorResources.h"
#include "../Undo/SceneUndo.h"
#include "EditorLayer.h"

#include "Eagle/Asset/AssetManager.h"
#include "Eagle/Animation/Animation.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace Eagle
{
	static const char* s_MetalnessHelpMsg = "Controls how 'metal-like' surface looks like.\nDefault is 0";
	static const char* s_RoughnessHelpMsg = "Controls how rough surface looks like.\nRoughness of 0 is a mirror reflection and 1 is completely matte.\nDefault is 0.5";
	static const char* s_AOHelpMsg = "Can be used to affect how ambient lighting is applied to an object. If it's 0, ambient lighting won't affect it. Default is 1.0";
	static const char* s_TriggerHelpMsg = "Its role is to report that there has been an overlap with another shape.\nTrigger shapes play no part in the simulation of the scene.\nNon-convex mesh colliders can't be triggers";
	static const char* s_SkyLightTypeHelpMsg = "It's rendered as background and lights the scene.\nSky: procedural sky. The light of the sun itself is not included, use a directional light for it\nIBL: texture";
	static const char* s_AttenuationRadiusHelpMsg = "Bounds of the light's visible influence.\nThis clamping of the light's influence is not physically correct but very important for performance";
	static const char* s_SourceRadiusHelpMsg = "Radius of the light's source. The bigger it is, the softer its shadows are.\nRequires `Soft Shadows` to be enabled in Renderer Settings.\n"
		"It only softens shadows, meaning the light still comes from its center, so it doesn't light through walls that the source overlaps";
	static const char* s_IndirectIntensityHelpMsg = "Fakes the light that bounces off the surroundings, for example in a closed room.\n"
		"It doesn't cast shadows, so it leaks through walls. Keep the attenuation radius close to the size of the room because the radius is used as the size of the room: the bigger it is, the less bounced light each surface gets";
	static const char* s_BlendModeHelpMsg = "Translucent materials do not cast shadows!\nUse translucent materials with caution cause rendering them can be expensive";
	static const char* s_OpacityHelpMsg = "Controls the translucency of the material. 0 - fully transparent, 1 - fully opaque. Default is 0.5";
	static const char* s_OpacityMaskHelpMsg = "When in Masked mode, a material is either completely visible or completely invisible.\nValues below 0.5 are invisible";
	static const char* s_CastsShadowsHelpMsg = "Translucent materials don't cast shadows unless 'Translucent shadows' feature is enabled. Translucent materials don't cast shadows on other translucent materials!";
	static const char* s_UI2DAnchorHelpMsg = "Point of the viewport it's attached to.\n(0; 0) is the top left corner of the viewport\n(0.5; 0.5) is the center\n(1; 1) is the bottom right corner";
	static const char* s_UI2DOffsetHelpMsg = "Offset from the anchor in reference pixels (Project Settings -> UI Scale). X points right, Y points down";
	static const char* s_Image2DPivotHelpMsg = "Point of the image placed at the anchor (+ offset). Basically, it determines which part of the image to pin to anchor. It's also the rotation pivot.\n"
		"(0; 0) is the top left corner of the image\n(0.5; 0.5) is the center\n(1; 1) is the bottom right corner";
	static const char* s_Text2DPivotHelpMsg = "Point of the text box placed at the anchor (+ offset). Basically, it determines which part of the text box to pin to anchor. It's also the rotation pivot.\n"
		"The box spans from the first line's ascender to the last line's descender. Its width is Max Width, or the width of the widest line if Max Width is 0.\n(0; 0) is the top left corner of the box\n(0.5; 0.5) is the center\n(1; 1) is the bottom right corner";
	static const char* s_UI2DRotationHelpMsg = "Degrees. Positive values rotate counter-clockwise around the pivot";
	static const char* s_UI2DColorHelpMsg = "Display-space color. 2D UI is drawn after tonemapping, so it isn't affected by exposure, bloom or other post-processing";
	static const char* s_IsVolumetricLightHelpMsg = "Note that it's performance intensive. For it to account for object interaction, light needs to cast shadows.\nIf you want to use it, enable volumetric light in Renderer Settings";
	static const char* s_TwoSidedMeshColliderHelpMsg = "Only affects non-convex mesh colliders.\nNon-convex meshes are one-sided meaning collision won't be registered from the back side. For example, that might be a problem for windows."
		" To fix it, set this flag";
	static const char* s_SpriteCoordsHelpMsg = "It's a sprite index within an atlas. For example, if an atlas is 128x128 and a sprite has a 32x32 size, and in case you want to select a sprite at 64x32, here you enter 2x1.";
	static const char* s_ObstacleHelpMsg = "Can be used for AI Navigation to block the path. Note: nav mesh obstacles are upright. A tilted box is covered by the smallest upright box around it, "
		"a capsule by an upright cylinder or a box along it (whichever is smaller), and a sphere by an upright cylinder.\n"
		"It works for triggers and colliders with disabled collision too. For example, a trigger can mark a zone that AI should avoid.\nMesh colliders can't be obstacles";
	static const char* s_SearchExtentsHelpMsg = "Extents around a point that's searched for the nav mesh: the start/end of a path, a crowd agent's move target, etc. "
		"Points farther from the nav mesh are treated as being off it.\n"
		"Scripts can override it per query. Changing it doesn't rebuild the nav mesh";
	static const char* s_OverrideSearchExtentsHelpMsg = "If not set, Search Half Extents are calculated based on the radius and height of the agent type";
	static const char* s_ColliderNavAreaHelpMsg = "The nav area of the walkable surface built from this collider, for example, Mud for a mud mesh. "
		"Only if it affects the nav mesh build. Where areas overlap, the one with the higher priority wins (see Project Settings > Navigation > Areas)";
	static const char* s_AreaVolumeAreaHelpMsg = "The walkable surface inside the box gets this area. Where areas overlap, the one with the higher priority wins (see Project Settings > Navigation > Areas).\n"
		"With a blocked area, agents can't walk there";
	static const char* s_AffectsNavMeshHelpMsg = "If set to false, it won't affect NavMesh builds. It still can be used as an obstacle though.\n"
		"Only static colliders/triggers affect NavMesh builds";
	static const char* s_FilterLowHangingObstaclesHelpMsg = "Marks non-walkable spans as walkable if their maximum is within the Max Climb of the agent type of the span below them.\n"
		"This removes small obstacles and rasterization artifacts that the agent would be able to walk over such as curbs.\n"
		"It also allows agents to move up terraced structures like stairs.";
	static const char* s_FilterLedgeSpans = "Marks spans that are ledges as not-walkable.\nA ledge is a span with one or more neighbors whose maximum is further away than the Max Climb of the agent type from the current span's maximum.\n"
		"This method removes the impact of the overestimation of conservative voxelization so the resulting mesh will not have regions hanging in the air over ledges.";
	static const char* s_FilterWalkableLowHeightSpans = "Marks walkable spans as not walkable if the clearance above the span is less than the Height of the agent type.\n"
		"For this filter, the clearance above the span is the distance from the span's maximum to the minimum of the next higher span in the same column.\n"
		"If there is no higher span in the column, the clearance is computed as the distance from the top of the span to the maximum heightfield height.";
	static const char* s_NavMeshAgentTypeHelpMsg = "Agents of this type navigate on this nav mesh. Agent types are configured in the project settings.\n"
		"A scene can have only one nav mesh per agent type";
	static const char* s_NavMeshDebugDrawHelpMsg = "If enabled, the nav mesh is always drawn when nav mesh visualization is enabled.\n"
		"Otherwise, it's drawn only while its entity is selected. If no nav mesh has this enabled and none is selected, all nav meshes are drawn";
	static const char* s_CrowdAgentTypeHelpMsg = "Nav mesh the agent moves on.\n"
		"Auto - the smallest nav mesh of the scene whose agent type fits the agent's radius and height (the largest one if none fits).\n"
		"Otherwise, the nav mesh of the selected type only. If the scene doesn't have it, the agent doesn't move";
	static const std::vector<std::string> s_LockStrings = { "X", "Y", "Z" };
	static const char* s_ParentBoneHelpMsg = "Attaches the entity to a bone of the parent's skeletal mesh (it follows the bone instead of the parent).\n"
		"The relative transform is the offset from the bone. Choosing a bone keeps the world transform. To put the entity on the bone, reset the relative transform";

	#define EG_INHERIT_HELP_MSG "From its parent, or from the bone it's attached to. Changing it keeps the world transform.\n"
	static const char* s_InheritLocationHelpMsg = EG_INHERIT_HELP_MSG "If it's off, the relative location is the world location";
	static const char* s_InheritRotationHelpMsg = EG_INHERIT_HELP_MSG "If it's off, the relative rotation is the world rotation, and the relative location is along the world's axes";
	static const char* s_InheritScaleHelpMsg = EG_INHERIT_HELP_MSG "If it's off, the relative scale is the world scale, and the relative location isn't scaled";
	#undef EG_INHERIT_HELP_MSG

	static const char* s_FFTTypeHelpMsg = "Used in spectrum analysis to reduce leakage/transient signals interfering with the analysis.\n"
		"This is a problem with analysis of continuous signals that only have a small portion of the signal sample (the fft window size).\n"
		"Windowing the signal with a curve or triangle tapers the sides of the fft window to help alleviate this problem.";
	static const char* s_PositionSolverIterationsHelpMsg = "The solver iteration count determines how accurately joints and contacts are resolved. "
		"If you are having trouble with jointed bodies oscillating and behaving erratically, then "
		"setting a higher position iteration count may improve their stability.";
	static const char* s_VelocitySolverIterationsHelpMsg = "If intersecting bodies are being depenetrated too violently, increase the number of velocity "
		"iterations.More velocity iterations will drive the relative exit velocity of the intersecting "
		"objects closer to the correct value given the restitution.";
	static const char* s_CollisionDetectionTypeHelpMsg = "When continuous collision detection (or CCD) is turned on, the affected rigid bodies will not go through other objects at high velocities (a problem also known as tunnelling). "
		"A cheaper but less robust approach is called speculative CCD";
	static const char* s_SlopeLimitHelpMsg = "The maximum slope which the character can walk up.In general it is desirable to limit where the character can walk, in particular it is unrealistic "
		"for the character to be able to climb arbitary slopes. A value of 0 disables this feature";
	static const char* s_StepOffsetHelpMsg = "Defines the maximum height of an obstacle which the character can climb. "
		"A small value will mean that the character gets stuck and cannot walk up stairs etc, a value which is too large will mean that the character can climb over unrealistically high obstacles.";
	static const char* s_CollidesWithOtherControllersHelpMsg = "If enabled, controller vs controller collisions will be resolved using collision groups. "
		"Otherwise, controllers won't collide with each other";
	static const char* s_MoveWholeEntityHelpMsg = "If enabled, the result of `Move` call will be applied to the parent entity.Otherwise, to this component only";
	static const char* s_ApplyGravityHelpMsg = "The scene's gravity is applied once a frame, before the physics & scripts update, whatever moves the controller (scripts, root motion, crowd agents). "
		"While it's on the ground, it stays on it when the ground drops by up to the step offset (stairs, slopes, small ledges).\n"
		"Turn it off if a script applies gravity itself";
	static const char* s_UseFootLocationHelpMsg = "If enabled, foot location (i.e.the position of the bottom of the shape, takes the contact offset into account) will be used as a result of the move operation. "
		"Otherwise, shape's center location will be used.";
	static const char* s_CapsuleClimbModeHelpMsg = "Easy - let the capsule climb over surfaces according to impact normal.\n"
		"Constrained - try to limit climbing according to the step offset.";
	static const char* s_Text2DEffectSizeHelpMsg = "In reference pixels. Effects reach at most about 10% of the font size outside of the glyphs, larger sizes are clamped";
	static const char* s_2DHitTestHelpMsg = "If set, the entity receives mouse events and blocks the 2D UI under it (even if it's transparent)\n"
		"C# Mouse events (for example, C# `Entity.OnMouseEnter`) get triggered during runtime.";
	static const char* s_EntityProcessModeHelpMsg = "Whether it's updated while the game runs, depending on whether it's paused (see `Scene.Paused` in scripts).\n"
		"Inherit - the same as its parent. Without a parent, it's Pausable.\n"
		"Pausable - updated while the game isn't paused.\n"
		"When Paused - updated only while the game is paused (for example, a pause menu).\n"
		"Always - always updated.\n"
		"Disabled - never updated.\n"
		"Note: the physics and the nav mesh crowd stop for the whole scene while it's paused";
	static const char* s_SceneTimeScaleHelpMsg = "Whether the scene's time scale affects this entity.\n"
		"Inherit - the same as its parent. Without a parent, it's applied.\n"
		"Apply - it's applied.\n"
		"Ignore - it isn't applied (for example, a pause menu or a HUD that run at the same speed in slow motion)";
	static const char* s_EntityTimeScaleHelpMsg = "Multiplies its time step, and its children's (theirs are multiplied by it too, unless they don't inherit it). 0 - it's frozen.\n"
		"It doesn't apply to the physics and the nav mesh crowd, they use the scene's time scale";
	static const char* s_PerceptionIgnoreOwnBodyHelpMsg = "The AI's own body so that it doesn't block its sight, it doesn't see it, and it doesn't hear or feel what it causes.\n"
		"Self - only this entity.\n"
		"Self And Children - this entity and everything under it.\n"
		"Physics Body - the nearest entity from this one up with a Rigid Body or a Character Controller, and everything under it. "
		"It works when this component is on a child entity (for example, the head), and when AIs are grouped under a parent entity. If there's none, the same as `Self And Children`";
	static const char* s_PerceptionSeenWhenRayHitsHelpMsg = "What AI's sight rays can hit for this entity to be seen.\n"
		"Self - only this entity.\n"
		"Self And Children - this entity and everything under it.\n"
		"Physics Body - the nearest entity from this one up with a Rigid Body or a Character Controller, and everything under it. "
		"Use it when this component is on a child entity (for example, the chest), so that hitting the character's capsule counts";
	static const char* s_PerceptionEyeBoneHelpMsg = "A bone of the entity's skeletal mesh to look from (for example, the head). It looks forward from it.\n"
		"If it's empty, or the mesh doesn't have it, it looks from this component";
	static const char* s_InheritTimeScaleHelpMsg = "If it's off, its time scale isn't multiplied by its parent's. "
		"For example, an effect that runs at its own speed while its parent is slowed or frozen.\n"
		"It doesn't change whether the scene's time scale applies, see `Scene Time Scale`";
	static const char* s_RootMotionLockPosHelpMsg = "Locked axes of the root motion aren't applied.\n"
		"With a character controller or a dynamic rigid body, locking Y lets gravity apply (for example, for walking). "
		"If Y isn't locked, the animation's vertical motion is followed and gravity is suspended (for example, a climb)";
	static const char* s_RootMotionLockRotHelpMsg = "If locked, root motion doesn't turn the entity, it only moves it.\n"
		"For example, when a crowd agent turns it with `Face Movement Direction`";
	static const char* s_DrawRootMotionHelpMsg = "For debugging purposes, While the game runs, draws:\n"
		"- White cross - where the drawing started.\n"
		"- Line - the path the entity moved along: orange where root motion moved it, gray where something else did.\n"
		"- Blue arrow - where the entity faces (its forward, -Z)";
	static const char* s_ApplyRootMotionHelpMsg = "If disabled, root motion isn't applied to the entity. It's still calculated, so a script can apply it itself (see `SkeletalMeshComponent.GetRootMotion()`)";
	static const char* s_FaceMovementDirHelpMsg = "Turns the entity around the world up to where the crowd wants it to go. For example, so that root motion moves it along its path";
	static const char* s_CenterOfMassHelpMsg = "Location relative to the entity. It's not affected by the entity's scale.\nIt's displayed in the viewport while the entity is selected";


	bool EntityPropertiesPanel::OnImGuiRender(Entity entity, bool bRuntime, bool bVolumetricsEnabled, Entity* newEntitySelection)
	{
		this->bRuntime = bRuntime;
		this->bVolumetricsEnabled = bVolumetricsEnabled;
		m_Entity = entity;
		bEntityChanged = false;

		DrawComponents(entity, newEntitySelection);

		return bEntityChanged;
	}

	void EntityPropertiesPanel::SetEntitySelected(Entity entity, SelectedComponent selectedComponent)
	{
		m_Entity = entity;
		m_SelectedComponent = selectedComponent;
	}

	SceneComponent* EntityPropertiesPanel::GetSelectedComponent()
	{
		if (!HasSelectedComponent())
			return nullptr;

		switch (m_SelectedComponent)
		{
		case SelectedComponent::None: return nullptr;
		case SelectedComponent::SpriteComponent: return &m_Entity.GetComponent<SpriteComponent>();
		case SelectedComponent::StaticMeshComponent: return &m_Entity.GetComponent<StaticMeshComponent>();
		case SelectedComponent::SkeletalMeshComponent: return &m_Entity.GetComponent<SkeletalMeshComponent>();
		case SelectedComponent::BillboardComponent: return &m_Entity.GetComponent<BillboardComponent>();
		case SelectedComponent::TextComponent: return &m_Entity.GetComponent<TextComponent>();
		case SelectedComponent::CameraComponent: return &m_Entity.GetComponent<CameraComponent>();
		case SelectedComponent::PointLightComponent: return &m_Entity.GetComponent<PointLightComponent>();
		case SelectedComponent::DirectionalLightComponent: return &m_Entity.GetComponent<DirectionalLightComponent>();
		case SelectedComponent::SpotLightComponent: return &m_Entity.GetComponent<SpotLightComponent>();
		case SelectedComponent::RectLightComponent: return &m_Entity.GetComponent<RectLightComponent>();
		case SelectedComponent::CharacterControllerComponent: return &m_Entity.GetComponent<CharacterControllerComponent>();
		case SelectedComponent::BoxColliderComponent: return &m_Entity.GetComponent<BoxColliderComponent>();
		case SelectedComponent::SphereColliderComponent: return &m_Entity.GetComponent<SphereColliderComponent>();
		case SelectedComponent::CapsuleColliderComponent: return &m_Entity.GetComponent<CapsuleColliderComponent>();
		case SelectedComponent::MeshColliderComponent: return &m_Entity.GetComponent<MeshColliderComponent>();
		case SelectedComponent::AudioComponent: return &m_Entity.GetComponent<AudioComponent>();
		case SelectedComponent::ReverbComponent: return &m_Entity.GetComponent<ReverbComponent>();
		case SelectedComponent::ParticleSystemComponent: return &m_Entity.GetComponent<ParticleSystemComponent>();
		case SelectedComponent::DecalComponent: return &m_Entity.GetComponent<DecalComponent>();
		case SelectedComponent::NavigationMeshComponent: return &m_Entity.GetComponent<NavigationMeshComponent>();
		case SelectedComponent::NavigationAreaVolumeComponent: return &m_Entity.GetComponent<NavigationAreaVolumeComponent>();
		case SelectedComponent::AIPerceptionComponent: return &m_Entity.GetComponent<AIPerceptionComponent>();
		case SelectedComponent::SceneSequenceComponent: return &m_Entity.GetComponent<SceneSequenceComponent>();
		}
		return nullptr;
	}

	bool EntityPropertiesPanel::HasSelectedComponent() const
	{
		if (!m_Entity)
			return false;

		switch (m_SelectedComponent)
		{
			case SelectedComponent::None: return false;
			case SelectedComponent::SpriteComponent: return m_Entity.HasComponent<SpriteComponent>();
			case SelectedComponent::StaticMeshComponent: return m_Entity.HasComponent<StaticMeshComponent>();
			case SelectedComponent::SkeletalMeshComponent: return m_Entity.HasComponent<SkeletalMeshComponent>();
			case SelectedComponent::BillboardComponent: return m_Entity.HasComponent<BillboardComponent>();
			case SelectedComponent::TextComponent: return m_Entity.HasComponent<TextComponent>();
			case SelectedComponent::CameraComponent: return m_Entity.HasComponent<CameraComponent>();
			case SelectedComponent::PointLightComponent: return m_Entity.HasComponent<PointLightComponent>();
			case SelectedComponent::DirectionalLightComponent: return m_Entity.HasComponent<DirectionalLightComponent>();
			case SelectedComponent::SpotLightComponent: return m_Entity.HasComponent<SpotLightComponent>();
			case SelectedComponent::RectLightComponent: return m_Entity.HasComponent<RectLightComponent>();
			case SelectedComponent::SkyLightComponent: return m_Entity.HasComponent<SkyLightComponent>();
			case SelectedComponent::ScriptComponent: return m_Entity.HasComponent<ScriptComponent>();
			case SelectedComponent::CharacterControllerComponent: return m_Entity.HasComponent<CharacterControllerComponent>();
			case SelectedComponent::RigidBodyComponent: return m_Entity.HasComponent<RigidBodyComponent>();
			case SelectedComponent::BoxColliderComponent: return m_Entity.HasComponent<BoxColliderComponent>();
			case SelectedComponent::SphereColliderComponent: return m_Entity.HasComponent<SphereColliderComponent>();
			case SelectedComponent::CapsuleColliderComponent: return m_Entity.HasComponent<CapsuleColliderComponent>();
			case SelectedComponent::MeshColliderComponent: return m_Entity.HasComponent<MeshColliderComponent>();
			case SelectedComponent::AudioComponent: return m_Entity.HasComponent<AudioComponent>();
			case SelectedComponent::ReverbComponent: return m_Entity.HasComponent<ReverbComponent>();
			case SelectedComponent::Text2DComponent: return m_Entity.HasComponent<Text2DComponent>();
			case SelectedComponent::Image2DComponent: return m_Entity.HasComponent<Image2DComponent>();
			case SelectedComponent::ParticleSystemComponent: return m_Entity.HasComponent<ParticleSystemComponent>();
			case SelectedComponent::DecalComponent: return m_Entity.HasComponent<DecalComponent>();
			case SelectedComponent::NavigationMeshComponent: return m_Entity.HasComponent<NavigationMeshComponent>();
			case SelectedComponent::NavigationCrowdAgentComponent: return m_Entity.HasComponent<NavigationCrowdAgentComponent>();
			case SelectedComponent::NavigationAreaVolumeComponent: return m_Entity.HasComponent<NavigationAreaVolumeComponent>();
			case SelectedComponent::AIPerceptionComponent: return m_Entity.HasComponent<AIPerceptionComponent>();
			case SelectedComponent::AIPerceptionSourceComponent: return m_Entity.HasComponent<AIPerceptionSourceComponent>();
			case SelectedComponent::SceneSequenceComponent: return m_Entity.HasComponent<SceneSequenceComponent>();
			case SelectedComponent::EntityAssetComponent: return m_Entity.HasComponent<EntityAssetComponent>();
		}
		return false;
	}

	void EntityPropertiesPanel::DrawComponents(Entity entity, Entity* newEntitySelection)
	{
		ImGui::PushID((void*)entity.GetGUID().GetHash());

		if (!HasSelectedComponent())
		{
			m_SelectedComponent = SelectedComponent::None;
		}
		
		std::string entityName = entity.GetName();
		if (UI::InputText("##Name", entityName))
		{
			entity.SetName(entityName);
			//TODO: Add Check for empty input
			bEntityChanged = true;
		}
		
		ImGui::SameLine();
		ImGui::PushItemWidth(-1);

		if (ImGui::Button("Add"))
			ImGui::OpenPopup("AddComponent");

		ImGui::SameLine();
		ImGui::Text("ID: %u", entity.GetID());

		if (ImGui::BeginPopup("AddComponent"))
		{
#define EG_ADD_COMPONENT_MENU_ITEM(type, name) do { if (DrawAddComponentMenuItem<type>(name, #type)) { m_SelectedComponent = SelectedComponent::type; } } while (0)

			UI::TextWithSeparator("Basic");
			EG_ADD_COMPONENT_MENU_ITEM(ScriptComponent, "C# Script");
			EG_ADD_COMPONENT_MENU_ITEM(CameraComponent, "Camera");
			EG_ADD_COMPONENT_MENU_ITEM(SceneSequenceComponent, "Scene Sequence");

			UI::TextWithSeparator("2D");
			EG_ADD_COMPONENT_MENU_ITEM(SpriteComponent, "Sprite");
			EG_ADD_COMPONENT_MENU_ITEM(BillboardComponent, "Billboard");
			EG_ADD_COMPONENT_MENU_ITEM(Text2DComponent, "Text 2D");
			EG_ADD_COMPONENT_MENU_ITEM(Image2DComponent, "Image 2D");
			EG_ADD_COMPONENT_MENU_ITEM(DecalComponent, "Decal");
			EG_ADD_COMPONENT_MENU_ITEM(ParticleSystemComponent, "Particle System");

			UI::TextWithSeparator("3D");
			EG_ADD_COMPONENT_MENU_ITEM(StaticMeshComponent, "Static Mesh");
			EG_ADD_COMPONENT_MENU_ITEM(SkeletalMeshComponent, "Skeletal Mesh");
			EG_ADD_COMPONENT_MENU_ITEM(TextComponent, "Text");

			UI::TextWithSeparator("Audio");
			EG_ADD_COMPONENT_MENU_ITEM(AudioComponent, "Audio");
			EG_ADD_COMPONENT_MENU_ITEM(ReverbComponent, "Reverb");

			UI::TextWithSeparator("Physics");
			EG_ADD_COMPONENT_MENU_ITEM(CharacterControllerComponent, "Character Controller");
			EG_ADD_COMPONENT_MENU_ITEM(RigidBodyComponent, "Rigid Body");
			EG_ADD_COMPONENT_MENU_ITEM(BoxColliderComponent, "Box Collider");
			EG_ADD_COMPONENT_MENU_ITEM(SphereColliderComponent, "Sphere Collider");
			EG_ADD_COMPONENT_MENU_ITEM(CapsuleColliderComponent, "Capsule Collider");
			EG_ADD_COMPONENT_MENU_ITEM(MeshColliderComponent, "Mesh Collider");

			UI::TextWithSeparator("AI Navigation");
			EG_ADD_COMPONENT_MENU_ITEM(NavigationMeshComponent, "Navigation Mesh");
			EG_ADD_COMPONENT_MENU_ITEM(NavigationCrowdAgentComponent, "Navigation Crowd Agent");
			EG_ADD_COMPONENT_MENU_ITEM(NavigationAreaVolumeComponent, "Navigation Area Volume");

			UI::TextWithSeparator("AI");
			EG_ADD_COMPONENT_MENU_ITEM(AIPerceptionComponent, "AI Perception");
			EG_ADD_COMPONENT_MENU_ITEM(AIPerceptionSourceComponent, "AI Perception Source");

			UI::TextWithSeparator("Lights");
			EG_ADD_COMPONENT_MENU_ITEM(PointLightComponent, "Point Light");
			EG_ADD_COMPONENT_MENU_ITEM(DirectionalLightComponent, "Directional Light");
			EG_ADD_COMPONENT_MENU_ITEM(SpotLightComponent, "Spot Light");
			EG_ADD_COMPONENT_MENU_ITEM(RectLightComponent, "Rect Light");
			EG_ADD_COMPONENT_MENU_ITEM(SkyLightComponent, "Sky Light");

#undef EG_ADD_COMPONENT_MENU_ITEM

			ImGui::EndPopup();
		}

		ImGui::PopItemWidth();

		if (UI::PushTreeNode("Components", true, true, "", (uint64_t)entity.GetID()))
		{
			ImGuiTreeNodeFlags childFlags = (m_SelectedComponent == SelectedComponent::None ? ImGuiTreeNodeFlags_Selected : 0) | ImGuiTreeNodeFlags_OpenOnArrow
				| ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;

			const std::string& entityName = entity.GetName();
			bool entityTreeOpened = ImGui::TreeNodeEx((void*)(typeid(Entity).hash_code() + typeid(Entity).hash_code()), childFlags, entityName.c_str());

			if (ImGui::IsItemClicked())
			{
				m_SelectedComponent = SelectedComponent::None;
			}
			
			if(entityTreeOpened)
			{
				const bool bCanRemoveRigidBody = !entity.HasAny<BoxColliderComponent, SphereColliderComponent, CapsuleColliderComponent, MeshColliderComponent>();

#define EG_DRAW_COMPONENT_LINE(label, type, typeEnum) { if (DrawComponentLine<type>(label, entity, m_SelectedComponent == typeEnum)) m_SelectedComponent = typeEnum; }
#define EG_DRAW_COMPONENT_LINE_EX(label, type, typeEnum, bCanRemove) { if (DrawComponentLine<type>(label, entity, m_SelectedComponent == typeEnum, bCanRemove)) m_SelectedComponent = typeEnum; }
				EG_DRAW_COMPONENT_LINE_EX("Entity Asset", EntityAssetComponent, SelectedComponent::EntityAssetComponent, false);
				EG_DRAW_COMPONENT_LINE("C# Script", ScriptComponent, SelectedComponent::ScriptComponent);
				EG_DRAW_COMPONENT_LINE("Audio", AudioComponent, SelectedComponent::AudioComponent);
				EG_DRAW_COMPONENT_LINE("Reverb", ReverbComponent, SelectedComponent::ReverbComponent);
				EG_DRAW_COMPONENT_LINE("Character Controller", CharacterControllerComponent, SelectedComponent::CharacterControllerComponent);
				EG_DRAW_COMPONENT_LINE_EX("Rigid Body", RigidBodyComponent, SelectedComponent::RigidBodyComponent, bCanRemoveRigidBody);
				EG_DRAW_COMPONENT_LINE("Box Collider", BoxColliderComponent, SelectedComponent::BoxColliderComponent);
				EG_DRAW_COMPONENT_LINE("Sphere Collider", SphereColliderComponent, SelectedComponent::SphereColliderComponent);
				EG_DRAW_COMPONENT_LINE("Capsule Collider", CapsuleColliderComponent, SelectedComponent::CapsuleColliderComponent);
				EG_DRAW_COMPONENT_LINE("Mesh Collider", MeshColliderComponent, SelectedComponent::MeshColliderComponent);
				EG_DRAW_COMPONENT_LINE("Sprite", SpriteComponent, SelectedComponent::SpriteComponent);
				EG_DRAW_COMPONENT_LINE("Static Mesh", StaticMeshComponent, SelectedComponent::StaticMeshComponent);
				EG_DRAW_COMPONENT_LINE("Skeletal Mesh", SkeletalMeshComponent, SelectedComponent::SkeletalMeshComponent);
				EG_DRAW_COMPONENT_LINE("Billboard", BillboardComponent, SelectedComponent::BillboardComponent);
				EG_DRAW_COMPONENT_LINE("Text", TextComponent, SelectedComponent::TextComponent);
				EG_DRAW_COMPONENT_LINE("Text 2D", Text2DComponent, SelectedComponent::Text2DComponent);
				EG_DRAW_COMPONENT_LINE("Image 2D", Image2DComponent, SelectedComponent::Image2DComponent);
				EG_DRAW_COMPONENT_LINE("Camera", CameraComponent, SelectedComponent::CameraComponent);
				EG_DRAW_COMPONENT_LINE("Scene Sequence", SceneSequenceComponent, SelectedComponent::SceneSequenceComponent);
				EG_DRAW_COMPONENT_LINE("Point Light", PointLightComponent, SelectedComponent::PointLightComponent);
				EG_DRAW_COMPONENT_LINE("Directional Light", DirectionalLightComponent, SelectedComponent::DirectionalLightComponent);
				EG_DRAW_COMPONENT_LINE("Spot Light", SpotLightComponent, SelectedComponent::SpotLightComponent);
				EG_DRAW_COMPONENT_LINE("Rect Light", RectLightComponent, SelectedComponent::RectLightComponent);
				EG_DRAW_COMPONENT_LINE("Sky Light", SkyLightComponent, SelectedComponent::SkyLightComponent);
				EG_DRAW_COMPONENT_LINE("Particle System", ParticleSystemComponent, SelectedComponent::ParticleSystemComponent);
				EG_DRAW_COMPONENT_LINE("Decal", DecalComponent, SelectedComponent::DecalComponent);
				EG_DRAW_COMPONENT_LINE("Navigation Mesh", NavigationMeshComponent, SelectedComponent::NavigationMeshComponent);
				EG_DRAW_COMPONENT_LINE("Navigation Crowd Agent", NavigationCrowdAgentComponent, SelectedComponent::NavigationCrowdAgentComponent);
				EG_DRAW_COMPONENT_LINE("Navigation Area Volume", NavigationAreaVolumeComponent, SelectedComponent::NavigationAreaVolumeComponent);
				EG_DRAW_COMPONENT_LINE("AI Perception", AIPerceptionComponent, SelectedComponent::AIPerceptionComponent);
				EG_DRAW_COMPONENT_LINE("AI Perception Source", AIPerceptionSourceComponent, SelectedComponent::AIPerceptionSourceComponent);
#undef EG_DRAW_COMPONENT_LINE
#undef EG_DRAW_COMPONENT_LINE_EX
				ImGui::TreePop();
			}

			UI::PopTreeNode();
		}

		if (m_SelectedComponent == SelectedComponent::None && entity.HasComponent<TransformComponent>())
		{
			DrawEntityTransformNode(entity);
			DrawEntityAttachmentNode(entity);
			DrawComponent<ProcessModeComponent>("Processing", entity, [this, &entity](ProcessModeComponent& component)
			{
				UI::BeginPropertyGrid("ProcessModeComponent");

				bEntityChanged |= UI::ComboEnum("Process Mode", component.Mode, s_EntityProcessModeHelpMsg);
				bEntityChanged |= UI::ComboEnum("Scene Time Scale", component.SceneTimeScale, s_SceneTimeScaleHelpMsg);
				if (UI::PropertyDrag("Time Scale", component.TimeScale, 0.01f, 0.f, 0.f, s_EntityTimeScaleHelpMsg))
				{
					component.TimeScale = glm::max(component.TimeScale, 0.f);
					bEntityChanged = true;
				}
				bEntityChanged |= UI::Property("Inherit Time Scale", component.bInheritTimeScale, s_InheritTimeScaleHelpMsg);

				if (bRuntime)
				{
					const Scene* scene = entity.GetScene();
					const EntityProcessState state = scene->GetEntityProcessState(entity);
					ImGui::TextUnformatted("State");
					ImGui::NextColumn();
					ImGui::TextDisabled("%s, time scale %.3g%s", state.bProcessing ? "Processing" : "Not processing", state.TimeScale, scene->IsPaused() ? " (the game is paused)" : "");
					ImGui::NextColumn();
				}

				UI::EndPropertyGrid();
			}, false);
			DrawComponent<TagComponent>("Tag", entity, [this](auto& component)
			{
				UI::BeginPropertyGrid("TagComponent");
				bEntityChanged |= UI::PropertyText("Tag", component.Tag);
				UI::EndPropertyGrid();
			}, false);
		}
		switch (m_SelectedComponent)
		{
			case SelectedComponent::SpriteComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<SpriteComponent>());
				DrawComponent<SpriteComponent>("Sprite", entity, [&entity, this](SpriteComponent& sprite)
				{
					bool bCastsShadows = sprite.DoesCastShadows();
					bool bReceivesDecals = sprite.DoesReceiveDecals();
					bool bAtlas = sprite.IsAtlas();
					bool bVisible = sprite.IsVisible();

					UI::BeginPropertyGrid("SpriteComponent");

					if (UI::Property("Is Visible", bVisible))
					{
						sprite.SetVisible(bVisible);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows, s_CastsShadowsHelpMsg))
					{
						sprite.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Receives Decals", bReceivesDecals))
					{
						sprite.SetReceivesDecals(bReceivesDecals);
						bEntityChanged = true;
					}

					if (UI::Property("Is Atlas", bAtlas))
					{
						sprite.SetIsAtlas(bAtlas);
						bEntityChanged = true;
					}
					
					if (bAtlas)
					{
						ImGui::Separator();

						glm::vec2 coords = sprite.GetAtlasSpriteCoords();
						glm::vec2 spriteSize = sprite.GetAtlasSpriteSize();
						glm::vec2 spriteSizeCoef = sprite.GetAtlasSpriteSizeCoef();

						if (UI::PropertyDrag("Sprite Coords", coords, 1.f, 0.f, 0.f, s_SpriteCoordsHelpMsg))
						{
							sprite.SetAtlasSpriteCoords(coords);
							bEntityChanged = true;
						}

						if (UI::PropertyDrag("Sprite Size", spriteSize, 1.f, 0.f, 0.f, "Size of a sprite within an atlas"))
						{
							sprite.SetAtlasSpriteSize(spriteSize);
							bEntityChanged = true;
						}

						if (UI::PropertyDrag("Sprite Size Coef", spriteSizeCoef, 1.f, 0.f, 0.f, "Some sprites might have different sizes within an atlas. If that's the case, you this coef to change the size"))
						{
							sprite.SetAtlasSpriteSizeCoef(spriteSizeCoef);
							bEntityChanged = true;
						}

						ImGui::Separator();
					}

					auto materialAsset = sprite.GetMaterialAsset();
					if (EditorResources::DrawAssetSelection("Material", materialAsset))
					{
						sprite.SetMaterialAsset(materialAsset);
						bEntityChanged = true;
					}
						 
					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::StaticMeshComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<StaticMeshComponent>());
				DrawComponent<StaticMeshComponent>("Static Mesh", entity, [&entity, this](StaticMeshComponent& smComponent)
				{
					UI::BeginPropertyGrid("StaticMeshComponent");
					bool bReceivesDecals = smComponent.DoesReceiveDecals();
					Ref<AssetStaticMesh> staticMesh = smComponent.GetMeshAsset();
					bool bCastsShadows = smComponent.DoesCastShadows();
					bool bVisible = smComponent.IsVisible();

					if (EditorResources::DrawAssetSelection("Static Mesh", staticMesh))
					{
						smComponent.SetMeshAsset(staticMesh);
						bEntityChanged = true;
					}

					if (UI::Property("Is Visible", bVisible))
					{
						smComponent.SetVisible(bVisible);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows, s_CastsShadowsHelpMsg))
					{
						smComponent.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Receives Decals", bReceivesDecals))
					{
						smComponent.SetReceivesDecals(bReceivesDecals);
						bEntityChanged = true;
					}
					UI::EndPropertyGrid();

					const uint32_t materialsCount = smComponent.GetMaterialsSlotsCount();
					if (materialsCount > 0)
					{
						ImGui::Separator();
						if (UI::PushTreeNode("Materials", true))
						{
							UI::BeginPropertyGrid("StaticMeshComponent");
							for (uint32_t i = 0; i < materialsCount; ++i)
							{
								auto materialAsset = smComponent.GetMaterialAsset(i);
								if (EditorResources::DrawAssetSelection("Material " + std::to_string(i), materialAsset))
								{
									smComponent.SetMaterialAsset(i, materialAsset);
									bEntityChanged = true;
								}
							}
							UI::EndPropertyGrid();
							UI::PopTreeNode();
						}
					}
				});
				break;
			}
			
			case SelectedComponent::SkeletalMeshComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<SkeletalMeshComponent>());
				DrawComponent<SkeletalMeshComponent>("Skeletal Mesh", entity, [&entity, this](SkeletalMeshComponent& smComponent)
				{
					Ref<AssetSkeletalMesh> skeletalMesh = smComponent.GetMeshAsset();
					bool bCastsShadows = smComponent.DoesCastShadows();
					bool bReceivesDecals = smComponent.DoesReceiveDecals();
					bool bRagdollEnabled = smComponent.IsRagdollEnabled();
					bool bRagdollBonesVisible = smComponent.IsRagdollCollisionShown();
					bool bVisible = smComponent.IsVisible();

					UI::BeginPropertyGrid("SkeletalMeshComponent");

					if (EditorResources::DrawAssetSelection("Skeletal Mesh", skeletalMesh))
					{
						smComponent.SetMeshAsset(skeletalMesh);
						bEntityChanged = true;
					}

					if (UI::Property("Is Visible", bVisible))
					{
						smComponent.SetVisible(bVisible);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows, s_CastsShadowsHelpMsg))
					{
						smComponent.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Receives Decals", bReceivesDecals))
					{
						smComponent.SetReceivesDecals(bReceivesDecals);
						bEntityChanged = true;
					}

					if (UI::Property("Ragdolling", bRagdollEnabled))
					{
						smComponent.SetRagdollEnabled(bRagdollEnabled);
						bEntityChanged = true;
					}

					if (UI::Property("Show Ragdoll Bones", bRagdollBonesVisible))
					{
						smComponent.SetShowRagdollCollision(bRagdollBonesVisible);
						bEntityChanged = true;
					}

					bEntityChanged |= UI::ComboEnum("Animation Type", smComponent.AnimType);

					Ref<AssetAnimationGraph> graphAsset;
					if (smComponent.AnimType == AnimationType::Clip)
					{
						auto animAsset = smComponent.GetAnimationAsset();
						if (EditorResources::DrawAssetSelection("Animation Clip", animAsset))
						{
							smComponent.SetAnimationAsset(animAsset);
							bEntityChanged = true;
						}

						const bool bHasAnim = animAsset.operator bool();
						float startPosition = bHasAnim ? smComponent.GetClipStartPosition() : 0.f;
						const float duration = bHasAnim ? animAsset->GetAnimation()->Duration : 1.f;
						if (!bHasAnim)
							UI::PushItemDisabled();

						if (UI::PropertySlider("Start Position", startPosition, 0.f, duration))
						{
							smComponent.SetClipStartPosition(startPosition);
							bEntityChanged = true;
						}

						if (!bHasAnim)
							UI::PopItemDisabled();

						bEntityChanged |= UI::PropertyDrag("Playback Speed", smComponent.ClipPlaybackSpeed, 0.1f);
						bEntityChanged |= UI::Property("Is Looping", smComponent.bClipLooping);
					}
					else
					{
						graphAsset = smComponent.GetAnimationGraphAsset();
						if (EditorResources::DrawAssetSelection("Animation Graph", graphAsset))
						{
							smComponent.SetAnimationGraphAsset(graphAsset);
							bEntityChanged = true;
						}
					}

					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Root Motion"))
					{
						UI::BeginPropertyGrid("SkeletalMeshRootMotion");

						bEntityChanged |= UI::Property("Apply", smComponent.bApplyRootMotion, s_ApplyRootMotionHelpMsg);

						const RootMotionLockFlag lockFlags = smComponent.GetRootMotionLockFlags();
						bool bLockPositions[3] = { HasFlags(lockFlags, RootMotionLockFlag::PositionX), HasFlags(lockFlags, RootMotionLockFlag::PositionY), HasFlags(lockFlags, RootMotionLockFlag::PositionZ) };
						if (UI::Property("Lock Position", s_LockStrings, bLockPositions, s_RootMotionLockPosHelpMsg))
						{
							smComponent.SetRootMotionLockFlag(RootMotionLockFlag::PositionX, bLockPositions[0]);
							smComponent.SetRootMotionLockFlag(RootMotionLockFlag::PositionY, bLockPositions[1]);
							smComponent.SetRootMotionLockFlag(RootMotionLockFlag::PositionZ, bLockPositions[2]);
							bEntityChanged = true;
						}

						bool bLockRotation = HasFlags(lockFlags, RootMotionLockFlag::Rotation);
						if (UI::Property("Lock Rotation", bLockRotation, s_RootMotionLockRotHelpMsg))
						{
							smComponent.SetRootMotionLockFlag(RootMotionLockFlag::Rotation, bLockRotation);
							bEntityChanged = true;
						}

						bEntityChanged |= UI::Property("Debug Draw", smComponent.bDrawDebugRootMotion, s_DrawRootMotionHelpMsg);

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}

					const uint32_t materialsCount = smComponent.GetMaterialsSlotsCount();
					if (materialsCount > 0)
					{
						ImGui::Separator();
						if (UI::PushTreeNode("Materials"))
						{
							UI::BeginPropertyGrid("SkeletalMeshComponent");
							for (uint32_t i = 0; i < materialsCount; ++i)
							{
								auto materialAsset = smComponent.GetMaterialAsset(i);
								if (EditorResources::DrawAssetSelection("Material " + std::to_string(i), materialAsset))
								{
									smComponent.SetMaterialAsset(i, materialAsset);
									bEntityChanged = true;
								}
							}
							UI::EndPropertyGrid();
							UI::PopTreeNode();
						}
					}

					if (graphAsset)
					{
						ImGui::Separator();
						if (UI::PushTreeNode("Graph Variables"))
						{
							UI::BeginPropertyGrid("Graph_Variables");

							bEntityChanged |= EditorResources::DrawGraphVariables(smComponent.GetAnimationGraph());

							UI::EndPropertyGrid();
							UI::PopTreeNode();
						}
					}
				});
				break;
			}

			case SelectedComponent::BillboardComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<BillboardComponent>());
				DrawComponent<BillboardComponent>("Billboard", entity, [&entity, this](BillboardComponent& billboard)
				{
					UI::BeginPropertyGrid("BillboardComponent");

					bEntityChanged |= EditorResources::DrawAssetSelection("Texture", billboard.TextureAsset);
					bEntityChanged |= UI::Property("Is Visible", billboard.bVisible);

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::TextComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<TextComponent>());
				DrawComponent<TextComponent>("Text", entity, [&entity, this](TextComponent& component)
				{
					float lineSpacing = component.GetLineSpacing();
					float letterSpacing = component.GetLetterSpacing();
					float maxWidth = component.GetMaxWidth();
					std::string text = component.GetText();
					bool bLit = component.IsLit();
					bool bCastsShadows = component.DoesCastShadows();
					bool bReceivesDecals = component.DoesReceiveDecals();
					bool bVisible = component.IsVisible();
					Ref<AssetFont> asset = component.GetFontAsset();
					Ref<AssetMaterial> materialAsset = component.GetMaterialAsset();

					UI::BeginPropertyGrid("TextComponent");

					if (EditorResources::DrawAssetSelection("Font", asset))
					{
						component.SetFontAsset(asset);
						bEntityChanged = true;
					}

					if (UI::PropertyTextMultiline("Text", text))
					{
						component.SetText(text);
						bEntityChanged = true;
					}

					if (UI::Property("Is Visible", bVisible))
					{
						component.SetVisible(bVisible);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows, s_CastsShadowsHelpMsg))
					{
						component.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Is Lit", bLit, "Should this text be affected by lighting?\nIf it is lit, 'Color' input is ignored and 'Albedo' & 'Emissive' are used instead"))
					{
						component.SetIsLit(bLit);
						bEntityChanged = true;
					}

					if (bLit)
					{
						if (EditorResources::DrawAssetSelection("Material", materialAsset))
						{
							component.SetMaterialAsset(materialAsset);
							bEntityChanged = true;
						}

						if (UI::Property("Receives Decals", bReceivesDecals))
						{
							component.SetReceivesDecals(bReceivesDecals);
							bEntityChanged = true;
						}
					}
					else
					{
						glm::vec3 color = component.GetColor();
						if (UI::PropertyColor("Color", color, true, "HDR"))
						{
							component.SetColor(color);
							bEntityChanged = true;
						}

						float opacity = component.GetOpacity();
						if (UI::PropertyDrag("Opacity", opacity, 0.05f, 0.f, 1.f))
						{
							component.SetOpacity(opacity);
							bEntityChanged = true;
						}

						bool bDoubleSided = component.IsDoubleSided();
						if (UI::Property("Double Sided", bDoubleSided))
						{
							component.SetDoubleSided(bDoubleSided);
							bEntityChanged = true;
						}
					}
					
					if (UI::PropertyDrag("Line Spacing", lineSpacing, 0.1f))
					{
						component.SetLineSpacing(lineSpacing);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Letter Spacing", letterSpacing, 0.1f))
					{
						component.SetLetterSpacing(letterSpacing);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Max Width", maxWidth, 0.1f, 0.f, 0.f, "Lines are wrapped at spaces to fit into it.\n0 - no wrapping, the box is as wide as the widest line"))
					{
						component.SetMaxWidth(maxWidth);
						bEntityChanged = true;
					}

					TextAlignment alignment = component.GetAlignment();
					if (UI::ComboEnum("Alignment", alignment))
					{
						component.SetAlignment(alignment);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();
				});
				break;
			}
			
			case SelectedComponent::Text2DComponent:
			{
				DrawComponent<Text2DComponent>("Text 2D", entity, [&entity, this](Text2DComponent& component)
				{
					float lineSpacing = component.GetLineSpacing();
					float letterSpacing = component.GetLetterSpacing();
					float maxWidth = component.GetMaxWidth();
					std::string text = component.GetText();
					Ref<AssetFont> asset = component.GetFontAsset();
					bool bPivotFollowsAnchor = component.DoesPivotFollowAnchor();

					UI::BeginPropertyGrid("Text2DComponent");

					if (EditorResources::DrawAssetSelection("Font", asset))
					{
						component.SetFontAsset(asset);
						bEntityChanged = true;
					}

					if (UI::PropertyTextMultiline("Text", text))
					{
						component.SetText(text);
						bEntityChanged = true;
					}

					bool bVisible = component.IsVisible();
					if (UI::Property("Is Visible", bVisible))
					{
						component.SetIsVisible(bVisible);
						bEntityChanged = true;
					}

					glm::vec3 color = component.GetColor();
					if (UI::PropertyColor("Color", color, false, s_UI2DColorHelpMsg))
					{
						component.SetColor(color);
						bEntityChanged = true;
					}

					glm::vec3 tint = component.GetTint();
					if (UI::PropertyColor("Tint", tint, false, s_UI2DColorHelpMsg))
					{
						component.SetTint(tint);
						bEntityChanged = true;
					}

					glm::vec2 anchor = component.GetAnchor();
					if (UI::PropertyDrag("Anchor", anchor, 0.01f, 0.f, 0.f, s_UI2DAnchorHelpMsg))
					{
						component.SetAnchor(anchor);
						bEntityChanged = true;
					}

					if (bPivotFollowsAnchor)
						UI::PushItemDisabled();

					glm::vec2 pivot = bPivotFollowsAnchor ? anchor : component.GetPivot();
					if (UI::PropertyDrag("Pivot", pivot, 0.01f, 0.f, 0.f, s_Text2DPivotHelpMsg))
					{
						component.SetPivot(pivot);
						bEntityChanged = true;
					}

					if (bPivotFollowsAnchor)
						UI::PopItemDisabled();

					if (UI::Property("Pivot follows Anchor", bPivotFollowsAnchor))
					{
						component.SetPivotFollowsAnchor(bPivotFollowsAnchor);
						bEntityChanged = true;
					}

					glm::vec2 offset = component.GetOffset();
					if (UI::PropertyDrag("Offset", offset, 1.f, 0.f, 0.f, s_UI2DOffsetHelpMsg))
					{
						component.SetOffset(offset);
						bEntityChanged = true;
					}

					float fontSize = component.GetFontSize();
					if (UI::PropertyDrag("Font Size", fontSize, 0.5f, 0.f, 0.f, "Height of the font (ascender to descender) in reference pixels"))
					{
						component.SetFontSize(fontSize);
						bEntityChanged = true;
					}

					TextAlignment alignment = component.GetAlignment();
					if (UI::ComboEnum<TextAlignment>("Alignment", alignment, "Alignment of the lines within the text box"))
					{
						component.SetAlignment(alignment);
						bEntityChanged = true;
					}

					float rotation = component.GetRotation();
					if (UI::PropertyDrag("Rotation", rotation, 1.f, 0.f, 0.f, s_UI2DRotationHelpMsg))
					{
						component.SetRotation(rotation);
						bEntityChanged = true;
					}

					float opacity = component.GetOpacity();
					if (UI::PropertyDrag("Opacity", opacity, 0.05f, 0.f, 1.f))
					{
						component.SetOpacity(opacity);
						bEntityChanged = true;
					}
					
					if (UI::PropertyDrag("Line Spacing", lineSpacing, 0.01f, 0.f, 0.f, "Added to the font's line height. In font sizes"))
					{
						component.SetLineSpacing(lineSpacing);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Letter Spacing", letterSpacing, 0.01f, 0.f, 0.f, "Added to the advance of each character. In font sizes"))
					{
						component.SetLetterSpacing(letterSpacing);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Max Width", maxWidth, 1.f, 0.f, 0.f, "Width of the text box in reference pixels. Lines are wrapped at spaces to fit into it, and aligned within it.\n0 - no wrapping, the box is as wide as the widest line"))
					{
						component.SetMaxWidth(maxWidth);
						bEntityChanged = true;
					}

					bool bHitTestable = component.IsHitTestable();
					if (UI::Property("Hit Testable", bHitTestable, s_2DHitTestHelpMsg))
					{
						component.SetIsHitTestable(bHitTestable);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Effects"))
					{
						Text2DEffects effects = component.GetEffects();
						bool bEffectsChanged = false;

						UI::BeginPropertyGrid("Text2DEffects");

						// Outline
						{
							bEffectsChanged |= UI::Property("Outline", effects.bOutline);

							if (!effects.bOutline)
								UI::PushItemDisabled();
							bEffectsChanged |= UI::PropertyColor("Outline Color", effects.OutlineColor);
							bEffectsChanged |= UI::PropertyDrag("Outline Width", effects.OutlineWidth, 0.1f, 0.f, FLT_MAX, s_Text2DEffectSizeHelpMsg);
							if (!effects.bOutline)
								UI::PopItemDisabled();
						}
						ImGui::Separator();

						// Glow
						{
							bEffectsChanged |= UI::Property("Glow", effects.bGlow);

							if (!effects.bGlow)
								UI::PushItemDisabled();
							bEffectsChanged |= UI::PropertyColor("Glow Color", effects.GlowColor);
							bEffectsChanged |= UI::PropertyDrag("Glow Size", effects.GlowSize, 0.1f, 0.f, FLT_MAX, std::string("How far the glow reaches outside of the outline.\n") + s_Text2DEffectSizeHelpMsg);
							if (!effects.bGlow)
								UI::PopItemDisabled();
						}
						ImGui::Separator();

						// Shadow
						{
							bEffectsChanged |= UI::Property("Shadow", effects.bShadow);

							if (!effects.bShadow)
								UI::PushItemDisabled();
							bEffectsChanged |= UI::PropertyColor("Shadow Color", effects.ShadowColor);
							bEffectsChanged |= UI::PropertyDrag("Shadow Offset", effects.ShadowOffset, 0.5f, 0.f, 0.f, "In reference pixels. X points right, Y points down. It doesn't rotate with the text");
							bEffectsChanged |= UI::PropertyDrag("Shadow Softness", effects.ShadowSoftness, 0.1f, 0.f, FLT_MAX, s_Text2DEffectSizeHelpMsg);
							if (!effects.bShadow)
								UI::PopItemDisabled();
						}
						UI::EndPropertyGrid();

						if (bEffectsChanged)
						{
							component.SetEffects(effects);
							bEntityChanged = true;
						}
						UI::PopTreeNode();
					}
				});
				break;
			}
			
			case SelectedComponent::Image2DComponent:
			{
				DrawComponent<Image2DComponent>("Image 2D", entity, [&entity, this](Image2DComponent& component)
				{
					Ref<AssetTexture2D> asset = component.GetTextureAsset();

					UI::BeginPropertyGrid("Image2DComponent");

					bool bVisible = component.IsVisible();
					if (UI::Property("Is Visible", bVisible))
					{
						component.SetIsVisible(bVisible);
						bEntityChanged = true;
					}

					if (EditorResources::DrawAssetSelection("Texture", asset))
					{
						component.SetTextureAsset(asset);
						bEntityChanged = true;
					}

					glm::vec3 tint = component.GetTint();
					if (UI::PropertyColor("Tint", tint, false, s_UI2DColorHelpMsg))
					{
						component.SetTint(tint);
						bEntityChanged = true;
					}

					glm::vec2 anchor = component.GetAnchor();
					if (UI::PropertyDrag("Anchor", anchor, 0.01f, 0.f, 0.f, s_UI2DAnchorHelpMsg))
					{
						component.SetAnchor(anchor);
						bEntityChanged = true;
					}

					bool bPivotFollowsAnchor = component.DoesPivotFollowAnchor();
					if (bPivotFollowsAnchor)
						UI::PushItemDisabled();

					glm::vec2 pivot = bPivotFollowsAnchor ? anchor : component.GetPivot();
					if (UI::PropertyDrag("Pivot", pivot, 0.01f, 0.f, 0.f, s_Image2DPivotHelpMsg))
					{
						component.SetPivot(pivot);
						bEntityChanged = true;
					}

					if (bPivotFollowsAnchor)
						UI::PopItemDisabled();

					if (UI::Property("Pivot follows Anchor", bPivotFollowsAnchor))
					{
						component.SetPivotFollowsAnchor(bPivotFollowsAnchor);
						bEntityChanged = true;
					}

					glm::vec2 offset = component.GetOffset();
					if (UI::PropertyDrag("Offset", offset, 1.f, 0.f, 0.f, s_UI2DOffsetHelpMsg))
					{
						component.SetOffset(offset);
						bEntityChanged = true;
					}

					glm::vec2 size = component.GetSize();
					if (UI::PropertyDrag("Size", size, 1.f, 0.f, 0.f, "In reference pixels. A negative size mirrors the image"))
					{
						component.SetSize(size);
						bEntityChanged = true;
					}

					float rotation = component.GetRotation();
					if (UI::PropertyDrag("Rotation", rotation, 1.f, 0.f, 0.f, s_UI2DRotationHelpMsg))
					{
						component.SetRotation(rotation);
						bEntityChanged = true;
					}

					float opacity = component.GetOpacity();
					if (UI::PropertyDrag("Opacity", opacity, 0.05f, 0.f, 1.f))
					{
						component.SetOpacity(opacity);
						bEntityChanged = true;
					}

					bool bHitTestable = component.IsHitTestable();
					if (UI::Property("Hit Testable", bHitTestable, s_2DHitTestHelpMsg))
					{
						component.SetIsHitTestable(bHitTestable);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::CameraComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<CameraComponent>());
				DrawComponent<CameraComponent>("Camera", entity, [&entity, this](CameraComponent& cameraComponent)
				{
					UI::BeginPropertyGrid("CameraComponent");
					auto& camera = cameraComponent.Camera;

					bEntityChanged |= UI::Property("Primary", cameraComponent.Primary);

					CameraProjectionMode projectionMode = camera.GetProjectionMode();
					if (UI::ComboEnum<CameraProjectionMode>("Projection", projectionMode))
					{
						camera.SetProjectionMode(projectionMode);
						bEntityChanged = true;
					}

					if (projectionMode == CameraProjectionMode::Perspective)
					{
						float verticalFov = glm::degrees(camera.GetPerspectiveVerticalFOV());
						if (UI::PropertyDrag("Vertical FOV", verticalFov))
						{
							camera.SetPerspectiveVerticalFOV(glm::radians(verticalFov));
							bEntityChanged = true;
						}

						float perspectiveNear = camera.GetPerspectiveNearClip();
						if (UI::PropertyDrag("Near Clip", perspectiveNear))
						{
							camera.SetPerspectiveNearClip(perspectiveNear);
							bEntityChanged = true;
						}

						float perspectiveFar = camera.GetPerspectiveFarClip();
						if (UI::PropertyDrag("Far Clip", perspectiveFar))
						{
							camera.SetPerspectiveFarClip(perspectiveFar);
							bEntityChanged = true;
						}
					}
					else
					{
						float size = camera.GetOrthographicSize();
						if (UI::PropertyDrag("Size", size))
						{
							camera.SetOrthographicSize(size);
							bEntityChanged = true;
						}

						float orthoNear = camera.GetOrthographicNearClip();
						if (UI::PropertyDrag("Near Clip", orthoNear))
						{
							camera.SetOrthographicNearClip(orthoNear);
							bEntityChanged = true;
						}

						float orthoFar = camera.GetOrthographicFarClip();
						if (UI::PropertyDrag("Far Clip", orthoFar))
						{
							camera.SetOrthographicFarClip(orthoFar);
							bEntityChanged = true;
						}

						bEntityChanged |= UI::Property("Fixed Aspect Ratio", cameraComponent.FixedAspectRatio);
					}

					float shadowFar = camera.GetShadowFarClip();
					if (UI::PropertyDrag("Shadow Far Clip", shadowFar, 1.f, 0.f, FLT_MAX, "If a light source is beyond this distance from the camera, its shadows won't be rendered (doesn't affect a directional light since it doesn't really have a position)"))
					{
						camera.SetShadowFarClip(shadowFar);
						bEntityChanged = true;
					}

					float dirLightShadowFar = camera.GetDirLightShadowFarClip();
					if (UI::PropertyDrag("Dir Light Shadow Far Clip", dirLightShadowFar, 1.f, 0.f, FLT_MAX, "Pixels beyond this distance from the camera won't receive shadows from a directional light"))
					{
						camera.SetDirLightShadowFarClip(dirLightShadowFar);
						bEntityChanged = true;
					}

					float cascadesSplitAlpha = camera.GetCascadesSplitAlpha();
					if (UI::PropertySlider("Cascades Split Alpha", cascadesSplitAlpha, 0.f, 1.f, "Used to determine how to split cascades for directional light shadows"))
					{
						camera.SetCascadesSplitAlpha(cascadesSplitAlpha);
						bEntityChanged = true;
					}

					float cascadesTransitionAlpha = camera.GetCascadesSmoothTransitionAlpha();
					if (UI::PropertySlider("Cascades Smooth Transition Alpha", cascadesTransitionAlpha, 0.f, 1.f, "The blend amount between cascades of directional light shadows (if smooth transition is enabled). Try to keep it as low as possible"))
					{
						camera.SetCascadesSmoothTransitionAlpha(cascadesTransitionAlpha);
						bEntityChanged = true;
					}

					bool bDebugFrustumCulling = cameraComponent.IsDebugFrustumCullingEnabled();
					if (UI::Property("Use for culling", bDebugFrustumCulling, "When enabled, this camera's frustum will be used for culling. This property is not saved. Use for debug purposes only"))
					{
						cameraComponent.SetDebugFrustumCullingEnabled(bDebugFrustumCulling);
					}
					
					UI::EndPropertyGrid();

					ImGui::Separator();
					if (ImGui::Button("Copy transform from the editor camera"))
					{
						const auto& scene = entity.GetScene();
						const auto& editorCamera = scene->EditorCamera;
						cameraComponent.SetWorldTransform(editorCamera.GetTransform());
						bEntityChanged = true;
					}
				});
				break;
			}

			case SelectedComponent::PointLightComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<PointLightComponent>());
				DrawComponent<PointLightComponent>("Point Light", entity, [&entity, this](PointLightComponent& pointLight)
				{
					glm::vec3 lightColor = pointLight.GetLightColor();
					float intensity = pointLight.GetIntensity();
					float fogIntensity = pointLight.GetVolumetricFogIntensity();
					float radius = pointLight.GetRadius();
					float sourceRadius = pointLight.GetSourceRadius();
					float indirectIntensity = pointLight.GetIndirectIntensity();
					bool bAffectsWorld = pointLight.DoesAffectWorld();
					bool bCastsShadows = pointLight.DoesCastShadows();
					bool bVisualizeRadius = pointLight.VisualizeRadiusEnabled();
					bool bVolumetric = pointLight.IsVolumetricLight();

					UI::BeginPropertyGrid("PointLightComponent");
					if (UI::PropertyColor("Light Color", lightColor))
					{
						pointLight.SetLightColor(lightColor);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Intensity", intensity, 0.1f, 0.f))
					{
						pointLight.SetIntensity(intensity);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Indirect Intensity", indirectIntensity, 0.01f, 0.f, 0.f, s_IndirectIntensityHelpMsg))
					{
						pointLight.SetIndirectIntensity(indirectIntensity);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Attenuation Radius", radius, 0.05f, 0.f, 0.f, s_AttenuationRadiusHelpMsg))
					{
						pointLight.SetRadius(radius);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Source Radius", sourceRadius, 0.01f, 0.f, 0.f, s_SourceRadiusHelpMsg))
					{
						pointLight.SetSourceRadius(sourceRadius);
						bEntityChanged = true;
					}

					if (UI::Property("Affects World", bAffectsWorld))
					{
						pointLight.SetAffectsWorld(bAffectsWorld);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows))
					{
						pointLight.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Visualize Radius", bVisualizeRadius))
					{
						pointLight.SetVisualizeRadiusEnabled(bVisualizeRadius);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PushItemDisabled();

					if (UI::Property("Is Volumetric", bVolumetric, s_IsVolumetricLightHelpMsg))
					{
						pointLight.SetIsVolumetricLight(bVolumetric);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Volumetric Fog Intensity", fogIntensity, 0.1f, 0.f, 0.f, "Requires `Is Volumetric` to be enabled"))
					{
						pointLight.SetVolumetricFogIntensity(fogIntensity);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PopItemDisabled();

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::DirectionalLightComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<DirectionalLightComponent>());
				DrawComponent<DirectionalLightComponent>("Directional Light", entity, [&entity, this](DirectionalLightComponent& directionalLight)
				{
					glm::vec3 lightColor = directionalLight.GetLightColor();
					glm::vec3 ambientColor = directionalLight.GetAmbientColor();
					float sourceAngle = directionalLight.GetSourceAngle();
					float intensity = directionalLight.GetIntensity();
					float fogIntensity = directionalLight.GetVolumetricFogIntensity();
					bool bAffectsWorld = directionalLight.DoesAffectWorld();
					bool bCastsShadows = directionalLight.DoesCastShadows();
					bool bCastsScreenSpaceShadows = directionalLight.DoesCastScreenSpaceShadows();
					bool bVolumetric = directionalLight.IsVolumetricLight();
					bool bVisualize = directionalLight.IsVisualizeDirectionEnabled();

					UI::BeginPropertyGrid("DirectionalLightComponent");
					if (UI::PropertyColor("Light Color", lightColor))
					{
						directionalLight.SetLightColor(lightColor);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Intensity", intensity, 0.1f, 0.f))
					{
						directionalLight.SetIntensity(intensity);
						bEntityChanged = true;
					}

					if (UI::PropertyColor("Ambient", ambientColor, false, "Constant light added to the whole scene. Not affected by the light's intensity"))
					{
						directionalLight.SetAmbientColor(ambientColor);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Source Angle", sourceAngle, 0.05f, 0.f, 90.f, "Angle subtended by the light's source in degrees. The sun is about 0.53 degrees. The bigger it is, the softer its shadows are.\nRequires `Soft Shadows` to be enabled in Renderer Settings"))
					{
						directionalLight.SetSourceAngle(sourceAngle);
						bEntityChanged = true;
					}
						
					if (UI::Property("Affects world", bAffectsWorld))
					{
						directionalLight.SetAffectsWorld(bAffectsWorld);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows))
					{
						directionalLight.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Casts screen space shadows", bCastsScreenSpaceShadows))
					{
						directionalLight.SetCastsScreenSpaceShadows(bCastsScreenSpaceShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Visualize direction", bVisualize))
					{
						directionalLight.SetVisualizeDirectionEnabled(bVisualize);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PushItemDisabled();

					if (UI::Property("Is Volumetric", bVolumetric, s_IsVolumetricLightHelpMsg))
					{
						directionalLight.SetIsVolumetricLight(bVolumetric);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Volumetric Fog Intensity", fogIntensity, 0.1f, 0.f, 0.f, "Requires `Is Volumetric` to be enabled"))
					{
						directionalLight.SetVolumetricFogIntensity(fogIntensity);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PopItemDisabled();

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::SpotLightComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<SpotLightComponent>());
				DrawComponent<SpotLightComponent>("Spot Light", entity, [&entity, this](SpotLightComponent& spotLight)
				{
					glm::vec3 lightColor = spotLight.GetLightColor();
					float intensity = spotLight.GetIntensity();
					float fogIntensity = spotLight.GetVolumetricFogIntensity();
					float inner = spotLight.GetInnerCutOffAngle();
					float outer = spotLight.GetOuterCutOffAngle();
					float distance = spotLight.GetDistance();
					float sourceRadius = spotLight.GetSourceRadius();
					bool bVisualizeDistance = spotLight.VisualizeDistanceEnabled();
					bool bAffectsWorld = spotLight.DoesAffectWorld();
					bool bCastsShadows = spotLight.DoesCastShadows();
					bool bVolumetric = spotLight.IsVolumetricLight();

					UI::BeginPropertyGrid("SpotLightComponent");
					if (UI::PropertyColor("Light Color", lightColor))
					{
						spotLight.SetLightColor(lightColor);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Intensity", intensity, 0.1f, 0.f))
					{
						spotLight.SetIntensity(intensity);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Attenuation Distance", distance, 0.1f, 0.f, 0.f, s_AttenuationRadiusHelpMsg))
					{
						spotLight.SetDistance(distance);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Source Radius", sourceRadius, 0.01f, 0.f, 0.f, s_SourceRadiusHelpMsg))
					{
						spotLight.SetSourceRadius(sourceRadius);
						bEntityChanged = true;
					}

					if (UI::PropertySlider("Inner Angle", inner, 1.f, 80.f))
					{
						spotLight.SetInnerCutOffAngle(inner);
						bEntityChanged = true;
					}

					if (UI::PropertySlider("Outer Angle", outer, 1.f, 80.f))
					{
						spotLight.SetOuterCutOffAngle(outer);
						bEntityChanged = true;
					}

					if (UI::Property("Affects world", bAffectsWorld))
					{
						spotLight.SetAffectsWorld(bAffectsWorld);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows))
					{
						spotLight.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Visualize Distance", bVisualizeDistance))
					{
						spotLight.SetVisualizeDistanceEnabled(bVisualizeDistance);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PushItemDisabled();

					if (UI::Property("Is Volumetric", bVolumetric, s_IsVolumetricLightHelpMsg))
					{
						spotLight.SetIsVolumetricLight(bVolumetric);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Volumetric Fog Intensity", fogIntensity, 0.1f, 0.f, 0.f, "Requires `Is Volumetric` to be enabled"))
					{
						spotLight.SetVolumetricFogIntensity(fogIntensity);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PopItemDisabled();

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::RectLightComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<RectLightComponent>());
				DrawComponent<RectLightComponent>("Rect Light", entity, [&entity, this](RectLightComponent& rectLight)
				{
					glm::vec3 lightColor = rectLight.GetLightColor();
					float intensity = rectLight.GetIntensity();
					float fogIntensity = rectLight.GetVolumetricFogIntensity();
					float width = rectLight.GetWidth();
					float height = rectLight.GetHeight();
					float range = rectLight.GetRange();
					float indirectIntensity = rectLight.GetIndirectIntensity();
					bool bTwoSided = rectLight.IsTwoSided();
					bool bVisualize = rectLight.VisualizeEnabled();
					bool bAffectsWorld = rectLight.DoesAffectWorld();
					bool bCastsShadows = rectLight.DoesCastShadows();
					bool bVolumetric = rectLight.IsVolumetricLight();

					UI::BeginPropertyGrid("RectLightComponent");
					if (UI::PropertyColor("Light Color", lightColor))
					{
						rectLight.SetLightColor(lightColor);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Intensity", intensity, 0.1f))
					{
						rectLight.SetIntensity(intensity);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Indirect Intensity", indirectIntensity, 0.01f, 0.f, 0.f, s_IndirectIntensityHelpMsg))
					{
						rectLight.SetIndirectIntensity(indirectIntensity);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Width", width, 0.05f))
					{
						rectLight.SetWidth(width);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Height", height, 0.05f))
					{
						rectLight.SetHeight(height);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Attenuation Range", range, 0.1f, 0.f, 0.f, s_AttenuationRadiusHelpMsg))
					{
						rectLight.SetRange(range);
						bEntityChanged = true;
					}

					if (UI::Property("Two Sided", bTwoSided, "If enabled, the light is emitted to both sides of the rectangle. Otherwise, along the forward vector only"))
					{
						rectLight.SetTwoSided(bTwoSided);
						bEntityChanged = true;
					}

					if (UI::Property("Affects world", bAffectsWorld))
					{
						rectLight.SetAffectsWorld(bAffectsWorld);
						bEntityChanged = true;
					}

					if (UI::Property("Casts shadows", bCastsShadows))
					{
						rectLight.SetCastsShadows(bCastsShadows);
						bEntityChanged = true;
					}

					if (UI::Property("Visualize", bVisualize))
					{
						rectLight.SetVisualizeEnabled(bVisualize);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PushItemDisabled();

					if (UI::Property("Is Volumetric", bVolumetric, s_IsVolumetricLightHelpMsg))
					{
						rectLight.SetIsVolumetricLight(bVolumetric);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Volumetric Fog Intensity", fogIntensity, 0.1f, 0.f, 0.f, "Requires `Is Volumetric` to be enabled"))
					{
						rectLight.SetVolumetricFogIntensity(fogIntensity);
						bEntityChanged = true;
					}

					if (!bVolumetricsEnabled)
						UI::PopItemDisabled();

					UI::EndPropertyGrid();
				});
				break;
			}
		
			case SelectedComponent::SkyLightComponent:
			{
				DrawComponent<SkyLightComponent>("Sky Light", entity, [this](SkyLightComponent& skyLight)
				{
					SkyLightSettings settings = skyLight.GetSettings();
					bool bAffectsWorld = skyLight.DoesAffectWorld();
					bool bSettingsChanged = false;

					UI::BeginPropertyGrid("SkyLightComponent");
					bSettingsChanged |= UI::ComboEnum("Type", settings.Type, s_SkyLightTypeHelpMsg);
					bSettingsChanged |= UI::PropertyDrag("Lighting Intensity", settings.Intensity, 0.1f, 0.f);

					if (UI::Property("Affects World", bAffectsWorld))
					{
						skyLight.SetAffectsWorld(bAffectsWorld);
						bEntityChanged = true;
					}
					ImGui::Separator();

					if (settings.Type == SkyLightType::IBL)
					{
						bSettingsChanged |= EditorResources::DrawAssetSelection("IBL", settings.IBL);
					}
					else
					{
						SkySettings& sky = settings.Sky;
						bSettingsChanged |= UI::PropertyDrag("Sky Intensity", sky.SkyIntensity, 0.1f);
						bSettingsChanged |= UI::PropertyDrag("Sky Scattering", sky.Scattering, 0.01f, 0.001f, 0.999f);
						bSettingsChanged |= UI::PropertyDrag("Haze", sky.Haze, 0.01f, 0.f, 1000.f, "Multiplier of the haze's density. 0 - clear air");
						bSettingsChanged |= UI::PropertyColor("Ground Color", sky.GroundColor, false, "Color below the horizon. It's lit by the sun and `Night Color`");
						bSettingsChanged |= UI::PropertyColor("Night Color", sky.NightColor, true, "Added to the sky, so that it's not black without the sun");
						bSettingsChanged |= UI::PropertyDrag("Sun Size", sky.SunSize, 0.01f, 0.f, FLT_MAX, "Multiplier of the directional light's source angle. Doesn't affect shadows");
						bSettingsChanged |= UI::PropertyDrag("Sun Brightness", sky.SunBrightness, 0.1f, 0.f, 1000.f, "Brightness of the sun's disk, relative to the sky's intensity. 0 hides it");
						bSettingsChanged |= UI::Property("Affects Directional Light", sky.bAffectsDirectionalLight, "If enabled, the directional light gets dimmer & redder when the sun is low, and it's off when the sun is behind the horizon");
						UI::EndPropertyGrid();

						if (UI::PushTreeNode("Clouds", true))
						{
							UI::BeginPropertyGrid("SkyLightComponent");

							bSettingsChanged |= UI::Property("Cirrus Clouds", sky.bEnableCirrusClouds);
							bSettingsChanged |= UI::Property("Cumulus Clouds", sky.bEnableCumulusClouds);

							bSettingsChanged |= UI::PropertyColor("Clouds Color", sky.CloudsColor);
							bSettingsChanged |= UI::PropertyDrag("Clouds Intensity", sky.CloudsIntensity, 0.1f);

							bSettingsChanged |= UI::PropertyDrag("Cirrus Clouds Amount", sky.Cirrus, 0.01f);
							bSettingsChanged |= UI::PropertyDrag("Cumulus Clouds Amount", sky.Cumulus, 0.01f);
							bSettingsChanged |= UI::PropertyDrag("Cumulus Clouds Layers", sky.CumulusLayers, 1.f, 1, INT_MAX);

							bSettingsChanged |= UI::PropertyDrag("Wind Speed", sky.WindSpeed, 0.1f, 0.f, FLT_MAX, "How fast the clouds move. In m/s");
							bSettingsChanged |= UI::PropertyDrag("Wind Direction", sky.WindDirection, 1.f, 0.f, 360.f, "Where the clouds move to. In degrees. 0 - along the X axis, 90 - along the Z axis");
							bSettingsChanged |= UI::PropertyDrag("Clouds Change Speed", sky.CloudsChangeSpeed, 0.01f, 0.f, FLT_MAX, "How fast the clouds change their shape. 0 - never");
							bSettingsChanged |= UI::Property("Clouds Update Lighting", sky.bCloudsUpdateLighting, "If enabled, moving clouds update the lighting from the sky every `Sky Light Update Interval`. Other changes of the sky always update it");

							UI::EndPropertyGrid();
							UI::PopTreeNode();
						}

						UI::BeginPropertyGrid("SkyLightComponent");
					}

					if (bSettingsChanged)
					{
						skyLight.SetSettings(settings);
						bEntityChanged = true;
					}
					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::ScriptComponent:
			{
				DrawComponent<ScriptComponent>("C# Script", entity, [&entity, this](ScriptComponent& scriptComponent)
				{
					UI::BeginPropertyGrid("ScriptComponent");

					if (bRuntime)
						UI::PushItemDisabled();

					bool bModuleExists = ScriptEngine::ModuleExists(scriptComponent.ModuleName);
					const auto& scriptClasses = ScriptEngine::GetEntityClasses();

					if (!bModuleExists)
						UI::PushFrameBGColor({150.f, 0.f, 0.f, 255.f});

					if(UI::ComboWithNone("Script Class", scriptComponent.ModuleName, scriptClasses))
					{
						ScriptEngine::UpdateEntityPublicFields(entity);
						bEntityChanged = true;
					}
						
					if (!bModuleExists)
						UI::PopFrameBGColor();

					if (bRuntime)
						UI::PopItemDisabled();

					ImGui::Separator();
					if (ScriptEngine::ModuleExists(scriptComponent.ModuleName))
					{
						EntityInstance* entityInstance = ScriptEngine::GetEntityInstance(entity);
						for (auto& field : scriptComponent.PublicFields)
						{
							// Don't mark as changed during runtime
							bEntityChanged |= UI::Property(field, entityInstance ? entityInstance->GetMonoInstance() : nullptr, bRuntime, entity) && !bRuntime;
						}
					}

					UI::EndPropertyGrid();
				});
				break;
			}
		
			case SelectedComponent::CharacterControllerComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<CharacterControllerComponent>());
				DrawComponent<CharacterControllerComponent>("Character Contoller", entity, [&entity, this](CharacterControllerComponent& component)
				{
					UI::BeginPropertyGrid("CharacterControllerComponent");

					Ref<AssetPhysicsMaterial> materialAsset = component.GetPhysicsMaterialAsset();
					bool bShowCollision = component.IsCollisionVisible();
					bool bCollidesWithOtherControllers = component.DoesCollideWithOtherControllers();
					uint32_t collisionGroup = (uint32_t)component.GetCollisionGroup();
					uint32_t interactingCollisionGroup = (uint32_t)component.GetInteractingCollisionGroup();
					const auto& collisionGroups = Project::GetAllCollisionGroups();
					float slopeLimit = component.GetSlopeLimit();
					float contactOffset = component.GetContactOffset();
					float stepOffset = component.GetStepOffset();
					CharacterControllerShape shape = component.GetShapeType();
					CapsuleClimbingMode climbingMode = component.GetCapsuleClimbingMode();
					float capsuleRadius = component.GetCapsuleRadius();
					float capsuleHeight = component.GetCapsuleHeight();
					glm::vec3 boxSize = component.GetBoxSize();
					glm::vec3 upDir = component.GetControllerUpDirection();

					if (UI::ComboEnum("Shape", shape))
					{
						component.SetShapeType(shape);
						bEntityChanged = true;
					}

					if (UI::Property("Collides with other controllers", bCollidesWithOtherControllers, s_CollidesWithOtherControllersHelpMsg))
					{
						component.SetDoesCollideWithOtherControllers(bCollidesWithOtherControllers);
						bEntityChanged = true;
					}

					if (UI::Property("Move Whole Entity", component.bMoveWholeEntity, s_MoveWholeEntityHelpMsg))
					{
						bEntityChanged = true;
					}

					if (UI::Property("Use Foot Location", component.bUseFootLocation, s_UseFootLocationHelpMsg))
					{
						bEntityChanged = true;
					}

					if (UI::Property("Apply Gravity", component.bApplyGravity, s_ApplyGravityHelpMsg))
					{
						bEntityChanged = true;
					}

					if (UI::Property("Is Collision Visible", bShowCollision))
					{
						component.SetShowCollision(bShowCollision);
						bEntityChanged = true;
					}

					ImGui::Separator();

					if (EditorResources::DrawAssetSelection("Physics Material", materialAsset))
					{
						component.SetPhysicsMaterialAsset(materialAsset);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Slope Limit", slopeLimit, 1, 0, 90, s_SlopeLimitHelpMsg))
					{
						component.SetSlopeLimit(slopeLimit);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Contact Offset", contactOffset, 0.01f, 0, FLT_MAX, "How close it can get to geometry before physics engine starts pushing it away"))
					{
						component.SetContactOffset(contactOffset);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Step Offset", stepOffset, 0.01f, 0, FLT_MAX, s_StepOffsetHelpMsg))
					{
						component.SetStepOffset(stepOffset);
						bEntityChanged = true;
					}

					if (UI::PropertyCustom("Up Direction", [&upDir](const char* idBuffer) -> bool
						{
							bool bChanged = false;
							bChanged |= ImGui::DragFloat3(idBuffer, &upDir.x, 0.01f, -1.0f, 1.0f);
							ImGui::SameLine();
							if (ImGui::Button("Unit"))
							{
								upDir = glm::length2(upDir) < 1e-5 ? glm::vec3(0, 1, 0) : glm::normalize(upDir);
								bChanged = true;
							}
							return bChanged;
						}, "Since controller doesn't react to rotations, use `up` direction to rotate it"))
					{
						component.SetControllerUpDirection(upDir);
					}

					ImGui::Separator();

					if (UI::ComboEnum("Capsule Climbing Mode", climbingMode, s_CapsuleClimbModeHelpMsg))
					{
						component.SetCapsuleClimbingMode(climbingMode);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Capsule Radius", capsuleRadius, 0.01f, 0, FLT_MAX))
					{
						component.SetCapsuleRadius(capsuleRadius);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Capsule Height", capsuleHeight, 0.01f, 0, FLT_MAX))
					{
						component.SetCapsuleHeight(capsuleHeight);
						bEntityChanged = true;
					}

					ImGui::Separator();

					if (UI::PropertyDrag("Box Size", boxSize, 0.01f))
					{
						component.SetBoxSize(boxSize);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Collision Groups", false, true, "Collision groups it belongs to"))
					{
						UI::BeginPropertyGrid("CharacterControllerComponent");
						if (UI::PropertyBitMask("Collision Groups", collisionGroup, collisionGroups))
						{
							component.SetCollisionGroup(CollisionGroup(collisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}

					if (UI::PushTreeNode("Interacting Collision Groups", false, true, "Collision groups it can interact with"))
					{
						UI::BeginPropertyGrid("CharacterControllerComponent");
						if (UI::PropertyBitMask("Interacting Collision Groups", interactingCollisionGroup, collisionGroups))
						{
							component.SetInteractingCollisionGroup(CollisionGroup(interactingCollisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}
				});
				break;
			}

			case SelectedComponent::RigidBodyComponent:
			{
				bool bCanRemove = !entity.HasAny<BoxColliderComponent, SphereColliderComponent, CapsuleColliderComponent, MeshColliderComponent>();
				DrawComponent<RigidBodyComponent>("Rigid Body", entity, [&entity, this](RigidBodyComponent& rigidBody)
				{
					UI::BeginPropertyGrid("RigidBodyComponent");

					PhysicsBodyType bodyType = rigidBody.GetBodyType();

					if (UI::ComboEnum<PhysicsBodyType>("Body type", bodyType))
					{
						rigidBody.SetBodyType(bodyType);
						bEntityChanged = true;
					}
						
					if (bodyType == PhysicsBodyType::Dynamic)
					{
						CollisionDetectionType collisionDetection = rigidBody.GetCollisionDetectionType();
						uint32_t positionSolverIterations = rigidBody.GetPositionSolverIterations();
						uint32_t velocitySolverIterations = rigidBody.GetVelocitySolverIterations();
						float mass = rigidBody.GetMass();
						glm::vec3 centerOfMass = rigidBody.GetCenterOfMass();
						float linearDamping = rigidBody.GetLinearDamping();
						float angularDamping = rigidBody.GetAngularDamping();
						float maxLinearVelocity = rigidBody.GetMaxLinearVelocity();
						float maxAngularVelocity = rigidBody.GetMaxAngularVelocity();
						bool bEnableGravity = rigidBody.IsGravityEnabled();
						bool bKinematic = rigidBody.IsKinematic();
						const ActorLockFlag lockFlags = rigidBody.GetLockFlags();
						bool bLockPositions[3] = { HasFlags(lockFlags, ActorLockFlag::PositionX), HasFlags(lockFlags, ActorLockFlag::PositionY), HasFlags(lockFlags, ActorLockFlag::PositionZ) };
						bool bLockRotations[3] = { HasFlags(lockFlags, ActorLockFlag::RotationX), HasFlags(lockFlags, ActorLockFlag::RotationY), HasFlags(lockFlags, ActorLockFlag::RotationZ) };

						if (bRuntime)
							UI::PushItemDisabled();
							
						if (UI::ComboEnum<CollisionDetectionType>("Collision Detection", collisionDetection, s_CollisionDetectionTypeHelpMsg))
						{
							rigidBody.SetCollisionDetectionType(collisionDetection);
							bEntityChanged = true;
						}
							
						if (bRuntime)
							UI::PopItemDisabled();
							
						if (UI::PropertyDrag("Position Solver Iterations", positionSolverIterations, 1, PhysicsSettings::MinPositionSolverIterations, PhysicsSettings::MaxPositionSolverIterations, s_PositionSolverIterationsHelpMsg))
						{
							rigidBody.SetPositionSolverIterations(positionSolverIterations);
							bEntityChanged = true;
						}
							
						if (UI::PropertyDrag("Velocity Solver Iterations", velocitySolverIterations, 1, PhysicsSettings::MinVelocitySolverIterations, PhysicsSettings::MaxVelocitySolverIterations, s_VelocitySolverIterationsHelpMsg))
						{
							rigidBody.SetVelocitySolverIterations(velocitySolverIterations);
							bEntityChanged = true;
						}
							
						if (UI::PropertyDrag("Mass", mass, 0.1f))
						{
							rigidBody.SetMass(mass);
							bEntityChanged = true;
						}

						if (UI::PropertyDrag("Center Of Mass", centerOfMass, 0.01f, 0.f, 0.f, s_CenterOfMassHelpMsg))
						{
							rigidBody.SetCenterOfMass(centerOfMass);
							bEntityChanged = true;
						}

						if (UI::PropertyDrag("Linear Damping", linearDamping, 0.1f))
						{
							rigidBody.SetLinearDamping(linearDamping);
							bEntityChanged = true;
						}

						if (UI::PropertyDrag("Angular Damping", angularDamping, 0.1f))
						{
							rigidBody.SetAngularDamping(angularDamping);
							bEntityChanged = true;
						}

						if (UI::PropertyDrag("Max Linear Velocity", maxLinearVelocity, 0.1f))
						{
							rigidBody.SetMaxLinearVelocity(maxLinearVelocity);
							bEntityChanged = true;
						}

						if (UI::PropertyDrag("Max Angular Velocity", maxAngularVelocity, 0.1f))
						{
							rigidBody.SetMaxAngularVelocity(maxAngularVelocity);
							bEntityChanged = true;
						}

						if (UI::Property("Enable Gravity", bEnableGravity))
						{
							rigidBody.SetEnableGravity(bEnableGravity);
							bEntityChanged = true;
						}

						if (UI::Property("Is Kinematic", bKinematic, "Kinametics have infinite mass and inertia. Use `SetKinematicTarget` to control it."
							" These are good for dynamic objects that are moved by your code instead of by the physics simulation (e.g. moving platform)"))
						{
							rigidBody.SetIsKinematic(bKinematic);
							bEntityChanged = true;
						}
						if (UI::Property("Lock Position", s_LockStrings, bLockPositions))
						{
							rigidBody.SetLockFlag(ActorLockFlag::PositionX, bLockPositions[0]);
							rigidBody.SetLockFlag(ActorLockFlag::PositionY, bLockPositions[1]);
							rigidBody.SetLockFlag(ActorLockFlag::PositionZ, bLockPositions[2]);
							bEntityChanged = true;
						}
						if (UI::Property("Lock Rotation", s_LockStrings, bLockRotations))
						{
							rigidBody.SetLockFlag(ActorLockFlag::RotationX, bLockRotations[0]);
							rigidBody.SetLockFlag(ActorLockFlag::RotationY, bLockRotations[1]);
							rigidBody.SetLockFlag(ActorLockFlag::RotationZ, bLockRotations[2]);
							bEntityChanged = true;
						}
					}
					UI::EndPropertyGrid();
				}, bCanRemove);
				break;
			}

			case SelectedComponent::BoxColliderComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<BoxColliderComponent>());
				DrawComponent<BoxColliderComponent>("Box Collider", entity, [&entity, this](BoxColliderComponent& collider)
				{
					UI::BeginPropertyGrid("BoxColliderComponent");

					Ref<AssetPhysicsMaterial> materialAsset = collider.GetPhysicsMaterialAsset();
					glm::vec3 size = collider.GetSize();
					bool bTrigger = collider.IsTrigger();
					bool bCollisionEnabled = collider.IsCollisionEnabled();
					bool bShowCollision = collider.IsCollisionVisible();
					bool bObstacle = collider.IsObstacle();
					bool bAffectsNavMesh = collider.DoesAffectNavMeshBuild();
					uint32_t collisionGroup = (uint32_t)collider.GetCollisionGroup();
					uint32_t interactingCollisionGroup = (uint32_t)collider.GetInteractingCollisionGroup();
					const auto& collisionGroups = Project::GetAllCollisionGroups();

					if (EditorResources::DrawAssetSelection("Physics Material", materialAsset))
					{
						collider.SetPhysicsMaterialAsset(materialAsset);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Size", size, 0.05f))
					{
						collider.SetSize(size);
						bEntityChanged = true;
					}

					if (UI::Property("Is Trigger", bTrigger, s_TriggerHelpMsg))
					{
						collider.SetIsTrigger(bTrigger);
						bEntityChanged = true;
					}

					if (UI::Property("Collision Enabled", bCollisionEnabled))
					{
						collider.SetCollisionEnabled(bCollisionEnabled);
						bEntityChanged = true;
					}

					if (UI::Property("Is Obstacle", bObstacle, s_ObstacleHelpMsg))
					{
						collider.SetIsObstacle(bObstacle);
						bEntityChanged = true;
					}

					if (UI::Property("Affects NavMesh", bAffectsNavMesh, s_AffectsNavMeshHelpMsg))
					{
						collider.SetAffectsNavMeshBuild(bAffectsNavMesh);
						bEntityChanged = true;
					}

					{
						uint32_t navAreaID = collider.GetNavAreaID();
						if (!bAffectsNavMesh)
							UI::PushItemDisabled();
						if (UI::NavAreaCombo("Nav Area", navAreaID, s_ColliderNavAreaHelpMsg))
						{
							collider.SetNavAreaID(navAreaID);
							bEntityChanged = true;
						}
						if (!bAffectsNavMesh)
							UI::PopItemDisabled();
					}

					if (UI::Property("Is Collision Visible", bShowCollision))
					{
						collider.SetShowCollision(bShowCollision);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Collision Groups", false, true, "Collision groups it belongs to"))
					{
						UI::BeginPropertyGrid("BoxColliderComponent");
						if (UI::PropertyBitMask("Collision Groups", collisionGroup, collisionGroups))
						{
							collider.SetCollisionGroup(CollisionGroup(collisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}

					if (UI::PushTreeNode("Interacting Collision Groups", false, true, "Collision groups it can interact with"))
					{
						UI::BeginPropertyGrid("BoxColliderComponent");
						if (UI::PropertyBitMask("Interacting Collision Groups", interactingCollisionGroup, collisionGroups))
						{
							collider.SetInteractingCollisionGroup(CollisionGroup(interactingCollisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}
				});
				break;
			}

			case SelectedComponent::SphereColliderComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<SphereColliderComponent>());
				DrawComponent<SphereColliderComponent>("Sphere Collider", entity, [&entity, this](SphereColliderComponent& collider)
				{
					UI::BeginPropertyGrid("SphereColliderComponent");

					Ref<AssetPhysicsMaterial> materialAsset = collider.GetPhysicsMaterialAsset();
					float radius = collider.GetRadius();
					bool bTrigger = collider.IsTrigger();
					bool bCollisionEnabled = collider.IsCollisionEnabled();
					bool bShowCollision = collider.IsCollisionVisible();
					bool bObstacle = collider.IsObstacle();
					bool bAffectsNavMesh = collider.DoesAffectNavMeshBuild();
					uint32_t collisionGroup = (uint32_t)collider.GetCollisionGroup();
					uint32_t interactingCollisionGroup = (uint32_t)collider.GetInteractingCollisionGroup();
					const auto& collisionGroups = Project::GetAllCollisionGroups();

					if (EditorResources::DrawAssetSelection("Physics Material", materialAsset))
					{
						collider.SetPhysicsMaterialAsset(materialAsset);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Radius", radius, 0.05f))
					{
						collider.SetRadius(radius);
						bEntityChanged = true;
					}

					if (UI::Property("Collision Enabled", bCollisionEnabled))
					{
						collider.SetCollisionEnabled(bCollisionEnabled);
						bEntityChanged = true;
					}
						
					if (UI::Property("Is Trigger", bTrigger, s_TriggerHelpMsg))
					{
						collider.SetIsTrigger(bTrigger);
						bEntityChanged = true;
					}

					if (UI::Property("Is Obstacle", bObstacle, s_ObstacleHelpMsg))
					{
						collider.SetIsObstacle(bObstacle);
						bEntityChanged = true;
					}

					if (UI::Property("Affects NavMesh", bAffectsNavMesh, s_AffectsNavMeshHelpMsg))
					{
						collider.SetAffectsNavMeshBuild(bAffectsNavMesh);
						bEntityChanged = true;
					}

					{
						uint32_t navAreaID = collider.GetNavAreaID();
						if (!bAffectsNavMesh)
							UI::PushItemDisabled();
						if (UI::NavAreaCombo("Nav Area", navAreaID, s_ColliderNavAreaHelpMsg))
						{
							collider.SetNavAreaID(navAreaID);
							bEntityChanged = true;
						}
						if (!bAffectsNavMesh)
							UI::PopItemDisabled();
					}

					if (UI::Property("Is Collision Visible", bShowCollision))
					{
						collider.SetShowCollision(bShowCollision);
						bEntityChanged = true;
					}
						
					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Collision Groups", false, true, "Collision groups it belongs to"))
					{
						UI::BeginPropertyGrid("SphereColliderComponent");
						if (UI::PropertyBitMask("Collision Groups", collisionGroup, collisionGroups))
						{
							collider.SetCollisionGroup(CollisionGroup(collisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}

					if (UI::PushTreeNode("Interacting Collision Groups", false, true, "Collision groups it can interact with"))
					{
						UI::BeginPropertyGrid("SphereColliderComponent");
						if (UI::PropertyBitMask("Interacting Collision Groups", interactingCollisionGroup, collisionGroups))
						{
							collider.SetInteractingCollisionGroup(CollisionGroup(interactingCollisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}
				});
				break;
			}

			case SelectedComponent::CapsuleColliderComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<CapsuleColliderComponent>());
				DrawComponent<CapsuleColliderComponent>("Capsule Collider", entity, [&entity, this](CapsuleColliderComponent& collider)
				{
					UI::BeginPropertyGrid("CapsuleColliderComponent");

					Ref<AssetPhysicsMaterial> materialAsset = collider.GetPhysicsMaterialAsset();
					float height = collider.GetHeight();
					float radius = collider.GetRadius();
					bool bTrigger = collider.IsTrigger();
					bool bCollisionEnabled = collider.IsCollisionEnabled();
					bool bShowCollision = collider.IsCollisionVisible();
					bool bObstacle = collider.IsObstacle();
					bool bAffectsNavMesh = collider.DoesAffectNavMeshBuild();
					uint32_t collisionGroup = (uint32_t)collider.GetCollisionGroup();
					uint32_t interactingCollisionGroup = (uint32_t)collider.GetInteractingCollisionGroup();
					const auto& collisionGroups = Project::GetAllCollisionGroups();

					if (EditorResources::DrawAssetSelection("Physics Material", materialAsset))
					{
						collider.SetPhysicsMaterialAsset(materialAsset);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Radius", radius, 0.05f))
					{
						collider.SetRadius(radius);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Height", height, 0.05f))
					{
						collider.SetHeight(height);
						bEntityChanged = true;
					}

					if (UI::Property("Is Trigger", bTrigger, s_TriggerHelpMsg))
					{
						collider.SetIsTrigger(bTrigger);
						bEntityChanged = true;
					}

					if (UI::Property("Collision Enabled", bCollisionEnabled))
					{
						collider.SetCollisionEnabled(bCollisionEnabled);
						bEntityChanged = true;
					}

					if (UI::Property("Is Obstacle", bObstacle, s_ObstacleHelpMsg))
					{
						collider.SetIsObstacle(bObstacle);
						bEntityChanged = true;
					}

					if (UI::Property("Affects NavMesh", bAffectsNavMesh, s_AffectsNavMeshHelpMsg))
					{
						collider.SetAffectsNavMeshBuild(bAffectsNavMesh);
						bEntityChanged = true;
					}

					{
						uint32_t navAreaID = collider.GetNavAreaID();
						if (!bAffectsNavMesh)
							UI::PushItemDisabled();
						if (UI::NavAreaCombo("Nav Area", navAreaID, s_ColliderNavAreaHelpMsg))
						{
							collider.SetNavAreaID(navAreaID);
							bEntityChanged = true;
						}
						if (!bAffectsNavMesh)
							UI::PopItemDisabled();
					}

					if (UI::Property("Is Collision Visible", bShowCollision))
					{
						collider.SetShowCollision(bShowCollision);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Collision Groups", false, true, "Collision groups it belongs to"))
					{
						UI::BeginPropertyGrid("CapsuleColliderComponent");
						if (UI::PropertyBitMask("Collision Groups", collisionGroup, collisionGroups))
						{
							collider.SetCollisionGroup(CollisionGroup(collisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}

					if (UI::PushTreeNode("Interacting Collision Groups", false, true, "Collision groups it can interact with"))
					{
						UI::BeginPropertyGrid("CapsuleColliderComponent");
						if (UI::PropertyBitMask("Interacting Collision Groups", interactingCollisionGroup, collisionGroups))
						{
							collider.SetInteractingCollisionGroup(CollisionGroup(interactingCollisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}
				});
				break;
			}

			case SelectedComponent::MeshColliderComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<MeshColliderComponent>());
				DrawComponent<MeshColliderComponent>("Mesh Collider", entity, [&entity, this](MeshColliderComponent& collider)
				{
					UI::BeginPropertyGrid("MeshColliderComponent");

					Ref<AssetPhysicsMaterial> materialAsset = collider.GetPhysicsMaterialAsset();
					Ref<AssetBaseMesh> collisionMesh = collider.GetCollisionMeshAsset();
					bool bTrigger = collider.IsTrigger();
					bool bCollisionEnabled = collider.IsCollisionEnabled();
					bool bShowCollision = collider.IsCollisionVisible();
					bool bConvex = collider.IsConvex();
					bool bTwoSided = collider.IsTwoSided();
					bool bAffectsNavMesh = collider.DoesAffectNavMeshBuild();
					uint32_t collisionGroup = (uint32_t)collider.GetCollisionGroup();
					uint32_t interactingCollisionGroup = (uint32_t)collider.GetInteractingCollisionGroup();
					const auto& collisionGroups = Project::GetAllCollisionGroups();

					if (EditorResources::DrawAssetSelection("Collision Mesh", collisionMesh, "Must be set. Set the mesh that will be used to generate collision data for it"))
					{
						collider.SetCollisionMeshAsset(collisionMesh);
						bEntityChanged = true;
					}

					if (EditorResources::DrawAssetSelection("Physics Material", materialAsset))
					{
						collider.SetPhysicsMaterialAsset(materialAsset);
						bEntityChanged = true;
					}

					if (UI::Property("Is Trigger", bTrigger, s_TriggerHelpMsg))
					{
						collider.SetIsTrigger(bTrigger);
						bEntityChanged = true;
					}

					if (UI::Property("Collision Enabled", bCollisionEnabled))
					{
						collider.SetCollisionEnabled(bCollisionEnabled);
						bEntityChanged = true;
					}

					if (UI::Property("Is Convex", bConvex, "Generates collision around the mesh.\nNon-convex mesh collider can be used only\nwith kinematic or static actors."))
					{
						collider.SetIsConvex(bConvex);
						bEntityChanged = true;
					}

					if (UI::Property("Is Two-Sided", bTwoSided, s_TwoSidedMeshColliderHelpMsg))
					{
						collider.SetIsTwoSided(bTwoSided);
						bEntityChanged = true;
					}

					if (UI::Property("Affects NavMesh", bAffectsNavMesh, s_AffectsNavMeshHelpMsg))
					{
						collider.SetAffectsNavMeshBuild(bAffectsNavMesh);
						bEntityChanged = true;
					}

					{
						uint32_t navAreaID = collider.GetNavAreaID();
						if (!bAffectsNavMesh)
							UI::PushItemDisabled();
						if (UI::NavAreaCombo("Nav Area", navAreaID, s_ColliderNavAreaHelpMsg))
						{
							collider.SetNavAreaID(navAreaID);
							bEntityChanged = true;
						}
						if (!bAffectsNavMesh)
							UI::PopItemDisabled();
					}

					if (UI::Property("Is Collision Visible", bShowCollision))
					{
						collider.SetShowCollision(bShowCollision);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Collision Groups", false, true, "Collision groups it belongs to"))
					{
						UI::BeginPropertyGrid("MeshColliderComponent");
						if (UI::PropertyBitMask("Collision Groups", collisionGroup, collisionGroups))
						{
							collider.SetCollisionGroup(CollisionGroup(collisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}

					if (UI::PushTreeNode("Interacting Collision Groups", false, true, "Collision groups it can interact with"))
					{
						UI::BeginPropertyGrid("MeshColliderComponent");
						if (UI::PropertyBitMask("Interacting Collision Groups", interactingCollisionGroup, collisionGroups))
						{
							collider.SetInteractingCollisionGroup(CollisionGroup(interactingCollisionGroup));
							bEntityChanged = true;
						}
						UI::EndPropertyGrid();

						UI::PopTreeNode();
					}
				});
				break;
			}
		
			case SelectedComponent::AudioComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<AudioComponent>());
				DrawComponent<AudioComponent>("Audio", entity, [&entity, this](AudioComponent& audio)
				{
					static const std::vector<std::string> rollOffModels = { "Linear", "Inverse", "Linear Square", "Inverse Tapered" };
					static const std::vector<std::string> rollOffToolTips = 
					{ 
						"This sound will follow a linear rolloff model where MinDistance = full volume, MaxDistance = silence",
						"This sound will follow the inverse rolloff model where MinDistance = full volume, MaxDistance = where sound stops attenuating, and rolloff is fixed according to the global rolloff factor",
						"This sound will follow a linear-square rolloff model where MinDistance = full volume, MaxDistance = silence",
						"This sound will follow the inverse rolloff model at distances close to MinDistance and a linear-square rolloff close to MaxDistance" 
					};

					int inSelectedRollOffModel = 0;
					UI::BeginPropertyGrid("AudioComponent");

					Ref<AssetAudio> asset = audio.GetAudioAsset();
					float volume = audio.GetVolume();
					float pitch = audio.GetPitch();
					float pan = audio.GetPan();
					int loopCount = audio.GetLoopCount();
					uint32_t fftSamples = audio.GetFFTSamples();
					FFTWindowType fftType = audio.GetFFTType();
					bool bLooping = audio.IsLooping();
					bool bMuted = audio.IsMuted();
					bool bStreaming = audio.IsStreaming();
					bool bFFTEnabled = audio.IsFFTEnabled();
					float minDistance = audio.GetMinDistance();
					float maxDistance = audio.GetMaxDistance();
					uint32_t currentRollOff = (uint32_t)audio.GetRollOffModel();
					bool b3D = audio.Is3D();

					if (EditorResources::DrawAssetSelection("Audio", asset))
					{
						audio.SetAudioAsset(asset);
						bEntityChanged = true;
					}

					if (UI::Property("Is 3D", b3D))
					{
						audio.SetIs3D(b3D);
						bEntityChanged = true;
					}

					if (UI::Combo("Roll off", currentRollOff, rollOffModels, inSelectedRollOffModel, rollOffToolTips))
					{
						audio.SetRollOffModel(RollOffModel(inSelectedRollOffModel));
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Volume", volume, 0.05f))
					{
						volume = glm::max(volume, 0.f);
						audio.SetVolume(volume);
						bEntityChanged = true;
					}

					if (UI::PropertySlider("Pitch", pitch, 0.f, 10.f))
					{
						audio.SetPitch(pitch);
						bEntityChanged = true;
					}

					if (UI::PropertySlider("Pan", pan, -1.f, 1.f))
					{
						audio.SetPan(pan);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Loop Count", loopCount, 1.f, -1, 10, "-1 = Loop Endlessly; 0 = Play once; 1 = Play twice, etc..."))
					{
						audio.SetLoopCount(loopCount);
						bEntityChanged = true;
					}

					if (UI::Property("Is Looping", bLooping))
					{
						audio.SetLooping(bLooping);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Min Distance", minDistance, 1.f, 0.f, maxDistance, "The minimum distance is the point at which the sound starts attenuating."
						" If the listener is any closer to the source than the minimum distance, the sound will play at full volume."))
					{
						audio.SetMinDistance(minDistance);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Max Distance", maxDistance, 1.f, 0.f, 100000.f, "The maximum distance is the point at which the sound stops"
						" attenuating and its volume remains constant (a volume which is not necessarily zero)"))
					{
						audio.SetMaxDistance(maxDistance);
						bEntityChanged = true;
					}
						
					if (UI::Property("Is Streaming", bStreaming, "When you stream a sound, you can only have one instance of it playing at any time."
						" This limitation exists because there is only one decode buffer per stream."
						" As a rule of thumb, streaming is great for music tracks, voice cues, and ambient tracks,"
						" while most sound effects should be loaded into memory"))
					{
						audio.SetStreaming(bStreaming);
						bEntityChanged = true;
					}

					if (UI::Property("Is Muted", bMuted))
					{
						audio.SetMuted(bMuted);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("FFT Samples", fftSamples, 1.f, 0, 0, "Must be a power of 2 between 64 and 8192"))
					{
						audio.SetFFTSamples(fftSamples);
						bEntityChanged = true;
					}

					if (UI::ComboEnum("FFT Type", fftType, s_FFTTypeHelpMsg))
					{
						audio.SetFFTType(fftType);
						bEntityChanged = true;
					}

					if (UI::Property("FFT Enabled", bFFTEnabled, "If enabled, you can extract spectrum data of the sound"))
					{
						audio.SetFFTEnabled(bFFTEnabled);
						bEntityChanged = true;
					}

					bEntityChanged |= UI::Property("Autoplay", audio.bAutoplay);
					bEntityChanged |= UI::Property("Enable Doppler Effect", audio.bEnableDopplerEffect);

					UI::EndPropertyGrid();
				});
				break;
			}
		
			case SelectedComponent::ReverbComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<ReverbComponent>());
				DrawComponent<ReverbComponent>("Reverb", entity, [&entity, this](auto& reverb)
				{
					static const std::vector<std::string> presets = { "Generic", "Padded cell", "Room", "Bathroom", "Living room" , "Stone room",
									"Auditorium" , "Concert hall" , "Cave" , "Arena" , "Hangar" , "Carpetted hallway" , "Hallway" , "Stone corridor" , 
									"Alley", "Forest" , "City" , "Mountains", "Quarry" , "Plain" , "Parking lot" , "Sewer pipe" , "Under water" };

					int inSelectedPreset = 0;
					float minDistance = reverb.GetMinDistance();
					float maxDistance = reverb.GetMaxDistance();
					bool bActive = reverb.IsActive();
					bool bVisualize = reverb.IsVisualizeRadiusEnabled();
					UI::BeginPropertyGrid("ReverbComponent");

					if (UI::Combo("Preset", (uint32_t)reverb.GetPreset(), presets, inSelectedPreset))
					{
						reverb.SetPreset(ReverbPreset(inSelectedPreset));
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Min Distance", minDistance, 0.25f, 0.f, maxDistance, "Reverb is at full volume within that radius"))
					{
						reverb.SetMinDistance(minDistance);
						bEntityChanged = true;
					}

					if (UI::PropertyDrag("Max Distance", maxDistance, 0.25f, minDistance, 0.f, "Reverb is disabled outside that radius"))
					{
						reverb.SetMaxDistance(maxDistance);
						bEntityChanged = true;
					}

					if (UI::Property("Is Active", bActive))
					{
						reverb.SetActive(bActive);
						bEntityChanged = true;
					}

					if (UI::Property("Visualize radius", bVisualize))
					{
						reverb.SetVisualizeRadiusEnabled(bVisualize);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();
				});
				break;
			}
		
			case SelectedComponent::ParticleSystemComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<ParticleSystemComponent>());
				DrawComponent<ParticleSystemComponent>("Particle System", entity, [&entity, this](ParticleSystemComponent& system)
				{
					auto asset = system.GetAsset();

					UI::BeginPropertyGrid("ParticleSystemComponent");

					if (EditorResources::DrawAssetSelection("Particle System", asset))
					{
						system.SetAsset(asset);
						bEntityChanged = true;
					}
					bEntityChanged |= UI::Property("Auto-spawn", system.bAutospawn);
					if (asset && UI::Button("Simulation", "Restart"))
						system.Restart();

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::SceneSequenceComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<SceneSequenceComponent>());
				DrawComponent<SceneSequenceComponent>("Scene Sequence", entity, [&entity, this](SceneSequenceComponent& sequence)
				{
					auto asset = sequence.GetAsset();
					bool bDriveCamera = sequence.AllowedToDriveCamera();
					bool bOverrideLooping = sequence.DoesOverrideLooping();
					bool bLooping = sequence.IsLoopingEnabled();

					UI::BeginPropertyGrid("SceneSequenceComponent");

					if (EditorResources::DrawAssetSelection("Scene Sequence", asset, "Click the preview to open the sequence editor"))
					{
						sequence.SetAsset(asset);
						bEntityChanged = true;
					}

					bEntityChanged |= UI::Property("Auto Play", sequence.bAutoPlay, "Starts playing as soon as the game starts");
					if (UI::Property("Drive Camera", bDriveCamera, "While playing, the scene renders through the sequence's camera track"))
					{
						sequence.SetDriveCameraAllowed(bDriveCamera);
						bEntityChanged = true;
					}
					bEntityChanged |= UI::Property("Play In World Space", sequence.bPlayInWorldSpace,
						"When enabled (default), keys are final world transforms and moving this entity doesn't affect the sequence.\nWhen disabled, keys are offsets from this component's transform, so the whole sequence moves with the entity");
					if (UI::Property("Override Looping", bOverrideLooping, "Use the loop flag below instead of the asset's own one"))
					{
						sequence.SetOverrideLooping(bOverrideLooping);
						bEntityChanged = true;
					}
					if (!bOverrideLooping)
						UI::PushItemDisabled();
					if (UI::Property("Looping", bLooping))
					{
						sequence.SetLoopingEnabled(bLooping);
						bEntityChanged = true;
					}
					if (!bOverrideLooping)
						UI::PopItemDisabled();
					bEntityChanged |= UI::Property("Draw Path In Editor", sequence.bDrawPathInEditor);

					float playRate = sequence.GetPlayRate();
					if (UI::PropertyDrag("Play Rate", playRate, 0.01f, -10.f, 10.f, "Negative values play the sequence backwards"))
					{
						sequence.SetPlayRate(playRate);
						bEntityChanged = true;
					}

					if (asset)
					{
						UI::TextWithSeparator("Preview");

						bool bPreviewing = sequence.IsOwningCamera();
						if (UI::Property("Previewing", bPreviewing))
						{
							if (bPreviewing)
							{
								sequence.Play();
								sequence.Pause();
							}
							else
							{
								sequence.Stop();
							}
						}

						float time = sequence.GetTime();
						if (UI::PropertySlider("Time", time, 0.f, sequence.GetDuration()))
						{
							sequence.SetTime(time);
						}

						const char* playLabel = sequence.IsPlaying() ? "Pause" : "Play";
						if (UI::Button("Playback", playLabel))
						{
							if (sequence.IsPlaying())
								sequence.Pause();
							else
								sequence.Play();
						}
						if (UI::Button("", "Stop"))
							sequence.Stop();
					}

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::DecalComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<DecalComponent>());
				DrawComponent<DecalComponent>("Decal", entity, [&entity, this](DecalComponent& decal)
				{
					UI::BeginPropertyGrid("DecalComponent");

					auto materialAsset = decal.GetMaterialAsset();
					uint32_t sortPriority = decal.GetSortPriority();
					bool bAdjustAspectRatio = decal.IsAdjustAspectRatioEnabled();
					bool bVisible = decal.IsVisible();

					if (EditorResources::DrawAssetSelection("Material", materialAsset, "Material data will be blended with the underlying material based on 'Opacity'"))
					{
						decal.SetMaterialAsset(materialAsset);
						bEntityChanged = true;
					}
					if (UI::PropertyDrag("Sort Priority", sortPriority, 1.f, 0, 0, "Higher value results in Decal being draw on top of others"))
					{
						decal.SetSortPriority(sortPriority);
						bEntityChanged = true;
					}
					if (UI::Property("Adjust Aspect Ratio", bAdjustAspectRatio, "Aspect Ratio will be adjusted according to Albedo texture"))
					{
						decal.SetAdjustAspectRatioEnabled(bAdjustAspectRatio);
						bEntityChanged = true;
					}
					if (UI::Property("Is Visible", bVisible))
					{
						decal.SetVisible(bVisible);
						bEntityChanged = true;
					}

					UI::EndPropertyGrid();
				});
				break;
			}
		
			case SelectedComponent::NavigationMeshComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<NavigationMeshComponent>());
				DrawComponent<NavigationMeshComponent>("Navigation Mesh", entity, [&entity, this](NavigationMeshComponent& component)
				{
					Scene* scene = entity.GetScene();
					UI::BeginPropertyGrid("NavigationMeshComponent");

					// Types used by other nav meshes of the scene can't be picked
					uint32_t agentTypeID = component.GetAgentTypeID();
					auto GetDisabledReason = [scene, &component](uint32_t id) -> std::string
					{
						if (id == component.GetAgentTypeID())
							return {};

						const NavigationMeshComponent* active = scene->GetActiveNavMeshComponent(id);
						return active ? "Used by the nav mesh of `" + active->Parent.GetName() + "`" : std::string();
					};

					if (UI::NavAgentTypeCombo("Agent Type", agentTypeID, false, s_NavMeshAgentTypeHelpMsg, GetDisabledReason))
					{
						component.SetAgentTypeID(agentTypeID);
						bEntityChanged = true;
					}

					const AINavigation::AgentType* agentType = Project::FindNavAgentType(component.GetAgentTypeID());
					const bool bActive = component.IsActive();
					if (!bActive)
					{
						const NavigationMeshComponent* active = scene->GetActiveNavMeshComponent(component.GetAgentTypeID());
						const std::string activeName = active ? active->Parent.GetName() : std::string();
						UI::Text("Inactive", "Used by `" + activeName + "`", "The nav mesh of `" + activeName + "` already uses this agent type, and a scene can have only one nav mesh per agent type.\n"
							"This one can't be built until it uses an agent type that no other nav mesh uses");
						UI::PushItemDisabled();
					}
					else if (agentType && component.GetNavMesh() && !agentType->HasSameDimensions(component.GetNavMesh()->GetAgentType()))
					{
						UI::Text("Outdated", "Needs a rebuild", "The agent type has changed in the project settings since this nav mesh was built. Rebuild it to apply the changes");
					}

					if (UI::Button("Build", "Build"))
					{
						scene->BuildNavMesh(component);
						bEntityChanged = true;
					}
					if (!bActive)
						UI::PopItemDisabled();

					bEntityChanged |= UI::Property("Auto Rebuild", component.bAutoRebuild, "If enabled, nav mesh is rebuilt automatically when its transform, settings or agent type are changed");
					bEntityChanged |= UI::Property("Debug Draw", component.bDebugDraw, s_NavMeshDebugDrawHelpMsg);

					UI::EndPropertyGrid();

					ImGui::Separator();
					if (agentType && UI::PushTreeNode("Agent", false, true, "The settings of the agent type. They're edited in the project settings"))
					{
						UI::BeginPropertyGrid("NavigationMeshComponent");
						UI::Text("Radius", std::format("{:.2f}", agentType->Radius), "The distance to erode/shrink the walkable area of the heightfield away from obstructions");
						UI::Text("Height", std::format("{:.2f}", agentType->Height), "Minimum floor to 'ceiling' height that will still allow the floor area to be considered walkable");
						UI::Text("Max Climb", std::format("{:.2f}", agentType->MaxClimb), "Maximum ledge height that is considered to still be traversable");
						UI::Text("Max Slope", std::format("{:.0f}", agentType->MaxSlope), "Degrees. The maximum slope that is considered walkable");
						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}

					ImGui::Separator();
					if (UI::PushTreeNode("Nav Mesh Settings"))
					{
						UI::BeginPropertyGrid("NavigationMeshComponent");

						bool bChanged = false;
						auto settings = component.GetSettings();
						const AINavigation::AgentType& extentsAgentType = agentType ? *agentType : Project::GetDefaultNavAgentType();

						bChanged |= UI::PropertyDrag("Bounds Min", settings.Bounds.Min, 0.1f, 0, 0);
						bChanged |= UI::PropertyDrag("Bounds Max", settings.Bounds.Max, 0.1f, 0, 0);
						bChanged |= UI::PropertyDrag("Max Query Nodes", settings.MaxQueryNodes, 32.f, 1, (int)AINavigation::MeshSettings::MaxQueryNodesLimit, "Maximum number of search nodes. [Limits: 0 < value <= 65535]");
						bChanged |= UI::PropertyDrag("Expected Layers per tile", settings.ExpectedLayersPerTile, 1.f, 1, (int)AINavigation::MeshSettings::MaxLayersLimit, "[Limits: 1 <= value <= 63]");
						bChanged |= UI::PropertyDrag("Max Layers", settings.MaxLayers, 1.f, 1, (int)AINavigation::MeshSettings::MaxLayersLimit, "[Limits: 1 <= value <= 63]");
						bChanged |= UI::PropertyDrag("Max Obstacles", settings.MaxObstacles, 1.f, 1, (int)AINavigation::MeshSettings::MaxObstaclesLimit, "[Limits: 1 <= value <= 65535]");
						bChanged |= UI::PropertyDrag("Tile Size", settings.TileSize, 1.f, (int)AINavigation::MeshSettings::MinTileSizeLimit, (int)AINavigation::MeshSettings::MaxTileSizeLimit, "The width/height size of tile's on the xz-plane. [Limits: 8 <= value <= 255]");
						bChanged |= UI::PropertyDrag("Cell Size", settings.CellSize, 0.001f, 0, 0, "The xz-plane cell size to use for fields");
						bChanged |= UI::PropertyDrag("Cell Height", settings.CellHeight, 0.001f, 0, 0, "The y-axis cell size to use for fields");
						bChanged |= UI::PropertyDrag("Edge Max Error", settings.EdgeMaxError, 0.05f, 0.f, 0.f, "The maximum distance a simplified contour's border edges should deviate the original raw contour");
						bChanged |= UI::PropertyDrag("Border Size", settings.BorderSize, 1, (int)AINavigation::MeshSettings::MinBorderSizeLimit, 0, "The size of the non-navigable border around the heightfield. [Limits: value >= 2]");
						if (UI::Property("Override Search Extents", settings.OverrideSearchExtents, s_OverrideSearchExtentsHelpMsg))
						{
							if (settings.OverrideSearchExtents)
								settings.SearchHalfExtents = settings.GetAutoSearchHalfExtents(extentsAgentType);
							bChanged = true;
						}

						if (!settings.OverrideSearchExtents)
							UI::PushItemDisabled();
						glm::vec3 searchHalfExtents = settings.GetSearchHalfExtents(extentsAgentType);
						bChanged |= UI::PropertyDrag("Search Half Extents", searchHalfExtents, 0.05f, 0.f, 0.f, s_SearchExtentsHelpMsg);
						if (!settings.OverrideSearchExtents)
							UI::PopItemDisabled();

						bChanged |= UI::Property("Filter Low Hanging Obstacles", settings.FilterLowHangingObstacles, s_FilterLowHangingObstaclesHelpMsg);
						bChanged |= UI::Property("Filter Ledge Spans", settings.FilterLedgeSpans, s_FilterLedgeSpans);
						bChanged |= UI::Property("Filter Walkable Low Height Spans", settings.FilterWalkableLowHeightSpans, s_FilterWalkableLowHeightSpans);

						if (bChanged)
						{
							component.SetSettings(settings);
							bEntityChanged = true;
						}

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
					ImGui::Separator();

					if (UI::PushTreeNode("Crowd Settings"))
					{
						UI::BeginPropertyGrid("NavigationMeshComponent");

						auto settings = component.GetCrowdSettings();
						bool bCrowdChanged = false;

						bCrowdChanged |= UI::PropertyDrag("Max Agents", settings.MaxAgents, 1.f, 1, (int)AINavigation::CrowdSettings::MaxAgentsLimit, "[Limits: 1 <= value <= 16383]");
						bCrowdChanged |= UI::PropertyDrag("Max Agent Radius", settings.MaxAgentRadius, 0.05f, 0.f, 0.f, "[Limits: value >= 0.01]");

						if (bCrowdChanged)
						{
							component.SetCrowdSettings(settings);
							bEntityChanged = true;
						}

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				});
				
				break;
			}

			case SelectedComponent::NavigationAreaVolumeComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<NavigationAreaVolumeComponent>());
				DrawComponent<NavigationAreaVolumeComponent>("Navigation Area Volume", entity, [this](NavigationAreaVolumeComponent& component)
				{
					UI::BeginPropertyGrid("NavigationAreaVolumeComponent");

					uint32_t areaID = component.GetAreaID();
					auto DefaultAreaWarning = [areaID]()
					{
						if (areaID != AINavigation::DefaultAreaID)
							return;

						ImGui::TextColored(ImVec4(1.f, 0.8f, 0.2f, 1.f), "(!)");
						if (ImGui::IsItemHovered())
							ImGui::SetTooltip("Does nothing. Default has the lowest priority, so it doesn't replace any area. Pick another one (see Project Settings > Navigation > Areas)");
					};
					if (UI::NavAreaCombo("Area", areaID, s_AreaVolumeAreaHelpMsg, DefaultAreaWarning))
					{
						component.SetAreaID(areaID);
						bEntityChanged = true;
					}

					const bool bDisable = areaID == AINavigation::DefaultAreaID;
					if (bDisable)
						UI::PushItemDisabled();

					glm::vec3 halfExtents = component.GetHalfExtents();
					if (UI::PropertyDrag("Half Extents", halfExtents, 0.05f))
					{
						component.SetHalfExtents(halfExtents);
						bEntityChanged = true;
					}

					bool bAllAgentTypes = component.AffectsAllAgentTypes();
					if (UI::Property("All Agent Types", bAllAgentTypes, "If unchecked, only the nav meshes of the checked agent types are affected"))
					{
						component.SetAffectsAllAgentTypes(bAllAgentTypes);
						bEntityChanged = true;
					}

					if (!bAllAgentTypes)
					{
						std::vector<uint32_t> agentTypeIDs = component.GetAgentTypeIDs();
						bool bTypesChanged = false;
						for (const AINavigation::AgentType& type : Project::GetNavAgentTypes())
						{
							ImGui::PushID(int(type.ID));
							bool bAffected = std::ranges::contains(agentTypeIDs, type.ID);
							if (UI::Property(type.Name, bAffected))
							{
								if (bAffected)
									agentTypeIDs.push_back(type.ID);
								else
									std::erase(agentTypeIDs, type.ID);
								bTypesChanged = true;
							}
							ImGui::PopID();
						}

						if (bTypesChanged)
						{
							component.SetAgentTypeIDs(agentTypeIDs);
							bEntityChanged = true;
						}
					}

					if (bDisable)
						UI::PopItemDisabled();

					UI::EndPropertyGrid();
				});
				break;
			}

			case SelectedComponent::AIPerceptionComponent:
			{
				DrawComponentTransformNode(entity, entity.GetComponent<AIPerceptionComponent>());
				DrawComponent<AIPerceptionComponent>("AI Perception", entity, [this](AIPerceptionComponent& component)
				{
					AIPerception::Settings settings = component.GetSettings();
					bool bChanged = false;

					UI::BeginPropertyGrid("AIPerceptionComponent");
					std::string eyeBone = component.GetEyeBone();
					if (UI::PropertyText("Eye Bone", eyeBone, s_PerceptionEyeBoneHelpMsg))
					{
						component.SetEyeBone(eyeBone);
						bEntityChanged = true;
					}
					bChanged |= UI::ComboEnum("Ignore Own Body", settings.IgnoreOwnBody, s_PerceptionIgnoreOwnBodyHelpMsg);
					bChanged |= UI::Property("Draw Debug", settings.bDrawDebug, "Drawn: what it can see (yellow) and hear (blue), what it sees (green), where it last sensed what it remembers, "
						"and rings where it sensed something in the last few seconds (green - seen, orange - lost sight, blue - heard, red - damaged by). Grey rings are reported noises");
					UI::EndPropertyGrid();

					ImGui::Separator();
					if (UI::PushTreeNode("Sight"))
					{
						UI::BeginPropertyGrid("AIPerceptionSight");
						bChanged |= UI::Property("Enabled", settings.bSight, "It sees entities with `AI Perception Source` components");

						if (!settings.bSight)
							UI::PushItemDisabled();
						bChanged |= UI::PropertyDrag("Range", settings.SightRange, 0.1f, 0.f, 0.f);
						bChanged |= UI::PropertyDrag("Lose Sight Range", settings.LoseSightRange, 0.1f, 0.f, 0.f, "What it sees is lost further than this. At least `Range`, so that a target at the edge isn't seen and lost repeatedly");
						bChanged |= UI::PropertyDrag("Half Angle", settings.SightHalfAngle, 0.5f, 0.f, 180.f, "Degrees from the forward direction of the eyes. 180 - all around");
						bChanged |= UI::PropertyDrag("Interval", settings.SightInterval, 0.01f, 0.f, 0.f, "Seconds between checks. Checks of different AIs are spread over it. 0 - every frame");
						bChanged |= UI::Property("Remember Forever", settings.bRememberSightForever, "It never forgets what it lost sight of. Max Age isn't used then");
						if (settings.bRememberSightForever)
							UI::PushItemDisabled();
						bChanged |= UI::PropertyDrag("Max Age", settings.SightMaxAge, 0.1f, 0.f, 0.f, "Seconds it remembers what it lost sight of. 0 - it's forgotten immediately");
						if (settings.bRememberSightForever)
							UI::PopItemDisabled();

						UI::EndPropertyGrid();

						if (UI::PushTreeNode("Blocked By Collision Groups", false, true, "Collision groups that block the sight"))
						{
							UI::BeginPropertyGrid("AIPerceptionSightBlockedBy");
							uint32_t blockedBy = uint32_t(settings.SightBlockedBy);
							if (UI::PropertyBitMask("Blocked By Collision Groups", blockedBy, Project::GetAllCollisionGroups()))
							{
								settings.SightBlockedBy = CollisionGroup(blockedBy);
								bChanged = true;
							}
							UI::EndPropertyGrid();
							UI::PopTreeNode();
						}

						if (!settings.bSight)
							UI::PopItemDisabled();
						UI::PopTreeNode();
					}

					ImGui::Separator();
					if (UI::PushTreeNode("Hearing"))
					{
						UI::BeginPropertyGrid("AIPerceptionHearing");

						bChanged |= UI::Property("Enabled", settings.bHearing, "It hears noises that scripts report (see `AIPerception.ReportNoise()`)");
						if (!settings.bHearing)
							UI::PushItemDisabled();
						bChanged |= UI::PropertyDrag("Range", settings.HearingRange, 0.1f, 0.f, 0.f, "A noise is heard within this range multiplied by its loudness");
						bChanged |= UI::Property("Remember Forever", settings.bRememberHearingForever, "It never forgets what it heard. Max Age isn't used then");
						if (settings.bRememberHearingForever)
							UI::PushItemDisabled();
						bChanged |= UI::PropertyDrag("Max Age", settings.HearingMaxAge, 0.1f, 0.f, 0.f, "Seconds it remembers what it heard. 0 - it's forgotten immediately");
						if (settings.bRememberHearingForever)
							UI::PopItemDisabled();
						if (!settings.bHearing)
							UI::PopItemDisabled();

						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}

					ImGui::Separator();
					if (UI::PushTreeNode("Damage"))
					{
						UI::BeginPropertyGrid("AIPerceptionDamage");
						bChanged |= UI::Property("Enabled", settings.bDamage, "It senses who damaged it (see `Entity.TakeDamage()`, or `AIPerception.ReportDamage()`)");
						if (!settings.bDamage)
							UI::PushItemDisabled();
						bChanged |= UI::Property("Remember Forever", settings.bRememberDamageForever, "It never forgets who damaged it. Max Age isn't used then");
						if (settings.bRememberDamageForever)
							UI::PushItemDisabled();
						bChanged |= UI::PropertyDrag("Max Age", settings.DamageMaxAge, 0.1f, 0.f, 0.f, "Seconds it remembers who damaged it. 0 - it's forgotten immediately");
						if (settings.bRememberDamageForever)
							UI::PopItemDisabled();
						if (!settings.bDamage)
							UI::PopItemDisabled();
						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}

					if (bChanged)
					{
						component.SetSettings(settings);
						bEntityChanged = true;
					}

					// What it perceives while the game runs
					ImGui::Separator();
					if (UI::PushTreeNode("Perceived"))
					{
						const Scene* scene = component.Parent.GetScene();
						const auto& targets = component.Memory.GetTargets();
						if (!scene->IsPlaying())
							ImGui::TextDisabled("While the game runs, what it perceives is listed here");
						else if (targets.empty())
							ImGui::TextDisabled("Nothing");

						UI::BeginPropertyGrid("AIPerceptionPerceived");
						for (const AIPerception::KnownTarget& known : targets)
						{
							const Entity target = scene->GetEntityByGUID(known.Target);
							std::string senses;
							for (uint32_t i = 0; i < AIPerception::SenseCount; ++i)
							{
								const AIPerception::SenseState& state = known.Senses[i];
								if (!state.bKnown)
									continue;

								if (!senses.empty())
									senses += ", ";
								const AIPerception::Sense sense = AIPerception::GetSenseByIndex(i);
								senses += (sense == AIPerception::Sense::Sight) ? "Sight" : (sense == AIPerception::Sense::Hearing) ? "Hearing" : "Damage";
								senses += state.bSensed ? " (now)" : std::format(" ({:.1f} s ago)", state.Age);
							}
							ImGui::PushID((void*)known.Target.GetHash());
							const std::string name = target ? target.GetName() : known.Target.IsNull() ? "<Unknown source>" : "<Destroyed>";
							UI::Text(name, senses);
							ImGui::PopID();
						}
						UI::EndPropertyGrid();
						UI::PopTreeNode();
					}
				});
				break;
			}

			case SelectedComponent::AIPerceptionSourceComponent:
			{
				DrawComponent<AIPerceptionSourceComponent>("AI Perception Source", entity, [this](AIPerceptionSourceComponent& component)
				{
					AIPerception::SourceSettings settings = component.GetSettings();
					bool bChanged = false;

					UI::BeginPropertyGrid("AIPerceptionSourceComponent");
					bChanged |= UI::Property("Sight", settings.bSight, "AIs can see it (see `AI Perception` component)");
					bChanged |= UI::PropertyDrag("Sight Offset", settings.SightOffset, 0.05f, 0.f, 0.f, "The point AIs look at, relative to the entity (for example, the chest). It's rotated with the entity");
					bChanged |= UI::ComboEnum("Seen When Ray Hits", settings.SeenWhenRayHits, s_PerceptionSeenWhenRayHitsHelpMsg);
					UI::EndPropertyGrid();

					if (bChanged)
					{
						component.SetSettings(settings);
						bEntityChanged = true;
					}
				});
				break;
			}

			case SelectedComponent::NavigationCrowdAgentComponent:
			{
				DrawComponent<NavigationCrowdAgentComponent>("Navigation Crowd Agent", entity, [&entity, this](NavigationCrowdAgentComponent& component)
				{
					auto settings = component.GetSettings();
					bool bChanged = false;

					UI::BeginPropertyGrid("NavigationCrowdAgentComponent");

					uint32_t agentTypeID = component.GetAgentTypeID();
					if (UI::NavAgentTypeCombo("Agent Type", agentTypeID, true, s_CrowdAgentTypeHelpMsg))
					{
						component.SetAgentTypeID(agentTypeID);
						bEntityChanged = true;
					}

					// Which nav mesh it'd move on, depending on the nav meshes that are built
					{
						const Scene* scene = entity.GetScene();
						const bool bAuto = component.GetAgentTypeID() == AINavigation::AutoAgentTypeID;
						const AINavigation::AgentType* explicitType = Project::FindNavAgentType(component.GetAgentTypeID());
						const uint32_t slot = scene->FindNavMeshSlotForAgent(component.GetAgentTypeID(), settings.AgentRadius, settings.AgentHeight);
						if (const Ref<AINavigation::Mesh>& navMesh = scene->GetNavMeshInSlot(slot))
						{
							// The nav mesh keeps a copy of the agent type made when it was built. The name might have changed since then
							const AINavigation::AgentType& meshType = navMesh->GetAgentType();
							const AINavigation::AgentType* projectType = Project::FindNavAgentType(meshType.ID);
							const NavigationMeshComponent* navMeshComponent = scene->GetActiveNavMeshComponent(meshType.ID);

							UI::Text("Nav Mesh", projectType ? projectType->Name : meshType.Name,
								std::format("The agent moves on the nav mesh of `{}`. It depends on the nav meshes that are built", navMeshComponent ? navMeshComponent->Parent.GetName() : std::string()));

							if (bAuto && (meshType.Radius < settings.AgentRadius || meshType.Height < settings.AgentHeight))
								UI::Text("Warning", "Too large", "The agent is larger than the agent types of all nav meshes, so it uses the largest one");
						}
						else if (explicitType)
							UI::Text("Warning", "Won't move", std::format("The scene doesn't have a built nav mesh of `{}` type", explicitType->Name));
						else if (component.GetAgentTypeID() == AINavigation::InvalidAgentTypeID)
							UI::Text("Warning", "Won't move", "Its agent type is invalid. Pick another one");
						else if (!bAuto)
							UI::Text("Warning", "Won't move", std::format("The project doesn't have an agent type with ID {}. Pick another one", component.GetAgentTypeID()));
						else
							UI::Text("Warning", "Won't move", "The scene doesn't have a built nav mesh");
					}
					
					if (UI::PropertyDrag("Agent Radius", settings.AgentRadius, 0.01f))
					{
						settings.AgentRadius = glm::max(settings.AgentRadius, 0.0f);
						bChanged = true;
					}

					if (UI::PropertyDrag("Agent Height", settings.AgentHeight, 0.01f))
					{
						settings.AgentHeight = glm::max(settings.AgentHeight, 0.001f);
						bChanged = true;
					}

					if (UI::PropertyDrag("Max Acceleration", settings.MaxAcceleration, 0.01f))
					{
						settings.MaxAcceleration = glm::max(settings.MaxAcceleration, 0.01f);
						bChanged = true;
					}

					if (UI::PropertyDrag("Max Speed", settings.MaxSpeed, 0.1f))
					{
						settings.MaxSpeed = glm::max(settings.MaxSpeed, 0.1f);
						bChanged = true;
					}

					if (UI::PropertyDrag("Separation Weight", settings.SeparationWeight, 0.1f))
					{
						settings.SeparationWeight = glm::max(settings.SeparationWeight, 0.1f);
						bChanged = true;
					}

					bChanged |= UI::ComboEnum("Obstacle Avoidance Quality", settings.ObstacleAvoidanceQuality);
					
					bChanged |= UI::Property("Anticipate Turns", settings.bAnticipateTurns);
					bChanged |= UI::Property("Optimize Path Visibility", settings.bOptimizeVis);
					bChanged |= UI::Property("Optimize Path Topology", settings.bOptimizeTopo);
					bChanged |= UI::Property("Crowd Separation", settings.bSeparation);

					bEntityChanged |= UI::Property("Face Movement Direction", component.bFaceMovementDirection, s_FaceMovementDirHelpMsg);

					if (!component.bFaceMovementDirection)
						UI::PushItemDisabled();
					if (UI::PropertyDrag("Turn Rate", component.TurnRate, 1.f, 0.f, 0.f, "Degrees per second. 0 - it turns immediately"))
					{
						component.TurnRate = glm::max(component.TurnRate, 0.f);
						bEntityChanged = true;
					}
					if (!component.bFaceMovementDirection)
						UI::PopItemDisabled();

					UI::EndPropertyGrid();

					if (bChanged)
					{
						component.SetSettings(settings);
						bEntityChanged = true;
					}
				});
				
				break;
			}

			case SelectedComponent::EntityAssetComponent:
			{
				DrawComponent<EntityAssetComponent>("Entity Asset", entity, [&entity, this, &newEntitySelection](EntityAssetComponent& component)
				{
					Ref<Asset> asset;
					AssetManager::Get(component.AssetGUID, &asset);

					ImGui::Text("This entity was created from an entity asset: %s", asset ? Utils::AsString(asset->GetPath().stem()) : "<unknown>");

					if (ImGui::Button("Show in Content Browser") && asset)
					{
						EditorLayer* editorLayer = EditorLayer::Get();
						EditorFrames::FocusTab(editorLayer);
						ContentBrowserPanel::Get().ShowAsset(asset->GetPath());
					}

					const bool bDisable = bRuntime || (asset == nullptr);
					if (bDisable)
						UI::PushItemDisabled();

					if (ImGui::Button("Reload from the asset"))
					{
						// The entity is recreated and references to it are updated, so any entity of the scene can change
						const Ref<Scene> scene = m_UndoScene.lock();
						SceneTransaction transaction(m_UndoHistory, scene && scene.get() == entity.GetScene() ? scene : nullptr, "Reload Entity from Asset");
						transaction.TrackAll();
						Entity newEntity = entity.GetScene()->ReloadEntityCreatedFromAsset(entity);
						if (newEntitySelection)
							*newEntitySelection = newEntity;
						bEntityChanged = true;
					}

					if (bDisable)
						UI::PopItemDisabled();
				});
				break;
			}
		}

		ImGui::PopID();
	}

	void EntityPropertiesPanel::DrawEntityTransformNode(Entity& entity)
	{
		Transform transform;
		bool bValueChanged = false;
		bool bUseRelativeTransform = false;

		if (Entity parent = entity.GetParent())
		{
			transform = entity.GetRelativeTransform();
			bUseRelativeTransform = true;
		}
		else
			transform = entity.GetWorldTransform();

		DrawComponent<TransformComponent>(bUseRelativeTransform ? "Transform (relative)" : "Transform", entity, [&transform, &bValueChanged](auto& transformComponent)
		{
			glm::quat quat = transform.Rotation.GetQuat();

			bValueChanged |= UI::DrawVec3Control("Location", transform.Location, glm::vec3{ 0.f });
			if (UI::DrawQuatControl("Rotation (Quat)", quat))
			{
				transform.Rotation = quat;
				bValueChanged = true;
			}
			bValueChanged |= UI::DrawVec3Control("Scale", transform.Scale3D, glm::vec3{ 1.f });
		}, false);

		if (bValueChanged)
		{
			if (bUseRelativeTransform)
				entity.SetRelativeTransform(transform);
			else
				entity.SetWorldTransform(transform);

			bEntityChanged |= bValueChanged;
		}
	}

	void EntityPropertiesPanel::DrawEntityAttachmentNode(Entity& entity)
	{
		const Entity parent = entity.GetParent();
		if (!parent)
			return;

		DrawComponent<OwnershipComponent>("Attachment", entity, [this, &entity, &parent](auto& ownershipComponent)
		{
			UI::BeginPropertyGrid("Attachment");

			const Ref<AssetSkeletalMesh>* meshAsset = parent.HasComponent<SkeletalMeshComponent>() ? &parent.GetComponent<SkeletalMeshComponent>().GetMeshAsset() : nullptr;
			if (meshAsset && *meshAsset)
			{
				const std::string& currentBone = entity.GetParentBone();
				std::vector<std::string> boneNames;
				int currentIndex = -1;
				for (const auto& bone : (*meshAsset)->GetMesh()->GetSkeletalMeshInfo().GetFlattenedBones())
				{
					if (bone.Node->GetName() == currentBone)
						currentIndex = int(boneNames.size());
					boneNames.push_back(bone.Node->GetName());
				}
				const bool bBoneMissing = currentIndex < 0 && !currentBone.empty(); // For example, the mesh was replaced
				if (bBoneMissing)
				{
					currentIndex = int(boneNames.size());
					boneNames.push_back(currentBone + " (not found)");
				}

				if (bBoneMissing)
					UI::PushFrameBGColor({ 150.f, 0.f, 0.f, 255.f });

				int selectedIndex = currentIndex;
				if (UI::ComboWithNone("Parent Bone", currentIndex, boneNames, selectedIndex, {}, s_ParentBoneHelpMsg))
				{
					const std::string boneName = selectedIndex < 0 ? std::string() : (bBoneMissing && selectedIndex == currentIndex ? currentBone : boneNames[selectedIndex]);
					if (boneName != currentBone)
					{
						entity.SetParentBone(boneName);
						bEntityChanged = true;
					}
				}

				if (bBoneMissing)
					UI::PopFrameBGColor();
			}

			const TransformInheritFlag flags = entity.GetInheritFlags();
			TransformInheritFlag newFlags = flags;
			auto DrawInheritFlag = [&newFlags](const char* label, TransformInheritFlag flag, const char* helpMsg)
			{
				bool bInherit = HasFlags(newFlags, flag);
				if (UI::Property(label, bInherit, helpMsg))
					SetFlag(newFlags, flag, bInherit);
			};
			DrawInheritFlag("Inherit Location", TransformInheritFlag::Location, s_InheritLocationHelpMsg);
			DrawInheritFlag("Inherit Rotation", TransformInheritFlag::Rotation, s_InheritRotationHelpMsg);
			DrawInheritFlag("Inherit Scale", TransformInheritFlag::Scale, s_InheritScaleHelpMsg);
			if (newFlags != flags)
			{
				entity.SetInheritFlags(newFlags);
				bEntityChanged = true;
			}

			UI::EndPropertyGrid();
		}, false);
	}

	void EntityPropertiesPanel::DrawComponentTransformNode(Entity& entity, SceneComponent& sceneComponent)
	{
		Transform relativeTranform = sceneComponent.GetRelativeTransform();
		bool bValueChanged = false;

		DrawComponent<TransformComponent>("Transform (relative)", entity, [&relativeTranform, &bValueChanged](auto& transformComponent)
		{
			glm::quat quat = relativeTranform.Rotation.GetQuat();

			bValueChanged |= UI::DrawVec3Control("Location", relativeTranform.Location, glm::vec3{0.f});
			if (UI::DrawQuatControl("Rotation (Quat)", quat))
			{
				relativeTranform.Rotation = quat;
				bValueChanged = true;
			}
			bValueChanged |= UI::DrawVec3Control("Scale", relativeTranform.Scale3D, glm::vec3{1.f});
		}, false);

		if (bValueChanged)
		{
			sceneComponent.SetRelativeTransform(relativeTranform);
			bEntityChanged |= bValueChanged;
		}
	}
}
