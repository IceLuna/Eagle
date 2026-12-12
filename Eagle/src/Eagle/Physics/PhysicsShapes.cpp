#include "egpch.h"
#include "PhysicsShapes.h"
#include "PhysXInternal.h"
#include "PhysicsMaterial.h"
#include "PhysicsActor.h"
#include "PhysXCookingFactory.h"
#include "Eagle/Components/Components.h"

namespace Eagle
{
	static physx::PxMaterial* GetMaterial_Internal(const Ref<AssetPhysicsMaterial>& materialAsset)
	{
		const Ref<PhysicsMaterial>& material = materialAsset ? materialAsset->GetMaterial() : PhysicsEngine::GetDefaultMaterial();
		return (physx::PxMaterial*)material->GetNativeHandle();
	}

	void ColliderShape::SetPhysicsMaterial(const Ref<AssetPhysicsMaterial>& materialAsset)
	{
		physx::PxMaterial* material = GetMaterial_Internal(materialAsset);
		m_Shape->setMaterials(&material, 1);
	}

	void ColliderShape::SetIsTrigger(bool bTrigger)
	{
		if (bTrigger && m_Type == ColliderType::TriangleMesh)
		{
			// PhysX doesn't support triangle mesh triggers
			EG_CORE_WARN("Non-convex mesh colliders can't be triggers. Make the mesh collider convex to use it as a trigger");
			bTrigger = false;
		}

		m_IsTrigger = bTrigger;
		UpdateCollisionFlags();
	}

	void ColliderShape::SetRelativeLocationAndRotation(const Transform& transform)
	{
		const physx::PxTransform pose = PhysXUtils::ToPhysXTranform(transform).getNormalized();
		if (m_Shape->getLocalPose() == pose)
			return;

		m_Shape->setLocalPose(pose);
		UpdateActorMassAndInertia();
	}

	void ColliderShape::SetShowCollision(bool bShowCollision)
	{
		m_Shape->setFlag(physx::PxShapeFlag::Enum::eVISUALIZATION, bShowCollision);
	}

	void ColliderShape::SetCollisionEnabled(bool bEnabled)
	{
		m_CollisionEnabled = bEnabled;
		UpdateCollisionFlags();
	}

	void ColliderShape::UpdateCollisionFlags()
	{
		using namespace physx;

		// All flags are set at once because PhysX validates every change, and rejects any state where a shape is both a trigger and a simulation shape.
		// So setting the flags one by one fails when the trigger flag is cleared after the simulation flag is set, and the shape ends up with neither
		PxShapeFlags flags = m_Shape->getFlags();
		flags.clear(PxShapeFlag::eSIMULATION_SHAPE);
		flags.clear(PxShapeFlag::eTRIGGER_SHAPE);
		flags.clear(PxShapeFlag::eSCENE_QUERY_SHAPE);

		if (m_CollisionEnabled)
		{
			flags |= m_IsTrigger ? PxShapeFlag::eTRIGGER_SHAPE : PxShapeFlag::eSIMULATION_SHAPE;
			flags |= PxShapeFlag::eSCENE_QUERY_SHAPE;
		}

		const PxShapeFlags oldFlags = m_Shape->getFlags();
		if (flags != oldFlags)
		{
			m_Shape->setFlags(flags);
			if (flags.isSet(PxShapeFlag::eSIMULATION_SHAPE) != oldFlags.isSet(PxShapeFlag::eSIMULATION_SHAPE))
				UpdateActorMassAndInertia(); // Only simulation shapes contribute to the mass
		}
	}

	void ColliderShape::UpdateActorMassAndInertia()
	{
		if (physx::PxRigidActor* actor = m_Shape->getActor())
			((PhysicsActor*)actor->userData)->UpdateMassAndInertia();
	}
	
	void ColliderShape::SetCollisionGroup(CollisionGroup group)
	{
		m_CollisionGroup = group;
		UpdateFilterData();
	}
	
	void ColliderShape::SetInteractingCollisionGroup(CollisionGroup group)
	{
		m_InteractingCollisionGroup = group;
		UpdateFilterData();
	}

	void ColliderShape::UpdateFilterData()
	{
		CollisionDetectionType collisionDetection = ((PhysicsActor*)m_Shape->getActor()->userData)->GetCollisionDetectionType();
		physx::PxFilterData filterData = PhysXUtils::GetPxFilterData(m_CollisionGroup, m_InteractingCollisionGroup, collisionDetection);
		m_Shape->setSimulationFilterData(filterData);
		m_Shape->setQueryFilterData(filterData);
	}

