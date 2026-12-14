#include "egpch.h"
#include "MeshProcessing.h"

#include "Eagle/Classes/StaticMesh.h"
#include "Eagle/Classes/SkeletalMesh.h"

#include <meshoptimizer.h>

static_assert(sizeof(Eagle::Index) == sizeof(uint32_t), "meshoptimizer functions expect 32-bit indices");

namespace Eagle
{
	static float ClampSetting(float value, float minValue, float maxValue, float fallback)
	{
		// Also handles NaN
		if (!(value >= minValue && value <= maxValue))
			return value > maxValue ? maxValue : (value < minValue ? minValue : fallback);
		return value;
	}

	MeshProcessingSettings MeshProcessingSettings::GetValidated() const
	{
		const MeshProcessingSettings defaults{};

		MeshProcessingSettings result = *this;
		result.OverdrawThreshold = ClampSetting(OverdrawThreshold, 1.f, 3.f, defaults.OverdrawThreshold);
		result.LODCount = glm::min(LODCount, MaxLODCount);
		result.LODTriangleRatio = ClampSetting(LODTriangleRatio, 0.05f, 0.95f, defaults.LODTriangleRatio);
		result.LODMaxError = ClampSetting(LODMaxError, 0.0001f, 1.f, defaults.LODMaxError);
		result.LODNormalWeight = ClampSetting(LODNormalWeight, 0.f, 10.f, defaults.LODNormalWeight);

		// The overdraw optimizer requires indices that are optimized for the vertex cache
		if (!result.bOptimizeVertexCache)
			result.bOptimizeOverdraw = false;

		return result;
	}

	namespace
	{
		template<typename VertexType>
		struct MeshGeometry
		{
			std::vector<VertexType> Vertices;
			std::vector<MeshLOD> LODs;
		};

		template<typename VertexType>
		const float* GetPositions(const std::vector<VertexType>& vertices)
		{
			static_assert(offsetof(VertexType, Position) == 0, "meshoptimizer expects positions in the first 12 bytes of a vertex");
			return &vertices[0].Position.x;
		}

		template<typename VertexType>
		const float* GetNormals(const std::vector<VertexType>& vertices)
		{
			return &vertices[0].Normal.x;
		}

		template<typename VertexType>
		bool IsGeometryValid(const std::vector<VertexType>& vertices, const std::vector<std::vector<Index>>& indicesPerMaterial)
		{
			const size_t verticesCount = vertices.size();
			for (const auto& indices : indicesPerMaterial)
			{
				if (indices.size() % 3 != 0)
					return false;

				for (Index index : indices)
				{
					if (index >= verticesCount)
						return false;
				}
			}
			return true;
		}

		// Removes degenerate & duplicate triangles.
		// Vertices are compared by their positions, and also by their bone influences for skeletal meshes, since they affect skinned positions
		template<typename VertexType>
		void FilterTriangles(const std::vector<VertexType>& vertices, std::vector<Index>& indices)
		{
			if (indices.empty())
				return;

			std::vector<Index> filtered(indices.size());
			size_t count = 0;
			if constexpr (std::is_same_v<VertexType, SkeletalVertex>)
			{
				static_assert(offsetof(SkeletalVertex, BoneID) == offsetof(SkeletalVertex, Weights) + sizeof(SkeletalVertex::Weights), "Bone weights & IDs are expected to be next to each other");
				const meshopt_Stream streams[] =
				{
					{ &vertices[0].Position, sizeof(SkeletalVertex::Position), sizeof(SkeletalVertex) },
					{ &vertices[0].Weights[0], sizeof(SkeletalVertex::Weights) + sizeof(SkeletalVertex::BoneID), sizeof(SkeletalVertex) },
				};
				count = meshopt_filterIndexBufferMulti(filtered.data(), indices.data(), indices.size(), vertices.size(), streams, std::size(streams));
			}
			else
			{
				count = meshopt_filterIndexBuffer(filtered.data(), indices.data(), indices.size(), &vertices[0].Position, vertices.size(), sizeof(VertexType::Position), sizeof(VertexType));
			}

			filtered.resize(count);
			indices = std::move(filtered);
		}

