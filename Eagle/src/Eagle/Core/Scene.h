#pragma once

#include "Eagle/Renderer/RendererUtils.h"
#include "Eagle/Renderer/PostProcessOverride.h"
#include "Eagle/Core/Timestep.h"
#include "Eagle/Input/MouseButtonCodes.h"
#include "Eagle/Camera/EditorCamera.h"
#include "Eagle/Audio/Sound3D.h"
#include "Eagle/Physics/PhysicsSettings.h"
#include "Eagle/Animation/Animation.h"
#include "Eagle/SceneSequence/SequenceTrack.h"
#include "Eagle/AI/NavigationMesh.h"
#include "Eagle/AI/Perception.h"
#include "GUID.h"
#include "Notifications.h"

#include <entt.hpp>
#include <ankerl/unordered_dense.h>

namespace Eagle
{
	class SceneRenderer;
	class Entity;
	class SpriteComponent;
	class BillboardComponent;
	class TextComponent;
	class Text2DComponent;
	class Image2DComponent;
	class ParticleSystemComponent;
	class DecalComponent;
	class AssetTextureCube;
	class Event;
	class CameraComponent;
	class PhysicsScene;
	class PhysicsActor;
	class PointLightComponent;
	class SpotLightComponent;
	class RectLightComponent;
	class TextureCube;
	class DirectionalLightComponent;
	class StaticMeshComponent;
	class SkeletalMeshComponent;
	class ReverbComponent;
	class NavigationMeshComponent;
	class BaseColliderComponent;
	class CharacterControllerComponent;
	class EntitySceneNameComponent;
	class Sound2D;
	class AssetAudio;
	class AssetSceneSequence;
	class AssetEntity;
	class AssetScene;
	class AssetAnimationGraph;
	class Component;
	class SceneLoadRequest;

	struct EntityProcessState
	{
		float TimeScale = 1.f; // Its own, its parents, and the scene's
		bool bProcessing = true;
	};

	struct SceneSoundData
	{
		GUID ID;
		Ref<Sound> Sound;
	};

	struct SceneSkyboxSettings
	{
		Ref<AssetTextureCube> IBL;
		SkySettings Sky;
		float Intensity = 1.f;
		bool bEnabled = true;
		bool bRenderSkybox = true;
		bool bUseSkyAsBackground = true;

		bool operator==(const SceneSkyboxSettings& other) const = default;
	};

	struct SceneSettings
	{
		PhysicsSettings Physics;
		SceneSkyboxSettings Skybox;

		bool operator==(const SceneSettings& other) const = default;
	};

	// Note regarding nav meshes:
	//     A scene has at most one nav mesh per agent type (see the project settings).
	//     If several nav mesh components use the same agent type, only one is active, and only it can be built.
	//     The first one that uses a type becomes active. When the active one is removed or changes its type, another one of that type becomes active
	//     It isn't built automatically
	class Scene
	{
		struct DirtyFlags
		{
			bool bStaticMeshesDirty = true;
			bool bStaticMeshTransformsDirty = true;

			bool bSkeletalMeshesDirty = true;
			bool bSkeletalMeshTransformsDirty = true;

			bool bSpritesDirty = true;
			bool bSpriteTransformsDirty = true;

			bool bPointLightsDirty = true;
			bool bSpotLightsDirty = true;
			bool bRectLightsDirty = true;
			bool bDirLightsDirty = true;

			bool bTextDirty = true;
			bool bText2DDirty = true;
			bool bTextTransformsDirty = true;
			bool bImage2DDirty = true;

			bool bDecalsDirty = true;
			bool bDecalTransformsDirty = true;

			bool bRecreateParticleSystems = true;

			bool bOutlinesDirty = true;

			void SetEverythingDirty(bool bDirty)
			{
				bStaticMeshesDirty = bDirty;
				bStaticMeshTransformsDirty = bDirty;
				bSkeletalMeshesDirty = bDirty;
				bSkeletalMeshTransformsDirty = bDirty;
				bSpritesDirty = bDirty;
				bSpriteTransformsDirty = bDirty;
				bPointLightsDirty = bDirty;
				bSpotLightsDirty = bDirty;
				bRectLightsDirty = bDirty;
				bDirLightsDirty = bDirty;
				bTextDirty = bDirty;
				bText2DDirty = bDirty;
				bTextTransformsDirty = bDirty;
				bImage2DDirty = bDirty;
				bDecalsDirty = bDirty;
				bDecalTransformsDirty = bDirty;
				bRecreateParticleSystems = bDirty;
				bOutlinesDirty = bDirty;
			}
		};

	public:
		// Used by asset manager to store entity assets since they need to be tied to a scene.
		// So don't use it.
		Scene();

		// Used by `AsyncSceneLoader`. Creates a scene without a scene renderer, so that it can be built on a background thread
		// So don't use it.
		Scene(const std::string& debugName, bool bRuntime);

		Scene(const std::string& debugName, const Ref<SceneRenderer>& sceneRenderer = nullptr, bool bRuntime = false);
		Scene(const Ref<Scene>& other, const std::string& debugName);
		~Scene();

		// Use copy constructor
		Scene(Scene&& other) = delete;
		Scene& operator=(const Scene& other) = delete;
		Scene& operator=(Scene&& other) = delete;

		Entity CreateEntity(const std::string& name = std::string());
		Entity CreateEntityWithGUID(GUID guid, const std::string& name = std::string());
		Entity CreateFromEntity(const Entity& source, bool bCopyGUID = false);
		Entity CreateFromEntityAsset(const Ref<AssetEntity>& asset, bool bCopyGUID = false);
		void DestroyEntity(Entity entity, bool bDestroyChildren = false);