	BoxColliderShape::BoxColliderShape(const BoxColliderComponent& component, PhysicsActor& actor)
	: ColliderShape(ColliderType::Box)
	{
		auto& physics = PhysXInternal::GetPhysics();
		const auto& materialAsset = component.GetPhysicsMaterialAsset();
		physx::PxMaterial* material = GetMaterial_Internal(materialAsset);

		m_ColliderScale = component.GetWorldTransform().Scale3D * component.GetSize();
		physx::PxBoxGeometry geometry = physx::PxBoxGeometry(m_ColliderScale.x * 0.5f, m_ColliderScale.y * 0.5f, m_ColliderScale.z * 0.5f);
		m_Shape = physx::PxRigidActorExt::createExclusiveShape(*actor.GetPhysXActor(), geometry, *material);
		m_Shape->setLocalPose(PhysXUtils::ToPhysXTranform(component.GetShapeLocalPose()));
		m_Shape->userData = this;
		SetShowCollision(component.IsCollisionVisible());
		SetIsTrigger(component.IsTrigger());
		SetCollisionGroup(component.GetCollisionGroup());
		SetInteractingCollisionGroup(component.GetInteractingCollisionGroup());
		SetCollisionEnabled(component.IsCollisionEnabled());
	}

	void BoxColliderShape::SetSize(const glm::vec3& size)
	{
		const glm::vec3 absSize = glm::max(glm::vec3(0.000001f), glm::abs(size));
		if (m_ColliderScale == absSize)
			return;

		m_ColliderScale = absSize;
		physx::PxBoxGeometry geometry = physx::PxBoxGeometry(m_ColliderScale.x * 0.5f, m_ColliderScale.y * 0.5f, m_ColliderScale.z * 0.5f);
		m_Shape->setGeometry(geometry);
		UpdateActorMassAndInertia();
	}

	void BoxColliderShape::GetGeometry(std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices, const AABB* optionalBounds) const
	{
		const physx::PxGeometry& geom = m_Shape->getGeometry();
		if (geom.getType() == physx::PxGeometryType::eBOX)
		{
			const auto& boxGeom = static_cast<const physx::PxBoxGeometry&>(geom);
			PhysXUtils::GetBoxGeometry(boxGeom, vertices, indices);
		}
	}

	SphereColliderShape::SphereColliderShape(const SphereColliderComponent& component, PhysicsActor& actor)
	: ColliderShape(ColliderType::Sphere)
	{
		auto& physics = PhysXInternal::GetPhysics();
		const auto& materialAsset = component.GetPhysicsMaterialAsset();
		physx::PxMaterial* material = GetMaterial_Internal(materialAsset);

		const auto& scale = component.GetWorldTransform().Scale3D;
		const float largestAxis = glm::max(scale.x, glm::max(scale.y, scale.z));
		const float radius = glm::max(0.000001f, glm::abs(largestAxis * component.GetRadius()));
		m_ColliderScale = glm::vec3(radius);

		physx::PxSphereGeometry geometry = physx::PxSphereGeometry(radius);
		m_Shape = physx::PxRigidActorExt::createExclusiveShape(*actor.GetPhysXActor(), geometry, *material);
		m_Shape->setLocalPose(PhysXUtils::ToPhysXTranform(component.GetShapeLocalPose()));
		m_Shape->userData = this;
		SetShowCollision(component.IsCollisionVisible());
		SetIsTrigger(component.IsTrigger());
		SetCollisionGroup(component.GetCollisionGroup());
		SetInteractingCollisionGroup(component.GetInteractingCollisionGroup());
		SetCollisionEnabled(component.IsCollisionEnabled());
	}

	void SphereColliderShape::SetRadius(float radius)
	{
		const float absRadius = glm::max(0.000001f, glm::abs(radius));
		if (m_ColliderScale.x == absRadius)
			return;

		m_ColliderScale = glm::vec3(absRadius);
		physx::PxSphereGeometry geometry = physx::PxSphereGeometry(m_ColliderScale.x);
		m_Shape->setGeometry(geometry);
		UpdateActorMassAndInertia();
	}

	void SphereColliderShape::GetGeometry(std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices, const AABB* optionalBounds) const
	{
		constexpr uint32_t numStacks = 48u;
		constexpr uint32_t numSlices = 48u;

		const physx::PxGeometry& geom = m_Shape->getGeometry();
		if (geom.getType() == physx::PxGeometryType::eSPHERE)
		{
			const auto& sphereGeom = static_cast<const physx::PxSphereGeometry&>(geom);
			PhysXUtils::GetSphereGeometry(sphereGeom, vertices, indices, numStacks, numSlices);
		}
	}
	