		// Materials are simplified at once, as one mesh. It requires materials not to share vertices,
		// so that a material of a triangle can be determined by its vertices after the simplification.
		// Returns the material of each vertex. A vertex that's shared by several materials is duplicated for each of them
		template<typename VertexType>
		std::vector<uint32_t> SeparateMaterialVertices(MeshGeometry<VertexType>& geometry)
		{
			constexpr uint32_t noMaterial = UINT32_MAX;
			std::vector<uint32_t> vertexMaterials(geometry.Vertices.size(), noMaterial);

			auto& indicesPerMaterial = geometry.LODs[0].IndicesPerMaterial;
			const uint32_t materialsCount = (uint32_t)indicesPerMaterial.size();
			ankerl::unordered_dense::map<Index, Index> duplicates; // Original vertex -> its duplicate for the current material
			for (uint32_t material = 0; material < materialsCount; ++material)
			{
				duplicates.clear();
				for (Index& index : indicesPerMaterial[material])
				{
					uint32_t& owner = vertexMaterials[index];
					if (owner == noMaterial)
					{
						owner = material;
						continue;
					}
					if (owner == material)
						continue;

					auto [it, bInserted] = duplicates.try_emplace(index, Index(geometry.Vertices.size()));
					if (bInserted)
					{
						const VertexType vertex = geometry.Vertices[index]; // Copy, since `push_back` can reallocate
						geometry.Vertices.push_back(vertex);
						vertexMaterials.push_back(material);
					}
					index = it->second;
				}
			}

			return vertexMaterials;
		}

		// Generates LODs from LOD0 (or less, if the mesh can't be simplified further within the error limit).
		// Each LOD is simplified from the previous one, which is faster and gives smoother transitions between the LODs.
		// So their errors are accumulated.
		// @errorScale. Converts the errors to the units of the mesh's local space
		template<typename VertexType>
		void GenerateLODs(MeshGeometry<VertexType>& geometry, const MeshProcessingSettings& settings, float errorScale)
		{
			constexpr bool bSkeletal = std::is_same_v<VertexType, SkeletalVertex>;

			if (geometry.Vertices.empty())
				return;

			const std::vector<uint32_t> vertexMaterials = SeparateMaterialVertices(geometry);
			const uint32_t materialsCount = (uint32_t)geometry.LODs[0].IndicesPerMaterial.size();
			const size_t verticesCount = geometry.Vertices.size();

			std::vector<Index> current;
			for (const auto& indices : geometry.LODs[0].IndicesPerMaterial)
				current.insert(current.end(), indices.begin(), indices.end());

			if (current.empty())
				return;

			const float* positions = GetPositions(geometry.Vertices);
			const float* normals = GetNormals(geometry.Vertices);
			const float normalWeight = settings.LODNormalWeight;
			const float attributeWeights[3] = { normalWeight, normalWeight, normalWeight };
			const size_t attributesCount = normalWeight > 0.f ? 3 : 0;

			// Converts the relative errors returned by the simplifier to the absolute ones
			const float simplifyScale = meshopt_simplifyScale(positions, verticesCount, sizeof(VertexType));

			uint32_t options = 0;
			if (settings.bLODLockBorders)
				options |= meshopt_SimplifyLockBorder;
			if (settings.bLODPrune)
				options |= meshopt_SimplifyPrune;

			// More regular triangles deform better when skinned
			if constexpr (bSkeletal)
				options |= meshopt_SimplifyRegularize;

			// Recommended when the error is used to select LODs. Prevents large attribute errors from making the LOD selection overly conservative
			if (attributesCount > 0)
				options |= meshopt_SimplifyErrorClamped;

			std::vector<Index> simplified;
			float accumulatedError = 0.f; // Relative
			for (uint32_t lod = 0; lod < settings.LODCount; ++lod)
			{
				const size_t prevTriangles = current.size() / 3;
				const size_t targetTriangles = size_t(double(prevTriangles) * double(settings.LODTriangleRatio));
				const float errorLimit = settings.LODMaxError - accumulatedError;
				if (targetTriangles == 0 || errorLimit <= 0.f)
					break;

				float error = 0.f;
				simplified.resize(current.size());
				const size_t indicesCount = meshopt_simplifyWithAttributes(simplified.data(), current.data(), current.size(), positions, verticesCount, sizeof(VertexType),
					attributesCount ? normals : nullptr, sizeof(VertexType), attributesCount ? attributeWeights : nullptr, attributesCount, nullptr,
					targetTriangles * 3, errorLimit, options, &error);
				simplified.resize(indicesCount);

				// Stop if the simplifier didn't get at least halfway to the target (the error limit or the topology prevents it).
				// Such an LOD would cost memory without making rendering noticeably cheaper
				const size_t triangles = indicesCount / 3;
				if (triangles == 0 || triangles > (prevTriangles + targetTriangles) / 2)
					break;

				accumulatedError += error;

				MeshLOD& meshLOD = geometry.LODs.emplace_back();
				meshLOD.Error = accumulatedError * simplifyScale * errorScale;
				meshLOD.IndicesPerMaterial.resize(materialsCount);
				for (size_t i = 0; i < indicesCount; i += 3)
				{
					// The simplifier preserves the boundaries between materials since they don't share vertices, so all vertices of a triangle have the same material
					const uint32_t material = vertexMaterials[simplified[i]];
					EG_CORE_ASSERT(material == vertexMaterials[simplified[i + 1]] && material == vertexMaterials[simplified[i + 2]]);

					auto& materialIndices = meshLOD.IndicesPerMaterial[material];
					materialIndices.insert(materialIndices.end(), simplified.begin() + i, simplified.begin() + i + 3);
				}

				std::swap(current, simplified);
			}
		}