		// Note: Carefule when using it since it will invalidate `entity`.
		// @bDestroyChildren. If set to true, child entities will also be removed from the scene and invalidated
		void DestroyEntityImmediately(Entity entity, bool bDestroyChildren = false);

		// Deletes an old entity and creates a new one instead of it.
		// Returns a newly create entity
		Entity ReloadEntityCreatedFromAsset(Entity entity);
		void ReloadEntitiesCreatedFromAsset(const Ref<AssetEntity>& asset);

		void OnUpdate(Timestep ts, bool bRender = true, bool bForceAnimationsUpdate = false);

		void OnRuntimeStart();
		void OnRuntimeStop();

		void OnEventEditor(Event& e);
		void OnEventRuntime(Event& e);

		void OnViewportResize(uint32_t width, uint32_t height);

		Entity GetUIElementAt(glm::vec2 viewportPosition); // Topmost visible, hit-testable Text2D or Image2D at the point
		Entity GetHoveredUIElement() const; // Topmost visible, hit-testable Text2D or Image2D under the mouse

		void ClearScene();

		bool IsPlaying() const { return bIsPlaying; }

		// The entities that are `Pausable` stop being updated.
		// The physics and the nav mesh crowd stop too.
		// It takes effect at the start of the next update, so that all of a frame is updated the same way. `IsPaused()` returns the latest value that was set
		void SetPaused(bool bPaused) { m_bPausedRequested = bPaused; }
		bool IsPaused() const { return m_bPausedRequested; }

		void SetTimeScale(float timeScale) { m_TimeScaleRequested = glm::max(timeScale, 0.f); }
		float GetTimeScale() const { return m_TimeScaleRequested; }

		// How the entity is updated while the game runs
		EntityProcessState GetEntityProcessState(const Entity& entity) const;
		bool IsEntityProcessing(const Entity& entity) const { return GetEntityProcessState(entity).bProcessing; }

		float GetEntityDeltaTime(const Entity& entity, Timestep ts) const
		{
			const EntityProcessState state = GetEntityProcessState(entity);
			return state.bProcessing ? ts * state.TimeScale : 0.f;
		}

		// Needs to be called every frame
		void DrawDebugLine(const RendererLine& line)
		{
			m_UserDebugLines.push_back(line);
		}

		// Needs to be called every frame
		void DrawDebugTriangle(const RendererTriangle& triangle)
		{
			m_UserDebugTriangles.push_back(triangle);
		}

		// Needs to be called every frame
		void DrawAABB(const AABB& aabb, const Transform& transform)
		{
			m_UserAABBs.emplace_back(aabb, transform);
		}

		void DrawBox(const AABB& aabb, const Transform& transform)
		{
			m_UserBoxes.emplace_back(aabb, transform);
		}

		// Needs to be called every frame
		void DrawArrow(const glm::vec3& start, const glm::vec3& end, const glm::vec3& up);
		void DrawCone(const glm::vec3& location, const glm::quat& rotation, float distance, float angleRad);
		void DrawFrustum(const CameraComponent& camera);

		// Camera path of a scene sequence: the path itself, a marker per location key, and the pose at `time`.
		// @highlightKeyID. Location key drawn in a highlight colour (e.g. the one selected in the editor). Can be null
		void DrawSequencePath(const Ref<AssetSceneSequence>& asset, const Transform& base, float time, const GUID& highlightKeyID = GUID(0, 0));

		// Draws root motion path: where the path started (white cross), the path (orange where root motion moved the entity, gray where something else did),
		// and where the entity faces (blue arrow, its forward, -Z)
		void DrawRootMotionPath(const RootMotionPath& path, const Transform& entityTransform);

		SceneSoundData SpawnSound2D(const Ref<AssetAudio>& audio, const SoundSettings& settings);
		SceneSoundData SpawnSound3D(const Ref<AssetAudio>& audio, const glm::vec3& position, RollOffModel rollOff = RollOffModel::Default, const SoundSettings& settings = {});
		Ref<Sound> GetSpawnedSound(GUID id) const;

		Ref<PhysicsScene>& GetPhysicsScene() { return m_PhysicsScene; }
		const Ref<PhysicsScene>& GetPhysicsScene() const { return m_PhysicsScene; }

		const Ref<SceneRenderer>& GetSceneRenderer() const { return m_SceneRenderer; }
		Ref<SceneRenderer>& GetSceneRenderer() { return m_SceneRenderer; }

		Entity GetEntityByGUID(const GUID& guid) const;
		const Ref<PhysicsActor>& GetPhysicsActor(const Entity& entity) const;
		Ref<PhysicsActor>& GetPhysicsActor(const Entity& entity);

		const std::string& GetDebugName() const { return m_DebugName; }

		GUID GetGUID() const { return m_GUID; }
		void SetGUID(GUID guid);

		const SceneSettings& GetSettings() const { return m_Settings; }
		void SetSettings(const SceneSettings& settings);

		const PhysicsSettings& GetPhysicsSettings() const { return m_Settings.Physics; }
		void SetPhysicsSettings(const PhysicsSettings& settings);

		const SceneSkyboxSettings& GetSkyboxSettings() const { return m_Settings.Skybox; }
		void SetSkyboxSettings(const SceneSkyboxSettings& settings);

		void SetGravity(const glm::vec3& gravity);
		const glm::vec3& GetGravity() const { return m_Settings.Physics.Gravity; }

