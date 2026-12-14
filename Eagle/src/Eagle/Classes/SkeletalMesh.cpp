#include "egpch.h"
#include "SkeletalMesh.h"
#include "Eagle/Math/Math.h"
#include "Eagle/Animation/Animation.h"
#include "Eagle/Animation/AnimationSystem.h"
#include "Eagle/Asset/Asset.h"
#include "Eagle/Core/Project.h"

namespace Eagle
{
	namespace Utils
	{
        static bool IsIKBone(std::string name)
        {
            constexpr std::array IKs = { "_ik", "ik_", "_target", "target_", "_pole", "pole_" };
            std::transform(name.begin(), name.end(), name.begin(),
                [](unsigned char c) { return std::tolower(c); });

            for (const auto& ik : IKs)
            {
                if (name.find(ik) != std::string::npos)
                {
                    return true;
                }
            }

            return false;
        }

        // Merges bone-colliders based on `minBoneSize`
        static SkeletalRagdollBone MergeBones(float minBoneSize, const BonesMap& boneMap, const BoneNode& node, const glm::mat4& baseTransform = glm::mat4(1.f))
        {
            SkeletalRagdollBone data;
            if (node.bVirtualBone)
                return data;

#if 0 // We dont need to account for the curret pose here
            if (auto it = currentPose.FindBone(node.Name); it != currentPose.Bones.end())
            {
                const auto& bone = it->second;
                const glm::mat4 boneTransform = Math::ToTransformMatrix(bone);
                data.LocalTransform = baseTransform * boneTransform;
            }
            else
#endif
            {
                data.LocalTransform = baseTransform * node.Transformation;
            }

            const glm::vec3 parentLocation = Math::DecomposeTransformMatrix(data.LocalTransform).Location;
            data.AABB.Grow(parentLocation);
            data.Name = node.GetName();
            data.Children.reserve(node.Children.size());
            const bool bCanMergeToCurrent = boneMap.find(node.GetName()) != boneMap.end();
            for (const auto& child : node.Children)
            {
                if (child.bVirtualBone || IsIKBone(child.GetName()))
                    continue;

                SkeletalRagdollBone childData = MergeBones(minBoneSize, boneMap, child, data.LocalTransform);
                const glm::vec3 childPos = Math::DecomposeTransformMatrix(childData.LocalTransform).Location;
                data.AABB.Grow(childPos);

                if (bCanMergeToCurrent && childData.AABB.Length() < minBoneSize)
                {
                    // Merge
                    data.Children.insert(data.Children.end(), std::make_move_iterator(childData.Children.begin()), std::make_move_iterator(childData.Children.end()));
                    data.AABB.Grow(childData.AABB);
                }
                else
                {
                    data.Children.emplace_back(std::move(childData)); // It's big enough
                }
            }

            return data;
        }

        static void PrepareAABB(SkeletalRagdollBone& bone)
        {
            // Transform AABB back to local space so that it can be transformed to any `SkeletalPose`
            bone.AABB.Transform(glm::inverse(bone.LocalTransform));
            for (auto& child : bone.Children)
                PrepareAABB(child);
        }

        static void SetUserSettings(SkeletalRagdollBone& node, const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings)
        {
            auto it = ragdollPerBoneSettings.find(node.Name);
            if (it != ragdollPerBoneSettings.end())
                node.Settings = it->second;

            for (auto& child : node.Children)
                SetUserSettings(child, ragdollPerBoneSettings);
        }

        static void GetUserSettings(const SkeletalRagdollBone& node, std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings)
        {
            ragdollPerBoneSettings[node.Name] = node.Settings;

            for (const auto& child : node.Children)
                GetUserSettings(child, ragdollPerBoneSettings);
        }

        static void ResetUserSettings(SkeletalRagdollBone& node)
        {
            node.Settings = {};
            for (auto& child : node.Children)
                ResetUserSettings(child);
        }
	}