	CapsuleColliderShape::CapsuleColliderShape(const CapsuleColliderComponent& component, PhysicsActor& actor)
	: ColliderShape(ColliderType::Capsule)
	{
		auto& physics = PhysXInternal::GetPhysics();
		const auto& materialAsset = component.GetPhysicsMaterialAsset();
		physx::PxMaterial* material = GetMaterial_Internal(materialAsset);

		const auto& scale = component.GetWorldTransform().Scale3D;
		const float radius = glm::max(0.000001f, glm::abs(glm::max(scale.x, scale.z) * component.GetRadius()));
		const float height = glm::max(0.000001f, glm::abs(scale.y * component.GetHeight()));
		m_ColliderScale = glm::vec3(radius, height, 1.f);

		physx::PxCapsuleGeometry geometry = physx::PxCapsuleGeometry(radius, height * 0.5f);
		m_Shape = physx::PxRigidActorExt::createExclusiveShape(*actor.GetPhysXActor(), geometry, *material);
		m_Shape->setLocalPose(PhysXUtils::ToPhysXTranform(component.GetShapeLocalPose()));
		m_Shape->userData = this;

		SetShowCollision(component.IsCollisionVisible());
		SetIsTrigger(component.IsTrigger());
		SetCollisionGroup(component.GetCollisionGroup());
		SetInteractingCollisionGroup(component.GetInteractingCollisionGroup());
		SetCollisionEnabled(component.IsCollisionEnabled());
	}

	void CapsuleColliderShape::SetHeightAndRadius(float height, float radius)
	{
		const float absRadius = glm::max(0.000001f, glm::abs(radius));
		const float absHeight = glm::max(0.000001f, glm::abs(height));

		if (m_ColliderScale.x == absRadius && m_ColliderScale.y == absHeight)
			return;

		m_ColliderScale = glm::vec3(absRadius, absHeight, 1.f);
		physx::PxCapsuleGeometry geometry = physx::PxCapsuleGeometry(m_ColliderScale.x, m_ColliderScale.y * 0.5f);
		m_Shape->setGeometry(geometry);
		UpdateActorMassAndInertia();
	}

	void CapsuleColliderShape::GetGeometry(std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices, const AABB* optionalBounds) const
	{
		constexpr uint32_t numStacks = 48u;
		constexpr uint32_t numSlices = 48u;

		const physx::PxGeometry& geom = m_Shape->getGeometry();
		if (geom.getType() == physx::PxGeometryType::eCAPSULE)
		{
			const auto& capsuleGeom = static_cast<const physx::PxCapsuleGeometry&>(geom);
			PhysXUtils::GetCapsuleGeometry(capsuleGeom, vertices, indices, numStacks, numSlices);
		}
	}
	
	ConvexMeshShape::ConvexMeshShape(const MeshColliderComponent& component, PhysicsActor& actor)
		: MeshShape(ColliderType::ConvexMesh)
	{
		bValid = component.IsConvex();
		EG_CORE_ASSERT(bValid, "Component is not Convex");

		if (!bValid)
			return;

		const auto& materialAsset = component.GetPhysicsMaterialAsset();
		physx::PxMaterial* material = GetMaterial_Internal(materialAsset);

		ScopedDataBuffer colliderData;
		CookingResult cookingResult = PhysXCookingFactory::CookMesh(component.GetCollisionMeshAsset(), component.IsConvex(), false, &colliderData);

		if (cookingResult != CookingResult::Success)
		{
			EG_CORE_ERROR("[Physics Engine] Cooking mesh failed");
			bValid = false;
			return;
		}

		m_ColliderScale = component.GetWorldTransform().Scale3D;

		physx::PxDefaultMemoryInputData input((physx::PxU8*)colliderData.Data(), (physx::PxU32)colliderData.Size());
		m_ConvexMesh = PhysXInternal::GetPhysics().createConvexMesh(input);
		physx::PxConvexMeshGeometry convexGeometry = physx::PxConvexMeshGeometry(m_ConvexMesh,
													 physx::PxMeshScale(PhysXUtils::ToPhysXVector(m_ColliderScale)));

		convexGeometry.meshFlags = physx::PxConvexMeshGeometryFlag::Enum::eTIGHT_BOUNDS;

		m_Shape = physx::PxRigidActorExt::createExclusiveShape(*actor.GetPhysXActor(), convexGeometry, *material);
		m_Shape->setLocalPose(PhysXUtils::ToPhysXTranform(component.GetShapeLocalPose()));
		SetShowCollision(component.IsCollisionVisible());
		SetIsTrigger(component.IsTrigger());
		SetCollisionGroup(component.GetCollisionGroup());
		SetInteractingCollisionGroup(component.GetInteractingCollisionGroup());
		SetCollisionEnabled(component.IsCollisionEnabled());

		m_Shape->userData = this;
	}