		template<typename VertexType>
		void OptimizeTriangleOrder(const std::vector<VertexType>& vertices, std::vector<Index>& indices, const MeshProcessingSettings& settings, std::vector<Index>& temp)
		{
			if (indices.empty() || !settings.bOptimizeVertexCache)
				return;

			temp.resize(indices.size());
			meshopt_optimizeVertexCache(temp.data(), indices.data(), indices.size(), vertices.size());
			std::swap(indices, temp);

			if (settings.bOptimizeOverdraw)
			{
				meshopt_optimizeOverdraw(temp.data(), indices.data(), indices.size(), GetPositions(vertices), vertices.size(), sizeof(VertexType), settings.OverdrawThreshold);
				std::swap(indices, temp);
			}
		}

		// Reorders the vertices in the order they're used, and removes the unused ones.
		// The coarsest LOD is first, so that coarser LODs use a smaller range of the vertex buffer
		template<typename VertexType>
		void OptimizeVertexFetch(MeshGeometry<VertexType>& geometry)
		{
			std::vector<Index> allIndices;
			for (auto it = geometry.LODs.rbegin(); it != geometry.LODs.rend(); ++it)
				for (const auto& indices : it->IndicesPerMaterial)
					allIndices.insert(allIndices.end(), indices.begin(), indices.end());

			if (allIndices.empty())
				return;

			const size_t verticesCount = geometry.Vertices.size();
			std::vector<unsigned int> remap(verticesCount);
			const size_t newVerticesCount = meshopt_optimizeVertexFetchRemap(remap.data(), allIndices.data(), allIndices.size(), verticesCount);

			std::vector<VertexType> vertices(newVerticesCount);
			meshopt_remapVertexBuffer(vertices.data(), geometry.Vertices.data(), verticesCount, sizeof(VertexType), remap.data());
			geometry.Vertices = std::move(vertices);

			for (auto& lod : geometry.LODs)
			{
				for (auto& indices : lod.IndicesPerMaterial)
				{
					for (Index& index : indices)
						index = remap[index];
				}
			}
		}

		template<typename VertexType>
		bool ProcessGeometry(MeshGeometry<VertexType>& geometry, const MeshProcessingSettings& settings, float errorScale)
		{
			if (geometry.LODs.empty() || !IsGeometryValid(geometry.Vertices, geometry.LODs[0].IndicesPerMaterial))
				return false;

			geometry.LODs.resize(1);
			geometry.LODs[0].Error = 0.f;

			if (settings.bFilterTriangles)
			{
				for (auto& indices : geometry.LODs[0].IndicesPerMaterial)
					FilterTriangles(geometry.Vertices, indices);
			}

			if (settings.LODCount > 0)
				GenerateLODs(geometry, settings, errorScale);

			std::vector<Index> temp;
			for (auto& lod : geometry.LODs)
			{
				for (auto& indices : lod.IndicesPerMaterial)
					OptimizeTriangleOrder(geometry.Vertices, indices, settings, temp);
			}

			if (settings.bOptimizeVertexFetch)
				OptimizeVertexFetch(geometry);

			return true;
		}

