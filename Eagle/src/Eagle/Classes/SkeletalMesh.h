#pragma once

#include "Eagle/Core/GUID.h"
#include "Eagle/Renderer/RendererUtils.h"
#include "Eagle/Math/AABB.h"
#include "Eagle/Math/Transform.h"
#include "Eagle/Physics/PhysicsEngine.h"
#include "Eagle/Utils/MeshProcessing.h"

#include <vector>
#include <functional>
#include <glm/glm.hpp>
#include <ankerl/unordered_dense.h>

namespace Eagle
{
	class AssetPhysicsMaterial;

	struct SkeletalVertex
	{
		glm::vec3 Position;
		glm::vec3 Normal;
		glm::vec3 Tangent;
		glm::vec2 TexCoords;
		uint16_t Weights[EG_MAX_BONES_PER_VERTEX] = { 0, 0, 0, 0 }; // unorm16
		uint16_t BoneID[EG_MAX_BONES_PER_VERTEX] = { 0, 0, 0, 0 };

		bool operator==(const SkeletalVertex& other) const
		{
			return Position == other.Position &&
				Normal == other.Normal &&
				Tangent == other.Tangent &&
				TexCoords == other.TexCoords &&
				Weights[0] == other.Weights[0] &&
				Weights[1] == other.Weights[1] &&
				Weights[2] == other.Weights[2] &&
				Weights[3] == other.Weights[3] &&
				BoneID[0] == other.BoneID[0] &&
				BoneID[1] == other.BoneID[1] &&
				BoneID[2] == other.BoneID[2] &&
				BoneID[3] == other.BoneID[3];
		}

		bool operator!=(const SkeletalVertex& other) const
		{
			return !((*this) == other);
		}
	};

	struct BoneNode
	{
	private:
		std::string m_Name;
		uint64_t m_NameHash = 0;
	public:
		glm::mat4 Transformation = glm::mat4(1.f);
		std::vector<BoneNode> Children;
		bool bVirtualBone = false;

		void SetName(const std::string& name)
		{
			m_Name = name;
			m_NameHash = Utils::CalculateBoneNameHash(m_Name);
		}

		void SetName(std::string&& name)
		{
			m_Name = std::move(name);
			m_NameHash = Utils::CalculateBoneNameHash(m_Name);
		}

		// Finds a node with the required name
		// Returns true on success and sets `outNode` to point to that node
		bool FindNode(const std::string& name, BoneNode** outNode);
		bool FindNode(uint64_t nameHash, BoneNode** outNode);
		bool FindNode(const std::string& name, const BoneNode** outNode) const;
		bool FindNode(uint64_t nameHash, const BoneNode** outNode) const;

		const std::string& GetName() const { return m_Name; }
		uint64_t GetNameHash() const { return m_NameHash; }

		bool operator==(const BoneNode& other) const = default;
	};

	struct BoneInfo
	{
		glm::mat4 Offset = glm::mat4(1.f); // From model space to bone space
		uint32_t BoneID = 0;
	};

	// TODO: Optimize these structs by using `std::vector` and storing indices into it, instead of making a look-up into a hash map
	// string - bone name
	using BonesMap = ankerl::unordered_dense::map<std::string, BoneInfo>;
	using BonesMapByHash = ankerl::unordered_dense::map<uint64_t, BoneInfo>;

	struct SkeletalMeshInfo
	{
	private:
		BonesMap m_BoneInfoMap;
		BonesMapByHash m_BoneInfoMapByHash;

	public:
		glm::mat4 InverseTransform = glm::mat4(1.f);
		glm::mat4 CoordCorrection = glm::mat4(1.f); // Stores matrix that can be used for coord system correction, since some imported meshes can have different basis

		// One entry per bone in the skeleton, in parent-before-child (topological) order.
		// Precomputed so that per-frame pose evaluation (`FinalizePose`, `BlendPoses`, etc.) can walk a flat array
		// instead of recursing through `BoneNode::Children` every frame for every bone.
		struct FlatBoneNode
		{
			const BoneNode* Node = nullptr;
			const BoneNode* ParentNode = nullptr; // nullptr for the root bone
			int32_t ParentIndex = -1; // Index into `GetFlattenedBones()`, -1 for the root bone

