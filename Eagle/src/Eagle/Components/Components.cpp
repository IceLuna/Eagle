#include "egpch.h"
#include "Components.h"

#include "Eagle/Classes/SkeletalMesh.h"
#include "Eagle/Animation/AnimationGraph.h"
#include "Eagle/Animation/AnimationSystem.h"
#include "Eagle/Physics/PhysicsActor.h"
#include "Eagle/Physics/PhysicsRagdollActor.h"
#include "Eagle/Physics/PhysicsShapes.h"
#include "Eagle/Physics/PhysicsScene.h"
#include "Eagle/Physics/PhysicsCharacterController.h"
#include "Eagle/Core/Project.h"

namespace Eagle
{
	namespace Utils
	{
		// True if found
		static bool GetBoneWorldTransform(const SkeletalPose& pose, const BoneNode& node, const glm::mat4& parentTransform, const std::string_view targetBoneName, Transform* outTransform)
		{
			glm::mat4 globalTransformation;
			if (auto it = pose.FindBone(node.GetNameHash()); it != pose.Bones.end())
			{
				const auto& bone = it->second;
				const glm::mat4 boneTransform = Math::ToTransformMatrix(bone);
				globalTransformation = parentTransform * boneTransform;
			}
			else
				globalTransformation = parentTransform * node.Transformation;

			if (node.GetName() == targetBoneName)
			{
				*outTransform = Math::DecomposeTransformMatrix(globalTransformation);
				return true;
			}

			for (auto& child : node.Children)
				if (GetBoneWorldTransform(pose, child, globalTransformation, targetBoneName, outTransform))
					return true;

			return false;
		}

		static bool GetBoneWorldTransform_Ragdoll(const SkeletalPose& pose, const BoneNode& node, const glm::mat4& worldTransform, const glm::mat4& parentTransform, const std::string_view targetBoneName, Transform* outTransform)
		{
			glm::mat4 globalTransformation;
			if (auto it = pose.FindBone(node.GetNameHash()); it != pose.Bones.end())
			{
				const auto& bone = it->second;
				const glm::mat4 boneTransform = Math::ToTransformMatrix(bone);
				// If a ragdoll, then it's already a global transform
				globalTransformation = boneTransform;
			}
			else
				globalTransformation = parentTransform * node.Transformation;

			if (node.GetName() == targetBoneName)
			{
				*outTransform = Math::DecomposeTransformMatrix(worldTransform * globalTransformation);
				return true;
			}

			for (auto& child : node.Children)
				if (GetBoneWorldTransform_Ragdoll(pose, child, worldTransform, globalTransformation, targetBoneName, outTransform))
					return true;

			return false;
		}

		// True if found
		static bool HasBone(const BoneNode& node, const std::string_view targetBoneName)
		{
			const std::string& nodeName = node.GetName();
			if (nodeName == targetBoneName)
			{
				return true;
			}

			for (const auto& child : node.Children)
			{
				if (HasBone(child, targetBoneName))
					return true;
			}

			return false;
		}

		static float ClampToClipDuration(const Ref<AssetAnimation>& animation, float time)
		{
			if (animation && animation->GetAnimation())
				return glm::clamp(time, 0.f, animation->GetAnimation()->Duration);
			return glm::max(time, 0.f);
		}
	}

	namespace ObstacleUtils
	{
		// Detour obstacles are upright (cylinders, and boxes that can only be rotated around Y)
		struct UprightBox
		{
			glm::vec3 HalfExtents = glm::vec3(0.f);
			float Yaw = 0.f; // Radians, around Y. Same convention as glm (and Detour's `addBoxObstacle`)
		};

		// Yaw that turns the X axis to the direction of `v` projected on the XZ plane
		static float YawOf(const glm::vec3& v)
		{
			return std::atan2(-v.z, v.x);
		}

		// Finds the smallest upright box around a box with the given rotation and half extents.
		// For a box that's only rotated around Y, it's the box itself
		static UprightBox GetUprightBoxAround(const glm::quat& rotation, const glm::vec3& halfExtents)
		{
			const glm::vec3 axes[3] =
			{
				rotation * glm::vec3(halfExtents.x, 0.f, 0.f),
				rotation * glm::vec3(0.f, halfExtents.y, 0.f),
				rotation * glm::vec3(0.f, 0.f, halfExtents.z)
			};

			UprightBox result;
			result.HalfExtents.y = glm::abs(axes[0].y) + glm::abs(axes[1].y) + glm::abs(axes[2].y);

			// Try aligning the upright box with each of the box's axes (projected on XZ) and keep the smallest footprint
			float bestArea = std::numeric_limits<float>::max();
			for (const glm::vec3& candidate : axes)
			{
				if (candidate.x * candidate.x + candidate.z * candidate.z < 1e-12f)
					continue; // Vertical axis or zero extent

				const float yaw = YawOf(candidate);
				const glm::vec3 boxX = glm::vec3(std::cos(yaw), 0.f, -std::sin(yaw)); // Upright box's X axis
				const glm::vec3 boxZ = glm::vec3(std::sin(yaw), 0.f, std::cos(yaw));  // Upright box's Z axis

				float hx = 0.f, hz = 0.f;
				for (const glm::vec3& axis : axes)
				{
					hx += glm::abs(glm::dot(axis, boxX));
					hz += glm::abs(glm::dot(axis, boxZ));
				}

				const float area = hx * hz;
				if (area < bestArea)
				{
					bestArea = area;
					result.HalfExtents.x = hx;
					result.HalfExtents.z = hz;
					result.Yaw = yaw;
				}
			}

			if (bestArea == std::numeric_limits<float>::max())
			{
				// Degenerate box. Use its axis aligned bounds
				result.HalfExtents.x = glm::abs(axes[0].x) + glm::abs(axes[1].x) + glm::abs(axes[2].x);
				result.HalfExtents.z = glm::abs(axes[0].z) + glm::abs(axes[1].z) + glm::abs(axes[2].z);
				result.Yaw = 0.f;
			}

			return result;
		}

		// Half extents of the axis aligned bounds of a rotated box
		static glm::vec3 GetRotatedBoxExtents(const glm::quat& rotation, const glm::vec3& halfExtents)
		{
			const glm::mat3 m = glm::mat3_cast(rotation);
			return glm::abs(m[0]) * halfExtents.x + glm::abs(m[1]) * halfExtents.y + glm::abs(m[2]) * halfExtents.z;
		}
	}

	void RigidBodyComponent::SetBodyType(PhysicsBodyType type)
	{
		m_BodyType = type;

		if (const auto& actor = Parent.GetPhysicsActor())
		{
			if (Parent.HasComponent<BoxColliderComponent>())
				Parent.GetComponent<BoxColliderComponent>().OnRemoved();
			if (Parent.HasComponent<SphereColliderComponent>())
				Parent.GetComponent<SphereColliderComponent>().OnRemoved();
			if (Parent.HasComponent<CapsuleColliderComponent>())
				Parent.GetComponent<CapsuleColliderComponent>().OnRemoved();
			if (Parent.HasComponent<MeshColliderComponent>())
				Parent.GetComponent<MeshColliderComponent>().OnRemoved();

			Parent.GetScene()->GetPhysicsScene()->RemovePhysicsActor(actor);
			
			// Recreate actor and colliders
			Parent.GetScene()->GetPhysicsScene()->CreatePhysicsActor(Parent);
			if (Parent.HasComponent<BoxColliderComponent>())
				Parent.GetComponent<BoxColliderComponent>().OnInit();
			if (Parent.HasComponent<SphereColliderComponent>())
				Parent.GetComponent<SphereColliderComponent>().OnInit();
			if (Parent.HasComponent<CapsuleColliderComponent>())
				Parent.GetComponent<CapsuleColliderComponent>().OnInit();
			if (Parent.HasComponent<MeshColliderComponent>())
				Parent.GetComponent<MeshColliderComponent>().OnInit();

			Parent.GetScene()->RebuildNavMeshes();
		}
	}

	void RigidBodyComponent::SetCollisionDetectionType(CollisionDetectionType type)
	{
		m_CollisionDetection = type;
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetCollisionDetectionType(m_CollisionDetection);
	}

	void RigidBodyComponent::SetPositionSolverIterations(uint32_t iterations)
	{
		PositionSolverIterations = std::clamp(iterations, PhysicsSettings::MinPositionSolverIterations, PhysicsSettings::MaxPositionSolverIterations);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetPositionSolverIterations(PositionSolverIterations);
	}

	void RigidBodyComponent::SetVelocitySolverIterations(uint32_t iterations)
	{
		VelocitySolverIterations = std::clamp(iterations, PhysicsSettings::MinVelocitySolverIterations, PhysicsSettings::MaxVelocitySolverIterations);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetVelocitySolverIterations(VelocitySolverIterations);
	}

	void RigidBodyComponent::SetMass(float mass)
	{
		Mass = std::max(0.f, mass);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetMass(Mass);
	}

	void RigidBodyComponent::SetCenterOfMass(const glm::vec3& location)
	{
		CenterOfMass = location;
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetCenterOfMass(CenterOfMass);
	}

	void RigidBodyComponent::SetLinearDamping(float linearDamping)
	{
		LinearDamping = std::max(0.f, linearDamping);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetLinearDamping(LinearDamping);
	}

	void RigidBodyComponent::SetAngularDamping(float angularDamping)
	{
		AngularDamping = std::max(0.f, angularDamping);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetAngularDamping(AngularDamping);
	}

	void RigidBodyComponent::SetEnableGravity(bool bEnable)
	{
		bEnableGravity = bEnable;
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetGravityEnabled(bEnable);
	}

	void RigidBodyComponent::SetIsKinematic(bool bKinematic)
	{
		this->bKinematic = bKinematic;
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetKinematic(bKinematic);
	}

	void RigidBodyComponent::WakeUp()
	{
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->WakeUp();
	}

	void RigidBodyComponent::SetMaxLinearVelocity(float velocity)
	{
		MaxLinearVelocity = glm::max(0.f, velocity);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetMaxLinearVelocity(MaxLinearVelocity);
	}

	void RigidBodyComponent::SetMaxAngularVelocity(float velocity)
	{
		MaxAngularVelocity = glm::max(0.f, velocity);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetMaxAngularVelocity(MaxAngularVelocity);
	}

	void RigidBodyComponent::SetLockFlag(ActorLockFlag flag, bool value)
	{
		SetFlag(m_LockFlags, flag, value);
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetLockFlag(m_LockFlags);
	}

	void RigidBodyComponent::SetLockFlag(ActorLockFlag flag)
	{
		m_LockFlags = flag;
		if (const auto& actor = Parent.GetPhysicsActor())
			actor->SetLockFlag(m_LockFlags);
	}

	CharacterControllerComponent::CharacterControllerComponent(const Entity& entity)
		: SceneComponent(entity)
	{
		m_Controller = MakeRef<PhysicsCharacterController>(*this);
	}

	CharacterControllerComponent& CharacterControllerComponent::operator=(const CharacterControllerComponent& other)
	{
		if (this == &other)
			return *this;

		SetSlopeLimit(other.GetSlopeLimit());
		SetContactOffset(other.GetContactOffset());
		SetStepOffset(other.GetStepOffset());
		SetPhysicsMaterialAsset(other.GetPhysicsMaterialAsset());
		SetShapeType(other.GetShapeType());
		SetCapsuleRadius(other.GetCapsuleRadius());
		SetCapsuleHeight(other.GetCapsuleHeight());
		SetBoxSize(other.GetBoxSize());
		SetCapsuleClimbingMode(other.GetCapsuleClimbingMode());
		SetCollisionGroup(other.GetCollisionGroup());
		SetInteractingCollisionGroup(other.GetInteractingCollisionGroup());
		SetShowCollision(other.IsCollisionVisible());
		SetDoesCollideWithOtherControllers(other.DoesCollideWithOtherControllers());
		SetControllerUpDirection(other.GetControllerUpDirection());
		bMoveWholeEntity = other.bMoveWholeEntity;
		bUseFootLocation = other.bUseFootLocation;
		bApplyGravity = other.bApplyGravity;

		// Needs to be last because other function calls can adjust the location,
		// but we want it to match exactly
		SceneComponent::operator=(other);
		UpdateTransform(false);

		return *this;
	}