		template<typename VertexType>
		MeshAnalysisReport AnalyzeGeometry(const std::vector<VertexType>& vertices, const std::vector<MeshLOD>& lods, float errorScale)
		{
			// The defaults of meshoptimizer's analyzers
			constexpr uint32_t cacheSize = 16;
			constexpr uint32_t warpSize = 0;
			constexpr uint32_t primGroupSize = 0;

			MeshAnalysisReport report;
			const size_t verticesCount = vertices.size();
			report.VerticesCount = (uint32_t)verticesCount;
			report.VerticesMemory = verticesCount * sizeof(VertexType);
			if (verticesCount == 0 || !MeshLOD::AreValid(lods))
				return report;

			const float meshScale = meshopt_simplifyScale(GetPositions(vertices), verticesCount, sizeof(VertexType)) * errorScale;

			std::vector<uint32_t> materialStamps(verticesCount, 0u); // Used to count the vertices of each draw call (material)
			std::vector<uint8_t> usedVertices(verticesCount, 0u);
			std::vector<Index> allIndices;
			uint32_t stamp = 0u;

			auto analyzeLOD = [&](const std::vector<std::vector<Index>>& lodIndicesPerMaterial, float error)
			{
				MeshLODStatistics& stats = report.LODs.emplace_back();
				stats.Error = error;
				stats.RelativeError = meshScale > 0.f ? error / meshScale : 0.f;

				std::fill(usedVertices.begin(), usedVertices.end(), uint8_t(0));
				allIndices.clear();

				// Each material is a separate draw call, so the statistics are gathered per material
				uint64_t verticesTransformed = 0;
				uint64_t bytesFetched = 0;
				uint64_t drawCallVertices = 0;
				for (const auto& indices : lodIndicesPerMaterial)
				{
					if (indices.empty())
						continue;

					++stamp;
					for (Index index : indices)
					{
						if (materialStamps[index] != stamp)
						{
							materialStamps[index] = stamp;
							++drawCallVertices;
						}
						usedVertices[index] = 1u;
					}

					verticesTransformed += meshopt_analyzeVertexCache(indices.data(), indices.size(), verticesCount, cacheSize, warpSize, primGroupSize).vertices_transformed;
					bytesFetched += meshopt_analyzeVertexFetch(indices.data(), indices.size(), verticesCount, sizeof(VertexType)).bytes_fetched;
					allIndices.insert(allIndices.end(), indices.begin(), indices.end());
					report.IndicesMemory += indices.size() * sizeof(Index);
				}

				stats.Triangles = (uint32_t)(allIndices.size() / 3);
				for (uint8_t bUsed : usedVertices)
					stats.Vertices += bUsed;

				if (stats.Triangles == 0)
					return;

				stats.ACMR = float(double(verticesTransformed) / double(stats.Triangles));
				stats.ATVR = float(double(verticesTransformed) / double(drawCallVertices));
				stats.Overfetch = float(double(bytesFetched) / double(drawCallVertices * sizeof(VertexType)));
				stats.Overdraw = meshopt_analyzeOverdraw(allIndices.data(), allIndices.size(), GetPositions(vertices), verticesCount, sizeof(VertexType)).overdraw;
			};

			for (const auto& lod : lods)
			{
				if (!IsGeometryValid(vertices, lod.IndicesPerMaterial))
					break;
				analyzeLOD(lod.IndicesPerMaterial, lod.Error);
			}

			return report;
		}

		// The units of the vertices of a skeletal mesh are converted by its `CoordCorrection` (which is applied with the bone transforms).
		// So it scales the errors of the LODs too
		float GetErrorScale(const SkeletalMesh& mesh)
		{
			const glm::mat4& correction = mesh.GetSkeletalMeshInfo().CoordCorrection;
			const float maxScale = glm::max(glm::length(glm::vec3(correction[0])), glm::max(glm::length(glm::vec3(correction[1])), glm::length(glm::vec3(correction[2]))));
			return maxScale > 0.f ? maxScale : 1.f;
		}

