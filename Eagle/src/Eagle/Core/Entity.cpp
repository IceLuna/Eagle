#include "egpch.h"

#include "Entity.h"
#include "Eagle/Components/Components.h"
#include "Eagle/Physics/PhysicsActor.h"
#include "Eagle/Physics/PhysicsRagdollActor.h"

namespace Eagle
{
	Entity Entity::Null = Entity();

	static Transform ToWorldTransform(const Transform& parentTransform, const Transform& relativeTransform, TransformInheritFlag flags)
	{
		const bool bInheritRotation = HasFlags(flags, TransformInheritFlag::Rotation);
		const bool bInheritScale = HasFlags(flags, TransformInheritFlag::Scale);

		Transform result;
		result.Rotation = bInheritRotation ? parentTransform.Rotation * relativeTransform.Rotation : relativeTransform.Rotation;
		result.Scale3D = bInheritScale ? parentTransform.Scale3D * relativeTransform.Scale3D : relativeTransform.Scale3D;

		if (HasFlags(flags, TransformInheritFlag::Location))
		{
			glm::vec3 offset = bInheritScale ? relativeTransform.Location * parentTransform.Scale3D : relativeTransform.Location;
			if (bInheritRotation)
				offset = parentTransform.Rotation.GetQuat() * offset;
			result.Location = parentTransform.Location + offset;
		}
		else
		{
			result.Location = relativeTransform.Location;
		}

		return result;
	}

	static Transform ToRelativeTransform(const Transform& parentTransform, const Transform& worldTransform, TransformInheritFlag flags)
	{
		const bool bInheritRotation = HasFlags(flags, TransformInheritFlag::Rotation);
		const bool bInheritScale = HasFlags(flags, TransformInheritFlag::Scale);
		const Rotator inverseParentRotation = parentTransform.Rotation.Conjugate();

		Transform result;
		result.Rotation = bInheritRotation ? inverseParentRotation * worldTransform.Rotation : worldTransform.Rotation;
		result.Scale3D = bInheritScale ? worldTransform.Scale3D / parentTransform.Scale3D : worldTransform.Scale3D;

		if (HasFlags(flags, TransformInheritFlag::Location))
		{
			glm::vec3 offset = worldTransform.Location - parentTransform.Location;
			if (bInheritRotation)
				offset = inverseParentRotation.GetQuat() * offset;
			if (bInheritScale)
				offset /= parentTransform.Scale3D;
			result.Location = offset;
		}
		else
		{
			result.Location = worldTransform.Location;
		}

		return result;
	}

	void Entity::SetParent(Entity parent, const std::string& boneName)
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		auto& ownershipComponent = GetComponent<OwnershipComponent>();

		if (ownershipComponent.EntityParent)
			ownershipComponent.EntityParent.RemoveChildren(*this);

		ownershipComponent.EntityParent = parent;