    SkeletalMesh::SkeletalMesh(const std::vector<SkeletalVertex>& vertices, std::vector<MeshLOD>&& lods, const SkeletalMeshInfo& skeletal, const AABB& aabb,
        const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings, const RagdollGenerationSettings& ragdollSettings,
        CollisionDetectionType collisionDetection, CollisionGroup collisionGroup, CollisionGroup interactingCollisionGroup, const MeshProcessingSettings& processingSettings)
        : m_Vertices(vertices)
        , m_LODs(std::move(lods))
        , m_ProcessingSettings(processingSettings)
        , m_Skeletal(skeletal)
        , m_AABB(aabb)
        , m_MaterialSlots(m_LODs.empty() ? 0u : (uint32_t)m_LODs[0].IndicesPerMaterial.size())
        , m_Materials(m_MaterialSlots)
        , m_MaterialsCallbacks(m_MaterialSlots)
        , m_RagdollSettings(ragdollSettings)
        , m_CollisionDetection(collisionDetection)
        , m_CollisionGroup(collisionGroup)
        , m_InteractingCollisionGroup(interactingCollisionGroup)
    {
        EG_CORE_ASSERT(MeshLOD::AreValid(m_LODs));
        m_RagdollRoot = Utils::MergeBones(m_RagdollSettings.MinBoneSize, m_Skeletal.GetBoneInfoMap(), m_Skeletal.GetRootBone());
        Utils::PrepareAABB(m_RagdollRoot);
        Utils::SetUserSettings(m_RagdollRoot, ragdollPerBoneSettings);
    }

    SkeletalMesh::SkeletalMesh(const SkeletalMesh& other, std::vector<SkeletalVertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings)
        : m_Vertices(std::move(vertices))
        , m_LODs(std::move(lods))
        , m_ProcessingSettings(processingSettings)
        , m_Skeletal(other.m_Skeletal)
        , m_AABB(other.m_AABB)
        , m_MaterialSlots(other.m_MaterialSlots)
        , m_Materials(m_MaterialSlots)
        , m_MaterialsCallbacks(m_MaterialSlots)
        , m_RagdollRoot(other.m_RagdollRoot)
        , m_RagdollSettings(other.m_RagdollSettings)
        , m_CollisionDetection(other.m_CollisionDetection)
        , m_CollisionGroup(other.m_CollisionGroup)
        , m_InteractingCollisionGroup(other.m_InteractingCollisionGroup)
    {
        EG_CORE_ASSERT(MeshLOD::AreValid(m_LODs) && m_LODs[0].IndicesPerMaterial.size() == m_MaterialSlots);
        for (uint32_t i = 0; i < m_MaterialSlots; ++i)
        {
            SetMaterialAsset(i, other.m_Materials[i]);
        }
    }

    SkeletalMesh::SkeletalMesh(const SkeletalMesh& other)
        : SkeletalMesh(other, std::vector<SkeletalVertex>(other.m_Vertices), std::vector<MeshLOD>(other.m_LODs), other.m_ProcessingSettings)
    {
    }

    SkeletalMesh::~SkeletalMesh()
    {
        for (uint32_t i = 0; i < m_MaterialSlots; ++i)
        {
            if (m_Materials[i])
            {
                m_Materials[i]->RemoveOnAssetModifiedCallback(m_MaterialsCallbacks[i]);
            }
        }
    }

    void SkeletalMesh::SetMaterialAsset(uint32_t index, const Ref<AssetMaterial>& material)
    {
        if (m_Materials[index])
        {
            m_Materials[index]->RemoveOnAssetModifiedCallback(m_MaterialsCallbacks[index]);
        }
        m_Materials[index] = material;
        if (material)
        {
            material->AddOnAssetModifiedCallback(m_MaterialsCallbacks[index], [this]()
            {
                OnMaterialPropertyModified();
            });
        }
    }

    void SkeletalMesh::AddOnMaterialPropertyModifiedCallback(const GUID& id, const std::function<void()>& func)
    {
        std::scoped_lock lock(m_Mutex);
        m_Callbacks[id] = func;
    }

    void SkeletalMesh::RemoveOnMaterialPropertyModifiedCallback(const GUID& id)
    {
        std::scoped_lock lock(m_Mutex);
        m_Callbacks.erase(id);
    }

    void SkeletalMesh::OnMaterialPropertyModified()
    {
        for (auto& [_, func] : m_Callbacks)
            func();
    }

    static size_t GetBoneTreeMemoryUsage(const BoneNode& node)
    {
        size_t result = sizeof(BoneNode) + node.GetName().capacity() + (node.Children.capacity() - node.Children.size()) * sizeof(BoneNode);
        for (const BoneNode& child : node.Children)
            result += GetBoneTreeMemoryUsage(child);

        return result;
    }

    static size_t GetRagdollTreeMemoryUsage(const SkeletalRagdollBone& bone)
    {
        size_t result = sizeof(SkeletalRagdollBone) + bone.Name.capacity() + (bone.Children.capacity() - bone.Children.size()) * sizeof(SkeletalRagdollBone);
        for (const SkeletalRagdollBone& child : bone.Children)
            result += GetRagdollTreeMemoryUsage(child);

        return result;
    }