		void SetPhysicsUpdateRate(uint32_t updateRate);
		uint32_t GetPhysicsUpdateRate() const { return m_Settings.Physics.UpdateRate; }

		void SetPhysicsDebugOnPlay(bool bEnable);
		bool IsPhysicsDebugOnPlayEnabled() const { return m_Settings.Physics.bDebugOnPlay; }

		void SetPhysicsDebugType(DebugType type);
		DebugType GetPhysicsDebugType() const { return m_Settings.Physics.DebugType; }
		
		void InvalidateCollisionGroups(uint32_t validMasks);

		template <typename... T>
		auto GetAllEntitiesWith()
		{
			return m_Registry.view<T...>();
		}

		template <typename... T>
		std::vector<Entity> GetAllEntitiesWith_Vector()
		{
			auto view = m_Registry.view<T...>();
			std::vector<Entity> result;
			result.reserve(view.size());
			for (auto& e : view)
			{
				result.emplace_back(e, this);
			}

			return result;
		}

		// void(const Entity);
		template<typename Func>
		void OnEach(Func func)
		{
			for (auto [entt] : m_Registry.storage<entt::entity>().each())
			{
				Entity entity(entt, this);
				func(entity);
			}
		}

		size_t GetEntitiesCount() const
		{
			return m_Registry.storage<entt::entity>()->size();
		}

		bool IsForcingShowCollision() const { return bForceShowCollision; }
		void SetForceShowCollision(bool bForce);

		// Skybox
		void SetSkybox(const Ref<AssetTextureCube>& ibl);
		const Ref<AssetTextureCube>& GetSkybox() const { return m_Settings.Skybox.IBL; }
		void SetSkyboxIntensity(float intensity);
		float GetSkyboxIntensity() const { return m_Settings.Skybox.Intensity; }

		void SetSkybox(const SkySettings& sky);
		const SkySettings& GetSkySettings() const { return m_Settings.Skybox.Sky; }

		// Also disables/enables sky (not just cubemap)
		void SetSkyboxEnabled(bool bEnabled);
		bool IsSkyboxEnabled() const { return m_Settings.Skybox.bEnabled; }
		void SetRenderSkybox(bool bEnabled);
		bool IsRenderSkyboxEnabled() const { return m_Settings.Skybox.bRenderSkybox; }

		void SetUseSkyAsBackground(bool value);
		bool GetUseSkyAsBackground() const { return m_Settings.Skybox.bUseSkyAsBackground; }

		bool BuildNavMesh(NavigationMeshComponent& navMesh); // Returns false on failure
		void DestroyNavMesh(NavigationMeshComponent& navMesh);
		void RebuildNavMeshes(); // Rebuilds the built nav meshes that have `Auto Rebuild` enabled

		// Built nav meshes with `Auto Rebuild` that touch `region`.
		// If `region` is not set, all the active ones are rebuilt.
		// They're rebuilt at the start of the next frame so that many changes in a frame cause one rebuild
		void RequestNavMeshRebuild(const std::optional<AABB>& region = {});

		AINavigation::AreaCostSources GetNavAreaCostSources(uint32_t agentTypeID) const;

		void SetNavAreaBlocked(uint32_t agentTypeID, uint32_t areaID, bool bBlocked);
		void ResetNavAreaBlocked(uint32_t agentTypeID, uint32_t areaID); // Back to the project settings
		void ResetNavAreasBlocked(uint32_t agentTypeID);
		bool IsNavAreaBlocked(uint32_t agentTypeID, uint32_t areaID) const;

		void RebuildCrowd(NavigationMeshComponent& navMesh); // Recreates the crowd of a built nav mesh with the component's crowd settings

		// AI perception
		// @instigator. Can be null. Then AIs remember the noise as the unknown source
		void ReportNoise(const glm::vec3& location, float loudness, Entity instigator);

		// @instigator. Can be null. Then the victim remembers the damage as the unknown source.
		// @cameFrom. Where the damage came from. If it's not set, it's the instigator's location, or the victim's own if there's no instigator
		void ReportDamage(Entity victim, Entity instigator, float amount, const std::optional<glm::vec3>& cameFrom = {});

		// Returns null if the scene doesn't have a built nav mesh of the agent type
		const Ref<AINavigation::Mesh>& GetNavMesh(uint32_t agentTypeID) const;

		// Returns null if failed
		NavigationMeshComponent* GetActiveNavMeshComponent(uint32_t agentTypeID) const;

		// Makes the component active for its agent type. The nav mesh of the previously active component is destroyed
		void SetActiveNavMeshComponent(NavigationMeshComponent& navMesh);

		// Null if the slot is empty or invalid
		const Ref<AINavigation::Mesh>& GetNavMeshInSlot(uint32_t slot) const;

		// Returns the slot index of the nav mesh that a crowd agent moves on, or `InvalidNavMeshSlot` if there's none.
		// `AutoAgentTypeID`: the smallest nav mesh whose agent type fits the radius and the height (the largest one if none fits).
		// Otherwise, only the nav mesh of that agent type
		uint32_t FindNavMeshSlotForAgent(uint32_t agentTypeID, float radius, float height) const;

		// Returns the first type that no other component uses. Otherwise, the default type.
		uint32_t GetFallbackNavAgentTypeID(const NavigationMeshComponent* exclude) const;

		// Returns true if anything was changed
		bool OnNavAgentTypesChanged();

		void OnNavMeshAgentTypeChanged(NavigationMeshComponent& navMesh, uint32_t oldAgentTypeID);
		void OnNavAreasChanged();