	void ConvexMeshShape::SetScale(const glm::vec3& scale)
	{
		const glm::vec3 absScale = glm::max(glm::vec3(0.000001f), glm::abs(scale));
		if (m_ColliderScale == absScale)
			return;

		m_ColliderScale = absScale;
		physx::PxConvexMeshGeometry convexGeometry = physx::PxConvexMeshGeometry(m_ConvexMesh,
			physx::PxMeshScale(PhysXUtils::ToPhysXVector(m_ColliderScale)));

		convexGeometry.meshFlags = physx::PxConvexMeshGeometryFlag::Enum::eTIGHT_BOUNDS;

		m_Shape->setGeometry(convexGeometry);
		UpdateActorMassAndInertia();
	}

	void ConvexMeshShape::GetGeometry(std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices, const AABB* optionalBounds) const
	{
		const physx::PxGeometry& geom = m_Shape->getGeometry();
		if (geom.getType() == physx::PxGeometryType::eCONVEXMESH)
		{
			const auto& meshGeom = static_cast<const physx::PxConvexMeshGeometry&>(geom);
			PhysXUtils::GetConvexMeshGeometry(meshGeom, vertices, indices);
		}
	}
	
	TriangleMeshShape::TriangleMeshShape(const MeshColliderComponent& component, bool bFlip, PhysicsActor& actor)
		: MeshShape(ColliderType::TriangleMesh)
	{
		bValid = !component.IsConvex();
		EG_CORE_ASSERT(bValid, "Component is Convex");
		
		if (!bValid)
			return;

		const auto& materialAsset = component.GetPhysicsMaterialAsset();
		physx::PxMaterial* material = GetMaterial_Internal(materialAsset);

		ScopedDataBuffer colliderData;
		CookingResult cookingResult = PhysXCookingFactory::CookMesh(component.GetCollisionMeshAsset(), component.IsConvex(), bFlip, &colliderData);

		if (cookingResult != CookingResult::Success)
		{
			EG_CORE_ERROR("[Physics Engine] Cooking mesh failed");
			bValid = false;
			return;
		}

		m_ColliderScale = component.GetWorldTransform().Scale3D;

		physx::PxDefaultMemoryInputData input((physx::PxU8*)colliderData.Data(), (physx::PxU32)colliderData.Size());
		m_TriMesh = PhysXInternal::GetPhysics().createTriangleMesh(input);
		physx::PxTriangleMeshGeometry triGeometry = physx::PxTriangleMeshGeometry(m_TriMesh,
			physx::PxMeshScale(PhysXUtils::ToPhysXVector(m_ColliderScale)));

		m_Shape = physx::PxRigidActorExt::createExclusiveShape(*actor.GetPhysXActor(), triGeometry, *material);
		m_Shape->setLocalPose(PhysXUtils::ToPhysXTranform(component.GetShapeLocalPose()));
		SetShowCollision(component.IsCollisionVisible());
		SetIsTrigger(component.IsTrigger());
		SetCollisionGroup(component.GetCollisionGroup());
		SetInteractingCollisionGroup(component.GetInteractingCollisionGroup());
		SetCollisionEnabled(component.IsCollisionEnabled());

		m_Shape->userData = this;
	}

	void TriangleMeshShape::SetScale(const glm::vec3& scale)
	{
		const glm::vec3 absScale = glm::max(glm::vec3(0.000001f), glm::abs(scale));
		if (m_ColliderScale == absScale)
			return;

		m_ColliderScale = absScale;
		physx::PxTriangleMeshGeometry triGeometry = physx::PxTriangleMeshGeometry(m_TriMesh,
			physx::PxMeshScale(PhysXUtils::ToPhysXVector(m_ColliderScale)));
		m_Shape->setGeometry(triGeometry);
	}
	
	void TriangleMeshShape::GetGeometry(std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices, const AABB* optionalBounds) const
	{
#if 0
		const auto& meshAsset = shape.GetCollisionMeshAsset();
		if (meshAsset)
		{
			const auto& mesh = meshAsset->GetMesh();
			const auto& meshVertices = mesh->GetVertices();
			vertices.reserve(meshVertices.size());
			indices.reserve(mesh->GetTotalIndicesCount());
			for (const auto& vertex : meshVertices)
				vertices.push_back(vertex.Position);
			for (uint32_t i = 0; i < mesh->GetMaterialSlotsCount(); ++i)
			{
				const auto& meshIndices = mesh->GetIndices(i);
				for (const auto& index : meshIndices)
					indices.push_back(index);
			}
		}
#else
		const physx::PxGeometry& geom = m_Shape->getGeometry();
		if (geom.getType() == physx::PxGeometryType::eTRIANGLEMESH)
		{
			const auto& meshGeom = static_cast<const physx::PxTriangleMeshGeometry&>(geom);
			PhysXUtils::GetTriangleMeshGeometry(meshGeom, vertices, indices);
		}
#endif
	}
}
