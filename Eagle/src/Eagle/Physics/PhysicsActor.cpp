#include "egpch.h"
#include "PhysicsActor.h"
#include "Eagle/Components/Components.h"
#include "Eagle/Math/Math.h"
#include "PhysXInternal.h"
#include "PhysicsEngine.h"
#include "Eagle/Script/ScriptEngine.h"

namespace Eagle
{
	PhysicsActor::PhysicsActor(const Entity& entity)
	: PhysicsActorBase(entity)
	{
		const auto& rigidBody = m_Entity.GetComponent<RigidBodyComponent>();
		m_BodyType = rigidBody.GetBodyType();
		CreateRigidActor();
	}
	
	PhysicsActor::~PhysicsActor()
	{
		Release();
	}
	
	void PhysicsActor::SetLocation(const glm::vec3& location, bool autowake)
	{
		physx::PxTransform transform = m_RigidActor->getGlobalPose();
		transform.p = PhysXUtils::ToPhysXVector(location);
		m_RigidActor->setGlobalPose(transform, autowake);
	}
	
	void PhysicsActor::SetRotation(const Rotator& rotation, bool autowake)
	{
		physx::PxTransform transform = m_RigidActor->getGlobalPose();
		transform.q = PhysXUtils::ToPhysXQuat(rotation);
		m_RigidActor->setGlobalPose(transform, autowake);
	}
	
	void PhysicsActor::Rotate(const Rotator& rotation, bool autowake)
	{
		physx::PxTransform transform = m_RigidActor->getGlobalPose();
		transform.q *= physx::PxQuat(rotation.GetQuat().x, {1.f, 0.f, 0.f})
					 * physx::PxQuat(rotation.GetQuat().y, {0.f, 1.f, 0.f})
					 * physx::PxQuat(rotation.GetQuat().z, {0.f, 0.f, 1.f});
		
		m_RigidActor->setGlobalPose(transform, autowake);
	}

	void PhysicsActor::SetTransform(const Transform& transform, bool bAutowake)
	{
		m_RigidActor->setGlobalPose(PhysXUtils::ToPhysXTranform(transform), bAutowake);
	}
	
	void PhysicsActor::SetTransform(const Transform& transform, PhysicsMove physicsMove)
	{
		using namespace physx;

		if (physicsMove == PhysicsMove::Skip)
			return;

		const PxTransform pose = PhysXUtils::ToPhysXTranform(transform);
		PxRigidDynamic* dynamic = m_RigidActor->is<PxRigidDynamic>();
		const bool bKinematic = dynamic && dynamic->getRigidBodyFlags().isSet(PxRigidBodyFlag::eKINEMATIC);

		// Reaches the target during the next physics update, pushing what's in its way
		if (physicsMove == PhysicsMove::Move && bKinematic)
		{
			dynamic->setKinematicTarget(pose);
			return;
		}

		// A dynamic body is driven by the simulation, so `Move` teleports it too, keeping its velocity
		m_RigidActor->setGlobalPose(pose);
		if (physicsMove == PhysicsMove::Reset && dynamic && !bKinematic)
		{
			dynamic->setLinearVelocity(PxVec3(0.f));
			dynamic->setAngularVelocity(PxVec3(0.f));
		}
	}

	void PhysicsActor::WakeUp()
	{
		if (IsDynamic())
			m_RigidActor->is<physx::PxRigidDynamic>()->wakeUp();
	}
	
	void PhysicsActor::PutToSleep()
	{
		if (IsDynamic())
			m_RigidActor->is<physx::PxRigidDynamic>()->putToSleep();
	}

