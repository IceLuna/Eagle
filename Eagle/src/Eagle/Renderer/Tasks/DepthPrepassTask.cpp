#include "egpch.h"
#include "DepthPrepassTask.h"

#include "Eagle/Renderer/RenderManager.h"
#include "Eagle/Renderer/SceneRenderer.h"
#include "Eagle/Renderer/MaterialSystem.h"
#include "Eagle/Renderer/TextureSystem.h"
#include "Eagle/Renderer/VidWrappers/RenderCommandManager.h"

#include "RenderMeshesTask.h"
#include "RenderSkeletalMeshesTask.h"
#include "RenderSpritesTask.h"
#include "RenderTextLitTask.h"
#include "RenderTextUnlitTask.h"
#include "RenderBillboardsTask.h"
#include "ParticleSystemTask.h"
#include "RenderLinesTask.h"
#include "RenderTrianglesTask.h"

#include "Eagle/Debug/CPUTimings.h"
#include "Eagle/Debug/GPUTimings.h"

namespace Eagle
{
	static constexpr uint32_t s_GBufferNormalsSet = 10;
	static constexpr uint32_t s_GBufferNormalsBinding = 0;

	static constexpr DepthPrepassGeometry s_GeometryFlags[] =
	{
		DepthPrepassGeometry::StaticMeshes,
		DepthPrepassGeometry::SkeletalMeshes,
		DepthPrepassGeometry::Sprites,
		DepthPrepassGeometry::LitTexts,
		DepthPrepassGeometry::UnlitTexts,
		DepthPrepassGeometry::Billboards,
		DepthPrepassGeometry::Particles,
		DepthPrepassGeometry::DebugLines,
		DepthPrepassGeometry::DebugTriangles,
	};

	static constexpr DepthPrepassGeometry s_MaskedGeometry = DepthPrepassGeometry::Meshes | DepthPrepassGeometry::Sprites | DepthPrepassGeometry::LitTexts;
	// Geometry that is alpha tested even if it's opaque
	static constexpr DepthPrepassGeometry s_AlphaTestedGeometry = DepthPrepassGeometry::LitTexts | DepthPrepassGeometry::UnlitTexts | DepthPrepassGeometry::Billboards | DepthPrepassGeometry::Particles;
	// Geometry that doesn't write GBuffer normals. So their normals are inherited from GBuffer
	static constexpr DepthPrepassGeometry s_InheritNormalsGeometry = DepthPrepassGeometry::UnlitTexts | DepthPrepassGeometry::Billboards | DepthPrepassGeometry::Particles | DepthPrepassGeometry::DebugGeometry;

	DepthPrepassTask::DepthPrepassTask(SceneRenderer& renderer, const DepthPrepassConfig& config)
		: RendererTask(renderer)
		, m_Config(config)
	{
		InitPipelines();
	}

	void DepthPrepassTask::SetConfig(const DepthPrepassConfig& config)
	{
		if (m_Config == config)
			return;

		m_Config = config;
		InitPipelines();
	}

	void DepthPrepassTask::InitPipelines()
	{
		EG_CORE_ASSERT(m_Config.DebugName);
		EG_CORE_ASSERT(m_Config.Depth);
		EG_CORE_ASSERT(!m_Config.bAlphaToCoverage || (m_Config.Normals && m_Config.Depth->GetSamplesCount() != SamplesCount::Samples1),
			"Alpha-to-coverage requires normals and multisampled images");
		EG_CORE_ASSERT(!m_Config.CameraBuffer || (m_Config.Geometry & (DepthPrepassGeometry::LitTexts | DepthPrepassGeometry::UnlitTexts | DepthPrepassGeometry::Particles | DepthPrepassGeometry::DebugGeometry)) == DepthPrepassGeometry::None,
			"Texts, particles and debug geometry don't support a custom camera");

		bWarnedNotReady = false;
		const bool bOpaque = HasFlags(m_Config.BlendModes, DepthPrepassBlendMode::Opaque);
		const bool bMasked = HasFlags(m_Config.BlendModes, DepthPrepassBlendMode::Masked);

		m_Geometry = DepthPrepassGeometry::None;
		for (uint32_t i = 0; i < GeometryCount; ++i)
		{
			const GeometryIndex geometry = GeometryIndex(i);
			const DepthPrepassGeometry flag = s_GeometryFlags[i];
			const bool bRequested = HasFlags(m_Config.Geometry, flag);
			const bool bRenderOpaque = bRequested && bOpaque;
			const bool bRenderMasked = bRequested && bMasked && HasFlags(s_MaskedGeometry, flag);

			for (Pass& pass : m_Passes[i])
				pass = Pass{};

			if (bRenderOpaque)
				InitPass(geometry, false);
			if (bRenderMasked)
				InitPass(geometry, true);

			if (bRenderOpaque || bRenderMasked)
				m_Geometry |= flag;
		}
	}