		// The active nav mesh component of each agent type that's used, sorted by agent type ID
		std::vector<NavigationMeshComponent*> GetActiveNavMeshComponents() const;
		
		// ---- Camera override ----
		// Allows anyone take over what the scene renders through
		// For example, the scene sequencer uses this to run cutscenes
		struct CameraOverrideData
		{
			Transform WorldTransform;
			float VerticalFOVRadians = glm::radians(45.f);
			float NearClip = 0.01f;
			float FarClip = 150.f;
		};

		// @owner. Identifies the requester. The most recent requester wins.
		void SetCameraOverride(const GUID& owner, const CameraOverrideData& data);

		// Only releases the override if `owner` is the one currently holding it
		void ClearCameraOverride(const GUID& owner);

		// Releases unconditionally
		void ClearCameraOverride();

		// Per-property override of the post process settings
		void SetPostProcessOverride(const GUID& owner, const PostProcessOverride& postProcess);
		void ClearPostProcessOverride(const GUID& owner);
		bool IsPostProcessOverridden() const;

		// Child entities aren't affected. Not serialized.
		void SetEntityOutline(const Entity& entity, const OutlineSettings& settings, OutlineLayer layer);
		void RemoveEntityOutline(const Entity& entity, OutlineLayer layer);
		void ClearEntityOutlines(OutlineLayer layer); // Removes outlines of all entities in that layer
		bool HasEntityOutline(const Entity& entity, OutlineLayer layer) const;
		const OutlineSettings* GetEntityOutline(const Entity& entity, OutlineLayer layer) const;

		bool IsCameraOverridden() const { return bCameraOverrideValid; }
		const GUID& GetCameraOverrideOwner() const { return m_CameraOverrideOwner; }
		const Camera& GetOverrideCamera() const { return m_OverrideCamera; }
		const glm::mat4& GetOverrideCameraViewMatrix() const { return m_OverrideViewMatrix; }

		//Camera
		CameraComponent* GetRuntimeCamera();
		Entity GetPrimaryCameraEntity(); //TODO: Remove

		//Static 
		static void SetCurrentScene(const Ref<Scene>& currentScene)
		{
			s_CurrentScene = currentScene;
			if (s_CurrentScene)
				s_CurrentScene->m_DirtyFlags.SetEverythingDirty(true);
		}

		// This call is delayed for 1 frame.
		// So use a callback to know exactly when a scene is ready to use
		// @bReuseCurrentSceneRenderer. If set to true, `s_CurrentScene`s SceneRenderer will be reused. Useful to not recreate GPU resources
		// @bRuntime. Set to true if a scene will be used for runtime simulations.
		static void OpenScene(const Ref<AssetScene>& sceneAsset, bool bReuseCurrentSceneRenderer = true, bool bRuntime = false);

		// Main thread only.
		// Loads a scene on a background thread while the current scene keeps running and rendering (for example, a loading screen).
		// Only one scene is loaded in the background at a time, meaning calling it again (or calling `OpenScene`) cancels the previous load.
		// @bActivateWhenReady. If false, the loaded scene waits until `SceneLoadRequest::Activate()` is called
		// @bReuseCurrentSceneRenderer. If set to true, `s_CurrentScene`s SceneRenderer will be reused. Useful to not recreate GPU resources
		// @bRuntime. Set to true if a scene will be used for runtime simulations.
		static Ref<SceneLoadRequest> OpenSceneAsync(const Ref<AssetScene>& sceneAsset, bool bActivateWhenReady = true, bool bReuseCurrentSceneRenderer = true, bool bRuntime = false);

		// @id. It's used to identify the callback function. It can be used to remove a callback.
		// Using the same ID for adding callback will remove the old callback
		[[nodiscard]] static GUID AddOnSceneOpenedCallback(const std::function<void(const Ref<Scene>&)>& func);
		static void RemoveOnSceneOpenedCallback(GUID id);

		static const Ref<Scene>& GetCurrentScene() { return s_CurrentScene; }

		void SetStaticMeshesDirty(bool bDirty)
		{
			m_DirtyFlags.bStaticMeshesDirty = bDirty;
		}

		void SetSkeletalMeshesDirty(bool bDirty)
		{
			m_DirtyFlags.bSkeletalMeshesDirty = bDirty;
		}

		void SetTextsDirty(bool bDirty)
		{
			m_DirtyFlags.bTextDirty = bDirty;
			m_DirtyFlags.bText2DDirty = bDirty;
		}

		void SetEverythingDirty()
		{
			m_DirtyFlags.SetEverythingDirty(true);
		}

		bool AnyEntityNameChanged() const { return bAnyEntityNameChanged; }
		bool HasEntityListChanged() const { return bEntityListChanged; }

		void AddParticleSystem(const ParticleSystemComponent& system);
		void RemoveParticleSystem(const ParticleSystemComponent& system, bool bForceImmediateRemoval);
		void UpdateParticleSystem(const ParticleSystemComponent& system);

		void DestroyPendingEntities();
		bool IsPendingDestroy(Entity entity) const;

		size_t GetSpritesCount() const { return m_Sprites.size(); }
		size_t GetStaticMeshesCount() const { return m_Meshes.size(); }
		size_t GetSkeletalMeshesCount() const { return m_SkeletalMeshes.size(); }
		size_t GetPointLightsCount() const { return m_PointLights.size(); }
		size_t GetSpotLightsCount() const { return m_SpotLights.size(); }
		size_t GetRectLightsCount() const { return m_RectLights.size(); }
		size_t GetDirLightsCount() const { return m_DirectionalLights.size(); }
		size_t GetShadowCastingPointLightsCount() const;
		size_t GetShadowCastingSpotLightsCount() const;
		size_t GetShadowCastingDirLightsCount() const;
		bool HasIBL() const { return m_Settings.Skybox.IBL && IsSkyboxEnabled(); }

