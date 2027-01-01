#pragma once

#include "RendererTask.h"
#include "MeshCullingTask.h"
#include "Eagle/Renderer/VidWrappers/PipelineGraphics.h"

namespace Eagle
{
	class Image;
	class Buffer;

	enum class DepthPrepassGeometry : uint32_t
	{
		None           = 0,
		StaticMeshes   = 1 << 0,
		SkeletalMeshes = 1 << 1,
		Sprites        = 1 << 2,
		LitTexts       = 1 << 3,
		UnlitTexts     = 1 << 4,
		Billboards     = 1 << 5,
		Particles      = 1 << 6,
		DebugLines     = 1 << 7,
		DebugTriangles = 1 << 8,

		Meshes = StaticMeshes | SkeletalMeshes,
		DebugGeometry = DebugLines | DebugTriangles,
		All = StaticMeshes | SkeletalMeshes | Sprites | LitTexts | UnlitTexts | Billboards | Particles | DebugGeometry
	};
	DECLARE_FLAGS(DepthPrepassGeometry);

	enum class DepthPrepassBlendMode : uint32_t
	{
		None        = 0,
		Opaque      = 1 << 0,
		Masked      = 1 << 1,
		Translucent = 1 << 2, // Not supported, it's ignored

		All = Opaque | Masked | Translucent
	};
	DECLARE_FLAGS(DepthPrepassBlendMode);

	struct DepthPrepassConfig
	{
		const char* DebugName = "Depth Prepass";
		Ref<Image> Depth;
		Ref<Image> Normals; // Optional. If set, packed geometry normals are written to its .xy
		DepthPrepassGeometry Geometry = DepthPrepassGeometry::None;

		// Note: unlit texts, billboards, particles and debug geometry don't have masked materials. They're rendered if `Opaque` is requested.
		DepthPrepassBlendMode BlendModes = DepthPrepassBlendMode::Opaque;

		// Requires `Normals` and multisampled images. If set, the alpha tested fragments output their opacity for alpha-to-coverage instead of being discarded
		bool bAlphaToCoverage = false;

		// Optional. If set, meshes, sprites and billboards are rendered with this camera instead of the renderer's one. Texts, particles and debug geometry aren't supported
		Ref<Buffer> CameraBuffer;

		float LineWidth = 1.f; // Width of debug lines

		bool operator==(const DepthPrepassConfig& other) const = default;
	};

	class DepthPrepassTask : public RendererTask
	{
	public:
		DepthPrepassTask(SceneRenderer& renderer, const DepthPrepassConfig& config);

		void RecordCommandBuffer(const Ref<CommandBuffer>& cmd) override { Render(cmd, CullingPass::All); }
		// Note: only meshes have the second pass. The rest is rendered with the first one
		void Render(const Ref<CommandBuffer>& cmd, CullingPass pass);
		void OnResize(glm::uvec2 size) override;

		void SetConfig(const DepthPrepassConfig& config);
		const DepthPrepassConfig& GetConfig() const { return m_Config; }

	private:
		enum GeometryIndex
		{
			StaticMeshesIndex,
			SkeletalMeshesIndex,
			SpritesIndex,
			LitTextsIndex,
			UnlitTextsIndex,
			BillboardsIndex,
			ParticlesIndex,
			DebugLinesIndex,
			DebugTrianglesIndex,
			GeometryCount
		};

		struct Pass
		{
			Ref<PipelineGraphics> Pipeline;
			uint64_t TexturesUpdatedFrames[RendererConfig::FramesInFlight] = { 0 };
			bool bUsesTextures = false;
		};

		void InitPipelines();
		void InitPass(GeometryIndex geometry, bool bMasked);
		void BindTextures(Pass& pass);
		const Ref<Buffer>& GetCameraBuffer() const;

		void RenderStaticMeshes(const Ref<CommandBuffer>& cmd, CullingPass cullingPass);
		void RenderSkeletalMeshes(const Ref<CommandBuffer>& cmd, CullingPass cullingPass);
		void RenderSprites(const Ref<CommandBuffer>& cmd);
		void RenderLitTexts(const Ref<CommandBuffer>& cmd);
		void RenderUnlitTexts(const Ref<CommandBuffer>& cmd);
		void RenderBillboards(const Ref<CommandBuffer>& cmd);
		void RenderParticles(const Ref<CommandBuffer>& cmd);
		void RenderDebugGeometry(const Ref<CommandBuffer>& cmd);

	private:
		DepthPrepassConfig m_Config;
		Pass m_Passes[GeometryCount][2]; // [Geometry][bMasked]
		DepthPrepassGeometry m_Geometry = DepthPrepassGeometry::None; // Requested & supported geometry
		bool bWarnedNotReady = false;
	};
}