	void DepthPrepassTask::InitPass(GeometryIndex geometry, bool bMasked)
	{
		const DepthPrepassGeometry flag = s_GeometryFlags[geometry];
		const bool bNormals = m_Config.Normals != nullptr;
		const bool bAlphaTested = bMasked || HasFlags(s_AlphaTestedGeometry, flag);
		const bool bAlphaToCoverage = bAlphaTested && bNormals && m_Config.bAlphaToCoverage;
		const bool bFragmentShader = bAlphaTested || bNormals;

		ShaderDefines vertexDefines;
		ShaderDefines fragmentDefines;
		if (!bFragmentShader)
			vertexDefines["EG_DEPTH_ONLY"] = "";
		if (bMasked)
			fragmentDefines["EG_MASKED"] = "";
		if (bNormals)
			fragmentDefines["EG_OUTPUT_NORMALS"] = "";
		if (bAlphaToCoverage)
			fragmentDefines["EG_ALPHA_TO_COVERAGE"] = "";

		PipelineGraphicsState state;
		const char* vertexShader = nullptr;
		const char* fragmentShader = nullptr;
		switch (geometry)
		{
			case StaticMeshesIndex:
				vertexShader = "mesh.vert";
				fragmentShader = "depth_prepass/mesh.frag";
				state.PerInstanceAttribs = RenderMeshesTask::PerInstanceAttribs;
				if (bFragmentShader)
					state.SecondaryVertexAttribs = RenderMeshesTask::SecondaryVertexAttribs;
				else
					vertexDefines["EG_POSITION_ONLY"] = "";
				state.CullMode = CullMode::Dynamic;
				break;
			case SkeletalMeshesIndex:
				vertexShader = "mesh_skeletal.vert";
				fragmentShader = "depth_prepass/mesh.frag";
				state.PerInstanceAttribs = RenderSkeletalMeshesTask::PerInstanceAttribs;
				state.CullMode = CullMode::Dynamic;
				break;
			case SpritesIndex:
				vertexShader = "sprite.vert";
				fragmentShader = "depth_prepass/mesh.frag";
				state.CullMode = CullMode::Dynamic;
				break;
			case LitTextsIndex:
				vertexShader = "text/text_lit.vert";
				fragmentShader = "depth_prepass/text_lit.frag";
				state.CullMode = CullMode::Dynamic;
				break;
			case UnlitTextsIndex:
				vertexShader = "text/text.vert";
				fragmentShader = "depth_prepass/text_unlit.frag";
				state.CullMode = CullMode::Dynamic;
				break;
			case BillboardsIndex:
				vertexShader = "billboard.vert";
				fragmentShader = "depth_prepass/billboard.frag";
				state.CullMode = CullMode::Back;
				break;
			case ParticlesIndex:
				vertexShader = "particle_system/particle2D.vert";
				fragmentShader = "depth_prepass/particle.frag";
				state.CullMode = CullMode::None;
				state.Topology = Topology::TriangleStrip;
				break;
			case DebugLinesIndex:
			case DebugTrianglesIndex:
				vertexShader = "simple_colored_geometry.vert";
				fragmentShader = "depth_prepass/debug_geometry.frag";
				state.Topology = geometry == DebugLinesIndex ? Topology::Lines : Topology::Triangles;
				state.LineWidth = m_Config.LineWidth;
				break;
			default:
				EG_CORE_ASSERT(false);
				return;
		}

		state.VertexShader = Shader::Create(vertexShader, ShaderType::Vertex, vertexDefines);
		if (bFragmentShader)
			state.FragmentShader = Shader::Create(fragmentShader, ShaderType::Fragment, fragmentDefines);

		if (bNormals)
		{
			ColorAttachment normalsAttachment;
			normalsAttachment.Image = m_Config.Normals;
			normalsAttachment.InitialLayout = ImageLayoutType::RenderTarget;
			normalsAttachment.FinalLayout = ImageLayoutType::RenderTarget;
			normalsAttachment.ClearOperation = ClearOperation::Load;
			state.ColorAttachments.push_back(normalsAttachment);
		}

		DepthStencilAttachment depthAttachment;
		depthAttachment.Image = m_Config.Depth;
		depthAttachment.InitialLayout = ImageLayoutType::DepthStencilWrite;
		depthAttachment.FinalLayout = ImageLayoutType::DepthStencilWrite;
		depthAttachment.ClearOperation = ClearOperation::Load;
		depthAttachment.DepthCompareOp = CompareOperation::GreaterEqual;
		depthAttachment.bWriteDepth = true;
		state.DepthStencilAttachment = depthAttachment;
		state.bEnableAlphaToCoverage = bAlphaToCoverage;

		Pass& pass = m_Passes[geometry][bMasked ? 1 : 0];
		pass.Pipeline = PipelineGraphics::Create(state);
		pass.bUsesTextures = bMasked || geometry == BillboardsIndex || geometry == ParticlesIndex;
	}