			// Cached `BoneInfo` of this node, so that `FinalizePose` doesn't need a hash look-up per bone per frame
			glm::mat4 Offset = glm::mat4(1.f);
			uint32_t BoneID = 0;
			bool bHasBoneInfo = false;
		};

		SkeletalMeshInfo() = default;

		SkeletalMeshInfo(const SkeletalMeshInfo& other)
			: m_BoneInfoMap(other.m_BoneInfoMap)
			, m_BoneInfoMapByHash(other.m_BoneInfoMapByHash)
			, InverseTransform(other.InverseTransform)
			, CoordCorrection(other.CoordCorrection)
			, m_RootBone(other.m_RootBone)
		{
			BuildFlattenedBones();
		}

		SkeletalMeshInfo(SkeletalMeshInfo&& other) noexcept
			: m_BoneInfoMap(std::move(other.m_BoneInfoMap))
			, m_BoneInfoMapByHash(std::move(other.m_BoneInfoMapByHash))
			, InverseTransform(other.InverseTransform)
			, CoordCorrection(other.CoordCorrection)
			, m_RootBone(std::move(other.m_RootBone))
		{
			other.m_FlattenedBones.clear();
			BuildFlattenedBones();
		}

		SkeletalMeshInfo& operator=(const SkeletalMeshInfo& other)
		{
			if (this != &other)
			{
				m_BoneInfoMap = other.m_BoneInfoMap;
				m_BoneInfoMapByHash = other.m_BoneInfoMapByHash;
				InverseTransform = other.InverseTransform;
				CoordCorrection = other.CoordCorrection;
				m_RootBone = other.m_RootBone;
				BuildFlattenedBones();
			}
			return *this;
		}

		SkeletalMeshInfo& operator=(SkeletalMeshInfo&& other) noexcept
		{
			if (this != &other)
			{
				m_BoneInfoMap = std::move(other.m_BoneInfoMap);
				m_BoneInfoMapByHash = std::move(other.m_BoneInfoMapByHash);
				InverseTransform = other.InverseTransform;
				CoordCorrection = other.CoordCorrection;
				m_RootBone = std::move(other.m_RootBone);
				other.m_FlattenedBones.clear();
				BuildFlattenedBones();
			}
			return *this;
		}

		const BoneNode& GetRootBone() const { return m_RootBone; }
		const std::vector<FlatBoneNode>& GetFlattenedBones() const { return m_FlattenedBones; }

		void SetRootBone(BoneNode rootBone)
		{
			m_RootBone = std::move(rootBone);
			BuildFlattenedBones();
		}

		// Calls `func(BoneNode& root)` to modify the bone tree, then rebuilds the cached data.
		// Returns what `func` returns.
		// Note: while `func` runs, `GetFlattenedBones()` may still describe the tree from before the edit.
		template<typename Func>
		decltype(auto) EditBones(Func&& func)
		{
			struct RebuildOnExit
			{
				SkeletalMeshInfo* Info;
				~RebuildOnExit() { Info->BuildFlattenedBones(); }
			} rebuild{ this };

			return func(m_RootBone);
		}

		// Calls `func(BoneNode& bone)` for a bone of this skeleton, then rebuilds the cached data.
		// Returns what `func` returns.
		template<typename Func>
		decltype(auto) EditBone(const BoneNode& bone, Func&& func)
		{
			EG_CORE_ASSERT(OwnsBone(bone), "The bone doesn't belong to this skeleton");

			return EditBones([&](BoneNode&) -> decltype(auto)
			{
				// Safe: `bone` is part of `m_RootBone`, which isn't const. It's only exposed as const so that edits go through here
				return func((BoneNode&)(bone));
			});
		}