	void PhysicsActor::SetCollisionDetectionType(CollisionDetectionType type)
	{
		m_CollisionDetection = type;
		if (!IsDynamic())
		{
			// Cannot set collision detection type for non-dynamic actor
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		actor->setRigidBodyFlag(physx::PxRigidBodyFlag::eENABLE_CCD, m_CollisionDetection == CollisionDetectionType::Continuous);
		actor->setRigidBodyFlag(physx::PxRigidBodyFlag::eENABLE_SPECULATIVE_CCD, m_CollisionDetection == CollisionDetectionType::ContinuousSpeculative);

		for (auto& shape : m_Colliders)
		{
			shape->UpdateFilterData();
		}
	}

	void PhysicsActor::SetPositionSolverIterations(uint32_t iterations)
	{
		if (!IsDynamic())
		{
			// Cannot set solver iterations of non-dynamic actor
			return;
		}
		iterations = glm::clamp(iterations, PhysicsSettings::MinPositionSolverIterations, PhysicsSettings::MaxPositionSolverIterations);

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		actor->setSolverIterationCounts(iterations, GetVelocitySolverIterations());
	}

	uint32_t PhysicsActor::GetPositionSolverIterations() const
	{
		//TODO: check if we can always return 'RigidBodyComponent.GetSolverIterations'
		if (IsDynamic())
		{
			uint32_t iterations = 4, unused;
			m_RigidActor->is<physx::PxRigidDynamic>()->getSolverIterationCounts(iterations, unused);
			return iterations;
		}

		return m_Entity.GetComponent<RigidBodyComponent>().GetPositionSolverIterations();
	}

	void PhysicsActor::SetVelocitySolverIterations(uint32_t iterations)
	{
		if (!IsDynamic())
		{
			// Cannot set solver iterations of non-dynamic actor
			return;
		}
		iterations = glm::clamp(iterations, PhysicsSettings::MinVelocitySolverIterations, PhysicsSettings::MaxVelocitySolverIterations);

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		actor->setSolverIterationCounts(GetPositionSolverIterations(), iterations);
	}

	uint32_t PhysicsActor::GetVelocitySolverIterations() const
	{
		//TODO: check if we can always return 'RigidBodyComponent.GetVelocitySolverIterations'
		if (IsDynamic())
		{
			uint32_t iterations = 1, unused;
			m_RigidActor->is<physx::PxRigidDynamic>()->getSolverIterationCounts(unused, iterations);
			return iterations;
		}

		return m_Entity.GetComponent<RigidBodyComponent>().GetVelocitySolverIterations();
	}
	
	float PhysicsActor::GetMass() const
	{
		//TODO: check if we can always return 'RigidBodyComponent.Mass'
		return !IsDynamic() ? m_Entity.GetComponent<RigidBodyComponent>().GetMass() : m_RigidActor->is<physx::PxRigidDynamic>()->getMass();
	}
	
	void PhysicsActor::SetMass(float mass)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set mass of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		actor->setMass(mass);
		UpdateMassAndInertia();
	}