    size_t SkeletalMeshSettings::GetMemoryUsage() const
    {
        // The roots are counted by `sizeof(*this)`
        return sizeof(*this) + Materials.capacity() * sizeof(Ref<AssetMaterial>) + CollisionGroupGUIDs.capacity() * sizeof(GUID64)
            + GetBoneTreeMemoryUsage(RootBone) - sizeof(BoneNode) + GetRagdollTreeMemoryUsage(RagdollRoot) - sizeof(SkeletalRagdollBone);
    }

    bool SkeletalMeshSettings::HasSameRagdoll(const SkeletalMeshSettings& other) const
    {
        return Ragdoll == other.Ragdoll && CollisionDetection == other.CollisionDetection
            && Group == other.Group && InteractingGroup == other.InteractingGroup && RagdollRoot == other.RagdollRoot;
    }

    bool SkeletalMeshSettings::operator==(const SkeletalMeshSettings& other) const
    {
        return Materials == other.Materials && HasSameRagdoll(other) && RootBone == other.RootBone;
    }

    SkeletalMeshSettings SkeletalMesh::GetSettings() const
    {
        SkeletalMeshSettings settings;
        settings.Materials = m_Materials;
        settings.RootBone = m_Skeletal.GetRootBone();
        settings.RagdollRoot = m_RagdollRoot;
        settings.Ragdoll = m_RagdollSettings;
        settings.CollisionDetection = m_CollisionDetection;
        settings.Group = m_CollisionGroup;
        settings.InteractingGroup = m_InteractingCollisionGroup;
        settings.CollisionGroupGUIDs = Project::GetProjectInfo().CollisionGroupGUIDs;
        return settings;
    }

    void SkeletalMesh::SetSettings(const SkeletalMeshSettings& settings)
    {
        const uint32_t materialsCount = glm::min(m_MaterialSlots, uint32_t(settings.Materials.size()));
        for (uint32_t i = 0; i < materialsCount; ++i)
        {
            if (m_Materials[i] != settings.Materials[i])
                SetMaterialAsset(i, settings.Materials[i]);
        }

        if (m_Skeletal.GetRootBone() != settings.RootBone)
            m_Skeletal.SetRootBone(settings.RootBone);

        // The groups that were removed since the settings were captured (in the project settings) aren't restored
        const ProjectInfo& projectInfo = Project::GetProjectInfo();
        uint32_t validGroups = projectInfo.AllCollisionGroupsMask;
        if (!settings.CollisionGroupGUIDs.empty())
        {
            for (size_t i = 0; i < projectInfo.CollisionGroupGUIDs.size() && i < 32u; ++i)
            {
                if (i >= settings.CollisionGroupGUIDs.size() || settings.CollisionGroupGUIDs[i] != projectInfo.CollisionGroupGUIDs[i])
                    validGroups &= ~(1u << i);
            }
        }

        m_CollisionDetection = settings.CollisionDetection;
        m_CollisionGroup = CollisionGroup(uint32_t(settings.Group) & validGroups);
        m_InteractingCollisionGroup = CollisionGroup(uint32_t(settings.InteractingGroup) & validGroups);
        SetRagdollData(settings.RagdollRoot, settings.Ragdoll);
    }

    void SkeletalMesh::SetRagdollData(const SkeletalRagdollBone& root, const RagdollGenerationSettings& settings)
    {
        m_RagdollRoot = root;
        m_RagdollSettings = settings;
    }

    void SkeletalMesh::RegenerateRagdollData(const RagdollGenerationSettings& settings)
    {
        m_RagdollSettings = settings;

        std::unordered_map<std::string, SkeletalRagdollBone::UserSettings> ragdollPerBoneSettings;
        Utils::GetUserSettings(m_RagdollRoot, ragdollPerBoneSettings);

        m_RagdollRoot = Utils::MergeBones(m_RagdollSettings.MinBoneSize, m_Skeletal.GetBoneInfoMap(), m_Skeletal.GetRootBone());
        Utils::PrepareAABB(m_RagdollRoot);
        Utils::SetUserSettings(m_RagdollRoot, ragdollPerBoneSettings);
    }

    void SkeletalMesh::ResetUserRagdollSettings()
    {
        Utils::ResetUserSettings(m_RagdollRoot);
    }