		bool OwnsBone(const BoneNode& bone) const
		{
			for (const auto& entry : m_FlattenedBones)
				if (entry.Node == &bone)
					return true;

			return false;
		}

		uint32_t GetNumBoneTransforms() const { return m_NumBoneTransforms; }

		void SetBonesInfoMap(BonesMap&& other)
		{
			m_BoneInfoMap = std::move(other);
			
			m_BoneInfoMapByHash.clear();
			for (const auto& [name, value] : m_BoneInfoMap)
			{
				m_BoneInfoMapByHash.emplace(Utils::CalculateBoneNameHash(name), value);
			}
			BuildFlattenedBones();
		}

		const BonesMap& GetBoneInfoMap() const { return m_BoneInfoMap; }

		auto FindBoneInfo(const std::string& name) const
		{
			return m_BoneInfoMap.find(name);
		}

		auto FindBoneInfo(uint64_t nameHash) const
		{
			return m_BoneInfoMapByHash.find(nameHash);
		}

		bool IsValid(const BonesMap::const_iterator& it) const
		{
			return it != m_BoneInfoMap.end();
		}

		bool IsValid(const BonesMapByHash::const_iterator& it) const
		{
			return it != m_BoneInfoMapByHash.end();
		}

	private:
		void BuildFlattenedBones()
		{
			m_FlattenedBones.clear();
			m_NumBoneTransforms = 0;
			std::function<void(const BoneNode&, const BoneNode*, int32_t)> visit =
				[this, &visit](const BoneNode& node, const BoneNode* parentNode, int32_t parentIndex)
			{
				const int32_t myIndex = (int32_t)m_FlattenedBones.size();
				FlatBoneNode& entry = m_FlattenedBones.emplace_back();
				entry.Node = &node;
				entry.ParentNode = parentNode;
				entry.ParentIndex = parentIndex;
				if (auto it = m_BoneInfoMapByHash.find(node.GetNameHash()); it != m_BoneInfoMapByHash.end())
				{
					entry.Offset = it->second.Offset;
					entry.BoneID = it->second.BoneID;
					entry.bHasBoneInfo = true;
					m_NumBoneTransforms = glm::max(m_NumBoneTransforms, entry.BoneID + 1u);
				}

				for (const auto& child : node.Children)
					visit(child, &node, myIndex);
			};
			visit(m_RootBone, nullptr, -1);
		}

	private:
		BoneNode m_RootBone;
		std::vector<FlatBoneNode> m_FlattenedBones;
		uint32_t m_NumBoneTransforms = 0;
	};

	struct SkeletalRagdollBone
	{
		glm::mat4 LocalTransform = glm::mat4(1.f);
		std::string Name;
		AABB AABB;
		std::vector<SkeletalRagdollBone> Children;

		struct UserSettings
		{
			Transform UserOffset;
			Ref<AssetPhysicsMaterial> Material;
			uint32_t PositionSolverIterations = 8;
			uint32_t VelocitySolverIterations = 2;
			float LinearDamping = 0.1f;
			float Mass = 1.f;
			float AngularDamping = 0.1f;
			bool bEnableSimulation = true;
			bool bEnableCollision = true;
			enum ShapeType
			{
				Box, Sphere, Capsule
			} Shape = ShapeType::Capsule;

			bool operator== (const UserSettings&) const = default;
		} Settings;

		bool operator==(const SkeletalRagdollBone& other) const = default;
	};

	// The settings a ragdoll is generated with
	struct RagdollGenerationSettings
	{
		float MinBoneSize = 0.1f; // Smaller bones are merged
		float MaxTwist = 22.5f;
		float MaxSwing = 45.f;

		bool operator==(const RagdollGenerationSettings&) const = default;
	};

	// The settings of a skeletal mesh that can be edited
	struct SkeletalMeshSettings
	{
		std::vector<Ref<AssetMaterial>> Materials;
		BoneNode RootBone;
		SkeletalRagdollBone RagdollRoot;
		RagdollGenerationSettings Ragdoll; // What `RagdollRoot` was generated with
		CollisionDetectionType CollisionDetection = CollisionDetectionType::Discrete;
		CollisionGroup Group = s_DefaultCollisionGroup;
		CollisionGroup InteractingGroup = s_DefaultInteractingCollisionGroup;

