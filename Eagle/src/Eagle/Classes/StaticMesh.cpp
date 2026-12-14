#include "egpch.h"
#include "StaticMesh.h"

#include "Eagle/Asset/Asset.h"

namespace Eagle
{
	StaticMesh::~StaticMesh()
	{
		for (uint32_t i = 0; i < m_MaterialSlots; ++i)
		{
			if (m_Materials[i])
			{
				m_Materials[i]->RemoveOnAssetModifiedCallback(m_MaterialsCallbacks[i]);
			}
		}
	}

	void StaticMesh::SetMaterialAsset(uint32_t index, const Ref<AssetMaterial>& material)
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

	void StaticMesh::AddOnMaterialPropertyModifiedCallback(const GUID& id, const std::function<void()>& func)
	{
		std::scoped_lock lock(m_Mutex);
		m_Callbacks[id] = func;
	}

	void StaticMesh::RemoveOnMaterialPropertyModifiedCallback(const GUID& id)
	{
		std::scoped_lock lock(m_Mutex);
		m_Callbacks.erase(id);
	}

	Ref<StaticMesh> StaticMesh::Create(const std::vector<Vertex>& vertices, const std::vector<std::vector<Index>>& indicesPerMaterial, const AABB& aabb)
	{
		return Create(vertices, std::vector<MeshLOD>{ MeshLOD{ indicesPerMaterial } }, aabb, MeshProcessingSettings::None());
	}

	Ref<StaticMesh> StaticMesh::Create(const std::vector<Vertex>& vertices, std::vector<MeshLOD>&& lods, const AABB& aabb, const MeshProcessingSettings& processingSettings)
	{
		class LocalStaticMesh : public StaticMesh
		{
		public:
			LocalStaticMesh(const std::vector<Vertex>& vertices, std::vector<MeshLOD>&& lods, const AABB& aabb, const MeshProcessingSettings& processingSettings)
				: StaticMesh(vertices, std::move(lods), aabb, processingSettings) {}
		};

		return MakeRef<LocalStaticMesh>(vertices, std::move(lods), aabb, processingSettings);
	}

	Ref<StaticMesh> StaticMesh::Create(const Ref<StaticMesh>& other)
	{
		class LocalStaticMesh : public StaticMesh
		{
		public:
			LocalStaticMesh(const StaticMesh& other)
				: StaticMesh(other) {}
		};

		return MakeRef<LocalStaticMesh>(*other.get());
	}

	Ref<StaticMesh> StaticMesh::Create(const Ref<StaticMesh>& other, std::vector<Vertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings)
	{
		class LocalStaticMesh : public StaticMesh
		{
		public:
			LocalStaticMesh(const Ref<StaticMesh>& other, std::vector<Vertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings)
				: StaticMesh(*other.get(), std::move(vertices), std::move(lods), processingSettings) { }
		};

		return MakeRef<LocalStaticMesh>(other, std::move(vertices), std::move(lods), processingSettings);
	}
	
	void StaticMesh::OnMaterialPropertyModified()
	{
		for (auto& [_, func] : m_Callbacks)
			func();
	}
}