	CharacterControllerCollisionFlags CharacterControllerComponent::Move(const glm::vec3& disp, float minDist, float elapsedTime)
	{
		auto result = m_Controller->Move(disp, minDist, elapsedTime);
		SyncEntityFromController();
		return result;
	}

	void CharacterControllerComponent::SyncEntityFromController()
	{
		bCurrentlyMoving = true;
		const glm::vec3 location = bUseFootLocation ? m_Controller->GetFootWorldLocation() : m_Controller->GetWorldLocation();
		if (bMoveWholeEntity)
		{
			Parent.SetWorldLocation(location - RelativeTransform.Location, PhysicsMove::Move);
		}
		else
		{
			Transform tr = GetWorldTransform();
			tr.Location = location;
			SetWorldTransform(tr);
		}
		bCurrentlyMoving = false;
	}

	void CharacterControllerComponent::SetSlopeLimit(float degrees)
	{
		m_Controller->SetSlopeLimit(degrees);
	}

	float CharacterControllerComponent::GetSlopeLimit() const
	{
		return m_Controller->GetSlopeLimit();
	}

	void CharacterControllerComponent::SetContactOffset(float contactOffset)
	{
		m_Controller->SetContactOffset(contactOffset);
	}

	float CharacterControllerComponent::GetContactOffset() const
	{
		return m_Controller->GetContactOffset();
	}

	void CharacterControllerComponent::SetStepOffset(float stepOffset)
	{
		m_Controller->SetStepOffset(stepOffset);
	}

	float CharacterControllerComponent::GetStepOffset() const
	{
		return m_Controller->GetStepOffset();
	}

	void CharacterControllerComponent::SetPhysicsMaterialAsset(const Ref<AssetPhysicsMaterial>& material)
	{
		m_Controller->SetPhysicsMaterialAsset(material);
	}

	const Ref<AssetPhysicsMaterial>& CharacterControllerComponent::GetPhysicsMaterialAsset() const
	{
		return m_Controller->GetPhysicsMaterialAsset();
	}

	void CharacterControllerComponent::SetShapeType(CharacterControllerShape shape)
	{
		m_Controller->SetShapeType(shape);
	}

	CharacterControllerShape CharacterControllerComponent::GetShapeType() const
	{
		return m_Controller->GetShapeType();
	}

	void CharacterControllerComponent::SetCapsuleClimbingMode(CapsuleClimbingMode mode)
	{
		m_Controller->SetCapsuleClimbingMode(mode);
	}

	CapsuleClimbingMode CharacterControllerComponent::GetCapsuleClimbingMode() const
	{
		return m_Controller->GetCapsuleClimbingMode();
	}

	void CharacterControllerComponent::SetCapsuleRadius(float radius)
	{
		m_Radius = radius;
		m_Controller->SetCapsuleRadius(GetScaledCapsuleRadius());
	}

	void CharacterControllerComponent::SetCapsuleHeight(float height)
	{
		m_Height = height;
		m_Controller->SetCapsuleHeight(GetScaledCapsuleHeight());

		// Controller can change the position, update it
		Transform transform = WorldTransform;
		transform.Location = m_Controller->GetWorldLocation();
		SetWorldTransform(transform);
	}

	void CharacterControllerComponent::SetBoxSize(const glm::vec3& size)
	{
		m_Size = size;
		m_Controller->SetBoxHalfExtent(GetScaledBoxSize() * 0.5f);

		// Controller can change the position, update it
		Transform transform = WorldTransform;
		transform.Location = m_Controller->GetWorldLocation();
		SetWorldTransform(transform);
	}

	void CharacterControllerComponent::SetWorldTransform(const Transform& worldTransform)
	{
		// Rotation is not supported.
		Transform tr = worldTransform;
		tr.Rotation = Rotator{};

		const bool bTransformChanged = tr != WorldTransform;

		// Same as SceneComponent::SetWorldTransform, but it ignores rotations
		{
			const auto& parentWorldTransform = Parent.GetWorldTransform();
			WorldTransform = tr;

			RelativeTransform.Location = WorldTransform.Location - parentWorldTransform.Location;
			RelativeTransform.Scale3D = WorldTransform.Scale3D / parentWorldTransform.Scale3D;

			RelativeTransform.Location /= parentWorldTransform.Scale3D; // Undo parent's scaling
		}

		if (bTransformChanged)
			UpdateTransform(bUseFootLocation);
	}

	void CharacterControllerComponent::SetRelativeTransform(const Transform& relativeTransform)
	{
		// Rotation is not supported.
		Transform tr = relativeTransform;
		tr.Rotation = Rotator{};

		const Transform trBefore = WorldTransform.Location;

		glm::vec3 rotated;
		// Same as SceneComponent::SetRelativeTransform, but it ignores rotations
		{
			const auto& parentWorldTransform = Parent.GetWorldTransform();
			RelativeTransform = tr;

			WorldTransform.Scale3D = parentWorldTransform.Scale3D * RelativeTransform.Scale3D;

			rotated = (RelativeTransform.Location * parentWorldTransform.Scale3D);
			WorldTransform.Location = parentWorldTransform.Location + rotated;
		}
		const bool bTransformChanged = trBefore != WorldTransform;

		if (bTransformChanged)
		{
			UpdateTransform(bUseFootLocation);
		}
	}

	glm::vec3 CharacterControllerComponent::GetControllerWorldLocation() const
	{
		return m_Controller->GetWorldLocation();
	}

	glm::vec3 CharacterControllerComponent::GetControllerFootWorldLocation() const
	{
		return m_Controller->GetFootWorldLocation();
	}

	void CharacterControllerComponent::UpdateTransform(bool bUseFoot)
	{
		// Hacky way to prevent controller affecting itself
		if (bCurrentlyMoving)
			return;

		m_Controller->SetBoxHalfExtent(GetScaledBoxSize() * 0.5f);
		m_Controller->SetCapsuleRadius(GetScaledCapsuleRadius());
		m_Controller->SetCapsuleHeight(GetScaledCapsuleHeight());
		if (bUseFoot)
		{
			m_Controller->SetFootWorldLocation(WorldTransform.Location);
		}
		else
		{
			m_Controller->SetWorldLocation(WorldTransform.Location);
		}
	}

	void CharacterControllerComponent::SetCollisionGroup(CollisionGroup groups)
	{
		m_Controller->SetCollisionGroup(groups);
	}

	CollisionGroup CharacterControllerComponent::GetCollisionGroup() const
	{
		return m_Controller->GetCollisionGroup();
	}

	void CharacterControllerComponent::SetInteractingCollisionGroup(CollisionGroup groups)
	{
		m_Controller->SetInteractingCollisionGroup(groups);
	}

	CollisionGroup CharacterControllerComponent::GetInteractingCollisionGroup() const
	{
		return m_Controller->GetInteractingCollisionGroup();
	}

	void CharacterControllerComponent::SetDoesCollideWithOtherControllers(bool bCollides)
	{
		m_Controller->SetDoesCollideWithOtherControllers(bCollides);
	}

	bool CharacterControllerComponent::DoesCollideWithOtherControllers() const
	{
		return m_Controller->DoesCollideWithOtherControllers();
	}

	glm::vec3 CharacterControllerComponent::GetScaledBoxSize() const
	{
		return WorldTransform.Scale3D * m_Size;
	}

	float CharacterControllerComponent::GetScaledCapsuleRadius() const
	{
		const auto& scale = WorldTransform.Scale3D;
		return glm::max(scale.x, scale.z) * m_Radius;
	}

	float CharacterControllerComponent::GetScaledCapsuleHeight() const
	{
		const auto& scale = WorldTransform.Scale3D;
		return scale.y * m_Height;
	}

	void CharacterControllerComponent::SetControllerUpDirection(const glm::vec3& upDir)
	{
		m_Controller->SetUpDirection(upDir);
	}

	const glm::vec3& CharacterControllerComponent::GetControllerUpDirection() const
	{
		return m_Controller->GetUpDirection();
	}

	void CharacterControllerComponent::ApplyGravity(const glm::vec3& gravity, Timestep ts)
	{
		const bool bSuspended = m_bGravitySuspended;
		m_bGravitySuspended = false;
		if (!bApplyGravity || float(ts) <= 0.f)
			return;

		if (bSuspended)
		{
			m_VerticalVelocity = 0.f;
			m_bGrounded = false;
			return;
		}

		// Along the controller's up direction
		const glm::vec3& up = GetControllerUpDirection();
		const bool bWasGrounded = m_bGrounded;
		m_VerticalVelocity += glm::dot(gravity, up) * float(ts);
		const auto flags = Move(up * (m_VerticalVelocity * float(ts)), MinMoveDistance, ts);
		m_bGrounded = HasFlags(flags, CharacterControllerCollisionFlags::Down);

		// It stepped off something (stairs, a slope, a small ledge), unless it's moving up
		const bool bMovingUp = m_VerticalVelocity > 0.f;
		if (!m_bGrounded && bWasGrounded && !bMovingUp)
			m_bGrounded = SnapToGround(ts);

		// It landed, or it hit something above while moving up
		if (m_bGrounded || (bMovingUp && HasFlags(flags, CharacterControllerCollisionFlags::Up)))
			m_VerticalVelocity = 0.f;
	}

	bool CharacterControllerComponent::SnapToGround(Timestep ts)
	{
		const float distance = GetStepOffset() + GetContactOffset();
		if (distance <= 0.f)
			return false;

		// The controller is moved first, and then the entity only if it found ground, so a failed attempt isn't visible
		const glm::vec3 location = m_Controller->GetWorldLocation();
		const auto flags = m_Controller->Move(-GetControllerUpDirection() * distance, MinMoveDistance, ts);
		if (HasFlags(flags, CharacterControllerCollisionFlags::Down))
		{
			SyncEntityFromController();
			return true;
		}

		// No ground within the distance, so it's falling
		m_Controller->SetWorldLocation(location);
		return false;
	}

	void BaseColliderComponent::SetPhysicsMaterialAsset(const Ref<AssetPhysicsMaterial>& material)
	{
		if (material == m_MaterialAsset)
			return;

		m_MaterialAsset = material;
		UpdatePhysicsMaterials();
	}

	void BaseColliderComponent::SetWorldTransform(const Transform& worldTransform)
	{
		SceneComponent::SetWorldTransform(worldTransform);
		UpdatePhysicsTransform();
	}

	void BaseColliderComponent::SetRelativeTransform(const Transform& relativeTransform)
	{
		SceneComponent::SetRelativeTransform(relativeTransform);
		UpdatePhysicsTransform();
	}

	Transform BaseColliderComponent::GetShapeLocalPose() const
	{
		return Transform(RelativeTransform.Location * Parent.GetWorldTransform().Scale3D, RelativeTransform.Rotation);
	}

	void BaseColliderComponent::SetNavAreaID(uint32_t areaID)
	{
		if (m_NavAreaID == areaID)
			return;

		m_NavAreaID = areaID;
		if (bAffectsNavMeshBuild)
			Parent.GetScene()->RequestNavMeshRebuild();
	}

