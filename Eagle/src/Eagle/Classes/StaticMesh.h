#pragma once

#include "Eagle/Core/GUID.h"
#include "Eagle/Renderer/RendererUtils.h"
#include "Eagle/Math/AABB.h"
#include "Eagle/Utils/MeshProcessing.h"

#include <vector>
#include <glm/glm.hpp>

namespace Eagle
{
	// TODO: Should compress Normal, Tangent, and use fp16 for UVs?
	// The size will go down from 44bytes to 24bytes, but will it noticably affect the quality?
	struct Vertex
	{
		glm::vec3 Position;
		glm::vec3 Normal;
		glm::vec3 Tangent;
		glm::vec2 TexCoords;

		bool operator==(const Vertex& other) const
		{
			return Position == other.Position &&
				Normal == other.Normal &&
				Tangent == other.Tangent &&
				TexCoords == other.TexCoords;
		}

		bool operator!=(const Vertex& other) const
		{
			return !((*this) == other);
		}
	};

	// Vertices are stored in two buffers separate buffers: positions in one buffers; and the rest of the attributes in the other one
	struct VertexAttributes
	{
		glm::vec3 Normal;
		glm::vec3 Tangent;
		glm::vec2 TexCoords;
	};

	class StaticMesh
	{
	protected:
		StaticMesh() = default;

		StaticMesh(const std::vector<Vertex>& vertices, std::vector<MeshLOD>&& lods, const AABB& aabb, const MeshProcessingSettings& processingSettings)
			: m_Vertices(vertices)
			, m_LODs(std::move(lods))
			, m_ProcessingSettings(processingSettings)
			, m_AABB(aabb)
			, m_MaterialSlots(m_LODs.empty() ? 0u : (uint32_t)m_LODs[0].IndicesPerMaterial.size())
			, m_Materials(m_MaterialSlots)
			, m_MaterialsCallbacks(m_MaterialSlots)
		{
			EG_CORE_ASSERT(MeshLOD::AreValid(m_LODs));
		}

		// Copies `other`, but with the given geometry
		StaticMesh(const StaticMesh& other, std::vector<Vertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings)
			: m_Vertices(std::move(vertices))
			, m_LODs(std::move(lods))
			, m_ProcessingSettings(processingSettings)
			, m_AABB(other.m_AABB)
			, m_MaterialSlots(other.m_MaterialSlots)
			, m_Materials(m_MaterialSlots)
			, m_MaterialsCallbacks(m_MaterialSlots)
		{
			EG_CORE_ASSERT(m_IndicesPerMaterial.size() == m_MaterialSlots);
			for (uint32_t i = 0; i < m_MaterialSlots; ++i)
			{
				SetMaterialAsset(i, other.m_Materials[i]);
			}
		}

		StaticMesh(const StaticMesh& other) 
			: StaticMesh(other, std::vector<Vertex>(other.m_Vertices), std::vector<MeshLOD>(other.m_LODs), other.m_ProcessingSettings)
		{
		}

		StaticMesh(StaticMesh&& other) = delete;
		~StaticMesh();

	public:
		// Indices of LOD0
		const Index* GetIndicesData(uint32_t materialIndex) const { return GetIndices(materialIndex).data(); }
		const std::vector<Index>& GetIndices(uint32_t materialIndex) const { return m_LODs[0].IndicesPerMaterial[materialIndex]; }
		size_t GetIndicesCount(uint32_t materialIndex) const { return GetIndices(materialIndex).size(); }
		size_t GetIndicesOffset(uint32_t materialIndex) const
		{
			size_t offset = 0;
			for (int i = int(materialIndex) - 1; i >= 0; --i)
				offset += GetIndicesCount(i);
			return offset;
		}
		size_t GetTotalIndicesCount() const { return m_LODs[0].GetIndicesCount(); }

		const Vertex* GetVerticesData() const { return m_Vertices.data(); }
		const std::vector<Vertex>& GetVertices() const { return m_Vertices; }
		size_t GetVerticesCount() const { return m_Vertices.size(); }

		// Note: they reference the same vertices
		const std::vector<MeshLOD>& GetLODs() const { return m_LODs; }
		uint32_t GetLODsCount() const { return (uint32_t)m_LODs.size(); }

		const MeshProcessingSettings& GetProcessingSettings() const { return m_ProcessingSettings; }

		void SetAABB(const AABB& aabb) { m_AABB = aabb; }
		const AABB& GetAABB() const { return m_AABB; }

		// True if vertex & index buffers contain data
		bool IsValid() const { return m_Vertices.size() && m_LODs.size() && m_LODs[0].IndicesPerMaterial.size(); }

		uint32_t GetMaterialSlotsCount() const { return m_MaterialSlots; }

		void SetMaterialAsset(uint32_t index, const Ref<AssetMaterial>& material);
		const Ref<AssetMaterial>& GetMaterialAsset(uint32_t index) const { return m_Materials[index]; }

		void AddOnMaterialPropertyModifiedCallback(const GUID& id, const std::function<void()>& func);
		void RemoveOnMaterialPropertyModifiedCallback(const GUID& id);

	public:
		static Ref<StaticMesh> Create(const std::vector<Vertex>& vertices, const std::vector<std::vector<Index>>& indicesPerMaterial, const AABB& aabb);
		static Ref<StaticMesh> Create(const std::vector<Vertex>& vertices, std::vector<MeshLOD>&& lods, const AABB& aabb, const MeshProcessingSettings& processingSettings);
		static Ref<StaticMesh> Create(const Ref<StaticMesh>& other);

		// Copies `other`, but with the given geometry
		static Ref<StaticMesh> Create(const Ref<StaticMesh>& other, std::vector<Vertex>&& vertices, std::vector<MeshLOD>&& lods, const MeshProcessingSettings& processingSettings);

	private:
		void OnMaterialPropertyModified();

	private:
		std::mutex m_Mutex;
		std::vector<Vertex> m_Vertices;
		std::vector<MeshLOD> m_LODs;
		MeshProcessingSettings m_ProcessingSettings;
		AABB m_AABB;
		uint32_t m_MaterialSlots;
		std::vector<Ref<AssetMaterial>> m_Materials;
		std::vector<GUID> m_MaterialsCallbacks;
		std::unordered_map<GUID, std::function<void()>> m_Callbacks;
	};
}