	void DepthPrepassTask::OnResize(glm::uvec2 size)
	{
		for (auto& passes : m_Passes)
		{
			for (Pass& pass : passes)
			{
				if (pass.Pipeline)
					pass.Pipeline->Resize(size.x, size.y);
			}
		}
	}

	void DepthPrepassTask::BindTextures(Pass& pass)
	{
		if (!pass.bUsesTextures)
			return;

		const uint64_t texturesChangedFrame = TextureSystem::GetUpdatedFrameNumber();
		uint64_t& updatedFrame = pass.TexturesUpdatedFrames[RenderManager::GetCurrentFrameIndex()];
		if (texturesChangedFrame >= updatedFrame)
		{
			pass.Pipeline->SetImageSamplerArray(TextureSystem::GetImages(), TextureSystem::GetSamplers(), EG_TEXTURES_SET, EG_BINDING_TEXTURES);
			updatedFrame = texturesChangedFrame + 1;
		}
	}

	const Ref<Buffer>& DepthPrepassTask::GetCameraBuffer() const
	{
		return m_Config.CameraBuffer ? m_Config.CameraBuffer : m_Renderer.GetCameraMatricesBuffer();
	}

	void DepthPrepassTask::Render(const Ref<CommandBuffer>& cmd, CullingPass pass)
	{
		if (m_Geometry == DepthPrepassGeometry::None)
			return;

		EG_GPU_TIMING_SCOPED(cmd, m_Config.DebugName);
		EG_CPU_TIMING_SCOPED(m_Config.DebugName);

		const DepthPrepassGeometry notReady = m_Geometry & (~m_Renderer.GetPreparedGeometry());
		if (notReady != DepthPrepassGeometry::None && !bWarnedNotReady)
		{
			EG_RENDERER_WARN("'{}': the data of some of the requested geometry is not ready yet, so it's not rendered. Geometry flags: {}", m_Config.DebugName, uint32_t(notReady));
			EG_CORE_ASSERT(false, "Depth prepass is rendered before the data of the requested geometry is ready");
			bWarnedNotReady = true;
		}
		DepthPrepassGeometry geometry = m_Geometry & m_Renderer.GetPreparedGeometry();
		if (!HasFlags(pass, CullingPass::First))
			geometry = geometry & DepthPrepassGeometry::Meshes;

		const Ref<Image>& normals = m_Renderer.GetGBuffer().Normals;
		const ImageLayout normalsLayout = normals->GetLayout();
		const bool bInheritNormals = m_Config.Normals && ((geometry & s_InheritNormalsGeometry) != DepthPrepassGeometry::None);
		if (bInheritNormals)
			cmd->TransitionLayout(normals, normalsLayout, ImageReadAccess::PixelShaderRead);

		if (HasFlags(geometry, DepthPrepassGeometry::StaticMeshes))
			RenderStaticMeshes(cmd, pass);
		if (HasFlags(geometry, DepthPrepassGeometry::Sprites))
			RenderSprites(cmd);
		if (HasFlags(geometry, DepthPrepassGeometry::SkeletalMeshes))
			RenderSkeletalMeshes(cmd, pass);
		if (HasFlags(geometry, DepthPrepassGeometry::LitTexts))
			RenderLitTexts(cmd);
		if (HasFlags(geometry, DepthPrepassGeometry::Billboards))
			RenderBillboards(cmd);
		if (HasFlags(geometry, DepthPrepassGeometry::UnlitTexts))
			RenderUnlitTexts(cmd);
		if (HasFlags(geometry, DepthPrepassGeometry::Particles))
			RenderParticles(cmd);
		if ((geometry & DepthPrepassGeometry::DebugGeometry) != DepthPrepassGeometry::None)
			RenderDebugGeometry(cmd);

		if (bInheritNormals)
			cmd->TransitionLayout(normals, ImageReadAccess::PixelShaderRead, normalsLayout);
	}

