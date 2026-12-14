#pragma once

#include "Eagle/Core/Core.h"
#include "Eagle/Core/DataBuffer.h"
#include "Eagle/Renderer/RendererUtils.h"

#include <vector>

namespace Eagle
{
	class StaticMesh;
	class SkeletalMesh;

	struct MeshProcessingSettings
	{
		// ----- Optimizations -----
		// Removes degenerate triangles, and duplicate triangles of the same material.
		// Duplicates with an opposite winding are kept, since they can be required for double-sided geometry
		bool bFilterTriangles = true;

		// Reorders triangles to reduce the number of vertex shader invocations
		bool bOptimizeVertexCache = true;

		// Reorders triangles to reduce overdraw. Requires `bOptimizeVertexCache`
		bool bOptimizeOverdraw = true;

		// How much the overdraw optimizer can degrade vertex cache efficiency to reduce overdraw (1.05 = up to 5%)
		float OverdrawThreshold = 1.05f;

		// Reorders vertices to improve the locality of vertex fetches, and removes unused vertices.
		// The vertices of less detailed LODs are placed first, so that they use a smaller range of the vertex buffer
		bool bOptimizeVertexFetch = true;

		// ----- LODs -----
		// LODs are generated from LOD0, and they share its vertices.
		// Number of generated LODs, not counting LOD0. 0 - no LODs. It can be less if the mesh can't be simplified further within `LODMaxError`
		uint32_t LODCount = 3;

		// The target number of triangles of each LOD relative to the previous one
		float LODTriangleRatio = 0.5f;

		// The maximum deviation of the least detailed LOD from LOD0, relative to the size of the mesh (0.05 = 5% of the mesh's size).
		// LODs are only generated while they're within this limit.
		// Note: it doesn't affect at which distance an LOD is used. A renderer selects an LOD when its deviation is smaller than a pixel
		float LODMaxError = 0.05f;

		// The importance of preserving normals relative to the positions during simplification. 0 - normals are ignored
		float LODNormalWeight = 0.5f;

		// Vertices on the open borders of the mesh are kept in place. Useful for meshes that are connected to other meshes (for example, modular pieces)
		bool bLODLockBorders = false;

		// Allows to remove small disconnected parts of the mesh
		bool bLODPrune = true;

		static constexpr uint32_t MaxLODCount = 7;

		// Settings that don't change the geometry
		static MeshProcessingSettings None()
		{
			MeshProcessingSettings settings;
			settings.bFilterTriangles = false;
			settings.bOptimizeVertexCache = false;
			settings.bOptimizeOverdraw = false;
			settings.bOptimizeVertexFetch = false;
			settings.LODCount = 0;
			return settings;
		}

		MeshProcessingSettings GetValidated() const;

		bool operator==(const MeshProcessingSettings&) const = default;
	};

	// All LODs of a mesh reference the same vertices, they only differ by indices
	struct MeshLOD
	{
		// Indices of each material slot of the mesh. Can be empty if a material has no triangles in this LOD
		std::vector<std::vector<Index>> IndicesPerMaterial;

		// The maximum deviation of this LOD from LOD0, in the units of the mesh's vertices (in the mesh's local space). 0 for LOD0.
		// Used to select the LOD based on its size on the screen
		float Error = 0.f;

		static constexpr uint32_t MaxCount = MeshProcessingSettings::MaxLODCount + 1u;

		size_t GetIndicesCount() const
		{
			size_t result = 0;
			for (const auto& indices : IndicesPerMaterial)
				result += indices.size();
			return result;
		}

		static bool AreValid(const std::vector<MeshLOD>& lods)
		{
			if (lods.empty() || lods.size() > MaxCount)
				return false;

			for (const MeshLOD& lod : lods)
			{
				if (lod.IndicesPerMaterial.size() != lods[0].IndicesPerMaterial.size())
					return false;
			}

			return true;
		}

		bool operator==(const MeshLOD&) const = default;
	};

	// The efficiency of a mesh's geometry, see `MeshProcessing::Analyze`
	struct MeshLODStatistics
	{
		uint32_t Triangles = 0;
		uint32_t Vertices = 0; // Used by this LOD
		float Error = 0.f; // In the units of the mesh's vertices
		float RelativeError = 0.f; // Relative to the size of the mesh
		float ACMR = 0.f; // Vertex shader invocations per triangle. Lower is better: 0.5 (best) - 3 (worst)
		float ATVR = 0.f; // Vertex shader invocations per vertex. Lower is better: 1 (best) - 6 (worst)
		float Overfetch = 0.f; // Fetched vertex bytes relative to the used vertex data. Lower is better, 1 is the best
		float Overdraw = 0.f; // Shaded pixels relative to the covered pixels (measured from several directions). Lower is better, 1 is the best
	};

	struct MeshAnalysisReport
	{
		std::vector<MeshLODStatistics> LODs;
		uint32_t VerticesCount = 0;
		size_t VerticesMemory = 0; // In bytes
		size_t IndicesMemory = 0; // In bytes. All LODs
	};

	namespace MeshProcessing
	{
		// Returns nullptr if failed
		Ref<StaticMesh> Process(const Ref<StaticMesh>& mesh, const MeshProcessingSettings& settings);
		Ref<SkeletalMesh> Process(const Ref<SkeletalMesh>& mesh, const MeshProcessingSettings& settings);

		// Measures the efficiency of each LOD of the mesh. Can be slow for big meshes, since overdraw is measured by rasterizing them
		MeshAnalysisReport Analyze(const StaticMesh& mesh);
		MeshAnalysisReport Analyze(const SkeletalMesh& mesh);

		// Lossless compression of vertex/index data.
		// Returns an empty buffer on failure
		ScopedDataBuffer EncodeVertices(const void* vertices, size_t verticesCount, size_t vertexSize);
		ScopedDataBuffer EncodeIndices(const std::vector<Index>& indices, size_t verticesCount);

		// @verticesCount, @vertexSize. Must match the encoded data
		// Returns false on failure
		bool DecodeVertices(DataBuffer encoded, void* outVertices, size_t verticesCount, size_t vertexSize);

		// @indicesCount. Must match the encoded data
		// @verticesCount. Used to validate the decoded indices
		bool DecodeIndices(DataBuffer encoded, size_t indicesCount, size_t verticesCount, std::vector<Index>* outIndices);
	}
}