		// The project's collision groups that `Group` and `InteractingGroup` refer to.
		// Groups are stored as bits, and the bit of a removed group can be reused by a group that's added later.
		// So when the settings are applied, only the bits of the groups that are still the same are kept. Empty means the current groups.
		// Not compared
		std::vector<GUID64> CollisionGroupGUIDs;

		size_t GetMemoryUsage() const;

		// Compares the ragdoll, its generation settings and its collision settings
		bool HasSameRagdoll(const SkeletalMeshSettings& other) const;
		bool operator==(const SkeletalMeshSettings& other) const;
	};

	class SkeletalMesh
	{
	protected:
		SkeletalMesh() = default;
		SkeletalMesh(const std::vector<SkeletalVertex>& vertices, std::vector<MeshLOD>&& lods, const SkeletalMeshInfo& skeletal, const AABB& aabb,
			const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings, const RagdollGenerationSettings& ragdollSettings,
			CollisionDetectionType collisionDetection, CollisionGroup collisionGroup, CollisionGroup interactingCollisionGroup, const MeshProcessingSettings& processingSettings);

		SkeletalMesh(const SkeletalMesh& other);

		// Copies `other`, but with the given geometry
		SkeletalMesh(const SkeletalMesh& other, std::vector<SkeletalVertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings);

		SkeletalMesh(SkeletalMesh&& other) = delete;
		~SkeletalMesh();

	public:
		// Indices of LOD0
		const Index* GetIndicesData(uint32_t materialIndex) const { return GetIndices(materialIndex).data(); }
		const std::vector<Index>& GetIndices(uint32_t materialIndex) const { return m_LODs[0].IndicesPerMaterial[materialIndex]; }
		size_t GetIndicesCount(uint32_t materialIndex) const { return GetIndices(materialIndex).size(); }

		const SkeletalVertex* GetVerticesData() const { return m_Vertices.data(); }
		const std::vector<SkeletalVertex>& GetVertices() const { return m_Vertices; }
		size_t GetVerticesCount() const { return m_Vertices.size(); }

		// Note: they reference the same vertices
		const std::vector<MeshLOD>& GetLODs() const { return m_LODs; }
		uint32_t GetLODsCount() const { return (uint32_t)m_LODs.size(); }

		const MeshProcessingSettings& GetProcessingSettings() const { return m_ProcessingSettings; }
		size_t GetIndicesOffset(uint32_t materialIndex) const
		{
			size_t offset = 0;
			for (int i = int(materialIndex) - 1; i >= 0; --i)
				offset += GetIndicesCount(i);
			return offset;
		}
		size_t GetTotalIndicesCount() const { return m_LODs[0].GetIndicesCount(); }

		void SetAABB(const AABB& aabb) { m_AABB = aabb; }
		const AABB& GetAABB() const { return m_AABB; }

		const SkeletalMeshInfo& GetSkeletalMeshInfo() const { return m_Skeletal; }
		SkeletalMeshInfo& GetSkeletalMeshInfo() { return m_Skeletal; }

		// True if vertex & index buffers contain data
		bool IsValid() const { return m_Vertices.size() && m_LODs.size() && m_LODs[0].IndicesPerMaterial.size(); }
		
		uint32_t GetMaterialSlotsCount() const { return m_MaterialSlots; }

		void SetMaterialAsset(uint32_t index, const Ref<AssetMaterial>& asset);
		const Ref<AssetMaterial>& GetMaterialAsset(uint32_t index) const { return m_Materials[index]; }

		void AddOnMaterialPropertyModifiedCallback(const GUID& id, const std::function<void()>& func);
		void RemoveOnMaterialPropertyModifiedCallback(const GUID& id);