	void DepthPrepassTask::RenderStaticMeshes(const Ref<CommandBuffer>& cmd, CullingPass cullingPass)
	{
		const auto& buffers = m_Renderer.GetStaticMeshesBuffers();
		const auto& culledMeshes = m_Renderer.GetCulledStaticMeshes();
		auto& stats = m_Renderer.GetStats();

		for (uint32_t i = 0; i < 2; ++i)
		{
			Pass& pass = m_Passes[StaticMeshesIndex][i];
			if (!pass.Pipeline)
				continue;

			const bool bFragmentShader = pass.Pipeline->GetState().FragmentShader != nullptr;
			BindTextures(pass);
			if (bFragmentShader)
			{
				pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MATERIALS);
				pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsRawBuffer(), EG_PERSISTENT_SET, EG_BINDING_RAW_MATERIALS);
			}
			pass.Pipeline->SetBuffer(m_Renderer.GetMeshTransformsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MAX);
			pass.Pipeline->SetBuffer(GetCameraBuffer(), 1, 0);

			const MaterialBlendMode blendMode = (i == 0) ? MaterialBlendMode::Opaque : MaterialBlendMode::Masked;
			RenderMeshesTask::DrawCulled(cmd, pass.Pipeline, buffers, culledMeshes, blendMode, stats, nullptr, cullingPass);
		}
	}

	void DepthPrepassTask::RenderSkeletalMeshes(const Ref<CommandBuffer>& cmd, CullingPass cullingPass)
	{
		const auto& buffers = m_Renderer.GetSkeletalMeshesBuffers();
		const auto& culledMeshes = m_Renderer.GetCulledSkeletalMeshes();
		auto& stats = m_Renderer.GetStats();

		for (uint32_t i = 0; i < 2; ++i)
		{
			Pass& pass = m_Passes[SkeletalMeshesIndex][i];
			if (!pass.Pipeline)
				continue;

			const bool bFragmentShader = pass.Pipeline->GetState().FragmentShader != nullptr;
			BindTextures(pass);
			pass.Pipeline->SetBuffer(m_Renderer.GetSkinnedPositions(), EG_PERSISTENT_SET, EG_BINDING_MAX);
			pass.Pipeline->SetBuffer(culledMeshes.InstanceBuffer, EG_PERSISTENT_SET, EG_BINDING_MAX + 1);
			pass.Pipeline->SetBuffer(GetCameraBuffer(), EG_PERSISTENT_SET, EG_BINDING_MAX + 2);
			if (bFragmentShader)
			{
				pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MATERIALS);
				pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsRawBuffer(), EG_PERSISTENT_SET, EG_BINDING_RAW_MATERIALS);
				pass.Pipeline->SetBuffer(m_Renderer.GetSkeletalMeshTransformsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MAX + 3);
				pass.Pipeline->SetBuffer(m_Renderer.GetSkinnedVertexAttributes(), EG_PERSISTENT_SET, EG_BINDING_MAX + 5);
			}

			const MaterialBlendMode blendMode = (i == 0) ? MaterialBlendMode::Opaque : MaterialBlendMode::Masked;
			RenderSkeletalMeshesTask::DrawCulled(cmd, pass.Pipeline, buffers, culledMeshes, blendMode, stats, nullptr, cullingPass);
		}
	}

	void DepthPrepassTask::RenderSprites(const Ref<CommandBuffer>& cmd)
	{
		const auto& singleSided = m_Renderer.GetSingleSidedSpritesRenderData();
		const auto& doubleSided = m_Renderer.GetDoubleSidedSpritesRenderData();
		auto& stats = m_Renderer.GetStats();

		for (uint32_t i = 0; i < 2; ++i)
		{
			Pass& pass = m_Passes[SpritesIndex][i];
			const bool bMasked = i == 1;
			const auto& singleSidedData = bMasked ? singleSided.Masked : singleSided.Opaque;
			const auto& doubleSidedData = bMasked ? doubleSided.Masked : doubleSided.Opaque;
			if (!pass.Pipeline || (singleSidedData.IsEmpty() && doubleSidedData.IsEmpty()))
				continue;

			const bool bFragmentShader = pass.Pipeline->GetState().FragmentShader != nullptr;
			BindTextures(pass);
			if (bFragmentShader)
			{
				pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MATERIALS);
				pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsRawBuffer(), EG_PERSISTENT_SET, EG_BINDING_RAW_MATERIALS);
			}
			pass.Pipeline->SetBuffer(m_Renderer.GetSpritesTransformsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MAX);
			pass.Pipeline->SetBuffer(GetCameraBuffer(), 1, 0);

			cmd->SetGraphicsCullMode(CullMode::Back);
			RenderSpritesTask::Draw(cmd, pass.Pipeline, singleSidedData, nullptr, stats);

			cmd->SetGraphicsCullMode(CullMode::None);
			RenderSpritesTask::Draw(cmd, pass.Pipeline, doubleSidedData, nullptr, stats);
		}
	}

	void DepthPrepassTask::RenderLitTexts(const Ref<CommandBuffer>& cmd)
	{
		const auto& singleSided = m_Renderer.GetSingleSidedTextsRenderData();
		const auto& doubleSided = m_Renderer.GetDoubleSidedTextsRenderData();
		const glm::mat4& viewProj = m_Renderer.GetViewProjection();
		auto& stats = m_Renderer.GetStats();

		for (uint32_t i = 0; i < 2; ++i)
		{
			Pass& pass = m_Passes[LitTextsIndex][i];
			const bool bMasked = i == 1;
			const auto& singleSidedData = bMasked ? singleSided.Masked : singleSided.Opaque;
			const auto& doubleSidedData = bMasked ? doubleSided.Masked : doubleSided.Opaque;
			if (!pass.Pipeline || (singleSidedData.IsEmpty() && doubleSidedData.IsEmpty()))
				continue;

			BindTextures(pass);
			pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MATERIALS);
			pass.Pipeline->SetBuffer(MaterialSystem::GetMaterialsRawBuffer(), EG_PERSISTENT_SET, EG_BINDING_RAW_MATERIALS);
			pass.Pipeline->SetBuffer(m_Renderer.GetTextsTransformsBuffer(), EG_PERSISTENT_SET, EG_BINDING_MAX);
			pass.Pipeline->SetTextureArray(m_Renderer.GetAtlases(), 1, 0);

			cmd->SetGraphicsCullMode(CullMode::Back);
			RenderTextLitTask::Draw(cmd, pass.Pipeline, singleSidedData, glm::value_ptr(viewProj), stats);

			cmd->SetGraphicsCullMode(CullMode::None);
			RenderTextLitTask::Draw(cmd, pass.Pipeline, doubleSidedData, glm::value_ptr(viewProj), stats);
		}
	}

	void DepthPrepassTask::RenderUnlitTexts(const Ref<CommandBuffer>& cmd)
	{
		const auto& singleSided = m_Renderer.GetSingleSidedUnlitTextsRenderData().Opaque;
		const auto& doubleSided = m_Renderer.GetDoubleSidedUnlitTextsRenderData().Opaque;
		Pass& pass = m_Passes[UnlitTextsIndex][0];
		if (!pass.Pipeline || (singleSided.IsEmpty() && doubleSided.IsEmpty()))
			return;

		const glm::mat4& viewProj = m_Renderer.GetViewProjection();
		auto& stats = m_Renderer.GetStats();

		pass.Pipeline->SetBuffer(m_Renderer.GetTextsTransformsBuffer(), 0, 0);
		pass.Pipeline->SetTextureArray(m_Renderer.GetAtlases(), 1, 0);
		if (m_Config.Normals)
			pass.Pipeline->SetImageSampler(m_Renderer.GetGBuffer().Normals, Sampler::PointSampler, s_GBufferNormalsSet, s_GBufferNormalsBinding);

		cmd->SetGraphicsCullMode(CullMode::Back);
		RenderTextUnlitTask::Draw(cmd, pass.Pipeline, singleSided, glm::value_ptr(viewProj), stats);

		cmd->SetGraphicsCullMode(CullMode::None);
		RenderTextUnlitTask::Draw(cmd, pass.Pipeline, doubleSided, glm::value_ptr(viewProj), stats);
	}

	void DepthPrepassTask::RenderBillboards(const Ref<CommandBuffer>& cmd)
	{
		const uint32_t quadsCount = (uint32_t)(m_Renderer.GetBillboardsVertices().size() / 4);
		Pass& pass = m_Passes[BillboardsIndex][0];
		if (!pass.Pipeline || quadsCount == 0)
			return;

		BindTextures(pass);
		pass.Pipeline->SetBuffer(GetCameraBuffer(), 1, 0);
		if (m_Config.Normals)
			pass.Pipeline->SetImageSampler(m_Renderer.GetGBuffer().Normals, Sampler::PointSampler, s_GBufferNormalsSet, s_GBufferNormalsBinding);

		RenderBillboardsTask::Draw(cmd, pass.Pipeline, m_Renderer.GetBillboardsVertexBuffer(), m_Renderer.GetBillboardsIndexBuffer(), quadsCount, m_Renderer.GetStats());
	}

	void DepthPrepassTask::RenderParticles(const Ref<CommandBuffer>& cmd)
	{
		const auto& particles = m_Renderer.GetParticleSystemTask();
		Pass& pass = m_Passes[ParticlesIndex][0];
		if (!pass.Pipeline || !particles->HasRenderData())
			return;

		ParticleSystemTask::DrawPushData pushData;
		pushData.View = m_Renderer.GetViewMatrix();
		pushData.Proj = m_Renderer.GetProjectionMatrix();

		BindTextures(pass);
		pass.Pipeline->SetBuffer(particles->GetParticlesBuffer(), 0, 0);
		pass.Pipeline->SetBuffer(particles->GetOpaqueIndicesToRender(), 0, 1);
		if (m_Config.Normals)
			pass.Pipeline->SetImageSampler(m_Renderer.GetGBuffer().Normals, Sampler::PointSampler, s_GBufferNormalsSet, s_GBufferNormalsBinding);

		ParticleSystemTask::DrawOpaque(cmd, pass.Pipeline, particles->GetDrawArgs(), pushData, m_Renderer.GetStats());
	}

	void DepthPrepassTask::RenderDebugGeometry(const Ref<CommandBuffer>& cmd)
	{
		for (const GeometryIndex geometry : { DebugTrianglesIndex, DebugLinesIndex })
		{
			const Ref<PipelineGraphics>& pipeline = m_Passes[geometry][0].Pipeline;
			if (!pipeline)
				continue;

			if (m_Config.Normals)
				pipeline->SetImageSampler(m_Renderer.GetGBuffer().Normals, Sampler::PointSampler, s_GBufferNormalsSet, s_GBufferNormalsBinding);

			if (geometry == DebugLinesIndex)
				m_Renderer.GetRenderLinesTask()->DrawOpaque(cmd, pipeline);
			else
				m_Renderer.GetRenderTrianglesTask()->DrawOpaque(cmd, pipeline);
		}
	}
}