	void BaseColliderComponent::SetIsObstacle(bool bValue)
	{
		if (bObstacle == bValue)
			return;

		bObstacle = bValue;
		if (bObstacle)
			CreateObstacle();
		else
			RemoveObstacle();
	}

	BaseColliderComponent& BaseColliderComponent::operator=(const BaseColliderComponent& other)
	{
		if (this == &other)
			return *this;

		SceneComponent::operator=(other);
		SetPhysicsMaterialAsset(other.m_MaterialAsset);
		SetIsTrigger(other.bTrigger);
		SetShowCollision(other.bShowCollision);
		SetAffectsNavMeshBuild(other.bAffectsNavMeshBuild);
		m_NavAreaID = other.m_NavAreaID;
		SetIsObstacle(other.IsObstacle());
		SetCollisionGroup(other.m_CollisionGroup);
		SetInteractingCollisionGroup(other.m_InteractingCollisionGroup);
		SetCollisionEnabled(other.IsCollisionEnabled());

		return *this;
	}

	bool BaseColliderComponent::RemoveObstacle(uint32_t slot)
	{
		if (m_ObstacleIDs[slot] == 0u)
			return true;

		const Ref<AINavigation::Mesh>& navMesh = Parent.GetScene()->GetNavMeshInSlot(slot);
		if (!navMesh)
		{
			m_ObstacleIDs[slot] = 0u;
			return true;
		}

		if (navMesh->RemoveObstacle(m_ObstacleIDs[slot]))
		{
			m_ObstacleIDs[slot] = 0u;
			return true;
		}

		return false;
	}

	bool BaseColliderComponent::RemoveObstacle()
	{
		bool bRemoved = true;
		for (uint32_t slot = 0; slot < (uint32_t)m_ObstacleIDs.size(); ++slot)
			bRemoved &= RemoveObstacle(slot);

		return bRemoved;
	}

	void BaseColliderComponent::CreateObstacle(uint32_t slot)
	{
		if (!RemoveObstacle(slot))
			return;

		const Ref<AINavigation::Mesh>& navMesh = Parent.GetScene()->GetNavMeshInSlot(slot);
		if (!navMesh)
			return;

		ObstacleShape shape;
		if (!GetObstacleShape(&shape))
			return;

		if (!AABB::Overlap(shape.Bounds, navMesh->GetAABB()))
			return;

		if (shape.bBox)
			m_ObstacleIDs[slot] = navMesh->AddBoxObstacle(shape.Location, shape.BoxHalfExtents, shape.BoxYaw);
		else
			m_ObstacleIDs[slot] = navMesh->AddCylinderObstacle(shape.Location, shape.CylinderRadius, shape.CylinderHeight);
	}

	void BaseColliderComponent::CreateObstacle()
	{
		for (uint32_t slot = 0; slot < (uint32_t)m_ObstacleIDs.size(); ++slot)
			CreateObstacle(slot);
	}
	
	BoxColliderComponent& BoxColliderComponent::operator=(const BoxColliderComponent& other)
	{
		if (this == &other)
			return *this;

		BaseColliderComponent::operator=(other);
		SetSize(other.m_Size);
		UpdatePhysicsTransform();

		return *this;
	}

	void BoxColliderComponent::SetIsTrigger(bool bTrigger)
	{
		this->bTrigger = bTrigger;
		m_Shape->SetIsTrigger(bTrigger);
	}
	
	void BoxColliderComponent::UpdatePhysicsMaterials()
	{
		m_Shape->SetPhysicsMaterial(m_MaterialAsset);
	}

	bool BoxColliderComponent::GetObstacleShape(ObstacleShape* outShape) const
	{
		const glm::vec3 halfExtents = m_Shape->GetColliderScale() * 0.5f;
		const glm::quat& rotation = WorldTransform.Rotation.GetQuat();
		const glm::vec3 worldExtents = ObstacleUtils::GetRotatedBoxExtents(rotation, halfExtents);
		outShape->Bounds = AABB(WorldTransform.Location - worldExtents, WorldTransform.Location + worldExtents);

		// Detour boxes can only be rotated around Y. A tilted box is covered by the smallest upright box around it
		const ObstacleUtils::UprightBox box = ObstacleUtils::GetUprightBoxAround(rotation, halfExtents);
		outShape->bBox = true;
		outShape->Location = WorldTransform.Location;
		outShape->BoxHalfExtents = box.HalfExtents;
		outShape->BoxYaw = box.Yaw;

		return true;
	}

	void BoxColliderComponent::UpdateShowCollisionState()
	{
		m_Shape->SetShowCollision(bShowCollision || Parent.GetScene()->IsForcingShowCollision());
	}
	
	void BoxColliderComponent::OnInit()
	{
		auto actor = Parent.GetPhysicsActor();
		if (actor)
			m_Shape = actor->AddCollider(*this);
		else
		{
			actor = Parent.GetScene()->GetPhysicsScene()->CreatePhysicsActor(Parent);
			m_Shape = actor->AddCollider(*this);
		}
	}

	void BoxColliderComponent::OnRemoved()
	{
		BaseColliderComponent::OnRemoved();
		const auto& actor = Parent.GetPhysicsActor();
		if (actor)
		{
			actor->RemoveCollider(m_Shape);
			m_Shape.reset();
		}
	}

	void BoxColliderComponent::SetCollisionGroup(CollisionGroup group)
	{
		m_CollisionGroup = group;
		m_Shape->SetCollisionGroup(m_CollisionGroup);
	}

	void BoxColliderComponent::SetInteractingCollisionGroup(CollisionGroup group)
	{
		m_InteractingCollisionGroup = group;
		m_Shape->SetInteractingCollisionGroup(m_InteractingCollisionGroup);
	}

	void BoxColliderComponent::SetCollisionEnabled(bool bEnabled)
	{
		bCollisionEnabled = bEnabled;
		m_Shape->SetCollisionEnabled(bEnabled);
	}
	
	void BoxColliderComponent::SetSize(const glm::vec3& size)
	{
		m_Size = glm::max(size, glm::vec3(0.f));
		m_Shape->SetSize(WorldTransform.Scale3D * m_Size);
		if (IsObstacle())
			CreateObstacle();
	}

	void BoxColliderComponent::UpdatePhysicsTransform()
	{
		if (m_Shape)
		{
			m_Shape->SetRelativeLocationAndRotation(GetShapeLocalPose());

			const glm::vec3 size = WorldTransform.Scale3D * m_Size;
			m_Shape->SetSize(size);

			if (IsObstacle())
				CreateObstacle(); // Recreate obstacle
		}
	}

	SphereColliderComponent& SphereColliderComponent::operator=(const SphereColliderComponent& other)
	{
		if (this == &other)
			return *this;

		BaseColliderComponent::operator=(other);
		SetRadius(other.m_Radius);
		UpdatePhysicsTransform();

		return *this;
	}

	void SphereColliderComponent::SetRadius(float radius)
	{
		m_Radius = glm::max(radius, 0.f);

		const auto& scale = WorldTransform.Scale3D;
		const float largestAxis = glm::max(scale.x, glm::max(scale.y, scale.z));
		m_Shape->SetRadius(largestAxis * m_Radius);
		if (IsObstacle())
			CreateObstacle();
	}
	
	void SphereColliderComponent::SetIsTrigger(bool bTrigger)
	{
		this->bTrigger = bTrigger;
		m_Shape->SetIsTrigger(bTrigger);
	}
	
	void SphereColliderComponent::UpdatePhysicsMaterials()
	{
		m_Shape->SetPhysicsMaterial(m_MaterialAsset);
	}

	bool SphereColliderComponent::GetObstacleShape(ObstacleShape* outShape) const
	{
		const float radius = m_Shape->GetColliderScale().x;
		outShape->Bounds = AABB(WorldTransform.Location - radius, WorldTransform.Location + radius);

		outShape->bBox = false;
		outShape->Location = WorldTransform.Location - glm::vec3(0.f, radius, 0.f); // Detour cylinders start at the bottom
		outShape->CylinderRadius = radius;
		outShape->CylinderHeight = radius * 2.f;

		return true;
	}

	void SphereColliderComponent::UpdateShowCollisionState()
	{
		m_Shape->SetShowCollision(bShowCollision || Parent.GetScene()->IsForcingShowCollision());
	}

	void SphereColliderComponent::SetCollisionGroup(CollisionGroup group)
	{
		m_CollisionGroup = group;
		m_Shape->SetCollisionGroup(m_CollisionGroup);
	}

	void SphereColliderComponent::SetInteractingCollisionGroup(CollisionGroup group)
	{
		m_InteractingCollisionGroup = group;
		m_Shape->SetInteractingCollisionGroup(m_InteractingCollisionGroup);
	}

	void SphereColliderComponent::SetCollisionEnabled(bool bEnabled)
	{
		bCollisionEnabled = bEnabled;
		m_Shape->SetCollisionEnabled(bEnabled);
	}
	
	void SphereColliderComponent::OnInit()
	{
		auto actor = Parent.GetPhysicsActor();
		if (actor)
			m_Shape = actor->AddCollider(*this);
		else
		{
			actor = Parent.GetScene()->GetPhysicsScene()->CreatePhysicsActor(Parent);
			m_Shape = actor->AddCollider(*this);
		}
	}

	void SphereColliderComponent::OnRemoved()
	{
		BaseColliderComponent::OnRemoved();
		const auto& actor = Parent.GetPhysicsActor();
		if (actor)
		{
			actor->RemoveCollider(m_Shape);
			m_Shape.reset();
		}
	}

	void SphereColliderComponent::UpdatePhysicsTransform()
	{
		if (m_Shape)
		{
			m_Shape->SetRelativeLocationAndRotation(GetShapeLocalPose());

			const auto& scale = WorldTransform.Scale3D;
			const float largestAxis = glm::max(scale.x, glm::max(scale.y, scale.z));
			const float radius = largestAxis * m_Radius;
			m_Shape->SetRadius(radius);

			if (IsObstacle())
				CreateObstacle(); // Recreate obstacle
		}
	}

	CapsuleColliderComponent& CapsuleColliderComponent::operator=(const CapsuleColliderComponent& other)
	{
		if (this == &other)
			return *this;

		BaseColliderComponent::operator=(other);
		SetHeightAndRadius(other.m_Height, other.m_Radius);
		UpdatePhysicsTransform();

		return *this;
	}

	void CapsuleColliderComponent::SetIsTrigger(bool bTrigger)
	{
		this->bTrigger = bTrigger;
		m_Shape->SetIsTrigger(bTrigger);
	}
	
	void CapsuleColliderComponent::UpdatePhysicsMaterials()
	{
		m_Shape->SetPhysicsMaterial(m_MaterialAsset);
	}

	void CapsuleColliderComponent::UpdateShowCollisionState()
	{
		m_Shape->SetShowCollision(bShowCollision || Parent.GetScene()->IsForcingShowCollision());
	}

	void CapsuleColliderComponent::SetCollisionGroup(CollisionGroup group)
	{
		m_CollisionGroup = group;
		m_Shape->SetCollisionGroup(m_CollisionGroup);
	}

	void CapsuleColliderComponent::SetInteractingCollisionGroup(CollisionGroup group)
	{
		m_InteractingCollisionGroup = group;
		m_Shape->SetInteractingCollisionGroup(m_InteractingCollisionGroup);
	}

	void CapsuleColliderComponent::SetCollisionEnabled(bool bEnabled)
	{
		bCollisionEnabled = bEnabled;
		m_Shape->SetCollisionEnabled(bEnabled);
	}
	