		auto& transformComponent = GetComponent<TransformComponent>();
		if (parent)
		{
			SetBoneAttachment(boneName);

			parent.AddChildren(*this);
			SetWorldTransform(GetWorldTransform());
		}
		else
		{
			// Without a parent, there's no bone to follow
			SetBoneAttachment({});
			transformComponent.RelativeTransform = transformComponent.WorldTransform;
		}
	}

	Entity Entity::GetParent()
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		return GetComponent<OwnershipComponent>().EntityParent;
	}

	const Entity Entity::GetParent() const
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		return GetComponent<OwnershipComponent>().EntityParent;
	}

	void Entity::NotifyAllChildren(Notification notification, PhysicsMove physicsMove)
	{
		auto& children = GetComponent<OwnershipComponent>().Children;

		// If the physics moved this entity, children's physics is teleported along
		const PhysicsMove childPhysicsMove = physicsMove == PhysicsMove::Skip ? PhysicsMove::Teleport : physicsMove;

		// Notify components before the children, because an attached entity might follow a bone, so its transform must be up to date
		ComponentsNotificationSystem::Notify(*this, Notification::OnParentTransformChanged);

		// Notify Entity-childs
		for (auto& child : children)
		{
			if (notification == Notification::OnParentTransformChanged)
				child.SetRelativeTransform(child.GetRelativeTransform(), childPhysicsMove);
			else
				child.OnNotify(notification);
		}
	}

	void Entity::AddChildren(Entity child)
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		GetComponent<OwnershipComponent>().Children.push_back(child);
	}

	void Entity::RemoveChildren(Entity child)
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		auto& oc = GetComponent<OwnershipComponent>();
		auto it = std::find(oc.Children.begin(), oc.Children.end(), child);
		if (it != oc.Children.end())
		{
			oc.Children.erase(it);
		}
	}

	void Entity::TriggerAnimationEvent(const std::string& name, float time) const
	{
		if (HasComponent<ScriptComponent>() == false)
			return;

		ScriptEngine::OnAnimationEventEntity(*this, name, time);
	}

	void Entity::TriggerSequenceEvent(const std::string& name, float time) const
	{
		if (HasComponent<ScriptComponent>() == false)
			return;

		ScriptEngine::OnSequenceEventEntity(*this, name, time);
	}

	const std::vector<Entity>& Entity::GetChildren() const
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		return GetComponent<OwnershipComponent>().Children;
	}

	const Transform& Entity::GetWorldTransform() const
	{
		return GetComponent<TransformComponent>().WorldTransform;
	}

	void Entity::SetParentBone(const std::string& boneName)
	{
		if (GetParentBone() == boneName)
			return;

		if (!HasParent())
		{
			if (!boneName.empty())
				EG_CORE_WARN("Couldn't attach '{}' to bone '{}'. It has no parent", GetName(), boneName);
			return;
		}

		const Transform worldTransform = GetWorldTransform();
		SetBoneAttachment(boneName);
		SetWorldTransform(worldTransform);
	}

	void Entity::SetBoneAttachment(const std::string& boneName)
	{
		if (boneName.empty())
		{
			if (HasComponent<BoneAttachmentComponent>())
				RemoveComponent<BoneAttachmentComponent>();
		}
		else if (HasComponent<BoneAttachmentComponent>())
		{
			GetComponent<BoneAttachmentComponent>().Bone = boneName;
		}
		else
		{
			std::string bone = boneName; // Intentional copy since it may be another entity's bone, which can move it in memory when adding a component
			AddComponent<BoneAttachmentComponent>().Bone = std::move(bone);
		}
	}

	const std::string& Entity::GetParentBone() const
	{
		static const std::string s_NoBone;
		return HasComponent<BoneAttachmentComponent>() ? GetComponent<BoneAttachmentComponent>().Bone : s_NoBone;
	}

	void Entity::SetInheritFlags(TransformInheritFlag flags)
	{
		auto& ownershipComponent = GetComponent<OwnershipComponent>();
		if (ownershipComponent.InheritFlags == flags)
			return;

		ownershipComponent.InheritFlags = flags;
		if (HasParent())
			SetWorldTransform(GetWorldTransform());
	}

	TransformInheritFlag Entity::GetInheritFlags() const
	{
		return GetComponent<OwnershipComponent>().InheritFlags;
	}

	bool Entity::IsAttachedToBone() const
	{
		return HasComponent<BoneAttachmentComponent>();
	}

	bool Entity::IsFollowingBone() const
	{
		for (Entity entity = *this; entity; entity = entity.GetParent())
			if (entity.IsAttachedToBone())
				return true;

		return false;
	}

	Transform Entity::GetParentAttachmentTransform() const
	{
		const Entity parent = GetParent();
		if (HasComponent<BoneAttachmentComponent>() && parent.HasComponent<SkeletalMeshComponent>())
		{
			Transform boneTransform;
			if (parent.GetComponent<SkeletalMeshComponent>().TryGetBoneWorldTransform(GetComponent<BoneAttachmentComponent>().Bone, &boneTransform))
				return boneTransform;
		}

		return parent.GetWorldTransform();
	}

	void Entity::SetWorldTransform(const Transform& worldTransform, PhysicsMove physicsMove)
	{
		auto& transformComponent = GetComponent<TransformComponent>();
		const Transform oldWorldTransform = transformComponent.WorldTransform;
		if (HasParent())
		{
			const Transform parentTransform = GetParentAttachmentTransform();
			transformComponent.WorldTransform = worldTransform;
			transformComponent.RelativeTransform = ToRelativeTransform(parentTransform, worldTransform, GetInheritFlags());
		}
		else
		{
			transformComponent.WorldTransform = worldTransform;
			transformComponent.RelativeTransform = worldTransform;
		}

		UpdatePhysicsTransform(oldWorldTransform, physicsMove);
		NotifyAllChildren(Notification::OnParentTransformChanged, physicsMove);

#if EG_DEBUG
		EG_CORE_ASSERT(!glm::any(glm::isnan(transformComponent.WorldTransform.Location)));
		EG_CORE_ASSERT(!glm::any(glm::isnan(transformComponent.WorldTransform.Rotation.GetQuat())));
		EG_CORE_ASSERT(!glm::any(glm::isnan(transformComponent.WorldTransform.Scale3D)));
#endif
	}

	void Entity::SetWorldLocation(const glm::vec3& worldLocation, PhysicsMove physicsMove)
	{
		Transform transform = GetComponent<TransformComponent>().WorldTransform;
		transform.Location = worldLocation;
		SetWorldTransform(transform, physicsMove);
	}

	const glm::vec3& Entity::GetWorldLocation() const
	{
		return GetComponent<TransformComponent>().WorldTransform.Location;
	}

	void Entity::SetWorldRotation(const Rotator& worldRotation, PhysicsMove physicsMove)
	{
		Transform transform = GetComponent<TransformComponent>().WorldTransform;
		transform.Rotation = worldRotation;
		SetWorldTransform(transform, physicsMove);
	}

	const Rotator& Entity::GetWorldRotation() const
	{
		return GetComponent<TransformComponent>().WorldTransform.Rotation;
	}

	void Entity::SetWorldScale(const glm::vec3& worldScale, PhysicsMove physicsMove)
	{
		Transform transform = GetComponent<TransformComponent>().WorldTransform;
		transform.Scale3D = worldScale;
		SetWorldTransform(transform, physicsMove);
	}

	const glm::vec3& Entity::GetWorldScale() const
	{
		return GetComponent<TransformComponent>().WorldTransform.Scale3D;
	}

	void Entity::SetRelativeLocation(const glm::vec3& relativeLocation, PhysicsMove physicsMove)
	{
		Transform transform = GetComponent<TransformComponent>().RelativeTransform;
		transform.Location = relativeLocation;
		SetRelativeTransform(transform, physicsMove);
	}

	const glm::vec3& Entity::GetRelativeLocation() const
	{
		return GetComponent<TransformComponent>().RelativeTransform.Location;
	}

	void Entity::SetRelativeRotation(const Rotator& relativeRotation, PhysicsMove physicsMove)
	{
		Transform transform = GetComponent<TransformComponent>().RelativeTransform;
		transform.Rotation = relativeRotation;
		SetRelativeTransform(transform, physicsMove);
	}

	const Rotator& Entity::GetRelativeRotation() const
	{
		return GetComponent<TransformComponent>().RelativeTransform.Rotation;
	}

	void Entity::SetRelativeScale(const glm::vec3& relativeScale, PhysicsMove physicsMove)
	{
		Transform transform = GetComponent<TransformComponent>().RelativeTransform;
		transform.Scale3D = relativeScale;
		SetRelativeTransform(transform, physicsMove);
	}

	const glm::vec3& Entity::GetRelativeScale() const
	{
		return GetComponent<TransformComponent>().RelativeTransform.Scale3D;
	}

	const Transform& Entity::GetRelativeTransform() const
	{
		return GetComponent<TransformComponent>().RelativeTransform;
	}

	void Entity::SetLinearVelocity(const glm::vec3& velocity)
	{
		if (auto actor = GetPhysicsActor())
			return actor->SetLinearVelocity(velocity);
	}

	glm::vec3 Entity::GetLinearVelocity() const
	{
		if (auto actor = GetPhysicsActor())
			return actor->GetLinearVelocity();
		return glm::vec3(0.f);
	}

	void Entity::SetAngularVelocity(const glm::vec3& velocity)
	{
		if (auto actor = GetPhysicsActor())
			return actor->SetAngularVelocity(velocity);
	}

	glm::vec3 Entity::GetAngularVelocity() const
	{
		if (auto actor = GetPhysicsActor())
			return actor->GetAngularVelocity();
		return glm::vec3(0.f);
	}

	void Entity::SetRelativeTransform(const Transform& relativeTransform, PhysicsMove physicsMove)
	{
		if (HasParent())
		{
			auto& transformComponent = GetComponent<TransformComponent>();
			const Transform oldWorldTransform = transformComponent.WorldTransform;

			const Transform parentTransform = GetParentAttachmentTransform();
			transformComponent.RelativeTransform = relativeTransform;
			transformComponent.WorldTransform = ToWorldTransform(parentTransform, relativeTransform, GetInheritFlags());

			UpdatePhysicsTransform(oldWorldTransform, physicsMove);
			NotifyAllChildren(Notification::OnParentTransformChanged, physicsMove);
		}
		else
		{
			SetWorldTransform(relativeTransform, physicsMove);
		}
	}

	void Entity::UpdatePhysicsTransform(const Transform& oldWorldTransform, PhysicsMove physicsMove)
	{
		if (physicsMove == PhysicsMove::Skip)
			return;

		const Transform& worldTransform = GetComponent<TransformComponent>().WorldTransform;
		if (const auto& physicsActor = GetPhysicsActor())
			physicsActor->SetTransform(worldTransform, physicsMove);

		// A ragdoll isn't attached to the entity, so it's teleported separately
		if (physicsMove != PhysicsMove::Move && HasComponent<SkeletalMeshComponent>())
		{
			if (const auto& ragdoll = GetComponent<SkeletalMeshComponent>().GetRagdollActor())
			{
				const bool bResetVelocity = physicsMove == PhysicsMove::Reset;
				ragdoll->Teleport(oldWorldTransform, worldTransform, bResetVelocity);
			}
		}
	}

	bool Entity::HasParent() const
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		return GetComponent<OwnershipComponent>().EntityParent;
	}

	bool Entity::HasChildren() const
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");

		return GetComponent<OwnershipComponent>().Children.size();
	}

	bool Entity::IsParentOf(const Entity& entity) const
	{
		EG_CORE_ASSERT(m_Scene, "Invalid Entity");
		if (entity.GetParent() == (*this))
			return true;

		const auto& children = GetChildren();
		for (auto& child : children)
		{
			if (child.IsParentOf(entity))
				return true;
		}
		return false;
	}

	std::vector<Entity> Entity::GetTopmostEntities(const std::vector<Entity>& entities)
	{
		std::vector<Entity> result;
		result.reserve(entities.size());
		for (const Entity& entity : entities)
		{
			const bool bParentListed = std::any_of(entities.begin(), entities.end(), [&entity](const Entity& other) { return other != entity && other.IsParentOf(entity); });
			if (!bParentListed)
				result.push_back(entity);
		}

		return result;
	}

	bool Entity::IsValid() const
	{
		return m_Scene && m_Scene->m_Registry.valid(m_Entity);
	}

	const GUID& Entity::GetGUID() const
	{
		return GetComponent<IDComponent>().ID;
	}

	void Entity::SetName(const std::string& name)
	{
		GetComponent<EntitySceneNameComponent>().SetName(name);
	}

	const std::string& Entity::GetName() const
	{
		return GetComponent<EntitySceneNameComponent>().GetName();
	}

	void Entity::OnNotify(Notification notification)
	{
		if (notification == Notification::OnParentTransformChanged)
		{
			SetRelativeTransform(GetRelativeTransform());
		}
	}

	EntityMovement Entity::GetMovement()
	{
		if (HasComponent<CharacterControllerComponent>())
			return EntityMovement::CharacterController;

		if (HasComponent<RigidBodyComponent>())
		{
			const auto& rigidBody = GetComponent<RigidBodyComponent>();
			if (rigidBody.GetBodyType() == PhysicsBodyType::Dynamic && !rigidBody.IsKinematic() && rigidBody.GetPhysicsActor())
				return EntityMovement::DynamicRigidBody;
		}

		return EntityMovement::Location;
	}
}