		SkeletalMeshSettings GetSettings() const;
		void SetSettings(const SkeletalMeshSettings& settings);

		void SetRagdollData(const SkeletalRagdollBone& root, const RagdollGenerationSettings& settings);
		void RegenerateRagdollData(const RagdollGenerationSettings& settings);
		void SetCollisionDetectionType(CollisionDetectionType type) { m_CollisionDetection = type; }
		void SetCollisionGroup(CollisionGroup groups) { m_CollisionGroup = groups; }
		void SetInteractingCollisionGroup(CollisionGroup groups) { m_InteractingCollisionGroup = groups; }

		void ResetUserRagdollSettings();

		const SkeletalRagdollBone& GetRagdollRoot() const { return m_RagdollRoot; }
		SkeletalRagdollBone& GetRagdollRoot() { return m_RagdollRoot; }
		const RagdollGenerationSettings& GetRagdollSettings() const { return m_RagdollSettings; }
		float GetMinRagdollBoneSize() const { return m_RagdollSettings.MinBoneSize; }
		float GetRagdollMaxTwist() const { return m_RagdollSettings.MaxTwist; }
		float GetRagdollMaxSwing() const { return m_RagdollSettings.MaxSwing; }
		CollisionDetectionType GetCollisionDetectionType() const { return m_CollisionDetection; }
		CollisionGroup GetCollisionGroup() const { return m_CollisionGroup; }
		CollisionGroup GetInteractingCollisionGroup() const { return m_InteractingCollisionGroup; }

	public:
		// @ragdollOffsets. Can be used to override `UserOffset` inside `SkeletalRagdollBone`. std::string is a bone name which `UserOffset` needs to be overwritten
		static Ref<SkeletalMesh> Create(const std::vector<SkeletalVertex>& vertices, const std::vector<std::vector<Index>>& m_IndicesPerMaterial, const SkeletalMeshInfo& skeletal, const AABB& aabb,
			const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings = {}, const RagdollGenerationSettings& ragdollSettings = {},
			CollisionDetectionType collisionDetection = CollisionDetectionType::Discrete, CollisionGroup collisionGroup = s_DefaultCollisionGroup, CollisionGroup interactingCollisionGroup = s_DefaultInteractingCollisionGroup);

		static Ref<SkeletalMesh> Create(const std::vector<SkeletalVertex>& vertices, std::vector<MeshLOD>&& lods, const SkeletalMeshInfo& skeletal, const AABB& aabb,
			const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings, const RagdollGenerationSettings& ragdollSettings,
			CollisionDetectionType collisionDetection, CollisionGroup collisionGroup, CollisionGroup interactingCollisionGroup,
			const MeshProcessingSettings& processingSettings);
		static Ref<SkeletalMesh> Create(const Ref<SkeletalMesh>& other);

		// Copies `other`, but with the given geometry. The LODs must have the same number of material slots as `other`
		static Ref<SkeletalMesh> Create(const Ref<SkeletalMesh>& other, std::vector<SkeletalVertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings);

	private:
		void OnMaterialPropertyModified();

	private:
		std::mutex m_Mutex;
		std::vector<SkeletalVertex> m_Vertices;
		std::vector<MeshLOD> m_LODs;
		MeshProcessingSettings m_ProcessingSettings;
		SkeletalMeshInfo m_Skeletal;
		AABB m_AABB;
		uint32_t m_MaterialSlots;
		std::vector<Ref<AssetMaterial>> m_Materials;
		std::vector<GUID> m_MaterialsCallbacks;
		std::unordered_map<GUID, std::function<void()>> m_Callbacks;
		
		// Ragdoll data
		SkeletalRagdollBone m_RagdollRoot;
		RagdollGenerationSettings m_RagdollSettings;
		CollisionDetectionType m_CollisionDetection = CollisionDetectionType::Discrete;
		CollisionGroup m_CollisionGroup = s_DefaultCollisionGroup;
		CollisionGroup m_InteractingCollisionGroup = s_DefaultInteractingCollisionGroup;
	};
}