	void CapsuleColliderComponent::SetHeightAndRadius(float height, float radius)
	{
		m_Height = glm::max(height, 0.f);
		m_Radius = glm::max(radius, 0.f);

		const auto& scale = WorldTransform.Scale3D;
		radius = glm::max(scale.x, scale.z) * m_Radius;
		height = scale.y * m_Height;

		m_Shape->SetHeightAndRadius(height, radius);
		if (IsObstacle())
			CreateObstacle();
	}
	
	void CapsuleColliderComponent::OnInit()
	{
		auto actor = Parent.GetPhysicsActor();
		if (actor)
			m_Shape = actor->AddCollider(*this);
		else
		{
			actor = Parent.GetScene()->GetPhysicsScene()->CreatePhysicsActor(Parent);
			m_Shape = actor->AddCollider(*this);
		}
	}

	bool CapsuleColliderComponent::GetObstacleShape(ObstacleShape* outShape) const
	{
		// Like in PhysX, the capsule lies along its X axis and is centered at its location.
		// Its segment has a length of `height`, plus `radius` at each end
		const glm::vec3& scale = m_Shape->GetColliderScale();
		const float radius = scale.x;
		const float halfHeight = scale.y * 0.5f;

		const glm::vec3 center = WorldTransform.Location;
		const glm::vec3 axis = WorldTransform.Rotation.GetQuat() * glm::vec3(1.f, 0.f, 0.f);
		const float horizontal = glm::sqrt(axis.x * axis.x + axis.z * axis.z); // Length of the axis projected on XZ
		const float halfY = glm::abs(axis.y) * halfHeight + radius;

		// Detour obstacles are upright. Use an upright cylinder or a box along the capsule, whichever is smaller
		const float cylinderRadius = horizontal * halfHeight + radius;
		const float cylinderArea = glm::pi<float>() * cylinderRadius * cylinderRadius;
		const glm::vec3 boxHalfExtents = glm::vec3(horizontal * halfHeight + radius, halfY, radius);
		const float boxArea = 4.f * boxHalfExtents.x * boxHalfExtents.z;
		const bool bUseBox = horizontal > 1e-4f && boxArea < cylinderArea;

		const glm::vec3 extents = bUseBox ? ObstacleUtils::GetRotatedBoxExtents(glm::angleAxis(ObstacleUtils::YawOf(axis), glm::vec3(0.f, 1.f, 0.f)), boxHalfExtents)
		                                  : glm::vec3(cylinderRadius, halfY, cylinderRadius);
		outShape->Bounds = AABB(center - extents, center + extents);

		outShape->bBox = bUseBox;
		if (bUseBox)
		{
			outShape->Location = center;
			outShape->BoxHalfExtents = boxHalfExtents;
			outShape->BoxYaw = ObstacleUtils::YawOf(axis);
		}
		else
		{
			outShape->Location = center - glm::vec3(0.f, halfY, 0.f); // Detour cylinders start at the bottom
			outShape->CylinderRadius = cylinderRadius;
			outShape->CylinderHeight = halfY * 2.f;
		}

		return true;
	}

	void CapsuleColliderComponent::OnRemoved()
	{
		BaseColliderComponent::OnRemoved();
		const auto& actor = Parent.GetPhysicsActor();
		if (actor)
		{
			actor->RemoveCollider(m_Shape);
			m_Shape.reset();
		}
	}

	void CapsuleColliderComponent::UpdatePhysicsTransform()
	{
		if (m_Shape)
		{
			m_Shape->SetRelativeLocationAndRotation(GetShapeLocalPose());

			const auto& scale = WorldTransform.Scale3D;
			const float radius = glm::max(scale.x, scale.z) * m_Radius;
			const float height = scale.y * m_Height;
			m_Shape->SetHeightAndRadius(height, radius);

			if (IsObstacle())
				CreateObstacle(); // Recreate obstacle
		}
	}

	MeshColliderComponent::~MeshColliderComponent()
	{
		if (m_CollisionMeshAsset)
		{
			m_CollisionMeshAsset->RemoveOnAssetModifiedCallback(m_CallbackID);
		}
	}

	MeshColliderComponent& MeshColliderComponent::operator=(const MeshColliderComponent& other)
	{
		if (this == &other)
			return *this;

		BaseColliderComponent::operator=(other);

		// This call is disabled since `SetIsConvex` will call it anyway. So we just set the mesh
		// SetCollisionMeshAsset(other.m_CollisionMeshAsset);
		m_CollisionMeshAsset = other.m_CollisionMeshAsset;
		
		{
			// Should be in this order so that we don't need to call `SetIsTwoSided`
			bTwoSided = other.bTwoSided;
			SetIsConvex(other.bConvex);
		}

		UpdatePhysicsTransform();

		return *this;
	}

	void MeshColliderComponent::SetIsTrigger(bool bTrigger)
	{
		this->bTrigger = bTrigger;
		for (auto& shape : m_Shapes)
			if (shape)
				shape->SetIsTrigger(bTrigger);
	}
	
	void MeshColliderComponent::UpdatePhysicsMaterials()
	{
		for (auto& shape : m_Shapes)
			if (shape)
				shape->SetPhysicsMaterial(m_MaterialAsset);
	}

	bool MeshColliderComponent::GetObstacleShape(ObstacleShape* outShape) const
	{
		// When/If support is added, update `Scene::GatherObstacleColliders()`
		EG_CORE_ASSERT(false);
		EG_CORE_ERROR("MeshColliderComponent can't be an obstacle!");
		return false;
	}

	void MeshColliderComponent::UpdateShowCollisionState()
	{
		this->bShowCollision = bShowCollision;
		if (m_Shapes[0]) // No need to enable it for the backside
			m_Shapes[0]->SetShowCollision(bShowCollision || Parent.GetScene()->IsForcingShowCollision());
	}

	void MeshColliderComponent::SetCollisionGroup(CollisionGroup group)
	{
		m_CollisionGroup = group;
		for (auto& shape : m_Shapes)
		{
			if (shape)
				shape->SetCollisionGroup(m_CollisionGroup);
		}
	}

	void MeshColliderComponent::SetInteractingCollisionGroup(CollisionGroup group)
	{
		m_InteractingCollisionGroup = group;
		for (auto& shape : m_Shapes)
		{
			if (shape)
				shape->SetInteractingCollisionGroup(m_InteractingCollisionGroup);
		}
	}

	void MeshColliderComponent::SetCollisionEnabled(bool bEnabled)
	{
		bCollisionEnabled = bEnabled;
		for (auto& shape : m_Shapes)
		{
			if (shape)
				shape->SetCollisionEnabled(bEnabled);
		}
	}
	
	void MeshColliderComponent::SetCollisionMeshAsset(const Ref<AssetBaseMesh>& meshAsset)
	{
		if (meshAsset != m_CollisionMeshAsset)
		{
			if (m_CollisionMeshAsset)
			{
				m_CollisionMeshAsset->RemoveOnAssetModifiedCallback(m_CallbackID);
			}
			m_CollisionMeshAsset = meshAsset;

			if (m_CollisionMeshAsset)
			{
				m_CollisionMeshAsset->AddOnAssetModifiedCallback(m_CallbackID, [entity = Parent]() mutable
				{
					if (entity.HasComponent<MeshColliderComponent>())
					{
						auto& comp = entity.GetComponent<MeshColliderComponent>();
						comp.SetCollisionMeshAsset(comp.GetCollisionMeshAsset());
					}
				});
			}
		}

		auto actor = Parent.GetPhysicsActor();
		if (actor)
		{
			for (auto& shape : m_Shapes)
			{
				actor->RemoveCollider(shape);
				shape.reset();
			}

			if (m_CollisionMeshAsset)
				m_Shapes = actor->AddCollider(*this);
		}
		else
		{
			actor = Parent.GetScene()->GetPhysicsScene()->CreatePhysicsActor(Parent);
			if (m_CollisionMeshAsset)
				m_Shapes = actor->AddCollider(*this);
			else
			{
				for (auto& shape : m_Shapes)
					shape.reset();
			}
		}

		SetShowCollision(bShowCollision);
		SetIsTrigger(bTrigger);
	}
	
	void MeshColliderComponent::OnInit()
	{
		if (!m_CollisionMeshAsset && Parent)
		{
			if (Parent.HasComponent<StaticMeshComponent>())
			{
				auto& comp = Parent.GetComponent<StaticMeshComponent>();
				m_CollisionMeshAsset = comp.GetMeshAsset();
				SetRelativeTransform(comp.GetRelativeTransform());
			}
			else if (Parent.HasComponent<SkeletalMeshComponent>())
			{
				auto& comp = Parent.GetComponent<SkeletalMeshComponent>();
				m_CollisionMeshAsset = comp.GetMeshAsset();
				SetRelativeTransform(comp.GetRelativeTransform());
			}
		}
		
		SetCollisionMeshAsset(m_CollisionMeshAsset);
	}

	void MeshColliderComponent::OnRemoved()
	{
		BaseColliderComponent::OnRemoved();
		const auto& actor = Parent.GetPhysicsActor();
		if (actor)
		{
			for (auto& shape : m_Shapes)
			{
				if (shape)
				{
					actor->RemoveCollider(shape);
					shape.reset();
				}
			}
		}
	}
	
	void MeshColliderComponent::UpdatePhysicsTransform()
	{
		for (auto& shape : m_Shapes)
		{
			if (shape)
			{
				shape->SetRelativeLocationAndRotation(GetShapeLocalPose());
				shape->SetScale(WorldTransform.Scale3D);
			}
		}
	}
	
	SkeletalMeshComponent::~SkeletalMeshComponent()
	{
		if (m_MeshAsset)
			m_MeshAsset->RemoveOnAssetModifiedCallback(m_CallbackID);
		if (m_AnimGraphAsset)
			m_AnimGraphAsset->RemoveOnAssetModifiedCallback(m_CallbackID);
	}

	Transform SkeletalMeshComponent::GetRootMotion() const
	{
		if (!LastPose.HasRootMotion())
			return Transform{};

		const glm::vec3 locationMask = glm::vec3(
			IsRootMotionLockFlagSet(RootMotionLockFlag::PositionX) ? 0.f : 1.f,
			IsRootMotionLockFlagSet(RootMotionLockFlag::PositionY) ? 0.f : 1.f,
			IsRootMotionLockFlagSet(RootMotionLockFlag::PositionZ) ? 0.f : 1.f);

		Transform rootMotion = LastPose.GetRootMotion();
		rootMotion.Location *= locationMask;
		if (IsRootMotionLockFlagSet(RootMotionLockFlag::Rotation))
			rootMotion.Rotation = Rotator::Unit();

		const Transform& worldTransform = GetWorldTransform();
		rootMotion.Location = Math::RootMotionLocationToWorld(rootMotion.Location, LastPose.TotalRootMotion.Rotation, worldTransform.Rotation, worldTransform.Scale3D);
		return rootMotion;
	}

	void SkeletalMeshComponent::SetClipStartPosition(float time)
	{
		m_ClipStartPosition = Utils::ClampToClipDuration(m_AnimAsset, time);
		ResetClipPlayTime();
	}

	void SkeletalMeshComponent::SetClipPlayTime(float time)
	{
		// Both are set so that the next update has no root motion or events between them
		time = Utils::ClampToClipDuration(m_AnimAsset, time);
		m_ClipPlayTime = time;
		m_PrevClipPlayTime = time;
		m_ClipStepDirection = 0.f;
	}

