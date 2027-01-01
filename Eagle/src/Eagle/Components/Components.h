#pragma once

#include "SceneComponent.h"

#include "Eagle/Asset/Asset.h"
#include "Eagle/Core/ScriptableEntity.h"
#include "Eagle/Core/GUID.h"
#include "Eagle/Math/Math.h"
#include "Eagle/Classes/StaticMesh.h"
#include "Eagle/Script/PublicField.h"
#include "Eagle/Script/ScriptEngine.h"
#include "Eagle/Physics/PhysicsMaterial.h"
#include "Eagle/Physics/PhysicsEngine.h"
#include "Eagle/Audio/Sound2D.h"
#include "Eagle/Audio/Sound3D.h"
#include "Eagle/Audio/Reverb3D.h"
#include "Eagle/Classes/Font.h"
#include "Eagle/Renderer/Material.h"
#include "Eagle/Renderer/ParticleEmitter.h"
#include "Eagle/AI/NavigationMesh.h"
#include "Eagle/AI/Perception.h"
#include "Eagle/SceneSequence/SceneSequencePlayer.h"

// If new component class is created, other changes are required:
// 1) Add new line into Scene's copy constructor;
// 2) Add new line into Scene::CopyComponents function;
// 3) Make it serializable (make sure `s_SerializedComponentTypes` is updated);
// 4) Add it to EntityPropertiesPanel to draw UI (optional)
// 5) Add to ScriptEngineRegistry (optional)

namespace Eagle
{
	class BoxColliderShape;
	class SphereColliderShape;
	class CapsuleColliderShape;
	class MeshShape;
	class PhysicsActor;
	class PhysicsRagdollActor;
	class PhysicsCharacterController;

	// Whether an entity is updated while the game runs
	enum class ProcessMode
	{
		Inherit,    // The same as its parent's. An entity without a parent is `Pausable`
		Pausable,   // Updated while the scene isn't paused
		WhenPaused, // Updated only while the scene is paused
		Always,     // Always updated
		Disabled,   // Never updated
	};

	// Whether the scene's time scale affects an entity's time step
	enum class SceneTimeScaleMode
	{
		Inherit, // The same as its parent's. An entity without a parent applies it
		Apply,
		Ignore,  // For example, a pause menu that runs at the same speed in slow motion
	};

	class IDComponent
	{
	public:
		IDComponent() = default;
		IDComponent(const GUID& other) : ID(other) {}

		GUID ID;
	};

	// An entity has it only while it's attached to a bone of its parent's skeletal mesh
	class BoneAttachmentComponent
	{
	public:
		std::string Bone;
	};

	class OwnershipComponent : public Component
	{
	public:
		OwnershipComponent(const Entity& entity) : Component(entity) {}

		OwnershipComponent& operator= (const OwnershipComponent& other)
		{
			if (this == &other)
				return *this;

			Component::operator=(other);

			const Scene* srcScene = other.Parent.GetScene();
			const Scene* destScene = Parent.GetScene();

			EG_CORE_ASSERT(srcScene, "Empty src Scene");
			EG_CORE_ASSERT(destScene, "Empty dest Scene");
			EG_CORE_ASSERT(srcScene != destScene, "Scene's are equal");
			
			InheritFlags = other.InheritFlags;

			Children.clear();
			for (auto& srcChild : other.Children)
			{
				Entity destChild = destScene->GetEntityByGUID(srcChild.GetComponent<IDComponent>().ID);

				// Before it's parented, so that its relative transform is calculated with them. The child may not be copied yet
				destChild.SetInheritFlags(srcChild.GetInheritFlags());
				destChild.SetParent(Parent, srcChild.GetParentBone());

				// A child attached to a bone keeps its offset from the bone. The parent's skeletal mesh may not be copied yet, so its world transform can't be kept
				if (srcChild.IsAttachedToBone())
					destChild.SetRelativeTransform(srcChild.GetRelativeTransform());
			}

			return *this;
		}

		OwnershipComponent(OwnershipComponent&&) = default;
		OwnershipComponent& operator= (OwnershipComponent&&) = default;

		Entity EntityParent = Entity::Null;
		std::vector<Entity> Children;
		TransformInheritFlag InheritFlags = TransformInheritFlag::All;
	};

	class EntitySceneNameComponent : public Component
	{
	public:
		EntitySceneNameComponent(const Entity& entity) : Component(entity) {}
		EntitySceneNameComponent(const Entity& entity, const std::string& name) : Component(entity), m_Name(name) {}

		COMPONENT_DEFAULTS(EntitySceneNameComponent);

		void SetName(const std::string& name)
		{
			m_Name = name;
			Parent.SignalComponentChanged<EntitySceneNameComponent>(Notification::OnStateChanged);
		}

		const std::string& GetName() const { return m_Name; }

	private:
		std::string m_Name;
	};

	// Internal component. It's used to indicate that an entity was created from AssetEntity.
	// So each entity, that was created from an asset, has this component.
	// It's used to get updated entities when an asset changes.
	class EntityAssetComponent
	{
	public:
		EntityAssetComponent() = default;

		GUID AssetGUID = GUID(0, 0);
	};

	class TransformComponent
	{
	public:
		TransformComponent() = default;
		Transform WorldTransform;
		Transform RelativeTransform;
	};

	class TagComponent
	{
	public:
		std::string Tag;
	};

	// Note: the physics and the nav mesh crowd are simulated for the whole scene, meaning they stop while the scene is paused, and they use its time scale
	class ProcessModeComponent
	{
	public:
		ProcessMode Mode = ProcessMode::Inherit;
		SceneTimeScaleMode SceneTimeScale = SceneTimeScaleMode::Inherit;
		float TimeScale = 1.f;

		// If false, its time scale isn't affected by its parent's. For example, an effect that runs at its own speed while its parent is slowed or frozen.
		bool bInheritTimeScale = true;
	};

	class LightComponent : public SceneComponent
	{
	public:
		LightComponent(const Entity& entity) : SceneComponent(entity) {}
		LightComponent(const Entity& entity, const glm::vec3& lightColor) : SceneComponent(entity), m_LightColor(lightColor) {}
		COMPONENT_DEFAULTS(LightComponent);

		const glm::vec3& GetLightColor() const { return m_LightColor; }
		bool DoesAffectWorld() const { return m_bAffectsWorld; }
		float GetIntensity() const { return m_Intensity; }
		float GetVolumetricFogIntensity() const { return m_VolumetricFogIntensity; }
		bool DoesCastShadows() const { return m_bCastsShadows; }
		bool IsVolumetricLight() const { return m_bVolumetricLight; }

		virtual void SetLightColor(const glm::vec3& lightColor)
		{
			m_LightColor = lightColor;
		}

		virtual void SetAffectsWorld(bool bAffects)
		{
			m_bAffectsWorld = bAffects;
		}

		virtual void SetIntensity(float intensity)
		{
			m_Intensity = glm::max(0.f, intensity);
		}

		virtual void SetVolumetricFogIntensity(float intensity)
		{
			m_VolumetricFogIntensity = glm::max(0.f, intensity);
		}

		virtual void SetCastsShadows(bool bCasts)
		{
			m_bCastsShadows = bCasts;
		}

		virtual void SetIsVolumetricLight(bool bVolumetric)
		{
			m_bVolumetricLight = bVolumetric;
		}
		
	protected:
		glm::vec3 m_LightColor = glm::vec3(1.f);
		float m_Intensity = 1.f;
		float m_VolumetricFogIntensity = 1.f;
		bool m_bAffectsWorld = true;
		bool m_bCastsShadows = true;
		bool m_bVolumetricLight = false;
	};

	class PointLightComponent : public LightComponent
	{
	public:
		PointLightComponent(const Entity& entity) : LightComponent(entity) {}
		PointLightComponent(const PointLightComponent&) = delete;
		PointLightComponent(PointLightComponent&& other) = default;
		PointLightComponent& operator=(PointLightComponent&& other) = default;

		PointLightComponent& operator=(const PointLightComponent& other)
		{
			if (this == &other)
				return *this;

			LightComponent::operator=(other);
			m_Radius = other.m_Radius;
			m_SourceRadius = other.m_SourceRadius;
			m_IndirectIntensity = other.m_IndirectIntensity;
			m_VisualizeRadiusEnabled = other.m_VisualizeRadiusEnabled;
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnDebugStateChanged);
			return *this;
		}