	private:
		static void OnSceneOpened(const Ref<Scene>& scene);

	private:
		void InitPhysicsScenes(bool bRuntime);

		void ApplyPhysicsSettings(PhysicsScene& physicsScene) const;
		void ApplySkyboxSettings();

		// Main thread only
		void SetSceneRenderer(const Ref<SceneRenderer>& sceneRenderer);

		void CopyComponents(Entity source, Entity dest);
		void DestroyScripts();
		void DestroyEntityImmediately_Internal(Entity entity, bool bDestroyChildren = false);
		Entity CreateFromEntity_Internal(const Entity& source, bool bCopyGUID = false, ankerl::unordered_dense::map<GUID, GUID>* mapping = nullptr);
		void ResolveCopiedPublicFields(Entity dst, const ankerl::unordered_dense::map<GUID, GUID>& mapping);
		void ResolveEntityReload(const GUID& oldGUID, const GUID& newGUID);
		void CallOnDestroyScripts(Entity entity, bool bPropagateToChildren);

		void OnUpdateEditor(Timestep ts, bool bRender, bool bForceAnimationsUpdate);
		void OnUpdateRuntime(Timestep ts, bool bRender, bool bForceAnimationsUpdate);
		void UpdateNavMesh(Timestep ts);
		void UpdateSceneSequences(Timestep ts, bool bPerEntityTime);
		void MoveCrowdAgentEntities(Timestep ts);
		void SyncCrowdAgentsFromEntities(Timestep ts);
		void UpdatePerception(Timestep ts);
		void SendPerceptionEvents();
		void SetupOnAppAssemblyReloadedCallback();

		void DestroyNavMesh_Internal(NavigationMeshComponent& navMesh);
		void OnNavMeshAddedAgentType(NavigationMeshComponent& navMesh);
		void OnNavMeshRemovedAgentType(NavigationMeshComponent& navMesh, uint32_t agentTypeID);
		const NavigationMeshComponent* FindNavMeshComponentToActivate(uint32_t agentTypeID, const NavigationMeshComponent* exclude) const;
		void ValidateActiveNavMeshes();
		void OnNavMeshComponentChanged(NavigationMeshComponent& navMesh);
		void ProcessNavMeshRebuildRequests();
		void UpdateNavMeshAreaCosts();
		uint32_t FindNavMeshSlot(const Ref<AINavigation::Mesh>& navMesh) const;
		void RefreshCrowdAgents();
		std::vector<BaseColliderComponent*> GatherObstacleColliders();

		void GatherLightsInfo();
		void GatherSkeletalMeshes();
		void UpdateScripts(Timestep ts);
		void LateUpdateScripts(Timestep ts);
		void UpdateAnimations(Timestep ts, bool bUseBasePose, bool bApplyRootMotion, bool bPerEntityTime);
		void UpdateBoneAttachments();
		void ApplyCharacterControllerGravity(Timestep ts);
		void UpdateAudioProcessing(); // Pauses the sounds of the entities that aren't processing, and resumes them
		
		float GetParticleSystemTimeScale(const Entity& entity) const;
		void UpdateParticleTimeScales();

		void RenderScene(Timestep ts, bool bRuntime);
		void UpdateOutlines();
		CameraComponent* FindOrCreateRuntimeCamera();
		void ConnectSignals();
		void RegisterSkeletalParticleIfCan(const ParticleSystemComponent& system);

		void OnStaticMeshComponentRemoved(entt::registry& r, entt::entity e);
		void OnSkeletalMeshComponentRemoved(entt::registry& r, entt::entity e);
		void OnSpriteComponentAddedRemoved(entt::registry& r, entt::entity e);
		void OnDecalComponentAddedRemoved(entt::registry& r, entt::entity e);
		void OnPointLightAdded(entt::registry& r, entt::entity e);
		void OnPointLightRemoved(entt::registry& r, entt::entity e);
		void OnSpotLightAdded(entt::registry& r, entt::entity e);
		void OnSpotLightRemoved(entt::registry& r, entt::entity e);
		void OnRectLightAdded(entt::registry& r, entt::entity e);
		void OnRectLightRemoved(entt::registry& r, entt::entity e);
		void OnTextAddedRemoved(entt::registry& r, entt::entity e);
		void OnText2DAddedRemoved(entt::registry& r, entt::entity e);
		void OnImage2DAddedRemoved(entt::registry& r, entt::entity e);
		void OnParticleSystemAdded(entt::registry& r, entt::entity e);
		void OnParticleSystemRemoved(entt::registry& r, entt::entity e);
		void OnNavMeshAdded(entt::registry& r, entt::entity e);
		void OnNavMeshRemoved(entt::registry& r, entt::entity e);
		void OnBoxColliderRemoved(entt::registry& r, entt::entity e);
		void OnSphereColliderRemoved(entt::registry& r, entt::entity e);
		void OnCapsuleColliderRemoved(entt::registry& r, entt::entity e);
		void OnCrowdAgentAdded(entt::registry& r, entt::entity e);
		void OnCrowdAgentRemoved(entt::registry& r, entt::entity e);
		void OnNavAreaVolumeRemoved(entt::registry& r, entt::entity e);
		void OnCameraRemoved(entt::registry& r, entt::entity e);
		void OnReverbRemoved(entt::registry& r, entt::entity e);
		void OnDirectionalLightAdded(entt::registry& r, entt::entity e);
		void OnDirectionalLightRemoved(entt::registry& r, entt::entity e);
		void OnCharacterControllerRemoved(entt::registry& r, entt::entity e);