	void SkeletalMeshComponent::AdvanceClipPlayTime(float nextTime)
	{
		m_PrevClipPlayTime = m_ClipPlayTime;
		m_ClipPlayTime = Utils::ClampToClipDuration(m_AnimAsset, nextTime);
		m_ClipStepDirection = ClipPlaybackSpeed > 0.f ? 1.f : (ClipPlaybackSpeed < 0.f ? -1.f : 0.f);
	}

	SkeletalMeshComponent& SkeletalMeshComponent::operator=(const SkeletalMeshComponent& other)
	{
		if (this == &other)
			return *this;

		SceneComponent::operator=(other);

		SetMeshAsset(other.m_MeshAsset);
		m_MaterialAssets = other.m_MaterialAssets;
		m_AnimAsset = other.m_AnimAsset;
		m_RootMotionLockFlags = other.m_RootMotionLockFlags;
		bApplyRootMotion = other.bApplyRootMotion;
		bDrawDebugRootMotion = other.bDrawDebugRootMotion;
		if (other.m_Graph)
		{
			VariablesMap copiedVars;
			for (const auto& [name, var] : other.m_Graph->GetVariables())
				copiedVars[name] = CopyVarByType(var);

			m_Graph = AnimationGraph::Create(other.m_Graph); // Copy
			m_Graph->SetVariablesToUse(copiedVars); // Forcing all graphs/subgraphs to use these variables
		}
		m_bCastsShadows = other.m_bCastsShadows;
		m_bReceivesDecals = other.m_bReceivesDecals;
		m_bVisible = other.m_bVisible;
		m_ClipStartPosition = other.m_ClipStartPosition;
		ResetClipPlayTime();
		ClipPlaybackSpeed = other.ClipPlaybackSpeed;
		bClipLooping = other.bClipLooping;
		AnimType = other.AnimType;
		LastPose = other.LastPose;
		SetAnimationGraphAsset(other.m_AnimGraphAsset);
		SetShowRagdollCollision(other.m_bRagdollCollisionVisible);

		if (m_MeshAsset)
		{
			if (other.m_bRagdollEnabled)
			{
				SetRagdollEnabled(true);
				if (other.IsRagdollCollisionShown())
					SetShowRagdollCollision(true);
			}
		}
		else
		{
			m_bRagdollEnabled = other.m_bRagdollEnabled;
		}

		Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnStateChanged);
		return *this;
	}

	void SkeletalMeshComponent::SetMeshAsset(const Ref<AssetSkeletalMesh>& mesh)
	{
		const bool bHadValidAsset = m_MeshAsset.operator bool();

		if (bHadValidAsset)
			m_MeshAsset->RemoveOnAssetModifiedCallback(m_CallbackID);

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
		{
			m_MaterialAssets.clear();
		}

		if (bHadValidAsset)
		{
			if (IsRagdollEnabled())
			{
				SetRagdollEnabled(false);
				// Restore the state after `SetRagdollEnabled()` call.
				// Needed so that we can automatically create a ragdoll when `SetMeshAsset` is called next time
				m_bRagdollEnabled = true;
			}
		}
		if (m_MeshAsset)
		{
			m_MeshAsset->AddOnAssetModifiedCallback(m_CallbackID, [entity = Parent]() mutable
				{
					auto& component = entity.GetComponent<SkeletalMeshComponent>();
					if (component.IsRagdollEnabled())
					{
						const bool bCollisionEnabled = component.IsRagdollCollisionShown();
						// Recreate ragdoll
						component.SetRagdollEnabled(false);
						component.SetRagdollEnabled(true);
						if (bCollisionEnabled)
							component.SetShowRagdollCollision(true);
					}
				}
			);

			if (IsRagdollEnabled())
			{
				// Required, otherwise `SetRagdollEnabled(true)` will early-exit
				m_bRagdollEnabled = false;
				SetRagdollEnabled(true);
			}
		}

		Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnStateChanged);
	}
	
	void SkeletalMeshComponent::SetAnimationGraphAsset(const Ref<AssetAnimationGraph>& anim, bool bMergeVars)
	{
		const bool bSameGraph = m_AnimGraphAsset == anim;
		if (bSameGraph == false)
		{
			if (m_AnimGraphAsset)
			{
				m_AnimGraphAsset->RemoveOnAssetModifiedCallback(m_CallbackID);
			}
		}
		m_AnimGraphAsset = anim;
		if (m_AnimGraphAsset)
		{
			if (bSameGraph == false)
			{
				m_AnimGraphAsset->AddOnAssetModifiedCallback(m_CallbackID, [entity = Parent, animGraph = m_AnimGraphAsset]() mutable
				{
					entity.GetComponent<SkeletalMeshComponent>().SetAnimationGraphAsset(animGraph); // Update graph
				});
			}
			// Merging means that the values of old variables will be used if possible
			bMergeVars &= bSameGraph && m_Graph;

			VariablesMap oldVars;
			if (bMergeVars)
				oldVars = m_Graph->GetVariables();

			{
				VariablesMap copiedVars;
				for (const auto& [name, var] : m_AnimGraphAsset->GetGraph()->GetVariables())
					copiedVars[name] = CopyVarByType(var);

				m_Graph = AnimationGraph::Create(m_AnimGraphAsset->GetGraph()); // Copy
				m_Graph->SetVariablesToUse(copiedVars); // Forcing all graphs/subgraphs to use these variables
			}
			if (bMergeVars)
			{
				const auto& usedVars = m_Graph->GetVariables();
				for (const auto& [name, oldVar] : oldVars)
				{
					auto it = usedVars.find(name);
					if (it == usedVars.end())
						continue; // Var is not present in the newly compiled graph. Ignore it

					// If types match, copy the old variable's value
					// Otherwise, keep newly compiled variable
					auto& usedVar = it->second;
					if (usedVar->GetType() == oldVar->GetType())
						usedVar->CopyValue(oldVar);
				}
			}
		}
		else
			m_Graph.reset();
	}

	void SkeletalMeshComponent::SetWorldTransform(const Transform& worldTransform)
	{
		SceneComponent::SetWorldTransform(worldTransform);
		if (m_RagdollActor)
			m_RagdollActor->MarkTransformDirty();

		Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnTransformChanged);
	}

	void SkeletalMeshComponent::SetRelativeTransform(const Transform& relativeTransform)
	{
		SceneComponent::SetRelativeTransform(relativeTransform);
		if (m_RagdollActor)
			m_RagdollActor->MarkTransformDirty();

		Parent.SignalComponentChanged<SkeletalMeshComponent>(Notification::OnTransformChanged);
	}

	bool SkeletalMeshComponent::HasBone(const std::string_view boneName) const
	{
		const auto& asset = GetMeshAsset();
		if (!asset)
			return false;

		return Utils::HasBone(asset->GetMesh()->GetSkeletalMeshInfo().GetRootBone(), boneName);
	}

	Transform SkeletalMeshComponent::GetBoneWorldTransform(const std::string_view boneName) const
	{
		Transform result;
		TryGetBoneWorldTransform(boneName, &result);
		return result;
	}

	bool SkeletalMeshComponent::TryGetBoneWorldTransform(const std::string_view boneName, Transform* outTransform) const
	{
		const auto& asset = GetMeshAsset();
		if (!asset)
			return false;

		const glm::mat4 worldTr = Math::ToTransformMatrix(GetWorldTransform());
		if (IsRagdollEnabled())
		{
			if (m_RagdollActor && m_RagdollActor->DoesNeedSync())
				m_RagdollActor->SynchronizeTransform();

			return Utils::GetBoneWorldTransform_Ragdoll(LastPose, asset->GetMesh()->GetSkeletalMeshInfo().GetRootBone(), worldTr, worldTr, boneName, outTransform);
		}
		return Utils::GetBoneWorldTransform(LastPose, asset->GetMesh()->GetSkeletalMeshInfo().GetRootBone(), worldTr, boneName, outTransform);
	}

	glm::vec3 SkeletalMeshComponent::GetBoneWorldLocation(const std::string_view boneName) const
	{
		return GetBoneWorldTransform(boneName).Location;
	}

	Rotator SkeletalMeshComponent::GetBoneWorldRotation(const std::string_view boneName) const
	{
		return GetBoneWorldTransform(boneName).Rotation;
	}

	glm::vec3 SkeletalMeshComponent::GetBoneWorldScale(const std::string_view boneName) const
	{
		return GetBoneWorldTransform(boneName).Scale3D;
	}

	void SkeletalMeshComponent::SetRagdollEnabled(bool bEnabled)
	{
		if (bEnabled == m_bRagdollEnabled)
			return;

		if (bEnabled)
		{
			m_PreRagdollLastPose = LastPose;
			m_RagdollActor = Parent.GetScene()->GetPhysicsScene()->CreateRagdoll(*this);
			m_bRagdollEnabled = m_RagdollActor.operator bool();
			if (m_RagdollActor)
				m_RagdollActor->SetShowCollision(m_bRagdollCollisionVisible);
		}
		else
		{
			Parent.GetScene()->GetPhysicsScene()->ReleaseRagdoll(*this);
			m_RagdollActor.reset();
			m_bRagdollEnabled = bEnabled;
			LastPose = m_PreRagdollLastPose;
		}
	}

	bool SkeletalMeshComponent::IsRagdollCollisionShown() const
	{
		return m_bRagdollCollisionVisible;
	}

	void SkeletalMeshComponent::SetShowRagdollCollision(bool bShow)
	{
		m_bRagdollCollisionVisible = bShow;
		if (m_RagdollActor)
			m_RagdollActor->SetShowCollision(bShow);
	}

	Transform SkeletalMeshComponent::GetRagdollBoneWorldTransform(const std::string& name) const
	{
		if (m_RagdollActor)
			return m_RagdollActor->GetBoneWorldTransform(name);

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::GetRagdollBoneWorldTransform. Ragdoll is null");
		return {};
	}

	Transform SkeletalMeshComponent::GetRagdollRootBoneWorldTransform() const
	{
		if (m_RagdollActor)
			return m_RagdollActor->GetRootBoneWorldTransform();

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::GetRagdollRootBoneWorldTransform. Ragdoll is null");
		return {};
	}

	void SkeletalMeshComponent::SetRagdollLinearVelocity(const glm::vec3& velocity, bool bApplyToRootOnly)
	{
		if (m_RagdollActor)
		{
			m_RagdollActor->SetLinearVelocity(velocity, bApplyToRootOnly);
			return;
		}

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::SetRagdollLinearVelocity. Ragdoll is null");
	}

	void SkeletalMeshComponent::SetRagdollAngularVelocity(const glm::vec3& velocity, bool bApplyToRootOnly)
	{
		if (m_RagdollActor)
		{
			m_RagdollActor->SetAngularVelocity(velocity, bApplyToRootOnly);
			return;
		}

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::SetRagdollAngularVelocity. Ragdoll is null");
	}

	void SkeletalMeshComponent::SetRagdollBoneLinearVelocity(const std::string& boneName, const glm::vec3& velocity)
	{
		if (m_RagdollActor)
		{
			m_RagdollActor->SetBoneLinearVelocity(boneName, velocity);
			return;
		}

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::SetRagdollBoneLinearVelocity. Ragdoll is null");
	}

	void SkeletalMeshComponent::SetRagdollBoneAngularVelocity(const std::string& boneName, const glm::vec3& velocity)
	{
		if (m_RagdollActor)
		{
			m_RagdollActor->SetBoneAngularVelocity(boneName, velocity);
			return;
		}

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::SetRagdollBoneAngularVelocity. Ragdoll is null");
	}

	glm::vec3 SkeletalMeshComponent::GetRagdollBoneLinearVelocity(const std::string& boneName) const
	{
		if (m_RagdollActor)
			return m_RagdollActor->GetBoneLinearVelocity(boneName);

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::GetRagdollBoneLinearVelocity. Ragdoll is null");
		return glm::vec3(0);
	}

	glm::vec3 SkeletalMeshComponent::GetRagdollBoneAngularVelocity(const std::string& boneName) const
	{
		if (m_RagdollActor)
			return m_RagdollActor->GetBoneAngularVelocity(boneName);

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::GetRagdollBoneAngularVelocity. Ragdoll is null");
		return glm::vec3(0);
	}

	void SkeletalMeshComponent::PutRagdollToSleep()
	{
		if (m_RagdollActor)
		{
			m_RagdollActor->PutToSleep();
			return;
		}

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::PutRagdollToSleep. Ragdoll is null");
	}

	void SkeletalMeshComponent::WakeUpRagdoll()
	{
		if (m_RagdollActor)
		{
			m_RagdollActor->WakeUp();
			return;
		}

		EG_CORE_ERROR("Failed to call SkeletalMeshComponent::WakeUpRagdoll. Ragdoll is null");
	}

	ParticleSystemComponent::~ParticleSystemComponent()
	{
		if (m_Asset)
			m_Asset->RemoveOnAssetModifiedCallback(m_SystemID);
	}

	ParticleSystemComponent& ParticleSystemComponent::operator=(const ParticleSystemComponent& other)
	{
		if (this == &other)
			return *this;

		SceneComponent::operator=(other);

		bAutospawn = other.bAutospawn;
		PerEmitterAnimData = other.PerEmitterAnimData;
		SetAsset(other.m_Asset);

		return *this;
	}

	void ParticleSystemComponent::SetAsset(const Ref<AssetParticleSystem>& asset)
	{
		if (m_Asset == asset)
			return;

		const bool bHadValidAsset = m_Asset.operator bool();
		if (bHadValidAsset)
			m_Asset->RemoveOnAssetModifiedCallback(m_SystemID);

		const bool bWillUseNewAsset = asset && bAutospawn;
		if (!bWillUseNewAsset) // Destroy the old one if we're not going to spawn a new one
			Destroy();

		m_Asset = asset;
		if (bWillUseNewAsset)
		{
			if (bHadValidAsset && bSpawned)
			{
				m_Asset->AddOnAssetModifiedCallback(m_SystemID, [entity = Parent]() mutable
				{
					entity.GetComponent<ParticleSystemComponent>().Update();
				});
				Update();
			}
			else
				Spawn();
		}
	}
	
	void ParticleSystemComponent::Spawn()
	{
		if (!bSpawned && m_Asset)
		{
			UpdatePerEmitterAnimData();
			Parent.GetScene()->AddParticleSystem(*this);
			bSpawned = true;
			m_Asset->AddOnAssetModifiedCallback(m_SystemID, [entity = Parent]() mutable
			{
				entity.GetComponent<ParticleSystemComponent>().Update();
			});
		}
	}

	void ParticleSystemComponent::Destroy(bool bForceImmediateRemoval)
	{
		if (bSpawned)
		{
			Parent.GetScene()->RemoveParticleSystem(*this, bForceImmediateRemoval);
			bSpawned = false;
			m_Asset->RemoveOnAssetModifiedCallback(m_SystemID);
		}
		PerEmitterAnimData.clear();
	}
	
	void ParticleSystemComponent::Restart()
	{
		Destroy(true);
		Spawn();
	}

	void ParticleSystemComponent::Update()
	{
		UpdatePerEmitterAnimData();
		if (bSpawned)
			Parent.GetScene()->UpdateParticleSystem(*this);
	}

	void ParticleSystemComponent::UpdatePerEmitterAnimData()
	{
		const auto& emitters = m_Asset->GetEmitters();
		const size_t emittersCount = emitters.size();
		PerEmitterAnimData.resize(emittersCount);
		for (size_t i = 0; i < emittersCount; ++i)
		{
			const auto& emitter = emitters[i];
			auto& data = PerEmitterAnimData[i];

			if (!emitter.IsSkeletalMeshUsed())
			{
				data.CurrentClipPlayTime = 0.f;
				data.PrevClipPlayTime = 0.f;
			}
			else
			{
				const auto& animAsset = emitter.MeshAnimationAsset;
				const SkeletalMeshAnimation* animation = animAsset ? animAsset->GetAnimation().get() : nullptr;
				if (animation)
				{
					// Make sure we don't go out of bounds if animation was changed
					data.CurrentClipPlayTime = AnimationSystem::WrapAnimationTime(animation->Duration, data.CurrentClipPlayTime, emitter.bClipLooping);
					data.PrevClipPlayTime = AnimationSystem::WrapAnimationTime(animation->Duration, data.PrevClipPlayTime, emitter.bClipLooping);
				}
				else
				{
					data.CurrentClipPlayTime = 0.f;
					data.PrevClipPlayTime = 0.f;
				}
			}
		}
	}

	NavigationMeshComponent::NavigationMeshComponent(const Entity& entity)
		: SceneComponent(entity), m_AgentTypeID(Project::GetDefaultNavAgentTypeID())
	{
	}

	NavigationMeshComponent& NavigationMeshComponent::operator=(const NavigationMeshComponent& other)
	{
		if (this == &other)
			return *this;

		Scene* scene = Parent.GetScene();
		SceneComponent::operator=(other);
		bAutoRebuild = other.bAutoRebuild;
		bDebugDraw = other.bDebugDraw;
		m_Settings = other.m_Settings;
		m_CrowdSettings = other.m_CrowdSettings;
		m_bBuildRequested = other.m_bBuildRequested;
		SetAgentTypeIDOrFallback(other.m_AgentTypeID);

		if (other.m_NavMesh && IsActive())
			scene->BuildNavMesh(*this);

		return *this;
	}

	bool NavigationMeshComponent::SetAgentTypeID(uint32_t agentTypeID)
	{
		if (!Project::FindNavAgentType(agentTypeID))
		{
			if (agentTypeID == AINavigation::AutoAgentTypeID)
				EG_CORE_ERROR("[AINavigation] Couldn't set the agent type of the nav mesh of `{}`. A nav mesh can't use Auto, it's built for one agent type", Parent.GetName());
			else if (agentTypeID == AINavigation::InvalidAgentTypeID)
				EG_CORE_ERROR("[AINavigation] Couldn't set the agent type of the nav mesh of `{}`. The agent type is invalid", Parent.GetName());
			else
				EG_CORE_ERROR("[AINavigation] Couldn't set the agent type of the nav mesh of `{}`. The project doesn't have an agent type with ID {}", Parent.GetName(), agentTypeID);
			return false;
		}

		ChangeAgentType(agentTypeID);
		return true;
	}

	void NavigationMeshComponent::SetAgentTypeIDOrFallback(uint32_t agentTypeID)
	{
		Scene* scene = Parent.GetScene();
		if (!Project::FindNavAgentType(agentTypeID))
		{
			const uint32_t fallback = scene->GetFallbackNavAgentTypeID(this);
			const AINavigation::AgentType* fallbackType = Project::FindNavAgentType(fallback);
			EG_CORE_WARN("[AINavigation] The nav mesh of `{}` can't use the agent type with ID {}, it doesn't exist. It'll use `{}` instead",
				Parent.GetName(), agentTypeID, fallbackType ? fallbackType->Name : std::string());
			agentTypeID = fallback;
		}

		ChangeAgentType(agentTypeID);
	}

	void NavigationMeshComponent::ChangeAgentType(uint32_t agentTypeID)
	{
		if (m_AgentTypeID == agentTypeID)
			return;

		const uint32_t oldAgentTypeID = m_AgentTypeID;
		m_AgentTypeID = agentTypeID;
		Parent.GetScene()->OnNavMeshAgentTypeChanged(*this, oldAgentTypeID);
	}

	bool NavigationMeshComponent::IsActive() const
	{
		return Parent.GetScene()->GetActiveNavMeshComponent(m_AgentTypeID) == this;
	}

	void NavigationMeshComponent::SetCrowdSettings(const AINavigation::CrowdSettings& settings)
	{
		m_CrowdSettings = settings;
		m_CrowdSettings.Clamp();

		if (m_NavMesh)
			Parent.GetScene()->RebuildCrowd(*this);
	}

	void NavigationMeshComponent::GetNavMeshDebugDraw(duDebugDraw* debugDraw) const
	{
		if (!m_NavMesh)
			return;

		m_NavMesh->GetDebugDraw(debugDraw);
	}

	void NavigationMeshComponent::SetSettings(const AINavigation::MeshSettings& settings)
	{
		AINavigation::MeshSettings newSettings = settings;
		newSettings.Clamp();

		AINavigation::MeshSettings oldSettings = m_Settings;
		oldSettings.SearchHalfExtents = newSettings.SearchHalfExtents;
		oldSettings.OverrideSearchExtents = newSettings.OverrideSearchExtents;

		const bool bBuildSettingsChanged = oldSettings != newSettings;
		m_Settings = newSettings;
		if (m_NavMesh)
			m_NavMesh->SetSearchHalfExtents(m_Settings.OverrideSearchExtents ? std::optional<glm::vec3>(m_Settings.SearchHalfExtents) : std::nullopt);

		if (bBuildSettingsChanged)
			OnChanged();
	}

	void NavigationMeshComponent::Build()
	{
		m_bBuildRequested = true;
		m_NavMesh.reset();

		const AINavigation::AgentType* agentType = Project::FindNavAgentType(m_AgentTypeID);
		if (!agentType)
			return;

		auto& physicsScene = Parent.GetScene()->GetPhysicsScene();

		glm::mat4 worldTr = Math::ToTransformMatrix(GetWorldTransform());
		auto settings = m_Settings;
		settings.Bounds.Transform(worldTr);

		const QueryHits overlaps = physicsScene->CollectCollidersWithinVolume(settings.Bounds);
		
		// Remove colliders that shouldn't affect the nav mesh
		QueryHits filteredOverlaps;
		filteredOverlaps.reserve(overlaps.size());
		for (const auto& overlap : overlaps)
		{
			if (!overlap.Shape)
				continue;

			const BaseColliderComponent* collider = nullptr;

			switch (overlap.Shape->GetType())
			{
			case ColliderType::Box:
				EG_CORE_ASSERT(overlap.HitEntity.HasComponent<BoxColliderComponent>());
				collider = &overlap.HitEntity.GetComponent<BoxColliderComponent>();
				break;
			case ColliderType::Sphere:
				EG_CORE_ASSERT(overlap.HitEntity.HasComponent<SphereColliderComponent>());
				collider = &overlap.HitEntity.GetComponent<SphereColliderComponent>();
				break;
			case ColliderType::Capsule:
				EG_CORE_ASSERT(overlap.HitEntity.HasComponent<CapsuleColliderComponent>());
				collider = &overlap.HitEntity.GetComponent<CapsuleColliderComponent>();
				break;
			case ColliderType::ConvexMesh:
			case ColliderType::TriangleMesh:
				EG_CORE_ASSERT(overlap.HitEntity.HasComponent<MeshColliderComponent>());
				collider = &overlap.HitEntity.GetComponent<MeshColliderComponent>();
				break;
			}

			EG_CORE_ASSERT(collider);
			if (collider->DoesAffectNavMeshBuild())
			{
				filteredOverlaps.push_back(overlap);
			}
		}

		auto geometry = physicsScene->AppendColliderGeometry(settings.Bounds, filteredOverlaps);

		// The collider areas per triangle
		std::vector<uint32_t> triangleAreas;
		triangleAreas.reserve(geometry.Indices.size() / 3u);
		for (size_t hit = 0; hit < filteredOverlaps.size(); ++hit)
		{
			const auto& overlap = filteredOverlaps[hit];
			uint32_t areaID = AINavigation::DefaultAreaID;
			switch (overlap.Shape->GetType())
			{
				case ColliderType::Box:          areaID = overlap.HitEntity.GetComponent<BoxColliderComponent>().GetNavAreaID(); break;
				case ColliderType::Sphere:       areaID = overlap.HitEntity.GetComponent<SphereColliderComponent>().GetNavAreaID(); break;
				case ColliderType::Capsule:      areaID = overlap.HitEntity.GetComponent<CapsuleColliderComponent>().GetNavAreaID(); break;
				case ColliderType::ConvexMesh:
				case ColliderType::TriangleMesh: areaID = overlap.HitEntity.GetComponent<MeshColliderComponent>().GetNavAreaID(); break;
			}

			const uint32_t triangles = hit < geometry.HitTriangleCounts.size() ? geometry.HitTriangleCounts[hit] : 0u;
			triangleAreas.insert(triangleAreas.end(), triangles, areaID);
		}

		auto volumeComponents = Parent.GetScene()->GetAllEntitiesWith<NavigationAreaVolumeComponent>();
		std::vector<AINavigation::AreaVolume> volumes;
		volumes.reserve(volumeComponents.size());

		for (auto e : volumeComponents)
		{
			const auto& volume = volumeComponents.get<NavigationAreaVolumeComponent>(e);
			if (!volume.AffectsAgentType(m_AgentTypeID) || !Project::FindNavArea(volume.GetAreaID()))
				continue;

			const AABB bounds = volume.GetWorldBounds();
			if (glm::all(glm::lessThanEqual(bounds.Min, settings.Bounds.Max)) && glm::all(glm::lessThanEqual(settings.Bounds.Min, bounds.Max)))
				volumes.push_back(volume.GetAreaVolume());
		}

		m_NavMesh = AINavigation::Mesh::Create(geometry, triangleAreas, Parent.GetScene()->GetNavAreaCostSources(agentType->ID), volumes, settings, *agentType, m_CrowdSettings);
	}

	NavigationAreaVolumeComponent::NavigationAreaVolumeComponent(const Entity& entity)
		: SceneComponent(entity)
	{
		const auto& areas = Project::GetNavAreas();
		if (!areas.empty())
			m_AreaID = areas.front().ID;

		OnChanged();
	}

	NavigationAreaVolumeComponent& NavigationAreaVolumeComponent::operator=(const NavigationAreaVolumeComponent& other)
	{
		if (this == &other)
			return *this;

		SceneComponent::operator=(other);
		m_AgentTypeIDs = other.m_AgentTypeIDs;
		m_HalfExtents = other.m_HalfExtents;
		m_AreaID = other.m_AreaID;
		m_bAllAgentTypes = other.m_bAllAgentTypes;
		OnChanged();

		return *this;
	}

	void NavigationAreaVolumeComponent::SetAreaID(uint32_t areaID)
	{
		if (m_AreaID == areaID)
			return;

		m_AreaID = areaID;
		OnChanged();
	}

	void NavigationAreaVolumeComponent::SetHalfExtents(const glm::vec3& halfExtents)
	{
		const glm::vec3 clamped = glm::max(halfExtents, glm::vec3(0.f));
		if (m_HalfExtents == clamped)
			return;

		m_HalfExtents = clamped;
		OnChanged();
	}

	void NavigationAreaVolumeComponent::SetAffectsAllAgentTypes(bool bAll)
	{
		if (m_bAllAgentTypes == bAll)
			return;

		m_bAllAgentTypes = bAll;
		OnChanged();
	}

	void NavigationAreaVolumeComponent::SetAgentTypeIDs(const std::vector<uint32_t>& agentTypeIDs)
	{
		if (m_AgentTypeIDs == agentTypeIDs)
			return;

		m_AgentTypeIDs = agentTypeIDs;
		OnChanged();
	}

	bool NavigationAreaVolumeComponent::AffectsAgentType(uint32_t agentTypeID) const
	{
		return m_bAllAgentTypes || std::ranges::contains(m_AgentTypeIDs, agentTypeID);
	}

	AABB NavigationAreaVolumeComponent::GetWorldBounds() const
	{
		return AABB::Transformed(AABB(-m_HalfExtents, m_HalfExtents), GetWorldTransform());
	}

	AINavigation::AreaVolume NavigationAreaVolumeComponent::GetAreaVolume() const
	{
		AINavigation::AreaVolume volume;
		volume.InverseTransform = glm::inverse(Math::ToTransformMatrix(GetWorldTransform()));
		volume.HalfExtents = m_HalfExtents;
		volume.Bounds = GetWorldBounds();
		volume.AreaID = m_AreaID;
		return volume;
	}

	void NavigationAreaVolumeComponent::OnChanged()
	{
		Scene* scene = Parent.GetScene();
		if (!scene)
			return;

		const AABB bounds = GetWorldBounds();
		if (m_LastBounds)
		{
			// Request the rebuild of old region to update nav meshes where this area used to be
			scene->RequestNavMeshRebuild(*m_LastBounds);
		}

		scene->RequestNavMeshRebuild(bounds);
		m_LastBounds = bounds;
	}
	
	NavigationCrowdAgentComponent& NavigationCrowdAgentComponent::operator=(const NavigationCrowdAgentComponent& other)
	{
		if (this == &other)
			return *this;

		Component::operator=(other);
		m_Settings = other.m_Settings;
		m_AgentTypeID = other.m_AgentTypeID;
		bFaceMovementDirection = other.bFaceMovementDirection;
		TurnRate = other.TurnRate;

		RemoveAgent();
		CreateAgent(Parent.GetWorldLocation());

		return *this;
	}
	
	void NavigationCrowdAgentComponent::TeleportAgent(const glm::vec3& location)
	{
		if (!IsValid())
			return;

		glm::vec3 oldLocation;
		const bool bHadLocation = GetLocation(&oldLocation);

		RemoveAgent();
		CreateAgent(location);

		// Otherwise the agent would be moved back to the entity. It's moved by the same amount to keep its offset from the agent
		const EntityMovement movement = Parent.GetMovement();
		glm::vec3 newLocation;
		if (bHadLocation && (movement == EntityMovement::CharacterController || movement == EntityMovement::DynamicRigidBody) && GetLocation(&newLocation))
			Parent.SetWorldLocation(Parent.GetWorldLocation() + (newLocation - oldLocation), PhysicsMove::Teleport);
	}

	const Ref<AINavigation::Mesh>& NavigationCrowdAgentComponent::GetNavMesh() const
	{
		return Parent.GetScene()->GetNavMeshInSlot(IsValid() ? m_NavMeshSlot : Scene::InvalidNavMeshSlot);
	}

	bool NavigationCrowdAgentComponent::SetMoveTarget(const glm::vec3& target, const std::optional<glm::vec3>& searchHalfExtents)
	{
		const auto& navMesh = GetNavMesh();
		if (!navMesh)
			return false;

		return navMesh->GetCrowd().SetMoveTarget(m_AgentIndex, target, searchHalfExtents);
	}

	void NavigationCrowdAgentComponent::ResetMoveTarget()
	{
		if (const auto& navMesh = GetNavMesh())
			navMesh->GetCrowd().ResetMoveTarget(m_AgentIndex);
	}

	bool NavigationCrowdAgentComponent::GetLocation(glm::vec3* outLocation) const
	{
		const auto& navMesh = GetNavMesh();
		if (!navMesh)
			return false;

		return navMesh->GetCrowd().GetAgentLocation(m_AgentIndex, outLocation);
	}

	bool NavigationCrowdAgentComponent::GetVelocity(glm::vec3* outVelocity) const
	{
		const auto& navMesh = GetNavMesh();
		if (!navMesh)
			return false;

		return navMesh->GetCrowd().GetAgentVelocity(m_AgentIndex, outVelocity);
	}

	bool NavigationCrowdAgentComponent::GetDesiredVelocity(glm::vec3* outVelocity) const
	{
		const auto& navMesh = GetNavMesh();
		if (!navMesh)
			return false;

		return navMesh->GetCrowd().GetAgentDesiredVelocity(m_AgentIndex, outVelocity);
	}

	bool NavigationCrowdAgentComponent::IsDrivenByRootMotion() const
	{
		return Parent.HasComponent<SkeletalMeshComponent>() && Parent.GetComponent<SkeletalMeshComponent>().bWasRootMotionApplied;
	}

	MoveRequestState NavigationCrowdAgentComponent::GetAgentTargetState() const
	{
		const auto& navMesh = GetNavMesh();
		if (!navMesh)
			return MoveRequestState::DT_CROWDAGENT_TARGET_NONE;

		return navMesh->GetCrowd().GetAgentTargetState(m_AgentIndex);
	}
	
	void NavigationCrowdAgentComponent::SetSettings(const AINavigation::AgentSettings& settings)
	{
		const bool bSizeChanged = settings.AgentRadius != m_Settings.AgentRadius || settings.AgentHeight != m_Settings.AgentHeight;
		m_Settings = settings;

		const Scene* scene = Parent.GetScene();
		const uint32_t currentNavMeshSlot = IsValid() ? m_NavMeshSlot : Scene::InvalidNavMeshSlot;
		const uint32_t newNavMeshSlot = scene->FindNavMeshSlotForAgent(m_AgentTypeID, m_Settings.AgentRadius, m_Settings.AgentHeight);

		if (bSizeChanged && currentNavMeshSlot != newNavMeshSlot)
		{
			// Recreate to put it into a newly picked nav mesh
			glm::vec3 location = Parent.GetWorldLocation();
			GetLocation(&location);

			RemoveAgent();
			CreateAgent(location);

			return;
		}

		if (const auto& navMesh = GetNavMesh())
			navMesh->GetCrowd().UpdateAgentSettings(m_AgentIndex, m_Settings);
	}

	bool NavigationCrowdAgentComponent::GetCurrentArea(uint32_t* outAreaID) const
	{
		const auto& navMesh = GetNavMesh();
		if (!navMesh)
			return false;

		const dtPolyRef poly = navMesh->GetCrowd().GetAgentPoly(m_AgentIndex);
		if (poly == 0u)
			return false;

		*outAreaID = navMesh->GetPolyArea(poly);
		return *outAreaID != AINavigation::InvalidAreaID;
	}

	bool NavigationCrowdAgentComponent::SetAgentTypeID(uint32_t agentTypeID)
	{
		// An unknown type is kept anyway, so that the agent doesn't move to make it noticable
		const bool bKnown = agentTypeID == AINavigation::AutoAgentTypeID || Project::FindNavAgentType(agentTypeID);
		if (agentTypeID == AINavigation::InvalidAgentTypeID)
			EG_CORE_ERROR("[AINavigation] The crowd agent of `{}` uses an invalid agent type. It won't move", Parent.GetName());
		else if (!bKnown)
			EG_CORE_ERROR("[AINavigation] The crowd agent of `{}` uses the agent type with ID {}, which the project doesn't have. It won't move", Parent.GetName(), agentTypeID);

		if (agentTypeID != m_AgentTypeID)
		{
			m_AgentTypeID = agentTypeID;

			glm::vec3 location = Parent.GetWorldLocation();
			GetLocation(&location);
			RemoveAgent();
			CreateAgent(location);
		}

		return bKnown;
	}
	
	bool NavigationCrowdAgentComponent::CreateAgent(const glm::vec3& location)
	{
		if (IsValid())
			return true;

		Scene* scene = Parent.GetScene();
		const uint32_t slot = scene->FindNavMeshSlotForAgent(m_AgentTypeID, m_Settings.AgentRadius, m_Settings.AgentHeight);
		const auto& navMesh = scene->GetNavMeshInSlot(slot);
		if (!navMesh)
			return false;

		m_AgentIndex = navMesh->GetCrowd().AddAgent(location, m_Settings);
		m_NavMeshSlot = m_AgentIndex != -1 ? slot : Scene::InvalidNavMeshSlot;
		m_LastEntityLocation = location;

		return IsValid();
	}
	
	void NavigationCrowdAgentComponent::RemoveAgent()
	{
		if (!IsValid())
			return;

		if (const auto& navMesh = Parent.GetScene()->GetNavMeshInSlot(m_NavMeshSlot))
			navMesh->GetCrowd().RemoveAgent(m_AgentIndex);

		m_AgentIndex = -1;
		m_NavMeshSlot = Scene::InvalidNavMeshSlot;
	}

	void NavigationCrowdAgentComponent::MoveEntity(Timestep ts)
	{
		if (bFaceMovementDirection)
			FaceMovementDirection(ts);

		// Root motion moved it already.
		// The agent is synced from where it ends up after the physics update
		if (IsDrivenByRootMotion())
			return;

		glm::vec3 location;
		glm::vec3 velocity;
		if (!GetLocation(&location) || !GetVelocity(&velocity))
			return;

		// The crowd moves on the nav mesh and its velocity is horizontal
		velocity.y = 0.f;
		ts = glm::max(0.0001f, float(ts)); // Guard against division by 0 if the game is paused

		switch (Parent.GetMovement())
		{
			case EntityMovement::CharacterController:
			{
				auto& controller = Parent.GetComponent<CharacterControllerComponent>();
				const auto& navMesh = GetNavMesh();
				const glm::vec3 footLocation = controller.GetControllerFootWorldLocation();
				const glm::vec3 displacement = velocity * float(ts);

				// The controller doesn't move by less than its min distance. From a standing position, the crowd speeds the agent up a bit every update,
				// so its first steps can be shorter than that. The agent keeps its velocity then.
				// Otherwise it'd be synced to 0 every update, and the agent would never start moving
				constexpr float minDistance = CharacterControllerComponent::MinMoveDistance;
				if (glm::dot(displacement, displacement) < minDistance * minDistance)
				{
					if (navMesh)
						navMesh->GetCrowd().SetAgentLocation(m_AgentIndex, footLocation, velocity);
					break;
				}

				controller.Move(displacement, minDistance, ts);

				const glm::vec3 newFootLocation = controller.GetControllerFootWorldLocation();
				if (navMesh)
					navMesh->GetCrowd().SetAgentLocation(m_AgentIndex, newFootLocation, (newFootLocation - footLocation) / float(ts));

				break;
			}
			case EntityMovement::DynamicRigidBody:
			{
				// Only while the crowd moves it, so that a standing agent can still be pushed around by physics
				if (GetAgentTargetState() == MoveRequestState::DT_CROWDAGENT_TARGET_NONE && glm::dot(velocity, velocity) < 1e-6f)
					break;

				auto& actor = Parent.GetComponent<RigidBodyComponent>().GetPhysicsActor();
				const glm::vec3 bodyVelocity = actor->GetLinearVelocity();
				actor->SetLinearVelocity(glm::vec3(velocity.x, bodyVelocity.y, velocity.z));
				break;
			}
			case EntityMovement::Location:
				Parent.SetWorldLocation(location, PhysicsMove::Move);
				break;
		}
	}

	void NavigationCrowdAgentComponent::SyncFromEntity(Timestep ts)
	{
		const EntityMovement movement = Parent.GetMovement();
		const glm::vec3 entityLocation = (movement == EntityMovement::CharacterController) ? Parent.GetComponent<CharacterControllerComponent>().GetControllerFootWorldLocation() : Parent.GetWorldLocation();
		const glm::vec3 lastEntityLocation = m_LastEntityLocation;
		m_LastEntityLocation = entityLocation;

		const auto& navMesh = GetNavMesh();
		if (!navMesh)
			return;

		if (movement == EntityMovement::DynamicRigidBody)
		{
			const auto& actor = Parent.GetComponent<RigidBodyComponent>().GetPhysicsActor();
			navMesh->GetCrowd().SetAgentLocation(m_AgentIndex, entityLocation, actor->GetLinearVelocity());
		}
		else if (IsDrivenByRootMotion() && float(ts) > 0.f)
		{
			navMesh->GetCrowd().SetAgentLocation(m_AgentIndex, entityLocation, (entityLocation - lastEntityLocation) / float(ts));
		}
	}

	void NavigationCrowdAgentComponent::FaceMovementDirection(Timestep ts)
	{
		glm::vec3 velocity;
		if (float(ts) <= 0.f || !GetDesiredVelocity(&velocity))
			return;

		velocity.y = 0.f;
		if (glm::dot(velocity, velocity) < 1e-4f)
			return;

		glm::vec3 forward = Parent.GetForwardVector();
		forward.y = 0.f;
		if (glm::dot(forward, forward) < 1e-6f)
			return; // It faces straight up or down

		// Around the world up, the shorter way
		float delta = std::remainder(std::atan2(velocity.x, velocity.z) - std::atan2(forward.x, forward.z), glm::two_pi<float>());
		if (TurnRate > 0.f)
		{
			const float maxStep = glm::radians(TurnRate) * float(ts);
			delta = glm::clamp(delta, -maxStep, maxStep);
		}
		if (glm::abs(delta) < 1e-5f)
			return;

		// Physics bodies keep their velocity
		const Rotator rotation = Rotator(glm::angleAxis(delta, glm::vec3(0.f, 1.f, 0.f))) * Parent.GetWorldRotation();
		Parent.SetWorldRotation(rotation, Parent.GetMovement() == EntityMovement::Location ? PhysicsMove::Move : PhysicsMove::Teleport);
	}
	
	void NativeScriptComponent::OnUpdate(Entity entity, Timestep ts)
	{
		InitScriptsIfNeeded(entity);
		if (Instance)
			Instance->OnUpdate(ts);
	}
	
	void NativeScriptComponent::OnEvent(Entity entity, Event& e)
	{
		InitScriptsIfNeeded(entity);
		if (Instance)
			Instance->OnEvent(e);
	}

	void NativeScriptComponent::Destroy()
	{
		if (Instance)
		{
			Instance->OnDestroy();
			Instance.reset();
		}
		m_TypeHash = 0;
	}

	SceneSequenceComponent::~SceneSequenceComponent()
	{
		ReleaseCameraOverride();
	}

	SceneSequenceComponent& SceneSequenceComponent::operator=(const SceneSequenceComponent& other)
	{
		if (this == &other)
			return *this;

		SceneComponent::operator=(other);

		// Intentionally not copied: a duplicated cutscene starts from the beginning
		m_Player = SceneSequencePlayer();
		m_Player.SetAsset(other.m_Player.GetAsset());
		m_Player.SetPlayRate(other.m_Player.GetPlayRate());

		bAutoPlay = other.bAutoPlay;
		bOverrideLooping = other.bOverrideLooping;
		bLooping = other.bLooping;
		bPlayInWorldSpace = other.bPlayInWorldSpace;
		bDriveCamera = other.bDriveCamera;
		bDrawPathInEditor = other.bDrawPathInEditor;

		Parent.SignalComponentChanged<SceneSequenceComponent>(Notification::OnStateChanged);
		return *this;
	}

	void SceneSequenceComponent::SetAsset(const Ref<AssetSceneSequence>& asset)
	{
		if (m_Player.GetAsset() == asset)
			return;

		Stop();
		m_Player.SetAsset(asset);

		Parent.SignalComponentChanged<SceneSequenceComponent>(Notification::OnStateChanged);
	}

	void SceneSequenceComponent::Play()
	{
		if (!m_Player.GetAsset())
		{
			EG_CORE_WARN("Can't play a scene sequence: no asset is assigned. Entity: {}", Parent.GetName());
			return;
		}

		if (bOverrideLooping)
			m_Player.SetLoopOverride(bLooping);
		else
			m_Player.ClearLoopOverride();

		m_Player.Play();

		// Apply immediately so the very first rendered frame already uses the sequence camera
		// instead of showing one frame through the gameplay camera
		OnUpdate(0.f);
	}

	void SceneSequenceComponent::Pause()
	{
		m_Player.Pause();
	}

	void SceneSequenceComponent::Stop()
	{
		m_Player.Stop();
		ReleaseCameraOverride();
	}

	void SceneSequenceComponent::SetTime(float time)
	{
		m_Player.SetTime(time);

		// Refresh the camera on the spot if we're the one currently driving it
		if (bDriveCamera && !m_Player.IsStopped() && IsOwningCamera())
		{
			m_Player.ApplyToScene(Parent.GetScene(), Parent.GetGUID(), GetBaseTransform());
		}
	}

	void SceneSequenceComponent::OnUpdate(Timestep ts)
	{
		if (m_Player.IsStopped())
			return;

		m_Player.Update(ts);
		if (m_Player.IsStopped())
		{
			ReleaseCameraOverride();
			return;
		}

		// Applied even when this component doesn't drive the camera: post process tracks still
		// override rendering settings while the sequence plays
		m_Player.ApplyToScene(Parent.GetScene(), Parent.GetGUID(), GetBaseTransform(), bDriveCamera);
	}

	void SceneSequenceComponent::SetDriveCameraAllowed(bool bAllowed)
	{
		bDriveCamera = bAllowed;
		// Hand the camera back right away rather than on the next update
		if (!bDriveCamera)
			SceneSequencePlayer::ReleaseScene(Parent.GetScene(), Parent.GetGUID());
	}

	void SceneSequenceComponent::SetOverrideLooping(bool bOverride)
	{
		bOverrideLooping = bOverride;

		if (bOverrideLooping)
			m_Player.SetLoopOverride(bLooping);
		else
			m_Player.ClearLoopOverride();
	}

	void SceneSequenceComponent::SetLoopingEnabled(bool bEnable)
	{
		bLooping = bEnable;
		if (bOverrideLooping)
			m_Player.SetLoopOverride(bLooping);
	}

	void SceneSequenceComponent::OnRemoved()
	{
		ReleaseCameraOverride();
	}

	bool SceneSequenceComponent::IsOwningCamera() const
	{
		return Parent.GetScene()->GetCameraOverrideOwner() == Parent.GetGUID();
	}

	void SceneSequenceComponent::ReleaseCameraOverride()
	{
		if (!Parent)
			return;

		SceneSequencePlayer::ReleaseScene(Parent.GetScene(), Parent.GetGUID());
	}

	AIPerceptionComponent& AIPerceptionComponent::operator=(const AIPerceptionComponent& other)
	{
		if (this == &other)
			return *this;

		SceneComponent::operator=(other);
		m_Settings = other.m_Settings;
		m_EyeBone = other.m_EyeBone;
		return *this;
	}

	void AIPerceptionComponent::SetSettings(const AIPerception::Settings& settings)
	{
		m_Settings = settings;
		m_Settings.Clamp();
	}

	Transform AIPerceptionComponent::GetEyeTransform() const
	{
		if (!m_EyeBone.empty() && Parent.HasComponent<SkeletalMeshComponent>())
		{
			const auto& mesh = Parent.GetComponent<SkeletalMeshComponent>();
			if (mesh.HasBone(m_EyeBone))
				return mesh.GetBoneWorldTransform(m_EyeBone);
		}

		return GetWorldTransform();
	}

	glm::vec3 AIPerceptionSourceComponent::GetSightPoint() const
	{
		const Transform& world = Parent.GetWorldTransform();
		return world.Location + world.Rotation.GetQuat() * m_Settings.SightOffset;
	}
}