		template<typename MeshType>
		Ref<MeshType> ProcessMesh(const Ref<MeshType>& mesh, const MeshProcessingSettings& inSettings, float errorScale)
		{
			using VertexType = typename std::remove_cvref_t<decltype(mesh->GetVertices())>::value_type;

			const MeshProcessingSettings settings = inSettings.GetValidated();

			// The other LODs are regenerated from LOD0
			MeshGeometry<VertexType> geometry;
			geometry.Vertices = mesh->GetVertices();
			geometry.LODs.reserve(size_t(settings.LODCount) + 1u);
			geometry.LODs.push_back(mesh->GetLODs()[0]);

			if (!ProcessGeometry(geometry, settings, errorScale))
			{
				EG_CORE_ERROR("Failed to process a mesh. Its geometry is invalid: indices reference non-existing vertices, or they don't form triangles");
				return {};
			}

			return MeshType::Create(mesh, std::move(geometry.Vertices), std::move(geometry.LODs), settings);
		}

		template<typename MeshType>
		MeshAnalysisReport AnalyzeMesh(const MeshType& mesh, float errorScale)
		{
			return AnalyzeGeometry(mesh.GetVertices(), mesh.GetLODs(), errorScale);
		}
	}

	namespace MeshProcessing
	{
		Ref<StaticMesh> Process(const Ref<StaticMesh>& mesh, const MeshProcessingSettings& settings)
		{
			return ProcessMesh(mesh, settings, 1.f);
		}

		Ref<SkeletalMesh> Process(const Ref<SkeletalMesh>& mesh, const MeshProcessingSettings& settings)
		{
			return ProcessMesh(mesh, settings, GetErrorScale(*mesh));
		}

		MeshAnalysisReport Analyze(const StaticMesh& mesh)
		{
			return AnalyzeMesh(mesh, 1.f);
		}

		MeshAnalysisReport Analyze(const SkeletalMesh& mesh)
		{
			return AnalyzeMesh(mesh, GetErrorScale(mesh));
		}

		ScopedDataBuffer EncodeVertices(const void* vertices, size_t verticesCount, size_t vertexSize)
		{
			if (vertexSize == 0 || vertexSize % 4 != 0 || vertexSize > 256)
			{
				EG_CORE_ERROR("Failed to encode vertices. Unsupported vertex size: {}", vertexSize);
				return {};
			}

			ScopedDataBuffer encoded(meshopt_encodeVertexBufferBound(verticesCount, vertexSize));
			const size_t encodedSize = meshopt_encodeVertexBuffer((unsigned char*)encoded.Data(), encoded.Size(), vertices, verticesCount, vertexSize);
			if (encodedSize == 0)
			{
				EG_CORE_ERROR("Failed to encode vertices");
				return {};
			}

			encoded.Resize(encodedSize);
			return encoded;
		}

		ScopedDataBuffer EncodeIndices(const std::vector<Index>& indices, size_t verticesCount)
		{
			if (indices.size() % 3 != 0)
			{
				EG_CORE_ERROR("Failed to encode indices. They don't form triangles");
				return {};
			}

			ScopedDataBuffer encoded(meshopt_encodeIndexBufferBound(indices.size(), verticesCount));
			const size_t encodedSize = meshopt_encodeIndexBuffer((unsigned char*)encoded.Data(), encoded.Size(), indices.data(), indices.size());
			if (encodedSize == 0)
			{
				EG_CORE_ERROR("Failed to encode indices");
				return {};
			}

			encoded.Resize(encodedSize);
			return encoded;
		}

		bool DecodeVertices(DataBuffer encoded, void* outVertices, size_t verticesCount, size_t vertexSize)
		{
			if (vertexSize == 0 || vertexSize % 4 != 0 || vertexSize > 256 || !encoded.Data)
				return false;

			return meshopt_decodeVertexBuffer(outVertices, verticesCount, vertexSize, (const unsigned char*)encoded.Data, encoded.Size) == 0;
		}

		bool DecodeIndices(DataBuffer encoded, size_t indicesCount, size_t verticesCount, std::vector<Index>* outIndices)
		{
			outIndices->clear();
			if (indicesCount % 3 != 0 || !encoded.Data)
				return false;

			outIndices->resize(indicesCount);
			if (meshopt_decodeIndexBuffer(outIndices->data(), indicesCount, sizeof(Index), (const unsigned char*)encoded.Data, encoded.Size) != 0)
			{
				outIndices->clear();
				return false;
			}

			// The decoder doesn't validate the data, corrupted data can result in out of range indices
			for (Index index : *outIndices)
			{
				if (index >= verticesCount)
				{
					outIndices->clear();
					return false;
				}
			}
			return true;
		}
	}
}