    Ref<SkeletalMesh> SkeletalMesh::Create(const std::vector<SkeletalVertex>& vertices, const std::vector<std::vector<Index>>& indicesPerMaterial, const SkeletalMeshInfo& skeletal, const AABB& aabb,
        const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings, const RagdollGenerationSettings& ragdollSettings,
        CollisionDetectionType collisionDetection, CollisionGroup collisionGroup, CollisionGroup interactingCollisionGroup)
	{
		return Create(vertices, std::vector<MeshLOD>{ MeshLOD{ indicesPerMaterial } }, skeletal, aabb, ragdollPerBoneSettings, ragdollSettings, collisionDetection, collisionGroup, interactingCollisionGroup,
			MeshProcessingSettings::None());
	}

    Ref<SkeletalMesh> SkeletalMesh::Create(const std::vector<SkeletalVertex>& vertices, std::vector<MeshLOD>&& lods, const SkeletalMeshInfo& skeletal, const AABB& aabb,
        const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings, const RagdollGenerationSettings& ragdollSettings,
        CollisionDetectionType collisionDetection, CollisionGroup collisionGroup, CollisionGroup interactingCollisionGroup,
        const MeshProcessingSettings& processingSettings)
	{
		class LocalSkeletalMesh : public SkeletalMesh
		{
		public:
			LocalSkeletalMesh(const std::vector<SkeletalVertex>& vertices, std::vector<MeshLOD>&& lods, const SkeletalMeshInfo& skeletal, const AABB& aabb,
                const std::unordered_map<std::string, SkeletalRagdollBone::UserSettings>& ragdollPerBoneSettings, const RagdollGenerationSettings& ragdollSettings,
                CollisionDetectionType collisionDetection, CollisionGroup collisionGroup, CollisionGroup interactingCollisionGroup,
                const MeshProcessingSettings& processingSettings)
				: SkeletalMesh(vertices, std::move(lods), skeletal, aabb, ragdollPerBoneSettings, ragdollSettings, collisionDetection, collisionGroup, interactingCollisionGroup,
                    processingSettings) {}
		};

		return MakeRef<LocalSkeletalMesh>(vertices, std::move(lods), skeletal, aabb, ragdollPerBoneSettings, ragdollSettings, collisionDetection, collisionGroup, interactingCollisionGroup,
            processingSettings);
	}

	Ref<SkeletalMesh> SkeletalMesh::Create(const Ref<SkeletalMesh>& other)
	{
		class LocalSkeletalMesh : public SkeletalMesh
		{
		public:
			LocalSkeletalMesh(const SkeletalMesh& other)
				: SkeletalMesh(other) {}
		};

		return MakeRef<LocalSkeletalMesh>(*other.get());
	}

	Ref<SkeletalMesh> SkeletalMesh::Create(const Ref<SkeletalMesh>& other, std::vector<SkeletalVertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings)
	{
		class LocalSkeletalMesh : public SkeletalMesh
		{
		public:
			LocalSkeletalMesh(const SkeletalMesh& other, std::vector<SkeletalVertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings)
				: SkeletalMesh(other, std::move(vertices), std::move(lods), processingSettings) {}
		};

		return MakeRef<LocalSkeletalMesh>(*other.get(), std::move(vertices), std::move(lods), processingSettings);
	}

    static bool FindNode_Internal(BoneNode& node, uint64_t nameHash, BoneNode** outNode)
    {
        if (node.GetNameHash() == nameHash)
        {
            *outNode = &node;
            return true;
        }

        for (auto& child : node.Children)
        {
            const bool bFound = FindNode_Internal(child, nameHash, outNode);
            if (bFound)
                return true;
        }

        return false;
    }

    bool BoneNode::FindNode(uint64_t nameHash, BoneNode** outNode)
    {
        return FindNode_Internal(*this, nameHash, outNode);
    }
    
    bool BoneNode::FindNode(const std::string& name, BoneNode** outNode)
    {
        const uint64_t nameHash = Utils::CalculateBoneNameHash(name);
        return FindNode(nameHash, outNode);
    }

    bool BoneNode::FindNode(uint64_t nameHash, const BoneNode** outNode) const
    {
        BoneNode* found = nullptr;
        const bool bFound = FindNode_Internal((BoneNode&)(*this), nameHash, &found);
        *outNode = found;
        return bFound;
    }

    bool BoneNode::FindNode(const std::string& name, const BoneNode** outNode) const
    {
        const uint64_t nameHash = Utils::CalculateBoneNameHash(name);
        return FindNode(nameHash, outNode);
    }
}