	void PhysicsActor::SetCenterOfMass(const glm::vec3& location)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set center of mass of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		actor->setCMassLocalPose(physx::PxTransform(PhysXUtils::ToPhysXVector(location)));
		UpdateMassAndInertia();
	}

	void PhysicsActor::UpdateMassAndInertia()
	{
		if (!IsDynamic())
			return;

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		// PhysX computes the inertia of a triangle mesh from its volume, which isn't meaningful for open or two-sided meshes.
		// Triangle meshes are only allowed on kinematic actors, which don't use the inertia, so it's left as is
		std::vector<physx::PxShape*> shapes(actor->getNbShapes());
		actor->getShapes(shapes.data(), (physx::PxU32)shapes.size());
		for (const physx::PxShape* shape : shapes)
		{
			if (shape->getGeometry().getType() == physx::PxGeometryType::eTRIANGLEMESH)
				return;
		}

		const physx::PxVec3 centerOfMass = actor->getCMassLocalPose().p; // Keeping the center of mass that was set
		physx::PxRigidBodyExt::setMassAndUpdateInertia(*actor, actor->getMass(), &centerOfMass);
	}
	
	void PhysicsActor::AddForce(const glm::vec3& force, ForceMode forceMode)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot add force to non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}
		else if (m_Entity.GetComponent<RigidBodyComponent>().IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot add force to Kinamatic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		actor->addForce(PhysXUtils::ToPhysXVector(force), (physx::PxForceMode::Enum)forceMode);
	}

	void PhysicsActor::AddForceAtLocation(const glm::vec3& location, const glm::vec3& force, ForceMode forceMode)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot add force to non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}
		else if (m_Entity.GetComponent<RigidBodyComponent>().IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot add force to Kinamatic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		physx::PxRigidBodyExt::addForceAtPos(*actor, PhysXUtils::ToPhysXVector(force), PhysXUtils::ToPhysXVector(location), (physx::PxForceMode::Enum)forceMode);
	}
	
	void PhysicsActor::AddTorque(const glm::vec3& torque, ForceMode forceMode)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot add torque to non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}
		else if (m_Entity.GetComponent<RigidBodyComponent>().IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot add torque to Kinamatic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		actor->addTorque(PhysXUtils::ToPhysXVector(torque), (physx::PxForceMode::Enum)forceMode);
	}
	
	glm::vec3 PhysicsActor::GetLinearVelocity() const
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get linear velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return glm::vec3(0.f);
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		return PhysXUtils::FromPhysXVector(actor->getLinearVelocity());
	}
	
	void PhysicsActor::SetLinearVelocity(const glm::vec3& velocity)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set linear velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		actor->setLinearVelocity(PhysXUtils::ToPhysXVector(velocity));
	}
	
	glm::vec3 PhysicsActor::GetAngularVelocity() const
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get angular velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return glm::vec3(0.f);
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		return PhysXUtils::FromPhysXVector(actor->getAngularVelocity());
	}
	
	void PhysicsActor::SetAngularVelocity(const glm::vec3& velocity)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set angular velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		actor->setAngularVelocity(PhysXUtils::ToPhysXVector(velocity));
	}
	
	float PhysicsActor::GetMaxLinearVelocity() const
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get max linear velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return 0.f;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		
		return actor->getMaxLinearVelocity();
	}
	
	void PhysicsActor::SetMaxLinearVelocity(float maxVelocity)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set max linear velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		actor->setMaxLinearVelocity(maxVelocity);
	}
	
	float PhysicsActor::GetMaxAngularVelocity() const
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get max angular velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return 0.f;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		return actor->getMaxAngularVelocity();
	}
	
	void PhysicsActor::SetMaxAngularVelocity(float maxVelocity)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set max angular velocity of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		actor->setMaxAngularVelocity(maxVelocity);
	}
	
	void PhysicsActor::SetLinearDamping(float damping)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set linear damping of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		actor->setLinearDamping(damping);
	}
	
	void PhysicsActor::SetAngularDamping(float damping)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set angular damping of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		actor->setAngularDamping(damping);
	}

	float PhysicsActor::GetLinearDamping() const
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get linear damping of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return 0.f;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		return actor->getLinearDamping();
	}

	float PhysicsActor::GetAngularDamping() const
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get angular damping of non-dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return 0.f;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		return actor->getAngularDamping();
	}

	Transform PhysicsActor::GetKinematicTarget() const
	{
		if (!IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get kinematic target of non-kinematic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return {};
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		physx::PxTransform transform;
		actor->getKinematicTarget(transform);
		return PhysXUtils::FromPhysXTransform(transform);
	}

	glm::vec3 PhysicsActor::GetKinematicTargetLocation() const
	{
		if (!IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get kinematic target location of non-kinematic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return glm::vec3(0.f);
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");
		
		physx::PxTransform transform;
		actor->getKinematicTarget(transform);
		return PhysXUtils::FromPhysXVector(transform.p);
	}

	Rotator PhysicsActor::GetKinematicTargetRotation() const
	{
		if (!IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot get kinematic target rotation of non-kinematic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return Rotator{};
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		physx::PxTransform transform;
		actor->getKinematicTarget(transform);
		return PhysXUtils::FromPhysXQuat(transform.q);
	}

	void PhysicsActor::SetKinematicTarget(const glm::vec3& location, const Rotator& rotation)
	{
		if (!IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set kinematic target of non-kinematic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		actor->setKinematicTarget(PhysXUtils::ToPhysXTranform(location, rotation));
	}

	void PhysicsActor::SetKinematicTargetLocation(const glm::vec3& location)
	{
		if (!IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set kinematic target location of non-kinematic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		physx::PxTransform transform;
		actor->getKinematicTarget(transform);
		transform.p = PhysXUtils::ToPhysXVector(location);

		actor->setKinematicTarget(transform);
	}

	void PhysicsActor::SetKinematicTargetRotation(const Rotator& rotation)
	{
		if (!IsKinematic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot set kinematic target rotation of non-kinematic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		physx::PxRigidDynamic* actor = m_RigidActor->is<physx::PxRigidDynamic>();
		EG_CORE_ASSERT(actor, "No actor");

		physx::PxTransform transform;
		actor->getKinematicTarget(transform);
		transform.q = PhysXUtils::ToPhysXQuat(rotation);

		actor->setKinematicTarget(transform);
	}
	
	bool PhysicsActor::IsKinematic() const
	{
		return IsDynamic() && m_Entity.GetComponent<RigidBodyComponent>().IsKinematic();
	}

	bool PhysicsActor::SetKinematic(bool bKinematic)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Static PhysicsActor can't be kinematic. Entity: '{0}'", m_Entity.GetName());
			return false;
		}

		m_RigidActor->is<physx::PxRigidDynamic>()->setRigidBodyFlag(physx::PxRigidBodyFlag::eKINEMATIC, bKinematic);
		return true;
	}

	void PhysicsActor::SetGravityEnabled(bool bEnabled)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Cannot call `SetGravityEnabled`. It's not a dynamic PhysicsActor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		m_RigidActor->setActorFlag(physx::PxActorFlag::eDISABLE_GRAVITY, !bEnabled);
	}

	void PhysicsActor::SetLockFlag(ActorLockFlag flag)
	{
		if (!IsDynamic())
		{
			EG_CORE_WARN("[PhysicsEngine] Can't lock Static Physics Actor. Entity: '{0}'", m_Entity.GetName());
			return;
		}

		m_LockFlags = flag;
		m_RigidActor->is<physx::PxRigidDynamic>()->setRigidDynamicLockFlags((physx::PxRigidDynamicLockFlags)uint32_t(m_LockFlags));
	}

	void PhysicsActor::OnFixedUpdate(Timestep fixedDeltaTime)
	{
		if (!ScriptEngine::IsEntityModuleValid(m_Entity))
			return;

		const Scene* scene = m_Entity.GetScene();
		if (scene && !scene->IsEntityProcessing(m_Entity))
			return;

		ScriptEngine::OnPhysicsUpdateEntity(m_Entity, fixedDeltaTime);
	}
	
	Ref<BoxColliderShape> PhysicsActor::AddCollider(BoxColliderComponent& collider)
	{
		auto shape = MakeRef<BoxColliderShape>(collider, *this);
		m_Colliders.insert(shape);
		UpdateMassAndInertia();
		return shape;
	}

	Ref<SphereColliderShape> PhysicsActor::AddCollider(SphereColliderComponent& collider)
	{
		auto shape = MakeRef<SphereColliderShape>(collider, *this);
		m_Colliders.insert(shape);
		UpdateMassAndInertia();
		return shape;
	}

	Ref<CapsuleColliderShape> PhysicsActor::AddCollider(CapsuleColliderComponent& collider)
	{
		auto shape = MakeRef<CapsuleColliderShape>(collider, *this);
		m_Colliders.insert(shape);
		UpdateMassAndInertia();
		return shape;
	}

	std::array<Ref<MeshShape>, 2> PhysicsActor::AddCollider(MeshColliderComponent& collider)
	{
		const auto& collisionMesh = collider.GetCollisionMeshAsset();
		if (!collisionMesh)
		{
			EG_CORE_ERROR("[Physics Engine] Set collision mesh inside MeshCollider Component. Entity: '{0}'", collider.Parent.GetName());
			return {};
		}

		if (collider.IsConvex())
		{
			auto shape = MakeRef<ConvexMeshShape>(collider, *this);
			if (shape->IsValid())
			{
				m_Colliders.insert(shape);
				UpdateMassAndInertia();
				return { shape, nullptr };
			}
			else
				return {};
		}
		else
		{
			std::array<Ref<MeshShape>, 2> resultShapes;
			auto shapeFront = MakeRef<TriangleMeshShape>(collider, false, *this);
			if (shapeFront->IsValid())
			{
				m_Colliders.insert(shapeFront);
				resultShapes[0] = shapeFront;
			}
			if (collider.IsTwoSided())
			{
				auto shapeBack = MakeRef<TriangleMeshShape>(collider, true, *this);
				if (shapeBack->IsValid())
				{
					m_Colliders.insert(shapeBack);
					resultShapes[1] = shapeBack;
				}
			}
			UpdateMassAndInertia();
			return resultShapes;
		}
	}

	bool PhysicsActor::RemoveCollider(const Ref<ColliderShape>& shape)
	{
		auto it = m_Colliders.find(shape);
		if (it != m_Colliders.end())
		{
			ColliderShape* collider = it->get();
			m_RigidActor->detachShape(*collider->GetShape());
			m_Colliders.erase(it);
			UpdateMassAndInertia();
			return true;
		}
		return false;
	}

	void PhysicsActor::RemoveAllColliders()
	{
		for (auto& collider : m_Colliders)
		{
			m_RigidActor->detachShape(*collider->GetShape());
		}
		m_Colliders.clear();
	}

	void PhysicsActor::Release()
	{
		RemoveAllColliders();
		m_RigidActor->release();
		m_RigidActor = nullptr;
	}

	void PhysicsActor::CreateRigidActor()
	{
		auto& physics = PhysXInternal::GetPhysics();
		const Transform& transform = m_Entity.GetWorldTransform();

		if (m_BodyType == PhysicsBodyType::Static)
		{
			m_RigidActor = physics.createRigidStatic(PhysXUtils::ToPhysXTranform(transform));
		}
		else
		{
			m_RigidActor = physics.createRigidDynamic(PhysXUtils::ToPhysXTranform(transform));

			const auto& rigidBody = m_Entity.GetComponent<RigidBodyComponent>();
			SetLinearDamping(rigidBody.GetLinearDamping());
			SetAngularDamping(rigidBody.GetAngularDamping());
			SetKinematic(rigidBody.IsKinematic());
			SetLockFlag(rigidBody.GetLockFlags());
			SetGravityEnabled(rigidBody.IsGravityEnabled());
			SetMaxLinearVelocity(rigidBody.GetMaxLinearVelocity());
			SetMaxAngularVelocity(rigidBody.GetMaxAngularVelocity());
			SetPositionSolverIterations(rigidBody.GetPositionSolverIterations());
			SetVelocitySolverIterations(rigidBody.GetVelocitySolverIterations());
			SetCollisionDetectionType(rigidBody.GetCollisionDetectionType());
			SetMass(rigidBody.GetMass());
			SetCenterOfMass(rigidBody.GetCenterOfMass());
		}

		m_RigidActor->userData = this;
		if (PhysicsEngine::IsVisualDebuggingSupported())
		{
			m_Name = m_Entity.GetName();
			m_RigidActor->setName(m_Name.c_str());
		}
	}
	
	void PhysicsActor::SynchronizeTransform()
	{
		Transform transform = PhysXUtils::FromPhysXTransform(m_RigidActor->getGlobalPose());
		transform.Scale3D = m_Entity.GetWorldScale();
		m_Entity.SetWorldTransform(transform, PhysicsMove::Skip);
	}
}