		void SetWorldTransform(const Transform& worldTransform) override
		{
			LightComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			LightComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnTransformChanged);
		}

		virtual void SetLightColor(const glm::vec3& lightColor) override
		{
			m_LightColor = lightColor;
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		virtual void SetAffectsWorld(bool bAffects) override
		{
			m_bAffectsWorld = bAffects;
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		virtual void SetIntensity(float intensity) override
		{
			m_Intensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		virtual void SetVolumetricFogIntensity(float intensity) override
		{
			m_VolumetricFogIntensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		void SetRadius(float radius)
		{
			m_Radius = glm::max(0.f, radius);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		float GetRadius() const { return m_Radius; }

		void SetSourceRadius(float radius)
		{
			m_SourceRadius = glm::max(0.f, radius);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		float GetSourceRadius() const { return m_SourceRadius; }

		float GetIndirectIntensity() const { return m_IndirectIntensity; }

		void SetIndirectIntensity(float intensity)
		{
			m_IndirectIntensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		void SetVisualizeRadiusEnabled(bool bEnabled)
		{
			if (m_VisualizeRadiusEnabled != bEnabled)
			{
				m_VisualizeRadiusEnabled = bEnabled;
				Parent.SignalComponentChanged<PointLightComponent>(Notification::OnDebugStateChanged);
			}
		}
		
		bool VisualizeRadiusEnabled() const { return m_VisualizeRadiusEnabled; }

		void SetCastsShadows(bool bCasts) override
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

		void SetIsVolumetricLight(bool bVolumetric) override
		{
			m_bVolumetricLight = bVolumetric;
			Parent.SignalComponentChanged<PointLightComponent>(Notification::OnStateChanged);
		}

	private:
		float m_Radius = 1.f;
		float m_SourceRadius = 0.05f;
		float m_IndirectIntensity = 0.f;
		bool m_VisualizeRadiusEnabled = false;
	};

	class DirectionalLightComponent : public LightComponent
	{
	public:
		DirectionalLightComponent(const Entity& entity) : LightComponent(entity) {}
		DirectionalLightComponent(const Entity& entity, const glm::vec3& lightColor)
			: LightComponent(entity, lightColor) {}

		DirectionalLightComponent(const DirectionalLightComponent&) = delete;
		DirectionalLightComponent(DirectionalLightComponent&& other) = default;
		DirectionalLightComponent& operator=(DirectionalLightComponent&& other) = default;
		DirectionalLightComponent& operator=(const DirectionalLightComponent& other)
		{
			if (this == &other)
				return *this;

			LightComponent::operator=(other);

			m_Ambient = other.m_Ambient;
			m_SourceAngle = other.m_SourceAngle;
			bVisualizeDirection = other.bVisualizeDirection;
			m_bCastsScreenSpaceShadows = other.m_bCastsScreenSpaceShadows;
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnDebugStateChanged);
			return *this;
		}

		void SetWorldTransform(const Transform& worldTransform) override
		{
			LightComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			LightComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnTransformChanged);
		}

		void SetLightColor(const glm::vec3& lightColor) override
		{
			m_LightColor = lightColor;
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		void SetAffectsWorld(bool bAffects) override
		{
			m_bAffectsWorld = bAffects;
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		void SetIntensity(float intensity) override
		{
			m_Intensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		void SetVolumetricFogIntensity(float intensity) override
		{
			m_VolumetricFogIntensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		void SetAmbientColor(const glm::vec3& ambient)
		{
			m_Ambient = ambient;
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		const glm::vec3& GetAmbientColor() const { return m_Ambient; }

		void SetSourceAngle(float angle)
		{
			m_SourceAngle = glm::clamp(angle, 0.f, 90.f);
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		float GetSourceAngle() const { return m_SourceAngle; }

		void SetVisualizeDirectionEnabled(bool bEnabled)
		{
			if (bVisualizeDirection != bEnabled)
			{
				bVisualizeDirection = bEnabled;
				Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnDebugStateChanged);
			}
		}

		bool IsVisualizeDirectionEnabled() const { return bVisualizeDirection; }

		void SetCastsShadows(bool bCasts) override
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		void SetIsVolumetricLight(bool bVolumetric) override
		{
			m_bVolumetricLight = bVolumetric;
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		void SetCastsScreenSpaceShadows(bool bCasts)
		{
			m_bCastsScreenSpaceShadows = bCasts;
			Parent.SignalComponentChanged<DirectionalLightComponent>(Notification::OnStateChanged);
		}

		bool DoesCastScreenSpaceShadows() const { return m_bCastsScreenSpaceShadows; }

	private:
		glm::vec3 m_Ambient = glm::vec3(0.f);
		float m_SourceAngle = 0.5357f; // The sun
		bool bVisualizeDirection = false;
		bool m_bCastsScreenSpaceShadows = true;
	};

	class SpotLightComponent : public LightComponent
	{
	public:
		SpotLightComponent(const Entity& entity) : LightComponent(entity) {}

		SpotLightComponent(const SpotLightComponent&) = delete;
		SpotLightComponent(SpotLightComponent&& other) = default;
		SpotLightComponent& operator=(SpotLightComponent&& other) = default;

		SpotLightComponent& operator=(const SpotLightComponent& other)
		{
			if (this == &other)
				return *this;

			LightComponent::operator=(other);
			m_InnerCutOffAngle = other.m_InnerCutOffAngle;
			m_OuterCutOffAngle = other.m_OuterCutOffAngle;
			m_Distance = other.m_Distance;
			m_SourceRadius = other.m_SourceRadius;
			m_VisualizeDistanceEnabled = other.m_VisualizeDistanceEnabled;

			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnDebugStateChanged);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
			return *this;
		}

		void SetWorldTransform(const Transform& worldTransform) override
		{
			LightComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			LightComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnTransformChanged);
		}

		void SetLightColor(const glm::vec3& lightColor) override
		{
			m_LightColor = lightColor;
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		void SetAffectsWorld(bool bAffects) override
		{
			m_bAffectsWorld = bAffects;
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		void SetIntensity(float intensity) override
		{
			m_Intensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		void SetVolumetricFogIntensity(float intensity) override
		{
			m_VolumetricFogIntensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		float GetInnerCutOffAngle() const { return m_InnerCutOffAngle; }
		
		void SetInnerCutOffAngle(float angle)
		{
			m_InnerCutOffAngle = glm::clamp(angle, 1.f, 80.f);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		float GetOuterCutOffAngle() const { return m_OuterCutOffAngle; }
		
		void SetOuterCutOffAngle(float angle)
		{
			m_OuterCutOffAngle = glm::clamp(angle, 1.f, 80.f);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		void SetDistance(float distance)
		{
			m_Distance = glm::max(0.f, distance);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		float GetDistance() const { return m_Distance; }

		void SetSourceRadius(float radius)
		{
			m_SourceRadius = glm::max(0.f, radius);
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		float GetSourceRadius() const { return m_SourceRadius; }

		void SetVisualizeDistanceEnabled(bool bEnabled)
		{
			if (m_VisualizeDistanceEnabled != bEnabled)
			{
				m_VisualizeDistanceEnabled = bEnabled;
				Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnDebugStateChanged);
			}
		}
		bool VisualizeDistanceEnabled() const { return m_VisualizeDistanceEnabled; }

		virtual void SetCastsShadows(bool bCasts) override
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

		virtual void SetIsVolumetricLight(bool bVolumetric) override
		{
			m_bVolumetricLight = bVolumetric;
			Parent.SignalComponentChanged<SpotLightComponent>(Notification::OnStateChanged);
		}

	private:
		float m_InnerCutOffAngle = 25.f;
		float m_OuterCutOffAngle = 45.f;
		float m_Distance = 1.f;
		float m_SourceRadius = 0.05f;
		bool m_VisualizeDistanceEnabled = false;
	};

	class RectLightComponent : public LightComponent
	{
	public:
		RectLightComponent(const Entity& entity) : LightComponent(entity) {}

		RectLightComponent(const RectLightComponent&) = delete;
		RectLightComponent(RectLightComponent&& other) = default;
		RectLightComponent& operator=(RectLightComponent&& other) = default;

		RectLightComponent& operator=(const RectLightComponent& other)
		{
			if (this == &other)
				return *this;

			LightComponent::operator=(other);
			m_Width = other.m_Width;
			m_Height = other.m_Height;
			m_Range = other.m_Range;
			m_IndirectIntensity = other.m_IndirectIntensity;
			m_bTwoSided = other.m_bTwoSided;
			m_VisualizeEnabled = other.m_VisualizeEnabled;

			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnDebugStateChanged);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
			return *this;
		}

		void SetWorldTransform(const Transform& worldTransform) override
		{
			LightComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			LightComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnTransformChanged);
		}

		void SetLightColor(const glm::vec3& lightColor) override
		{
			m_LightColor = lightColor;
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		void SetAffectsWorld(bool bAffects) override
		{
			m_bAffectsWorld = bAffects;
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		void SetIntensity(float intensity) override
		{
			m_Intensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		void SetVolumetricFogIntensity(float intensity) override
		{
			m_VolumetricFogIntensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		void SetCastsShadows(bool bCasts) override
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		void SetIsVolumetricLight(bool bVolumetric) override
		{
			m_bVolumetricLight = bVolumetric;
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		float GetWidth() const { return m_Width; }

		void SetWidth(float width)
		{
			m_Width = glm::max(0.f, width);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		float GetHeight() const { return m_Height; }

		void SetHeight(float height)
		{
			m_Height = glm::max(0.f, height);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		glm::vec2 GetWorldSize() const
		{
			const glm::vec3& scale = GetWorldTransform().Scale3D;
			return glm::abs(glm::vec2(m_Width * scale.x, m_Height * scale.y));
		}

		float GetRange() const { return m_Range; }

		void SetRange(float range)
		{
			m_Range = glm::max(0.f, range);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		float GetIndirectIntensity() const { return m_IndirectIntensity; }

		void SetIndirectIntensity(float intensity)
		{
			m_IndirectIntensity = glm::max(0.f, intensity);
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		bool IsTwoSided() const { return m_bTwoSided; }

		void SetTwoSided(bool bTwoSided)
		{
			m_bTwoSided = bTwoSided;
			Parent.SignalComponentChanged<RectLightComponent>(Notification::OnStateChanged);
		}

		void SetVisualizeEnabled(bool bEnabled)
		{
			if (m_VisualizeEnabled != bEnabled)
			{
				m_VisualizeEnabled = bEnabled;
				Parent.SignalComponentChanged<RectLightComponent>(Notification::OnDebugStateChanged);
			}
		}
		bool VisualizeEnabled() const { return m_VisualizeEnabled; }

	private:
		float m_Width = 1.f;
		float m_Height = 1.f;
		float m_Range = 10.f;
		float m_IndirectIntensity = 0.f;
		bool m_bTwoSided = false;
		bool m_VisualizeEnabled = false;
	};

	class SkyLightComponent : public Component
	{
	public:
		SkyLightComponent(const Entity& entity) : Component(entity) {}
		COMPONENT_DEFAULTS(SkyLightComponent);

		void SetSettings(const SkyLightSettings& settings)
		{
			m_Settings = settings;
			m_Settings.Intensity = glm::max(0.f, settings.Intensity);
			m_Settings.Sky.Haze = glm::clamp(settings.Sky.Haze, 0.f, 1000.f);
			m_Settings.Sky.SunSize = glm::max(0.f, settings.Sky.SunSize);
			m_Settings.Sky.SunBrightness = glm::clamp(settings.Sky.SunBrightness, 0.f, 1000.f);
			Parent.SignalComponentChanged<SkyLightComponent>(Notification::OnStateChanged);
		}

		const SkyLightSettings& GetSettings() const { return m_Settings; }

		void SetAffectsWorld(bool bAffects)
		{
			m_bAffectsWorld = bAffects;
			Parent.SignalComponentChanged<SkyLightComponent>(Notification::OnStateChanged);
		}

		bool DoesAffectWorld() const { return m_bAffectsWorld; }

	private:
		SkyLightSettings m_Settings;
		bool m_bAffectsWorld = true;
	};

	class SpriteComponent : public SceneComponent
	{
	public:
		SpriteComponent(const Entity& entity) : SceneComponent(entity) {}
		SpriteComponent(const SpriteComponent&) = delete;
		SpriteComponent(SpriteComponent&&) noexcept = default;
		SpriteComponent& operator=(SpriteComponent&&) noexcept = default;

		SpriteComponent& operator=(const SpriteComponent& other)
		{
			if (this == &other)
				return *this;

			SceneComponent::operator=(other);

			m_MaterialAsset = other.m_MaterialAsset;
			m_SpriteCoords = other.m_SpriteCoords;
			m_SpriteSize = other.m_SpriteSize;
			m_SpriteSizeCoef = other.m_SpriteSizeCoef;
			bAtlas = other.bAtlas;
			m_bCastsShadows = other.m_bCastsShadows;
			m_bReceivesDecals = other.m_bReceivesDecals;
			m_bVisible = other.m_bVisible;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);

			return *this;
		}

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnTransformChanged);
		}

		void SetIsAtlas(bool value)
		{
			bAtlas = value;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);
		}
		
		bool IsAtlas() const { return bAtlas; }

		void SetAtlasSpriteCoords(glm::vec2 coords)
		{
			m_SpriteCoords = coords;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);
		}

		glm::vec2 GetAtlasSpriteCoords() const { return m_SpriteCoords; }

		void SetAtlasSpriteSize(glm::vec2 size)
		{
			m_SpriteSize = size;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);
		}

		glm::vec2 GetAtlasSpriteSize() const { return m_SpriteSize; }

		void SetAtlasSpriteSizeCoef(glm::vec2 sizeCoef)
		{
			m_SpriteSizeCoef = sizeCoef;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);
		}

		glm::vec2 GetAtlasSpriteSizeCoef() const { return m_SpriteSizeCoef; }

		const Ref<AssetMaterial>& GetMaterialAsset() const { return m_MaterialAsset; }
		
		void SetMaterialAsset(const Ref<AssetMaterial>& material)
		{
			m_MaterialAsset = material;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnMaterialChanged);
		}

		void SetCastsShadows(bool bCasts)
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);
		}
		
		bool DoesCastShadows() const { return m_bCastsShadows; }

		void SetReceivesDecals(bool bReceives)
		{
			m_bReceivesDecals = bReceives;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);
		}
		bool DoesReceiveDecals() const { return m_bReceivesDecals; }

		void SetVisible(bool bVisible)
		{
			m_bVisible = bVisible;
			Parent.SignalComponentChanged<SpriteComponent>(Notification::OnStateChanged);
		}
		bool IsVisible() const { return m_bVisible; }

	private:
		Ref<AssetMaterial> m_MaterialAsset;
		
		// Atlas params
		glm::vec2 m_SpriteCoords = { 0, 0 };
		glm::vec2 m_SpriteSize = { 64, 64 };
		glm::vec2 m_SpriteSizeCoef = { 1, 1 };

		bool bAtlas = false;
		bool m_bCastsShadows = true;
		bool m_bReceivesDecals = true;
		bool m_bVisible = true;
	};

	class StaticMeshComponent : public SceneComponent
	{
	public:
		StaticMeshComponent(const Entity& entity) : SceneComponent(entity) {}
		StaticMeshComponent(const StaticMeshComponent&) = delete;
		StaticMeshComponent(StaticMeshComponent&& other) = default;
		StaticMeshComponent& operator=(StaticMeshComponent&& other) = default;

		StaticMeshComponent& operator=(const StaticMeshComponent& other)
		{
			if (this == &other)
				return *this;

			SceneComponent::operator=(other);

			m_MeshAsset = other.m_MeshAsset;
			m_MaterialAssets = other.m_MaterialAssets;
			m_bCastsShadows = other.m_bCastsShadows;
			m_bReceivesDecals = other.m_bReceivesDecals;
			m_bVisible = other.m_bVisible;

			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnStateChanged);
			return *this;
		}

		const Ref<AssetStaticMesh>& GetMeshAsset() const { return m_MeshAsset; }
		void SetMeshAsset(const Ref<AssetStaticMesh>& mesh)
		{
			m_MeshAsset = mesh;
			if (m_MeshAsset)
			{
				const auto& mesh = m_MeshAsset->GetMesh();
				const uint32_t materialsCount = mesh->GetMaterialSlotsCount();
				m_MaterialAssets.resize(materialsCount);
				for (uint32_t i = 0; i < materialsCount; ++i)
					m_MaterialAssets[i] = mesh->GetMaterialAsset(i);
			}
			else
				m_MaterialAssets.clear();

			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnStateChanged);
		}

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnTransformChanged);
		}

		void SetCastsShadows(bool bCasts)
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnStateChanged);
		}
		bool DoesCastShadows() const { return m_bCastsShadows; }

		uint32_t GetMaterialsSlotsCount() const { return (uint32_t)m_MaterialAssets.size(); }
		const Ref<AssetMaterial>& GetMaterialAsset(uint32_t index) const { return m_MaterialAssets[index]; }
		void SetMaterialAsset(uint32_t index, const Ref<AssetMaterial>& material)
		{
			if (index >= m_MaterialAssets.size())
				return;
			m_MaterialAssets[index] = material;
			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnMaterialChanged);
		}

		void SetReceivesDecals(bool bReceives)
		{
			m_bReceivesDecals = bReceives;
			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnStateChanged);
		}
		bool DoesReceiveDecals() const { return m_bReceivesDecals; }

		void SetVisible(bool bVisible)
		{
			m_bVisible = bVisible;
			Parent.SignalComponentChanged<StaticMeshComponent>(Notification::OnStateChanged);
		}
		bool IsVisible() const { return m_bVisible; }

	private:
		Ref<AssetStaticMesh> m_MeshAsset;
		std::vector<Ref<AssetMaterial>> m_MaterialAssets;
		bool m_bCastsShadows = true;
		bool m_bReceivesDecals = true;
		bool m_bVisible = true;
	};

	class SkeletalMeshComponent : public SceneComponent
	{
	public:
		SkeletalMeshComponent(const Entity& entity) : SceneComponent(entity) {}
		~SkeletalMeshComponent();
		SkeletalMeshComponent(const SkeletalMeshComponent&) = delete;
		SkeletalMeshComponent(SkeletalMeshComponent&& other) = default;
		SkeletalMeshComponent& operator=(SkeletalMeshComponent&& other) = default;

		SkeletalMeshComponent& operator=(const SkeletalMeshComponent& other);

		const Ref<AssetSkeletalMesh>& GetMeshAsset() const { return m_MeshAsset; }
		void SetMeshAsset(const Ref<AssetSkeletalMesh>& mesh);

		const Ref<AssetAnimation>& GetAnimationAsset() const { return m_AnimAsset; }
		void SetAnimationAsset(const Ref<AssetAnimation>& anim)
		{
			m_AnimAsset = anim;
			SetClipStartPosition(0);
		}

		// Also moves the playing clip there
		void SetClipStartPosition(float time);
		float GetClipStartPosition() const { return m_ClipStartPosition; }

		// Note: doesn't trigger root motion or events
		void ResetClipPlayTime() { SetClipPlayTime(m_ClipStartPosition); }

		float GetClipPlayTime() const { return m_ClipPlayTime; }
		float GetPrevClipPlayTime() const { return m_PrevClipPlayTime; }

		// How the next update plays from `GetPrevClipPlayTime()` to `GetClipPlayTime()`, for root motion and events.
		// 1 - forward; -1 - backward; 0 - it doesn't (they're the same)
		float GetClipStepDirection() const { return m_ClipStepDirection; }

		// Jumps to `time` (clamped to the clip's duration).
		// Note: doesn't trigger root motion or events for the time jumped over
		void SetClipPlayTime(float time);

		// Internal. Called by the animation system
		void AdvanceClipPlayTime(float nextTime);

		// @bMergeVars. If set to true, it'll try to merge vars to preserve current values of the variables (old variables will be used if possible)
		void SetAnimationGraphAsset(const Ref<AssetAnimationGraph>& anim, bool bMergeVars = true);
		const Ref<AssetAnimationGraph>& GetAnimationGraphAsset() const { return m_AnimGraphAsset; }

		const Ref<AnimationGraph>& GetAnimationGraph() const { return m_Graph; }

		void SetWorldTransform(const Transform& worldTransform) override;
		void SetRelativeTransform(const Transform& relativeTransform) override;

		void SetCastsShadows(bool bCasts)
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnStateChanged);
		}
		bool DoesCastShadows() const { return m_bCastsShadows; }

		void SetReceivesDecals(bool bReceives)
		{
			m_bReceivesDecals = bReceives;
			Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnStateChanged);
		}
		bool DoesReceiveDecals() const { return m_bReceivesDecals; }

		void SetVisible(bool bVisible)
		{
			m_bVisible = bVisible;
			Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnStateChanged);
		}
		bool IsVisible() const { return m_bVisible; }

		uint32_t GetMaterialsSlotsCount() const { return (uint32_t)m_MaterialAssets.size(); }
		const Ref<AssetMaterial>& GetMaterialAsset(uint32_t index) const { return m_MaterialAssets[index]; }
		void SetMaterialAsset(uint32_t index, const Ref<AssetMaterial>& material)
		{
			if (index >= m_MaterialAssets.size())
				return;
			m_MaterialAssets[index] = material;
			Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnMaterialChanged);
		}

		bool HasBone(const std::string_view boneName) const;
		Transform GetBoneWorldTransform(const std::string_view boneName) const;
		bool TryGetBoneWorldTransform(const std::string_view boneName, Transform* outTransform) const; // False if there's no mesh or no such bone
		glm::vec3 GetBoneWorldLocation(const std::string_view boneName) const;
		Rotator GetBoneWorldRotation(const std::string_view boneName) const;
		glm::vec3 GetBoneWorldScale(const std::string_view boneName) const;

		Transform GetRootMotion() const;

		bool IsRootMotionLockFlagSet(RootMotionLockFlag flag) const { return HasFlags(m_RootMotionLockFlags, flag); }
		void SetRootMotionLockFlag(RootMotionLockFlag flag, bool value) { SetFlag(m_RootMotionLockFlags, flag, value); }
		void SetRootMotionLockFlag(RootMotionLockFlag flag) { m_RootMotionLockFlags = flag; }
		RootMotionLockFlag GetRootMotionLockFlags() const { return m_RootMotionLockFlags; }

		void SetRagdollEnabled(bool bEnabled);
		bool IsRagdollEnabled() const { return m_bRagdollEnabled; }
		const Ref<PhysicsRagdollActor>& GetRagdollActor() const { return m_RagdollActor; }
		Ref<PhysicsRagdollActor>& GetRagdollActor() { return m_RagdollActor; }

		bool IsRagdollCollisionShown() const;
		void SetShowRagdollCollision(bool bShow);
		Transform GetRagdollBoneWorldTransform(const std::string& name) const;
		Transform GetRagdollRootBoneWorldTransform() const;

		// Update all bones
		void SetRagdollLinearVelocity(const glm::vec3& velocity, bool bApplyToRootOnly);
		void SetRagdollAngularVelocity(const glm::vec3& velocity, bool bApplyToRootOnly);

		void SetRagdollBoneLinearVelocity(const std::string& boneName, const glm::vec3& velocity);
		void SetRagdollBoneAngularVelocity(const std::string& boneName, const glm::vec3& velocity);
		glm::vec3 GetRagdollBoneLinearVelocity(const std::string& boneName) const;
		glm::vec3 GetRagdollBoneAngularVelocity(const std::string& boneName) const;

		void PutRagdollToSleep();
		void WakeUpRagdoll();

	public:
		SkeletalPose LastPose; // The final pose that was calculated during the last animation update

		// These are used only if `AnimType` == `AnimationType::Clip`
		float ClipPlaybackSpeed = 1.f;
		bool bClipLooping = true;

		AnimationType AnimType = AnimationType::Clip;
		bool bApplyRootMotion = true;
		bool bWasRootMotionApplied = false; // Whether root motion was applied to the entity during the last animation update

		// For debug rendering
		RootMotionPath RootMotionPath;
		bool bDrawDebugRootMotion = false;

	private:
		SkeletalPose m_PreRagdollLastPose; // Pose the mesh had before ragdoll was enabled
		Ref<AssetSkeletalMesh> m_MeshAsset;
		std::vector<Ref<AssetMaterial>> m_MaterialAssets;
		Ref<AssetAnimation> m_AnimAsset;
		Ref<AssetAnimationGraph> m_AnimGraphAsset;
		Ref<AnimationGraph> m_Graph;
		Ref<PhysicsRagdollActor> m_RagdollActor;
		GUID m_CallbackID;
		RootMotionLockFlag m_RootMotionLockFlags = RootMotionLockFlag::None;
		float m_ClipStartPosition = 0.f;
		float m_ClipPlayTime = 0.f;
		float m_PrevClipPlayTime = 0.f;
		float m_ClipStepDirection = 0.f;
		bool m_bCastsShadows = true;
		bool m_bReceivesDecals = true;
		bool m_bVisible = true;
		bool m_bRagdollEnabled = false;
		bool m_bRagdollCollisionVisible = false;
	};

	class BillboardComponent : public SceneComponent
	{
	public:
		BillboardComponent(const Entity& entity) : SceneComponent(entity) {}
		COMPONENT_DEFAULTS(BillboardComponent);

		Ref<AssetTexture2D> TextureAsset;
		bool bVisible = true;
	};

	class Image2DComponent : public Component
	{
	public:
		Image2DComponent(const Entity& entity) : Component(entity) {}
		COMPONENT_DEFAULTS(Image2DComponent);

		void SetTextureAsset(const Ref<AssetTexture2D>& asset)
		{
			m_TextureAsset = asset;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		void SetTint(const glm::vec3& tint)
		{
			m_Tint = tint;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		// Point of the viewport it's attached to: (0, 0) - top-left corner, (1, 1) - bottom-right corner
		void SetAnchor(glm::vec2 value)
		{
			m_Anchor = value;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		// Point of the image placed at the anchor (+ offset). (0, 0) - top-left corner, (1, 1) - bottom-right corner.
		// Basically, determines which part of the image to pin to anchor.
		void SetPivot(glm::vec2 value)
		{
			m_Pivot = value;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		// Offset from the anchor in reference pixels (see `UIScaleSettings`). X points right, Y points down
		void SetOffset(glm::vec2 value)
		{
			m_Offset = value;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		// In reference pixels (see `UIScaleSettings`). A negative size mirrors the image
		void SetSize(glm::vec2 value)
		{
			m_Size = value;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		// Degrees, counter-clockwise around the pivot
		void SetRotation(float value)
		{
			m_Rotation = value;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		void SetOpacity(float opacity)
		{
			m_Opacity = glm::clamp(opacity, 0.f, 1.f);
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		void SetIsVisible(bool bVisible)
		{
			m_IsVisible = bVisible;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		void SetPivotFollowsAnchor(bool bFollows)
		{
			m_PivotFollowsAnchor = bFollows;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		void SetIsHitTestable(bool bHitTestable)
		{
			m_bHitTestable = bHitTestable;
			Parent.SignalComponentChanged<Image2DComponent>(Notification::OnStateChanged);
		}

		const Ref<AssetTexture2D>& GetTextureAsset() const { return m_TextureAsset; }
		glm::vec3 GetTint() const { return m_Tint; }
		glm::vec2 GetAnchor() const { return m_Anchor; }
		glm::vec2 GetPivot() const { return m_Pivot; }
		glm::vec2 GetActualPivot() const { return m_PivotFollowsAnchor ? m_Anchor : m_Pivot; } // Returns anchor values if `m_PivotFollowsAnchor` is true
		glm::vec2 GetOffset() const { return m_Offset; }
		glm::vec2 GetSize() const { return m_Size; }
		float GetRotation() const { return m_Rotation; }
		float GetOpacity() const { return m_Opacity; }
		bool IsVisible() const { return m_IsVisible; }
		bool DoesPivotFollowAnchor() const { return m_PivotFollowsAnchor; }
		bool IsHitTestable() const { return m_bHitTestable; }

	private:
		Ref<AssetTexture2D> m_TextureAsset;
		glm::vec3 m_Tint = glm::vec3(1.f);
		glm::vec2 m_Anchor = glm::vec2(0.5f);
		glm::vec2 m_Pivot = glm::vec2(0.5f);
		glm::vec2 m_Offset = glm::vec2(0.f);
		glm::vec2 m_Size = glm::vec2(256.f);
		float m_Rotation = 0.f;
		float m_Opacity = 1.f;
		bool m_IsVisible = true;
		bool m_PivotFollowsAnchor = false; // If true, anchor value will be used for the pivot
		bool m_bHitTestable = true;
	};

	class TextComponent : public SceneComponent
	{
	public:
		TextComponent(const Entity& entity) : SceneComponent(entity) {}
		COMPONENT_DEFAULTS(TextComponent);

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<TextComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<TextComponent>(Notification::OnTransformChanged);
		}

		const Ref<AssetFont>& GetFontAsset() const { return m_FontAsset; }
		const Ref<AssetMaterial>& GetMaterialAsset() const { return m_MaterialAsset; }
		const std::string& GetText() const { return m_Text; }
		const glm::vec3& GetColor() const { return m_Color; }
		float GetOpacity() const { return m_Opacity; }
		float GetLineSpacing() const { return m_LineSpacing; }
		float GetLetterSpacing() const { return m_LetterSpacing; }
		float GetMaxWidth() const { return m_MaxWidth; }
		TextAlignment GetAlignment() const { return m_Alignment; }
		bool IsLit() const { return m_bLit; }

		TextLayoutSettings GetLayoutSettings() const
		{
			TextLayoutSettings settings;
			settings.LineSpacing = m_LineSpacing;
			settings.LetterSpacing = m_LetterSpacing;
			settings.MaxWidth = (m_MaxWidth > 0.f) ? m_MaxWidth : std::numeric_limits<float>::max();
			settings.BoxWidth = m_MaxWidth; // Doesn't move the text since its origin follows the alignment, but the box shows the wrap width
			settings.Alignment = m_Alignment;
			return settings;
		}

		Ref<const TextLayout> GetLayout() const
		{
			return m_LayoutCache.Get(m_FontAsset ? m_FontAsset->GetFont() : nullptr, m_Text, GetLayoutSettings());
		}

		void SetFontAsset(const Ref<AssetFont>& font)
		{
			m_FontAsset = font;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		void SetText(const std::string& text)
		{
			m_Text = text;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		void SetColor(const glm::vec3& color)
		{
			m_Color = color;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		// Only used by unlit texts
		void SetOpacity(float opacity)
		{
			m_Opacity = glm::clamp(opacity, 0.f, 1.f);
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		void SetLineSpacing(float value)
		{
			m_LineSpacing = value;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		void SetLetterSpacing(float value)
		{
			m_LetterSpacing = value;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		// Lines are wrapped at spaces to fit into it. 0 - no wrapping, the box is as wide as the widest line
		void SetMaxWidth(float value)
		{
			m_MaxWidth = glm::max(value, 0.f);
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		void SetAlignment(TextAlignment alignment)
		{
			m_Alignment = alignment;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		void SetIsLit(bool bLit)
		{
			m_bLit = bLit;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}

		void SetMaterialAsset(const Ref<AssetMaterial>& material)
		{
			m_MaterialAsset = material;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnMaterialChanged);
		}

		void SetCastsShadows(bool bCasts)
		{
			m_bCastsShadows = bCasts;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}
		bool DoesCastShadows() const { return m_bCastsShadows; }

		void SetReceivesDecals(bool bReceives)
		{
			m_bReceivesDecals = bReceives;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}
		bool DoesReceiveDecals() const { return m_bReceivesDecals; }

		void SetVisible(bool bVisible)
		{
			m_bVisible = bVisible;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}
		bool IsVisible() const { return m_bVisible; }

		void SetDoubleSided(bool bDoubleSided)
		{
			m_bDoubleSided = bDoubleSided;
			Parent.SignalComponentChanged<TextComponent>(Notification::OnStateChanged);
		}
		bool IsDoubleSided() const { return m_bDoubleSided; }

	private:
		std::string m_Text = "Hello, World!";
		Ref<AssetFont> m_FontAsset;
		Ref<AssetMaterial> m_MaterialAsset; // Used if bLit == true
		mutable TextLayoutCache m_LayoutCache;

		glm::vec3 m_Color = glm::vec3(1.f); // Used if bLit == false
		float m_Opacity = 1.f; // Used if bLit == false
		float m_LineSpacing = 0.0f;
		float m_LetterSpacing = 0.0f;
		float m_MaxWidth = 10.0f;
		TextAlignment m_Alignment = TextAlignment::Left;

		bool m_bDoubleSided = false; // Used if bLit == false
		bool m_bLit = false;
		bool m_bCastsShadows = false;
		bool m_bReceivesDecals = true;
		bool m_bVisible = true;
	};

	class Text2DComponent : public Component
	{
	public:
		Text2DComponent(const Entity& entity) : Component(entity) {}
		COMPONENT_DEFAULTS(Text2DComponent);

		void SetFontAsset(const Ref<AssetFont>& font)
		{
			m_FontAsset = font;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetText(const std::string& text)
		{
			m_Text = text;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetColor(const glm::vec3& color)
		{
			m_Color = color;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetTint(const glm::vec3& tint)
		{
			m_Tint = tint;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// In font sizes
		void SetLineSpacing(float value)
		{
			m_LineSpacing = value;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// In font sizes
		void SetLetterSpacing(float value)
		{
			m_LetterSpacing = value;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// Width of the text box in reference pixels (see `UIScaleSettings`). Lines are wrapped at spaces to fit into it, and aligned within it.
		// 0 - no wrapping, the box is as wide as the widest line
		void SetMaxWidth(float value)
		{
			m_MaxWidth = glm::max(value, 0.f);
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// Height of the font (ascender to descender) in reference pixels (see `UIScaleSettings`)
		void SetFontSize(float value)
		{
			m_FontSize = glm::max(value, 0.f);
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetAlignment(TextAlignment value)
		{
			m_Alignment = value;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// Point of the viewport it's attached to: (0, 0) - top-left corner, (1, 1) - bottom-right corner
		void SetAnchor(glm::vec2 value)
		{
			m_Anchor = value;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// Point of the text box placed at the anchor (+ offset). (0, 0) - top-left corner, (1, 1) - bottom-right corner.
		// Basically, determines which part of the text box to pin to anchor.
		void SetPivot(glm::vec2 value)
		{
			m_Pivot = value;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// Offset from the anchor in reference pixels (see `UIScaleSettings`). X points right, Y points down
		void SetOffset(glm::vec2 value)
		{
			m_Offset = value;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		// Degrees, counter-clockwise around the pivot
		void SetRotation(float value)
		{
			m_Rotation = value;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetOpacity(float opacity)
		{
			m_Opacity = glm::clamp(opacity, 0.f, 1.f);
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetIsVisible(bool bVisible)
		{
			m_IsVisible = bVisible;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetPivotFollowsAnchor(bool bFollows)
		{
			m_PivotFollowsAnchor = bFollows;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetIsHitTestable(bool bHitTestable)
		{
			m_bHitTestable = bHitTestable;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		void SetEffects(const Text2DEffects& effects)
		{
			m_Effects = effects;
			Parent.SignalComponentChanged<Text2DComponent>(Notification::OnStateChanged);
		}

		const Ref<AssetFont>& GetFontAsset() const { return m_FontAsset; }
		const std::string& GetText() const { return m_Text; }
		const glm::vec3& GetColor() const { return m_Color; }
		const glm::vec3& GetTint() const { return m_Tint; }
		float GetLineSpacing() const { return m_LineSpacing; }
		float GetLetterSpacing() const { return m_LetterSpacing; }
		float GetMaxWidth() const { return m_MaxWidth; }
		float GetFontSize() const { return m_FontSize; }
		TextAlignment GetAlignment() const { return m_Alignment; }
		glm::vec2 GetAnchor() const { return m_Anchor; }
		glm::vec2 GetPivot() const { return m_Pivot; }
		glm::vec2 GetActualPivot() const { return m_PivotFollowsAnchor ? m_Anchor : m_Pivot; } // Returns anchor values if `m_PivotFollowsAnchor` is true
		glm::vec2 GetOffset() const { return m_Offset; }
		float GetRotation() const { return m_Rotation; }
		float GetOpacity() const { return m_Opacity; }
		bool IsVisible() const { return m_IsVisible; }
		bool DoesPivotFollowAnchor() const { return m_PivotFollowsAnchor; }
		bool IsHitTestable() const { return m_bHitTestable; }
		const Text2DEffects& GetEffects() const { return m_Effects; }

		TextLayoutSettings GetLayoutSettings() const
		{
			const float maxWidth = (m_MaxWidth > 0.f && m_FontSize > 0.f) ? (m_MaxWidth / m_FontSize) : 0.f;

			TextLayoutSettings settings;
			settings.LineSpacing = m_LineSpacing;
			settings.LetterSpacing = m_LetterSpacing;
			settings.MaxWidth = (maxWidth > 0.f) ? maxWidth : std::numeric_limits<float>::max();
			settings.BoxWidth = maxWidth;
			settings.Alignment = m_Alignment;
			return settings;
		}

		Ref<const TextLayout> GetLayout() const
		{
			return m_LayoutCache.Get(m_FontAsset ? m_FontAsset->GetFont() : nullptr, m_Text, GetLayoutSettings());
		}

	private:
		std::string m_Text = "Hello, 2D World!";
		Ref<AssetFont> m_FontAsset;
		mutable TextLayoutCache m_LayoutCache;

		glm::vec3 m_Color = glm::vec3(1.f);
		glm::vec3 m_Tint = glm::vec3(1.f);
		float m_LineSpacing = 0.0f;
		float m_LetterSpacing = 0.0f;
		float m_MaxWidth = 0.f;
		float m_FontSize = 64.f;
		TextAlignment m_Alignment = TextAlignment::Left;
		glm::vec2 m_Anchor = glm::vec2(0.5f);
		glm::vec2 m_Pivot = glm::vec2(0.5f);
		glm::vec2 m_Offset = glm::vec2(0.f);
		float m_Rotation = 0.f;
		Text2DEffects m_Effects;
		float m_Opacity = 1.f;
		bool m_IsVisible = true;
		bool m_PivotFollowsAnchor = false; // If true, anchor value will be used for the pivot
		bool m_bHitTestable = true;
	};

	class CameraComponent : public SceneComponent
	{
	public:
		CameraComponent(const Entity& entity) : SceneComponent(entity) {}
		CameraComponent(const CameraComponent&) = delete;
		CameraComponent(CameraComponent&&) noexcept = default;
		CameraComponent& operator=(CameraComponent&&) noexcept = default;

		CameraComponent& operator=(const CameraComponent& other)
		{
			if (this == &other)
				return *this;

			SceneComponent::operator=(other);

			m_ViewMatrix = other.m_ViewMatrix;
			bDebugFrustumCulling = other.bDebugFrustumCulling;
			Camera = other.Camera;
			Primary = other.Primary;
			FixedAspectRatio = other.FixedAspectRatio;

			Parent.SignalComponentChanged<CameraComponent>(Notification::OnStateChanged);
			return *this;
		}

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			CalculateViewMatrix();
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			CalculateViewMatrix();
		}

		glm::mat4 GetViewProjection() const
		{
			return Camera.GetProjection() * GetViewMatrix();
		}
		
		const glm::mat4& GetViewMatrix() const
		{
			return m_ViewMatrix;
		}

		void SetDebugFrustumCullingEnabled(bool bEnabled)
		{
			bDebugFrustumCulling = bEnabled;
			Parent.SignalComponentChanged<CameraComponent>(Notification::OnDebugStateChanged);
		}

		bool IsDebugFrustumCullingEnabled() const { return bDebugFrustumCulling; }
		
	private:
		void CalculateViewMatrix()
		{
			const glm::mat4 R = WorldTransform.Rotation.ToMat4();
			const glm::mat4 T = glm::translate(glm::mat4(1.0f), WorldTransform.Location);
			m_ViewMatrix = T * R;
			m_ViewMatrix = glm::inverse(m_ViewMatrix);
		}

	private:
		glm::mat4 m_ViewMatrix = glm::mat4(1.f);
		bool bDebugFrustumCulling = false; // When enabled, this camera's frustum will be used for culling

	public:
		Camera Camera;
		bool Primary = false; //TODO: think about moving to Scene, or somewhere else
		bool FixedAspectRatio = false;
	};

	class RigidBodyComponent : public Component
	{
	public:
		RigidBodyComponent(const Entity& entity, PhysicsBodyType bodyType = PhysicsBodyType::Static) : Component(entity), m_BodyType(bodyType) {}
		COMPONENT_DEFAULTS(RigidBodyComponent);

		void SetBodyType(PhysicsBodyType type);
		PhysicsBodyType GetBodyType() const { return m_BodyType; }

		void SetCollisionDetectionType(CollisionDetectionType type);
		CollisionDetectionType GetCollisionDetectionType() const { return m_CollisionDetection; }

		/*
			The solver iteration count determines how accurately joints and contacts are resolved.
			If you are having trouble with jointed bodies oscillating and behaving erratically, then
			setting a higher position iteration count may improve their stability. Range: [1, 255]

			If intersecting bodies are being depenetrated too violently, increase the number of velocity
			iterations.More velocity iterations will drive the relative exit velocity of the intersecting
			objects closer to the correct value given the restitution. Range: [0, 255]
		*/
		void SetPositionSolverIterations(uint32_t iterations);
		void SetVelocitySolverIterations(uint32_t iterations);
		uint32_t GetPositionSolverIterations() const { return PositionSolverIterations; }
		uint32_t GetVelocitySolverIterations() const { return VelocitySolverIterations; }

		void SetMass(float mass);
		float GetMass() const { return Mass; }

		// Relative to the entity
		void SetCenterOfMass(const glm::vec3& location);
		const glm::vec3& GetCenterOfMass() const { return CenterOfMass; }

		Ref<PhysicsActor>& GetPhysicsActor() { return Parent.GetPhysicsActor(); }
		const Ref<PhysicsActor>& GetPhysicsActor() const { return Parent.GetPhysicsActor(); }

		void SetLinearDamping(float linearDamping);
		float GetLinearDamping() const { return LinearDamping; }

		void SetAngularDamping(float angularDamping);
		float GetAngularDamping() const { return AngularDamping; }

		void SetEnableGravity(bool bEnable);
		bool IsGravityEnabled() const { return bEnableGravity; }

		void SetMaxLinearVelocity(float velocity);
		float GetMaxLinearVelocity() const { return MaxLinearVelocity; }

		void SetMaxAngularVelocity(float velocity);
		float GetMaxAngularVelocity() const { return MaxAngularVelocity; }

		void SetIsKinematic(bool bKinematic);
		bool IsKinematic() const { return bKinematic; }

		void WakeUp();

		bool IsLockFlagSet(ActorLockFlag flag) const { return HasFlags(m_LockFlags, flag); }
		void SetLockFlag(ActorLockFlag flag, bool value);
		void SetLockFlag(ActorLockFlag flag);
		ActorLockFlag GetLockFlags() const { return m_LockFlags; }

	protected:
		PhysicsBodyType m_BodyType = PhysicsBodyType::Static;
		CollisionDetectionType m_CollisionDetection = CollisionDetectionType::Discrete;
		uint32_t PositionSolverIterations = 4; // [1; 255]
		uint32_t VelocitySolverIterations = 1; // [0; 255]
		glm::vec3 CenterOfMass = glm::vec3(0.f);
		float Mass = 1.f;
		float LinearDamping = 0.01f;
		float AngularDamping = 0.05f;
		float MaxLinearVelocity = 10000.f;
		float MaxAngularVelocity = 10000.f;
		bool bEnableGravity = false;
		bool bKinematic = false;
		
		ActorLockFlag m_LockFlags = ActorLockFlag::None;
	};

	// Uses physics engine's controller to move the entity.
	// The Character Controller (CCT) is a kinematic controller. Unlike a rigid body, you don't apply forces to it.
	// Every frame you compute the desired displacement yourself (from WASD, gravity, jumping, etc.) and pass that displacement to `Move(...)` function.
	// It then performs the collide-and-slide algorithm automatically
	// Avoid mixing it with other colliders. The controller creates it internally.
	class CharacterControllerComponent : public SceneComponent
	{
	public:
		// Note: a move shorter than it doesn't move the controller at all.
		// Moves are made every frame, so it's small enough not to stop slow movement at high frame rates
		static constexpr float MinMoveDistance = 0.0001f;

		CharacterControllerComponent(const Entity& entity);
		CharacterControllerComponent(const StaticMeshComponent&) = delete;
		CharacterControllerComponent(CharacterControllerComponent&& other) = default;
		CharacterControllerComponent& operator=(CharacterControllerComponent&& other) = default;

		CharacterControllerComponent& operator=(const CharacterControllerComponent& other);

		// Moves the character. To retrieve new position, use `GetWorldLocation()` or `GetFootWorldLocation()`
		// @disp is the displacement vector for current frame. It is typically a combination of vertical motion due to gravity and lateral motion when your character is moving.
		//		 Note that users are responsible for applying gravity to characters here.
		// @minDist is a minimal length used to stop the recursive displacement algorithm early when remaining distance to travel goes below this limit.
		// @elapsedTime is the amount of time that passed since the last call to the move function.
		// @return Returns collision flags
		CharacterControllerCollisionFlags Move(const glm::vec3& disp, float minDist, float elapsedTime);

		void SetSlopeLimit(float degrees);
		float GetSlopeLimit() const;

		void SetContactOffset(float contactOffset);
		float GetContactOffset() const;

		void SetStepOffset(float stepOffset);
		float GetStepOffset() const;

		void SetPhysicsMaterialAsset(const Ref<AssetPhysicsMaterial>& material);
		const Ref<AssetPhysicsMaterial>& GetPhysicsMaterialAsset() const;

		void SetShapeType(CharacterControllerShape shape);
		CharacterControllerShape GetShapeType() const;

		void SetCapsuleClimbingMode(CapsuleClimbingMode mode);
		CapsuleClimbingMode GetCapsuleClimbingMode() const;

		void SetCapsuleRadius(float radius);
		float GetCapsuleRadius() const { return m_Radius; }

		void SetCapsuleHeight(float height);
		float GetCapsuleHeight() const { return m_Height; }

		void SetBoxSize(const glm::vec3& size);
		const glm::vec3& GetBoxSize() const { return m_Size; }

		void SetWorldTransform(const Transform& worldTransform) override;
		void SetRelativeTransform(const Transform& relativeTransform) override;

		// Returns the center position of the controller
		glm::vec3 GetControllerWorldLocation() const;

		// Returns the "foot" position of the controller, i.e.the position of the bottom of the CCT's shape.
		// The foot position takes the contact offset into account
		glm::vec3 GetControllerFootWorldLocation() const;

		bool IsCollisionVisible() const { return bShowCollision; }
		void SetShowCollision(bool bShowCollision)
		{
			this->bShowCollision = bShowCollision;
			Parent.SignalComponentChanged<CharacterControllerComponent>(Notification::OnDebugStateChanged);
		}

		// Collision groups it belongs to. It can belong to different groups (use XOR to combine groups)
		void SetCollisionGroup(CollisionGroup groups);
		CollisionGroup GetCollisionGroup() const;

		// Collision groups it can interact with
		void SetInteractingCollisionGroup(CollisionGroup groups);
		CollisionGroup GetInteractingCollisionGroup() const;

		// If set to true, controller vs controller collisions will be resolved using collision groups.
		// If set to false, controllers won't collide with each other
		void SetDoesCollideWithOtherControllers(bool bCollides);
		bool DoesCollideWithOtherControllers() const;

		glm::vec3 GetScaledBoxSize() const;
		float GetScaledCapsuleRadius() const;
		float GetScaledCapsuleHeight() const;

		// Since controller doesn't react to rotations, use these to rotate it
		// `upDir` should be normalized
		void SetControllerUpDirection(const glm::vec3& upDir);
		const glm::vec3& GetControllerUpDirection() const;

		// Along the controller's up direction.
		// Note: updated only if `bApplyGravity` is set.
		float GetVerticalVelocity() const { return m_VerticalVelocity; }
		void SetVerticalVelocity(float velocity) { m_VerticalVelocity = velocity; }

		// Note: updated only if `bApplyGravity` is set.
		bool IsGrounded() const { return m_bGrounded; }

		// Gravity isn't applied during the next gravity update, and the vertical velocity is reset.
		// For example, root motion does it while it moves the controller vertically
		void SuspendGravity() { m_bGravitySuspended = true; }

		void ApplyGravity(const glm::vec3& gravity, Timestep ts);

	private:
		void UpdateTransform(bool bUseFoot);

		void SyncEntityFromController();

		// Returns true if it found ground within that distance. Otherwise, it's put back where it was
		bool SnapToGround(Timestep ts);

	public:
		bool bMoveWholeEntity = true; // If enabled, the result of `Move` call will be applied to the parent entity. Otherwise, to this component only
		bool bUseFootLocation = false; // If enabled, foot location (i.e.the position of the bottom of the shape, takes the contact offset into account) will be used as a result of the move operation. Otherwise, shape's center.
		bool bApplyGravity = true;

	private:
		Ref<PhysicsCharacterController> m_Controller;
		glm::vec3 m_Size = glm::vec3(1);
		float m_VerticalVelocity = 0.f;
		float m_Radius = 0.35f;
		float m_Height = 1.0f;
		bool bShowCollision = false;
		bool bCurrentlyMoving = false;
		bool m_bGrounded = false;
		bool m_bGravitySuspended = false;
	};

	class BaseColliderComponent : public SceneComponent
	{
	public:
		virtual void SetIsTrigger(bool bTrigger) = 0;
		bool IsTrigger() const { return bTrigger; }

		void SetPhysicsMaterialAsset(const Ref<AssetPhysicsMaterial>& material);
		const Ref<AssetPhysicsMaterial>& GetPhysicsMaterialAsset() const { return m_MaterialAsset; }

		virtual void SetWorldTransform(const Transform& worldTransform) override;
		virtual void SetRelativeTransform(const Transform& relativeTransform) override;

		// The pose of its shape relative to the entity, without its scale,
		// so the relative location is scaled by the entity's scale here (the shape's size is scaled separately)
		Transform GetShapeLocalPose() const;

		virtual void UpdateShowCollisionState() = 0;
		bool IsCollisionVisible() const { return bShowCollision; }
		void SetShowCollision(bool bShowCollision)
		{
			this->bShowCollision = bShowCollision;
			UpdateShowCollisionState();
		}

		bool IsCollisionEnabled() const { return bCollisionEnabled; }
		virtual void SetCollisionEnabled(bool bEnabled) = 0;

		void SetAffectsNavMeshBuild(bool bAffects) { bAffectsNavMeshBuild = bAffects; }
		bool DoesAffectNavMeshBuild() const { return bAffectsNavMeshBuild; }

		// The nav area of the walkable surface built from this collider (only if it affects the nav mesh build).
		// Nav meshes with `Auto Rebuild` are rebuilt when it changes. An area that the project doesn't have is treated as Default
		void SetNavAreaID(uint32_t areaID);
		uint32_t GetNavAreaID() const { return m_NavAreaID; }

		bool IsObstacle() const { return bObstacle; }
		void SetIsObstacle(bool bValue);

		// Collision groups it belongs to. It can belong to different groups (use XOR to combine groups)
		virtual void SetCollisionGroup(CollisionGroup groups) = 0;
		CollisionGroup GetCollisionGroup() const { return m_CollisionGroup; }

		// Collision groups it can interact with
		virtual void SetInteractingCollisionGroup(CollisionGroup groups) = 0;
		CollisionGroup GetInteractingCollisionGroup() const { return m_InteractingCollisionGroup; }

		// Internal use only. Used by the scene when it destroys a nav mesh, which destroys its obstacles too. The obstacle ref is forgotten
		// without asking Detour to remove it, so that a stale ref is never sent to a new nav mesh (where it could remove another collider's obstacle)
		void ForgetObstacle(uint32_t slot) { m_ObstacleIDs[slot] = 0u; }
		void RecreateObstacle(uint32_t slot) { if (bObstacle) CreateObstacle(slot); }

	protected:
		BaseColliderComponent(const Entity& entity) : SceneComponent(entity){}
		BaseColliderComponent& operator=(const BaseColliderComponent& other);
		BaseColliderComponent(const BaseColliderComponent&) = delete;
		BaseColliderComponent(BaseColliderComponent&&) noexcept = default;
		BaseColliderComponent& operator=(BaseColliderComponent&&) noexcept = default;

		virtual void UpdatePhysicsTransform() = 0;
		virtual void UpdatePhysicsMaterials() = 0;

		// Detour obstacles are upright boxes (rotated around Y only) and upright cylinders
		struct ObstacleShape
		{
			AABB Bounds;
			glm::vec3 Location = glm::vec3(0.f); // The center of a box. The bottom center of a cylinder
			glm::vec3 BoxHalfExtents = glm::vec3(0.f);
			float BoxYaw = 0.f; // Radians
			float CylinderRadius = 0.f;
			float CylinderHeight = 0.f;
			bool bBox = false;
		};

		// Returns false if it can't be an obstacle
		virtual bool GetObstacleShape(ObstacleShape* outShape) const = 0;

		// Creates/recreates the obstacle in every nav mesh of the scene.
		// Note: if an old obstacle can't be removed from a nav mesh, a new one isn't created
		void CreateObstacle();
		void CreateObstacle(uint32_t slot);

		// Returns true if success
		bool RemoveObstacle();
		bool RemoveObstacle(uint32_t slot);

	protected:
		Ref<AssetPhysicsMaterial> m_MaterialAsset;
		CollisionGroup m_CollisionGroup = s_DefaultCollisionGroup;
		CollisionGroup m_InteractingCollisionGroup = s_DefaultInteractingCollisionGroup;
		std::array<dtObstacleRef, AINavigation::MaxAgentTypes> m_ObstacleIDs{};
		bool bTrigger = false;
		bool bShowCollision = false;
		bool bAffectsNavMeshBuild = true; // If set to false, collider won't be used during the nav mesh build process
		uint32_t m_NavAreaID = AINavigation::DefaultAreaID;
		bool bObstacle = false; // Can be used for NavMesh to dynamically block the path. Not supported by mesh colliders
		bool bCollisionEnabled = true;
	};

	class BoxColliderComponent : public BaseColliderComponent
	{
	public:
		BoxColliderComponent(const Entity& entity) : BaseColliderComponent(entity) { OnInit(); }
		BoxColliderComponent& operator=(const BoxColliderComponent& other);
		BoxColliderComponent(const BoxColliderComponent&) = delete;
		BoxColliderComponent(BoxColliderComponent&&) noexcept = default;
		BoxColliderComponent& operator=(BoxColliderComponent&&) noexcept = default;

		void OnInit();

		void UpdateShowCollisionState() override;
		void SetIsTrigger(bool bTrigger) override;
		void OnRemoved() override;
		void SetCollisionGroup(CollisionGroup groups) override;
		void SetInteractingCollisionGroup(CollisionGroup groups) override;
		void SetCollisionEnabled(bool bEnabled) override;

		void SetSize(const glm::vec3& size);
		const glm::vec3& GetSize() const { return m_Size; }

		const Ref<BoxColliderShape>& GetShape() const { return m_Shape; }
	
	protected:
		void UpdatePhysicsTransform() override;
		void UpdatePhysicsMaterials() override;
		bool GetObstacleShape(ObstacleShape* outShape) const override;

	protected:
		Ref<BoxColliderShape> m_Shape;
		glm::vec3 m_Size = glm::vec3(1.f);
	};

	class SphereColliderComponent : public BaseColliderComponent
	{
	public:
		SphereColliderComponent(const Entity& entity) : BaseColliderComponent(entity) { OnInit(); }
		SphereColliderComponent& operator=(const SphereColliderComponent& other);
		SphereColliderComponent(const SphereColliderComponent&) = delete;
		SphereColliderComponent(SphereColliderComponent&&) noexcept = default;
		SphereColliderComponent& operator=(SphereColliderComponent&&) noexcept = default;

		void OnInit();

		void SetRadius(float radius);
		float GetRadius() const { return m_Radius; }

		void UpdateShowCollisionState() override;
		void SetIsTrigger(bool bTrigger) override;
		void SetCollisionGroup(CollisionGroup groups) override;
		void SetInteractingCollisionGroup(CollisionGroup groups) override;
		void SetCollisionEnabled(bool bEnabled) override;

		virtual void OnRemoved() override;

		const Ref<SphereColliderShape>& GetShape() const { return m_Shape; }
	
	protected:
		void UpdatePhysicsTransform() override;
		void UpdatePhysicsMaterials() override;
		bool GetObstacleShape(ObstacleShape* outShape) const override;

	protected:
		Ref<SphereColliderShape> m_Shape;
		float m_Radius = 0.5f;
	};

	class CapsuleColliderComponent : public BaseColliderComponent
	{
	public:
		CapsuleColliderComponent(const Entity& entity) : BaseColliderComponent(entity) { OnInit(); }
		CapsuleColliderComponent& operator=(const CapsuleColliderComponent& other);
		CapsuleColliderComponent(const CapsuleColliderComponent&) = delete;
		CapsuleColliderComponent(CapsuleColliderComponent&&) noexcept = default;
		CapsuleColliderComponent& operator=(CapsuleColliderComponent&&) noexcept = default;

		void OnInit();

		void UpdateShowCollisionState() override;
		void SetIsTrigger(bool bTrigger) override;
		void SetCollisionGroup(CollisionGroup groups) override;
		void SetInteractingCollisionGroup(CollisionGroup groups) override;
		void SetCollisionEnabled(bool bEnabled) override;

		void SetHeight(float height)
		{
			SetHeightAndRadius(height, m_Radius);
		}
		float GetHeight() const { return m_Height; }

		void SetRadius(float radius)
		{
			SetHeightAndRadius(m_Height, radius);
		}
		float GetRadius() const { return m_Radius; }

		void SetHeightAndRadius(float height, float radius);

		virtual void OnRemoved() override;

		const Ref<CapsuleColliderShape>& GetShape() const { return m_Shape; }

	protected:
		void UpdatePhysicsTransform() override;
		void UpdatePhysicsMaterials() override;
		bool GetObstacleShape(ObstacleShape* outShape) const override;

	protected:
		Ref<CapsuleColliderShape> m_Shape;
		float m_Radius = 0.5f;
		float m_Height = 1.f;
	};

	class MeshColliderComponent : public BaseColliderComponent
	{
	public:
		MeshColliderComponent(const Entity& entity) : BaseColliderComponent(entity) { OnInit(); }
		~MeshColliderComponent();
		MeshColliderComponent& operator=(const MeshColliderComponent& other);
		MeshColliderComponent(const MeshColliderComponent&) = delete;
		MeshColliderComponent(MeshColliderComponent&&) noexcept = default;
		MeshColliderComponent& operator=(MeshColliderComponent&&) noexcept = default;

		void OnInit();

		void UpdateShowCollisionState() override;
		void SetIsTrigger(bool bTrigger) override;
		void SetCollisionGroup(CollisionGroup groups) override;
		void SetInteractingCollisionGroup(CollisionGroup groups) override;
		void SetCollisionEnabled(bool bEnabled) override;

		void SetCollisionMeshAsset(const Ref<AssetBaseMesh>& meshAsset);
		const Ref<AssetBaseMesh>& GetCollisionMeshAsset() const { return m_CollisionMeshAsset; }

		bool IsConvex() const { return bConvex; }
		void SetIsConvex(bool bConvex)
		{
			this->bConvex = bConvex;
			if (m_CollisionMeshAsset)
				SetCollisionMeshAsset(m_CollisionMeshAsset);
		}

		bool IsTwoSided() const { return bTwoSided; }
		void SetIsTwoSided(bool bTwoSided)
		{
			this->bTwoSided = bTwoSided;
			if (!bConvex && m_CollisionMeshAsset)
				SetCollisionMeshAsset(m_CollisionMeshAsset);
		}

		virtual void OnRemoved() override;

		const Ref<MeshShape>& GetShape() const { return m_Shapes[0]; }

	protected:
		void UpdatePhysicsTransform() override;
		void UpdatePhysicsMaterials() override;
		bool GetObstacleShape(ObstacleShape* outShape) const override;

	protected:
		std::array<Ref<MeshShape>, 2> m_Shapes; // [0] - front side, [1] - backside. If two-sided collision is enabled, backside will be a valid shape
		GUID m_CallbackID;
		Ref<AssetBaseMesh> m_CollisionMeshAsset;
		bool bConvex = true;
		bool bTwoSided = false; // Only affects triangle mesh colliders
	};

	class ScriptComponent
	{
	public:
		ScriptComponent() = default;
		ScriptComponent(const std::string& moduleName) : ModuleName(moduleName) {}

	public:
		std::vector<PublicField> PublicFields;
		std::string ModuleName;
	};

	class NativeScriptComponent
	{
	public:
		NativeScriptComponent() = default;

		~NativeScriptComponent()
		{
			Destroy();
		}

		NativeScriptComponent(NativeScriptComponent&& other) noexcept 
		: Instance(std::move(other.Instance)), 
		InitScript(other.InitScript), m_TypeHash(other.m_TypeHash)
		{
			other.Instance = nullptr; 
			other.InitScript = nullptr;
			other.m_TypeHash = 0;
		}

		NativeScriptComponent& operator=(const NativeScriptComponent& other)
		{
			if (this == &other)
				return *this;

			InitScript = other.InitScript;
			m_TypeHash = other.m_TypeHash;
			return *this;
		}

		NativeScriptComponent& operator=(NativeScriptComponent&& other) noexcept 
		{ 
			Instance = std::move(other.Instance);
			InitScript = other.InitScript;
			m_TypeHash = other.m_TypeHash;

			other.Instance = nullptr;
			other.InitScript = nullptr;
			other.m_TypeHash = 0;

			return *this;
		}

		void OnUpdate(Entity entity, Timestep ts);
		void OnEvent(Entity entity, Event& e);
		void Destroy();

		template<typename T>
		void Bind()
		{
			Destroy();
			m_TypeHash = typeid(T).hash_code();
			InitScript = [](NativeScriptComponent* comp) { comp->Instance = MakeScope<T>(); };
		}

		template<typename T>
		bool Is() const
		{
			return m_TypeHash == typeid(T).hash_code();
		}

		template<typename T>
		T* As()
		{
			return Is<T>() ? (T*)Instance.get() : nullptr;
		}

		template<typename T>
		const T* As() const
		{
			return Is<T>() ? (T*)Instance.get() : nullptr;
		}

	protected:

		void InitScriptsIfNeeded(Entity entity)
		{
			if (!Instance && InitScript)
			{
				InitScript(this);
				Instance->Parent = entity;
				Instance->OnCreate();
			}
		}

	protected:
		Scope<ScriptableEntity> Instance = nullptr;
		void(*InitScript)(NativeScriptComponent*) = nullptr;
		size_t m_TypeHash = 0;
	};

	class AudioComponent : public SceneComponent
	{
	public:
		AudioComponent(const Entity& entity) : SceneComponent(entity) { }
		AudioComponent& operator=(const AudioComponent& other)
		{
			if (this == &other)
				return *this;

			SceneComponent::operator=(other);
			Volume = other.Volume;
			Pitch = other.Pitch;
			Pan = other.Pan;
			LoopCount = other.LoopCount;
			FFTSamples = other.FFTSamples;
			FFTType = other.FFTType;
			bLooping = other.bLooping;
			bMuted = other.bMuted;
			bStreaming = other.bStreaming;
			bEnableFFT = other.bEnableFFT;
			MinDistance = other.MinDistance;
			MaxDistance = other.MaxDistance;
			RollOff = other.RollOff;
			bAutoplay = other.bAutoplay;
			bEnableDopplerEffect = other.bEnableDopplerEffect;
			b3D = other.b3D;

			SetAudioAsset(other.m_AudioAsset);

			return *this;
		}

		AudioComponent(const AudioComponent&) = delete;
		AudioComponent(AudioComponent&&) noexcept = default;
		AudioComponent& operator=(AudioComponent&&) noexcept = default;

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			UpdateSoundPositionAndVelocity();
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			UpdateSoundPositionAndVelocity();
		}

		void SetMinDistance(float minDistance) { SetMinMaxDistance(minDistance, MaxDistance); }
		void SetMaxDistance(float maxDistance) { SetMinMaxDistance(MinDistance, maxDistance); }
		void SetMinMaxDistance(float minDistance, float maxDistance)
		{
			MinDistance = minDistance;
			MaxDistance = maxDistance;
			if (b3D && m_Sound)
				Cast<Sound3D>(m_Sound)->SetMinMaxDistance(MinDistance, MaxDistance);
		}
		float GetMinDistance() const { return MinDistance; }
		float GetMaxDistance() const { return MaxDistance; }

		void SetRollOffModel(RollOffModel rollOff)
		{
			RollOff = rollOff;
			if (b3D && m_Sound)
				Cast<Sound3D>(m_Sound)->SetRollOffModel(RollOff);
		}
		RollOffModel GetRollOffModel() const { return RollOff; }

		void SetVolume(float volume)
		{
			Volume = volume;
			if (m_Sound)
				m_Sound->SetVolumeMultiplier(volume);
		}
		float GetVolume() const { return Volume; }

		void SetPitch(float pitch)
		{
			Pitch = std::clamp(pitch, 0.f, 10.f);
			if (m_Sound)
				m_Sound->SetPitch(Pitch);
		}
		float GetPitch() const { return Pitch; }

		void SetPan(float pan)
		{
			Pan = std::clamp(pan, -1.f, 1.f);
			if (m_Sound)
				m_Sound->SetPan(Pan);
		}
		float GetPan() const { return Pan; }

		void SetLoopCount(int loopCount)
		{
			LoopCount = loopCount;
			if (m_Sound)
				m_Sound->SetLoopCount(loopCount);
		}
		int GetLoopCount() const { return LoopCount; }

		void SetFFTEnabled(bool bEnable)
		{
			bEnableFFT = bEnable;
			if (m_Sound)
				m_Sound->SetFFTEnabled(bEnable);
		}
		bool IsFFTEnabled() const { return bEnableFFT; }

		void SetFFTSamples(uint32_t samples)
		{
			if (samples == FFTSamples)
				return;

			uint32_t power = 0u;
			if (samples > FFTSamples)
				power = (uint32_t)std::ceil(std::log2(samples));
			else
				power = (uint32_t)std::floor(std::log2(samples));
			samples = (uint32_t)glm::pow(2u, power);
			samples = glm::clamp(samples, 64u, 8192u);

			FFTSamples = samples;
			if (m_Sound)
				m_Sound->SetFFTSamples(samples);
		}
		uint32_t GetFFTSamples() const { return FFTSamples; }

		void SetFFTType(FFTWindowType type)
		{
			FFTType = type;
			if (m_Sound)
				m_Sound->SetFFTType(FFTType);
		}
		FFTWindowType GetFFTType() const { return FFTType; }

		void SetLooping(bool bLooping)
		{
			this->bLooping = bLooping;
			if (m_Sound)
				m_Sound->SetLooping(bLooping);
		}
		bool IsLooping() const { return bLooping; }

		void SetMuted(bool bMuted)
		{
			this->bMuted = bMuted;
			if (m_Sound)
				m_Sound->SetMuted(bMuted);
		}
		bool IsMuted() const { return bMuted; }

		void SetAudioAsset(const Ref<AssetAudio>& asset)
		{
			m_bPausedByProcessing = false; // It's a new sound
			if (asset)
			{
				m_AudioAsset = asset;
				if (b3D)
				{
					m_Sound = Create3D();
				}
				else
				{
					m_Sound = Create2D();
				}
			}
			else
			{
				m_AudioAsset = nullptr;
				m_Sound.reset();
			}
		}
		const Ref<AssetAudio>& GetAudioAsset() const { return m_AudioAsset; }
		
		void SetStreaming(bool bStreaming)
		{
			this->bStreaming = bStreaming;
			if (m_Sound)
				m_Sound->SetStreaming(bStreaming);
		}
		bool IsStreaming() const { return bStreaming; }

		// Note: while its entity isn't processing, the scene pauses it again in its next update
		void Play()
		{
			m_bPausedByProcessing = false;
			if (m_Sound)
				m_Sound->Play();
		}
		void Stop()
		{
			m_bPausedByProcessing = false;
			if (m_Sound)
				m_Sound->Stop();
		}
		void SetPaused(bool bPaused)
		{
			m_bPausedByProcessing = false;
			if (m_Sound)
				m_Sound->SetPaused(bPaused);
		}

		// Called by the scene every runtime update.
		// The sound is paused while its entity isn't processing. It's resumed once the entity is processing again
		void SetPausedByProcessing(bool bPause)
		{
			if (!m_Sound)
				return;

			if (bPause)
			{
				if (!m_bPausedByProcessing && m_Sound->IsPlaying() && !m_Sound->IsPaused())
				{
					m_Sound->SetPaused(true);
					m_bPausedByProcessing = true;
				}
			}
			else if (m_bPausedByProcessing)
			{
				m_Sound->SetPaused(false);
				m_bPausedByProcessing = false;
			}
		}
		bool IsPausedByProcessing() const { return m_bPausedByProcessing; }

		bool IsPlaying() const 
		{
			if (m_Sound)
				return m_Sound->IsPlaying();
			return false;
		}

		// dataCount. Array size of `outData`
		// channelIndex. Allows to get data from a specific audio channel. Starts from 0. If -1, get average over all channels
		bool GetSpectrumData(float* outData, uint32_t dataCount, int channelIndex = -1) const
		{
			if (m_Sound)
				return m_Sound->GetSpectrumData(outData, dataCount, channelIndex);
			return false;
		}

		// Sample rate of the audio file. Spectrum data is computed at `AudioEngine::GetSpectrumSampleRate()` instead
		float GetSampleRate() const
		{
			if (m_Sound)
				return m_Sound->GetSampleRate();
			
			return 0.f;
		}

		int GetChannelsCount() const
		{
			if (m_Sound)
				return m_Sound->GetChannelsCount();
			
			return 0;
		}

		void SetPosition(uint32_t ms)
		{
			if (m_Sound)
				m_Sound->SetPosition(ms);
		}
		uint32_t GetPosition()
		{
			return m_Sound ? m_Sound->GetPosition() : 0u;
		}

		void SetIs3D(bool bValue)
		{
			if (bValue == b3D)
				return;

			b3D = bValue;
			if (m_Sound)
			{
				const bool bPlaying = m_Sound->IsPlaying();
				const bool bPaused = m_Sound->IsPaused();
				uint32_t ms = m_Sound->GetPosition();

				if (b3D)
					m_Sound = Create3D();
				else
					m_Sound = Create2D();

				if (bPlaying)
				{
					m_Sound->Play();
				}
				else if (bPaused)
				{
					m_Sound->Play();
					m_Sound->SetPaused(true);
				}

				if (m_Sound->IsPlaying())
					m_Sound->SetPosition(ms);
			}
		}
		bool Is3D() const { return b3D; }

	private:
		void UpdateSoundPositionAndVelocity()
		{
			if (b3D && m_Sound)
			{
				if (bEnableDopplerEffect)
					Cast<Sound3D>(m_Sound)->SetWorldPositionAndVelocity(WorldTransform.Location, Parent.GetLinearVelocity());
				else
					Cast<Sound3D>(m_Sound)->SetWorldPositionAndVelocity(WorldTransform.Location, glm::vec3{ 0.f });
			}
		}

		Ref<Sound2D> Create2D()
		{
			return Sound2D::Create(m_AudioAsset->GetAudio(), GetSoundSettings());
		}

		Ref<Sound3D> Create3D()
		{
			Ref<Sound3D> sound = Sound3D::Create(m_AudioAsset->GetAudio(), WorldTransform.Location, RollOff, GetSoundSettings());
			sound->SetMinMaxDistance(MinDistance, MaxDistance);
			return sound;
		}

		SoundSettings GetSoundSettings() const
		{
			SoundSettings settings;
			settings.VolumeMultiplier = Volume;
			settings.Pan = Pan;
			settings.Pitch = Pitch;
			settings.LoopCount = LoopCount;
			settings.FFTSamples = FFTSamples;
			settings.FFTType = FFTType;
			settings.IsLooping = bLooping;
			settings.IsMuted = bMuted;
			settings.IsStreaming = bStreaming;
			settings.bEnableFFT = bEnableFFT;

			return settings;
		}
	
	protected:
		Ref<AssetAudio> m_AudioAsset;
		Ref<Sound> m_Sound;
		bool m_bPausedByProcessing = false;
		float Volume = 1.f;
		float Pitch = 1.f;
		float Pan = 0.f;
		int LoopCount = -1;
		uint32_t FFTSamples = 256;
		FFTWindowType FFTType = FFTWindowType::Rect;
		bool bLooping = false;
		bool bMuted = false;
		bool bStreaming = false;
		bool bEnableFFT = false;
		bool b3D = true;
		float MinDistance = 1.f;
		float MaxDistance = 10000.f;
		RollOffModel RollOff = RollOffModel::Default;
	public:
		bool bAutoplay = true;
		bool bEnableDopplerEffect = false;
	};

	class ReverbComponent : public SceneComponent
	{
	public:
		ReverbComponent(const Entity& entity) : SceneComponent(entity) { OnInit(); }
		ReverbComponent& operator=(const ReverbComponent& other)
		{
			if (this == &other)
				return *this;

			SceneComponent::operator=(other);
			m_bVisualize = other.m_bVisualize;
			if (other.m_Reverb)
				m_Reverb = Reverb3D::Create(other.m_Reverb);
			if (m_bVisualize)
				Parent.SignalComponentChanged<ReverbComponent>(Notification::OnDebugStateChanged);

			return *this;
		}

		ReverbComponent(const ReverbComponent&) = delete;
		ReverbComponent(ReverbComponent&&) noexcept = default;
		ReverbComponent& operator=(ReverbComponent&&) noexcept = default;

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			if (m_Reverb)
				m_Reverb->SetPosition(WorldTransform.Location);
			if (m_bVisualize)
				Parent.SignalComponentChanged<ReverbComponent>(Notification::OnDebugStateChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			if (m_Reverb)
				m_Reverb->SetPosition(WorldTransform.Location);
			if (m_bVisualize)
				Parent.SignalComponentChanged<ReverbComponent>(Notification::OnDebugStateChanged);
		}

		void SetPreset(ReverbPreset preset) { m_Reverb->SetPreset(preset); }
		void SetActive(bool bActive) { return m_Reverb->SetActive(bActive); }
		bool IsActive() const { return m_Reverb->IsActive();; }

		void SetMinDistance(float minDistance)
		{
			m_Reverb->SetMinDistance(minDistance);
			if (m_bVisualize)
				Parent.SignalComponentChanged<ReverbComponent>(Notification::OnDebugStateChanged);
		}

		void SetMaxDistance(float maxDistance)
		{
			m_Reverb->SetMaxDistance(maxDistance);
			
			if (m_bVisualize)
				Parent.SignalComponentChanged<ReverbComponent>(Notification::OnDebugStateChanged);
		}

		void SetMinMaxDistance(float minDistance, float maxDistance)
		{
			m_Reverb->SetMinMaxDistance(minDistance, maxDistance);
			if (m_bVisualize)
				Parent.SignalComponentChanged<ReverbComponent>(Notification::OnDebugStateChanged);
		}

		float GetMinDistance() const { return m_Reverb->GetMinDistance(); }
		float GetMaxDistance() const { return m_Reverb->GetMaxDistance(); }
		ReverbPreset GetPreset() const { return m_Reverb->GetPreset(); }

		const Ref<Reverb3D>& GetReverb() const { return m_Reverb; }

		void SetVisualizeRadiusEnabled(bool bEnable)
		{
			m_bVisualize = bEnable;
			Parent.SignalComponentChanged<ReverbComponent>(Notification::OnDebugStateChanged);
		}
		bool IsVisualizeRadiusEnabled() const { return m_bVisualize; }

	private:
		void OnInit()
		{
			m_Reverb->SetPosition(WorldTransform.Location);
		}

	private:
		Ref<Reverb3D> m_Reverb = Reverb3D::Create();
		bool m_bVisualize = false;
	};

	class ParticleSystemComponent : public SceneComponent
	{
	public:
		// Note: Scene is responsible for ParticleSystem creation/destruction when this component is being created/deleted
		ParticleSystemComponent(const Entity& entity) : SceneComponent(entity) { }
		~ParticleSystemComponent();

		ParticleSystemComponent& operator=(const ParticleSystemComponent& other);
		ParticleSystemComponent(const ParticleSystemComponent&) = delete;
		ParticleSystemComponent(ParticleSystemComponent&&) noexcept = default;
		ParticleSystemComponent& operator=(ParticleSystemComponent&&) noexcept = default;

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<ParticleSystemComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<ParticleSystemComponent>(Notification::OnTransformChanged);
		}

		void SetAsset(const Ref<AssetParticleSystem>& asset);

		const Ref<AssetParticleSystem>& GetAsset() const { return m_Asset; }

		void Spawn();
		void Destroy(bool bForceImmediateRemoval = false);
		void Update();
		void Restart(); // Kills all particles immediately and spawns the system again from the start

		const GUID& GetSystemID() const { return m_SystemID; }

		struct AnimData
		{
			SkeletalPose LastPose; // The final pose that was calculated during the last animation update
			float CurrentClipPlayTime = 0.f;
			float PrevClipPlayTime = 0.f;
			float PrevClipPlaybackSpeed = 1.f;
			Entity SrcOfLastPose = Entity::Null; // If valid, its skeletal mesh component last pose will be used instead
		};
		std::vector<AnimData> PerEmitterAnimData;

	private:
		void UpdatePerEmitterAnimData();

	private:
		Ref<AssetParticleSystem> m_Asset;
		GUID m_SystemID = {};
		bool bSpawned = false;

	public:
		bool bAutospawn = true;
	};

	class SceneSequenceComponent : public SceneComponent
	{
	public:
		SceneSequenceComponent(const Entity& entity) : SceneComponent(entity) {}
		~SceneSequenceComponent();

		SceneSequenceComponent(const SceneSequenceComponent&) = delete;
		SceneSequenceComponent(SceneSequenceComponent&&) noexcept = default;
		SceneSequenceComponent& operator=(SceneSequenceComponent&&) noexcept = default;

		SceneSequenceComponent& operator=(const SceneSequenceComponent& other);

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<SceneSequenceComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<SceneSequenceComponent>(Notification::OnTransformChanged);
		}

		void SetAsset(const Ref<AssetSceneSequence>& asset);
		const Ref<AssetSceneSequence>& GetAsset() const { return m_Player.GetAsset(); }

		void Play();
		void Pause();
		void Stop();

		bool IsPlaying() const { return m_Player.IsPlaying(); }
		bool IsStopped() const { return m_Player.IsStopped(); }

		float GetTime() const { return m_Player.GetTime(); }

		// Moves the playhead. Also refreshes the camera immediately when the sequence is
		// currently driving it, so scrubbing from a script looks right on the same frame.
		void SetTime(float time);

		float GetDuration() const { return m_Player.GetDuration(); }

		float GetPlayRate() const { return m_Player.GetPlayRate(); }
		void SetPlayRate(float rate) { m_Player.SetPlayRate(rate); }

		// Called by `Scene::UpdateSceneSequences` every frame
		void OnUpdate(Timestep ts);

		SceneSequencePlayer& GetPlayer() { return m_Player; }
		const SceneSequencePlayer& GetPlayer() const { return m_Player; }

		bool AllowedToDriveCamera() const { return bDriveCamera; }
		void SetDriveCameraAllowed(bool bAllowed);

		bool DoesOverrideLooping() const { return bOverrideLooping; }
		void SetOverrideLooping(bool bOverride);

		bool IsLoopingEnabled() const { return bLooping; };
		void SetLoopingEnabled(bool bEnable);

		void OnRemoved() override;

		bool IsOwningCamera() const;

	private:
		// Transform the sequence is evaluated relative to
		Transform GetBaseTransform() const
		{
			return bPlayInWorldSpace ? Transform{} : WorldTransform;
		}

		void ReleaseCameraOverride();

	private:
		SceneSequencePlayer m_Player;

		// Whether this sequence is allowed to take the scene camera over while playing
		bool bDriveCamera = true;

		// Overrides the asset's own loop flag when enabled
		bool bOverrideLooping = false;
		bool bLooping = false;

	public:
		bool bAutoPlay = false;

		// When true, keys are final world-space transforms: moving the component
		// doesn't affect the sequence. When false, keys are offsets from this component's world
		// transform, so the whole sequence moves with it
		bool bPlayInWorldSpace = true;

		// Draws the camera path in the editor viewport while this entity is in the scene
		bool bDrawPathInEditor = true;
	};

	class DecalComponent : public SceneComponent
	{
	public:
		DecalComponent(const Entity& entity) : SceneComponent(entity) {}
		COMPONENT_DEFAULTS(DecalComponent);

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			Parent.SignalComponentChanged<DecalComponent>(Notification::OnTransformChanged);
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			Parent.SignalComponentChanged<DecalComponent>(Notification::OnTransformChanged);
		}

		void SetMaterialAsset(const Ref<AssetMaterial>& material)
		{
			m_MaterialAsset = material;
			Parent.SignalComponentChanged<DecalComponent>(Notification::OnStateChanged);
		}

		void SetSortPriority(uint32_t sortPriority)
		{
			m_SortPriority = sortPriority;
			Parent.SignalComponentChanged<DecalComponent>(Notification::OnStateChanged);
		}

		void SetAdjustAspectRatioEnabled(bool bAdjustAspectRatio)
		{
			m_AdjustAspectRatio = bAdjustAspectRatio;
			Parent.SignalComponentChanged<DecalComponent>(Notification::OnStateChanged);
		}
		
		void SetVisible(bool bVisible)
		{
			m_bVisible = bVisible;
			Parent.SignalComponentChanged<DecalComponent>(Notification::OnStateChanged);
		}
		bool IsVisible() const { return m_bVisible; }

		const Ref<AssetMaterial>& GetMaterialAsset() const { return m_MaterialAsset; }
		uint32_t GetSortPriority() const { return m_SortPriority; }
		bool IsAdjustAspectRatioEnabled() const { return m_AdjustAspectRatio; }

	private:
		Ref<AssetMaterial> m_MaterialAsset;
		uint32_t m_SortPriority = 0u;
		bool m_AdjustAspectRatio = true;
		bool m_bVisible = true;
	};

	class NavigationMeshComponent : public SceneComponent
	{
	public:
		NavigationMeshComponent(const Entity& entity);

		NavigationMeshComponent& operator=(const NavigationMeshComponent& other);
		NavigationMeshComponent(const NavigationMeshComponent&) = delete;
		NavigationMeshComponent(NavigationMeshComponent&&) noexcept = default;
		NavigationMeshComponent& operator=(NavigationMeshComponent&&) noexcept = default;

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			OnChanged();
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			OnChanged();
		}

		void SetSettings(const AINavigation::MeshSettings& settings);
		void SetCrowdSettings(const AINavigation::CrowdSettings& settings);

		const AINavigation::MeshSettings& GetSettings() const { return m_Settings; }
		const AINavigation::CrowdSettings& GetCrowdSettings() const { return m_CrowdSettings; }

		uint32_t GetAgentTypeID() const { return m_AgentTypeID; }

		// Returns false and keeps the current type if the project doesn't have the type.
		// Rebuilds the nav mesh if it was built
		bool SetAgentTypeID(uint32_t agentTypeID);

		// Similar to `SetAgentTypeID()`, but on failure it falls back to another one
		void SetAgentTypeIDOrFallback(uint32_t agentTypeID);

		// Only one nav mesh component per agent type is active in a scene
		bool IsActive() const;

		bool ShouldAutoRebuild() const { return bAutoRebuild && m_bBuildRequested; }

		void GetNavMeshDebugDraw(duDebugDraw* debugDraw) const;
		const Ref<AINavigation::Mesh>& GetNavMesh() const { return m_NavMesh; }

	public:
		bool bAutoRebuild = false; // Rebuilds on changes if activated
		bool bDebugDraw = false;

	private:
		void OnChanged()
		{
			Parent.SignalComponentChanged<NavigationMeshComponent>(Notification::OnStateChanged);
		}

		void ChangeAgentType(uint32_t agentTypeID);

	private:
		AINavigation::MeshSettings m_Settings;
		AINavigation::CrowdSettings m_CrowdSettings;
		Ref<AINavigation::Mesh> m_NavMesh;
		uint32_t m_AgentTypeID = AINavigation::InvalidAgentTypeID;
		bool m_bBuildRequested = false; // Auto Rebuild only rebuilds nav meshes that were requested to be built

		// The scene builds & destroys nav meshes, since it manages the obstacles and the crowd agents of all of them
		friend class Scene;
		void Build();

		void ReleaseNavMesh() { m_NavMesh.reset(); }
		void DestroyNavMesh() { m_NavMesh.reset(); m_bBuildRequested = false; }
	};

	// Where areas overlap, the one with the higher priority wins.
	class NavigationAreaVolumeComponent : public SceneComponent
	{
	public:
		NavigationAreaVolumeComponent(const Entity& entity);

		NavigationAreaVolumeComponent& operator=(const NavigationAreaVolumeComponent& other);
		NavigationAreaVolumeComponent(const NavigationAreaVolumeComponent&) = delete;
		NavigationAreaVolumeComponent(NavigationAreaVolumeComponent&&) noexcept = default;
		NavigationAreaVolumeComponent& operator=(NavigationAreaVolumeComponent&&) noexcept = default;

		void SetWorldTransform(const Transform& worldTransform) override
		{
			SceneComponent::SetWorldTransform(worldTransform);
			OnChanged();
		}

		void SetRelativeTransform(const Transform& relativeTransform) override
		{
			SceneComponent::SetRelativeTransform(relativeTransform);
			OnChanged();
		}

		void SetAreaID(uint32_t areaID);
		uint32_t GetAreaID() const { return m_AreaID; }

		void SetHalfExtents(const glm::vec3& halfExtents);
		const glm::vec3& GetHalfExtents() const { return m_HalfExtents; }

		// If false, only the nav meshes of `GetAgentTypeIDs()` are affected
		void SetAffectsAllAgentTypes(bool bAll);
		bool AffectsAllAgentTypes() const { return m_bAllAgentTypes; }
		bool AffectsAgentType(uint32_t agentTypeID) const;

		void SetAgentTypeIDs(const std::vector<uint32_t>& agentTypeIDs);
		const std::vector<uint32_t>& GetAgentTypeIDs() const { return m_AgentTypeIDs; }

		AABB GetWorldBounds() const;
		AINavigation::AreaVolume GetAreaVolume() const;

		const std::optional<AABB>& GetLastBuildBounds() const { return m_LastBounds; }

	private:
		void OnChanged();

	private:
		std::vector<uint32_t> m_AgentTypeIDs;
		glm::vec3 m_HalfExtents = glm::vec3(0.5f);
		uint32_t m_AreaID = AINavigation::DefaultAreaID;
		bool m_bAllAgentTypes = true;
		std::optional<AABB> m_LastBounds;
	};

	class NavigationCrowdAgentComponent : public Component
	{
	public:
		NavigationCrowdAgentComponent(const Entity& entity) : Component(entity) {}

		NavigationCrowdAgentComponent& operator=(const NavigationCrowdAgentComponent& other);
		NavigationCrowdAgentComponent(const NavigationCrowdAgentComponent&) = delete;
		NavigationCrowdAgentComponent(NavigationCrowdAgentComponent&&) noexcept = default;
		NavigationCrowdAgentComponent& operator=(NavigationCrowdAgentComponent&&) noexcept = default;

		// Agents are controlled by the crowd system. But if teleportation is required,
		// this function can be used. It'll recreate an agent at a new location.
		// An entity moved by physics (a character controller or a dynamic rigid body) is moved along with it.
		void TeleportAgent(const glm::vec3& location);

		// The target is snapped to the nav mesh to the nearest point within `searchHalfExtents`.
		// If it's not set, the nav mesh's Search Extents are used.
		// Returns false if failed.
		bool SetMoveTarget(const glm::vec3& target, const std::optional<glm::vec3>& searchHalfExtents = {});
		void ResetMoveTarget();

		bool GetLocation(glm::vec3* outLocation) const;
		bool GetVelocity(glm::vec3* outVelocity) const; // How it moved. While root motion drives it, it's the entity's actual velocity

		// Where the crowd wants it to go, while `GetVelocity` reports the real movement.
		// While root motion drives it, the animation should follow it (for example, as the speed and the direction of an animation graph).
		// Use it for anything that should say "where to go".
		bool GetDesiredVelocity(glm::vec3* outVelocity) const;

		// True if the root motion of its entity's skeletal mesh moves it, instead of the crowd
		bool IsDrivenByRootMotion() const;

		MoveRequestState GetAgentTargetState() const;

		const AINavigation::AgentSettings& GetSettings() const { return m_Settings; }

		// Note: if the radius or the height changes and its agent type is Auto, it might move to another nav mesh
		void SetSettings(const AINavigation::AgentSettings& settings);

		uint32_t GetAgentTypeID() const { return m_AgentTypeID; }
		
		// If the project doesn't have the type, it's still set, so the agent doesn't move, and false is returned.
		bool SetAgentTypeID(uint32_t agentTypeID);

		// Null if the agent isn't valid
		const Ref<AINavigation::Mesh>& GetNavMesh() const;

		bool IsValid() const { return m_AgentIndex != -1; }

		// Returns false if the agent isn't valid or isn't on the nav mesh
		bool GetCurrentArea(uint32_t* outAreaID) const;

	public:
		// Turns the entity around the world up to where the crowd wants it to go.
		// For example, so that root motion moves it along its path
		bool bFaceMovementDirection = true;
		float TurnRate = 120.0f; // Degrees per second. 0 - it turns immediately

	private:
		bool CreateAgent(const glm::vec3& location);
		void RemoveAgent();
		friend class Scene;

		// Called before the physics update.
		// A character controller is moved with the agent's velocity, a dynamic rigid body gets its horizontal velocity,
		// and anything else is moved to the agent's location
		// Note: it isn't moved while root motion drives it
		void MoveEntity(Timestep ts);

		// Called after the physics update. Syncs the agent with the physics or with where root motion moved the entity
		void SyncFromEntity(Timestep ts);

		void FaceMovementDirection(Timestep ts);

	private:
		AINavigation::AgentSettings m_Settings{};
		glm::vec3 m_LastEntityLocation = glm::vec3(0.f);
		int m_AgentIndex = -1;
		uint32_t m_NavMeshSlot = ~0u;
		uint32_t m_AgentTypeID = AINavigation::AutoAgentTypeID;
	};

	// Perception for NPCs.
	// This component is used as a location source for perception checks (or a bone of the entity's skeletal mesh).
	// Note: it only sees entities with `AIPerceptionSourceComponent`.
	// Noises and damage are reported through C# API (AIPerception.ReportNoise and AIPerception.ReportDamage).
	// C# events are triggered for perception events (`Entity.OnPerceptionUpdated` and `Entity.OnPerceptionForgotten`).
	class AIPerceptionComponent : public SceneComponent
	{
	public:
		AIPerceptionComponent(const Entity& entity) : SceneComponent(entity) {}

		AIPerceptionComponent& operator=(const AIPerceptionComponent& other);
		AIPerceptionComponent(const AIPerceptionComponent&) = delete;
		AIPerceptionComponent(AIPerceptionComponent&&) noexcept = default;
		AIPerceptionComponent& operator=(AIPerceptionComponent&&) noexcept = default;

		const AIPerception::Settings& GetSettings() const { return m_Settings; }
		void SetSettings(const AIPerception::Settings& settings);

		// A bone of the entity's skeletal mesh to look from (for example, the head)
		const std::string& GetEyeBone() const { return m_EyeBone; }
		void SetEyeBone(const std::string& bone) { m_EyeBone = bone; }

		Transform GetEyeTransform() const;

		// Without events
		bool Forget(const GUID& target) { return Memory.Forget(target); }
		void ForgetAll() { Memory.ForgetAll(); }

	public:
		AIPerception::Memory Memory;
		std::vector<AIPerception::Event> PendingEvents;
		float SightTimer = -1.f; // Negative before the first one, which is at a random time, so that AIs don't check at the same time
		std::vector<AIPerception::DebugMarker> DebugMarkers;

	private:
		AIPerception::Settings m_Settings{};
		std::string m_EyeBone;
	};

	// Something that AIs can see. Hearing and damage don't need it
	class AIPerceptionSourceComponent : public Component
	{
	public:
		AIPerceptionSourceComponent(const Entity& entity) : Component(entity) {}
		COMPONENT_DEFAULTS(AIPerceptionSourceComponent);

		const AIPerception::SourceSettings& GetSettings() const { return m_Settings; }
		void SetSettings(const AIPerception::SourceSettings& settings) { m_Settings = settings; }

		// The point that AIs look at
		glm::vec3 GetSightPoint() const;

	private:
		AIPerception::SourceSettings m_Settings{};
	};
}