		void DrawRootMotionDebug();

		// T - is component type
		template<typename T>
		void OnComponentChanged(T& component, Notification notification)
		{
			if constexpr (std::is_base_of<StaticMeshComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnMaterialChanged)
				{
					m_DirtyFlags.bStaticMeshesDirty = true;
				}
				else if (notification == Notification::OnTransformChanged)
				{
					m_DirtyTransformStaticMeshes.emplace(component.Parent.GetID());
					m_DirtyFlags.bStaticMeshTransformsDirty = true;
				}
			}

			if constexpr (std::is_base_of<SkeletalMeshComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnMaterialChanged)
				{
					m_DirtyFlags.bSkeletalMeshesDirty = true;
				}
				else if (notification == Notification::OnTransformChanged)
				{
					m_DirtyTransformSkeletalMeshes.emplace(component.Parent.GetID());
					m_DirtyFlags.bSkeletalMeshTransformsDirty = true;
				}
			}

			if constexpr (std::is_base_of<SpriteComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnMaterialChanged)
				{
					m_DirtyFlags.bSpritesDirty = true;
				}
				else if (notification == Notification::OnTransformChanged)
				{
					m_DirtyTransformSprites.emplace(component.Parent.GetID());
					m_DirtyFlags.bSpriteTransformsDirty = true;
				}
			}

			if constexpr (std::is_base_of<PointLightComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnTransformChanged)
				{
					m_DirtyFlags.bPointLightsDirty = true;
				}
				else if (notification == Notification::OnDebugStateChanged)
				{
					if (component.VisualizeRadiusEnabled())
					{
						m_PointLightsDebugRadii.emplace(component.Parent.GetID());
					}
					else
					{
						m_PointLightsDebugRadii.erase(component.Parent.GetID());
					}
				}
			}

			if constexpr (std::is_base_of<SpotLightComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnTransformChanged)
				{
					m_DirtyFlags.bSpotLightsDirty = true;
				}

				else if (notification == Notification::OnDebugStateChanged)
				{
					if (component.VisualizeDistanceEnabled())
					{
						m_SpotLightsDebugRadii.emplace(component.Parent.GetID());
					}
					else
					{
						m_SpotLightsDebugRadii.erase(component.Parent.GetID());
					}
				}
			}

			if constexpr (std::is_base_of<RectLightComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnTransformChanged)
				{
					m_DirtyFlags.bRectLightsDirty = true;
				}
				else if (notification == Notification::OnDebugStateChanged)
				{
					if (component.VisualizeEnabled())
					{
						m_RectLightsDebug.emplace(component.Parent.GetID());
					}
					else
					{
						m_RectLightsDebug.erase(component.Parent.GetID());
					}
				}
			}

			if constexpr (std::is_base_of<DirectionalLightComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnTransformChanged)
				{
					m_DirtyFlags.bDirLightsDirty = true;
				}

				else if (notification == Notification::OnDebugStateChanged)
				{
					if (component.IsVisualizeDirectionEnabled())
					{
						m_DirLightsDebugDirection.emplace(component.Parent.GetID());
					}
					else
					{
						m_DirLightsDebugDirection.erase(component.Parent.GetID());
					}
				}
			}

			if constexpr (std::is_base_of<CharacterControllerComponent, T>::value)
			{
				if (notification == Notification::OnDebugStateChanged)
				{
					if (component.IsCollisionVisible())
					{
						m_CharacterControllerDebug.emplace(component.Parent.GetID());
					}
					else
					{
						m_CharacterControllerDebug.erase(component.Parent.GetID());
					}
				}
			}
		
			if constexpr (std::is_base_of<ReverbComponent, T>::value)
			{
				if (notification == Notification::OnDebugStateChanged)
				{
					if (component.IsVisualizeRadiusEnabled())
					{
						m_ReverbDebugBoxes.emplace(component.Parent.GetID());
					}
					else
					{
						m_ReverbDebugBoxes.erase(component.Parent.GetID());
					}
				}
			}

			if constexpr (std::is_base_of<TextComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged || notification == Notification::OnMaterialChanged)
				{
					m_DirtyFlags.bTextDirty = true;
				}
				else if (notification == Notification::OnTransformChanged)
				{
					m_DirtyTransformTexts.emplace(component.Parent.GetID());
					m_DirtyFlags.bTextTransformsDirty = true;
				}
			}

			if constexpr (std::is_base_of<Text2DComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged)
				{
					m_DirtyFlags.bText2DDirty = true;
				}
			}

			if constexpr (std::is_base_of<Image2DComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged)
				{
					m_DirtyFlags.bImage2DDirty = true;
				}
			}

			if constexpr (std::is_base_of<ParticleSystemComponent, T>::value)
			{
				if (notification == Notification::OnTransformChanged)
				{
					m_DirtyTransformParticles.emplace(component.Parent.GetID());
				}
			}

			if constexpr (std::is_base_of<DecalComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged)
				{
					m_DirtyFlags.bDecalsDirty = true;
				}
				else if (notification == Notification::OnTransformChanged)
				{
					m_DirtyTransformDecals.emplace(component.Parent.GetID());
					m_DirtyFlags.bDecalTransformsDirty = true;
				}
			}

			if constexpr (std::is_base_of<NavigationMeshComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged)
					OnNavMeshComponentChanged(component);
			}

			if constexpr (std::is_base_of<CameraComponent, T>::value)
			{
				if (notification == Notification::OnDebugStateChanged)
				{
					if (component.IsDebugFrustumCullingEnabled())
					{
						m_DebugCameras.emplace(component.Parent.GetID());
					}
					else
					{
						m_DebugCameras.erase(component.Parent.GetID());
					}
				}
			}

			if constexpr (std::is_base_of<EntitySceneNameComponent, T>::value)
			{
				if (notification == Notification::OnStateChanged)
				{
					bAnyEntityNameChanged = true;
				}
			}
		}

	public:
		EditorCamera EditorCamera;
		glm::vec2 ViewportBounds[2] = { glm::vec2(0.f) };
		bool bViewportHovered = true; // If false, the mouse doesn't interact with 2D UI
		bool bCanUpdateEditorCamera = false;
		bool bDrawMiscellaneous = true;
		bool bDrawNavMesh = false;
		bool bColorNavMeshByArea = true;
		float NavMeshOpacity = 1.f;
		GUID NavMeshDebugSelectedEntity = GUID(0, 0);
		bool bDrawMeshAABBs = false;
		bool bDrawBones = false;
		AIPerception::DebugDrawMode PerceptionDebugDraw = AIPerception::DebugDrawMode::Selected;
		GUID PerceptionDebugSelectedEntity = GUID(0, 0);

		GUID TextUIDebugSelectedEntity = GUID(0, 0);
		bool bDrawAllTextUIBounds = false;

		// Their lights are visualized even if their "Visualize" option is disabled
		std::vector<GUID> LightsDebugSelectedEntities;

		static constexpr uint32_t InvalidNavMeshSlot = ~0u;

	private:
		// Implemented in SceneDebugDraw.cpp
		void GatherDebugDrawData();
		void ClearUserDebugDraws();

		void AddTextUIBoundsDebugLines();
		void UpdateUIMouse();
		std::optional<glm::vec2> GetMousePositionInViewport() const;
		const glm::vec3& GetViewLocation() const;

		static Ref<Scene> s_CurrentScene;
		Ref<PhysicsScene> m_PhysicsScene;
		Ref<PhysicsScene> m_RuntimePhysicsScene;
		SceneSettings m_Settings;
		uint32_t m_ViewportWidth = 1;
		uint32_t m_ViewportHeight = 1;
		Ref<SceneRenderer> m_SceneRenderer;

		// Key - mesh ID (entity ID)
		ankerl::unordered_dense::map<uint32_t, std::vector<glm::mat4>> m_AnimationTransforms;
		std::vector<uint32_t> m_Ragdolls; // Entity IDs of ragdolls during the animation update
		// Key - system ID; Value - transforms per emitter
		ankerl::unordered_dense::map<GUID, ankerl::unordered_dense::map<GUID, std::vector<glm::mat4>>> m_SkeletalParticlesAnimationTransforms;

		std::unordered_map<GUID, Ref<Sound>> m_SpawnedSounds;

		std::vector<AnimationEventData> m_AnimationsToTrigger;
		std::vector<SequenceEventData> m_SequenceEventsToTrigger;
		std::vector<ParticleSystemComponent*> m_SystemsToUpdateAnims;

		// entt::entity. Can't store Entity (forward declaration)
		std::unordered_set<uint32_t> m_DirtyTransformStaticMeshes;
		std::unordered_set<uint32_t> m_DirtyTransformSkeletalMeshes;
		std::unordered_set<uint32_t> m_DirtyTransformSprites;
		std::unordered_set<uint32_t> m_DirtyTransformTexts;
		std::unordered_set<uint32_t> m_DirtyTransformDecals;

		// entt::entity. Can't store Entity (forward declaration)
		std::unordered_set<uint32_t> m_SkeletalParticles; // Particles that use animated mesh
		std::unordered_set<uint32_t> m_DirtyTransformParticles;

		std::unordered_set<const ParticleSystemComponent*> m_TempParticleSystems; // Used to update and to avoid reallocation of this data structure

		ankerl::unordered_dense::map<GUID, Entity> m_AliveEntities;
		std::vector<const PointLightComponent*> m_PointLights;
		std::vector<const SpotLightComponent*> m_SpotLights;
		std::vector<const RectLightComponent*> m_RectLights;
		std::vector<const DirectionalLightComponent*> m_DirectionalLights;
		ankerl::unordered_dense::map<entt::entity, bool> m_EntitiesToDestroy; // Key - entity to destroy; Value - whether to destroy its children

		// Camera override (see `SetCameraOverride`).
		// Declared before `m_Registry` on purpose: components release the override from their destructors,
		// so these must outlive the registry during scene destruction
		Camera m_OverrideCamera;
		glm::mat4 m_OverrideViewMatrix = glm::mat4(1.f);
		glm::vec3 m_OverrideViewPos = glm::vec3(0.f);
		glm::vec3 m_OverrideViewDir = glm::vec3(0.f, 0.f, -1.f);
		glm::vec3 m_OverrideViewUp = glm::vec3(0.f, 1.f, 0.f);
		GUID m_CameraOverrideOwner = GUID(0, 0);
		bool bCameraOverrideValid = false;

		// Components that observe entities of this scene. Key - entt::entity (see `ComponentsNotificationSystem`).
		// Declared before `m_Registry` on purpose because components unregister themselves when they're destroyed, so it must outlive the registry
		ankerl::unordered_dense::map<uint32_t, std::vector<Component*>> m_ComponentObservers;

		entt::registry m_Registry;
		CameraComponent* m_RuntimeCamera = nullptr;

		// It's a scope-pointer because `Entity` is forward declared.
		Scope<Entity> m_RuntimeCameraHolder = nullptr; // In case there's no user provided runtime primary-camera

		std::vector<const StaticMeshComponent*> m_Meshes;
		std::vector<SkeletalMeshComponent*> m_SkeletalMeshes;
		std::vector<const SpriteComponent*> m_Sprites;
		std::vector<const BillboardComponent*> m_Billboards;
		std::vector<const TextComponent*> m_Texts;
		std::vector<const Text2DComponent*> m_Texts2D;
		std::vector<const Image2DComponent*> m_Images2D;

		// Mouse over 2D UI
		// Hovered when mouse buttons were pressed (stores state for each mouse button)
		std::array<GUID, s_MouseButtonsCount> m_UIPressedEntities = []()
		{
			// Init all elements to zeros instead of doing it in each constructor and potentially missing it
			std::array<GUID, s_MouseButtonsCount> arr;
			arr.fill(GUID(0, 0));
			return arr;
		}();
		uint32_t m_UIPressedButtons = 0u; // Bit per button
		GUID m_UIHoveredEntity = GUID(0, 0);

		std::vector<const DecalComponent*> m_Decals;
		std::string m_DebugName;

		bool bIsPlaying = false;

		bool m_bPaused = false;
		bool m_bPausedRequested = false;
		float m_TimeScale = 1.f;
		float m_TimeScaleRequested = 1.f;

		std::vector<float> m_SkeletalMeshDeltaTimes; // of `m_SkeletalMeshes`
		std::vector<float> m_SystemsToUpdateAnimsDeltaTimes; // of `m_SystemsToUpdateAnims`

		// The particle systems that were added to the renderer, and the time scales it has of them. Key - system ID
		struct ParticleSystemTimeScale
		{
			uint32_t EntityID = 0u;
			float TimeScale = 1.f;
		};
		ankerl::unordered_dense::map<GUID, ParticleSystemTimeScale> m_ParticleSystemTimeScales;

		DirtyFlags m_DirtyFlags;

		// Dirty fix but here's the problem it fixes:
		// 1. In order for `GetBoneWorldTransform()` to return the most up-to-date info for scripts, we need to update animations before running scripts.
		// 2. In order to update animations, we need to gather all skeletal meshes.
		// So, we Gather Skeletals -> Update Anims -> Run scrips.
		// But the problem is that scripts might spawn/delete skeletal meshes, which will invalidate gathered skeletal mesh info.
		// And there'll be a mismatch between gathered skeletal mesh data and animation data.
		// So here's the fix: if scripts invalidated skeletal meshes data, we just ignore it for the current frame, and force it to be updated on the next one.
		// This way we keep animation data and skeletal data in sync.
		bool bForceSkeletalMeshUpdateNextFrame = false;

		// Can be used to force collision visualization
		bool bForceShowCollision = false;

		bool bAnyEntityNameChanged = false;
		bool bEntityListChanged = false;

		// Debug data
		std::vector<RendererLine> m_UserDebugLines;
		std::vector<RendererLine> m_DebugLinesToDraw;
		std::vector<RendererLine2D> m_DebugLines2DToDraw;
		std::vector<RendererTriangle> m_DebugTrianglesToDraw;
		std::vector<RendererTriangle> m_UserDebugTriangles;
		std::vector<std::pair<AABB, Transform>> m_UserBoxes; // Box and its world transform
		std::vector<std::pair<AABB, Transform>> m_UserAABBs; // AABB and its world transform
		std::vector<AIPerception::DebugNoise> m_PerceptionDebugNoises;

		// entt::entity. Can't store Entity (forward declaration)
		std::unordered_set<uint32_t> m_PointLightsDebugRadii;
		std::unordered_set<uint32_t> m_SpotLightsDebugRadii;
		std::unordered_set<uint32_t> m_RectLightsDebug;
		std::unordered_set<uint32_t> m_DirLightsDebugDirection;
		std::unordered_set<uint32_t> m_CharacterControllerDebug;
		std::unordered_set<uint32_t> m_ReverbDebugBoxes;
		std::unordered_set<uint32_t> m_DebugCameras;

		// Key - entt::entity. Can't store Entity (forward declaration)
		// Value - outline per layer (indexed by `OutlineLayer`)
		using EntityOutlineLayers = std::array<std::optional<OutlineSettings>, (uint32_t)OutlineLayer::Num>;
		ankerl::unordered_dense::map<uint32_t, EntityOutlineLayers> m_EntityOutlines;

		GUID m_GUID;

		struct NavMeshSlot
		{
			GUID Entity;
			Ref<AINavigation::Mesh> Mesh;
		};
		std::array<NavMeshSlot, AINavigation::MaxAgentTypes> m_NavMeshSlots;

		// The active nav mesh component of each agent type that's used. GUID is used so that a scene copy keeps the same components active
		struct ActiveNavMesh
		{
			GUID Entity;
			uint32_t AgentTypeID = AINavigation::InvalidAgentTypeID;
		};
		std::vector<ActiveNavMesh> m_ActiveNavMeshes;

		std::vector<AABB> m_NavMeshRebuildRegions;

		// Agent type ID -> blocked/unblocked areas
		std::unordered_map<uint32_t, std::vector<AINavigation::AreaBlock>> m_NavBlockedAreas;
		bool m_bRebuildAllNavMeshes = false;

		friend class Entity;
		friend class ComponentsNotificationSystem;
		friend class AsyncSceneLoader;
	};
}
