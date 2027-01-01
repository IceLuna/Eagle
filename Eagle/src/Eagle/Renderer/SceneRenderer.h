#pragma once

#include "VidWrappers/Image.h"
#include "VidWrappers/Buffer.h"
#include "PostProcessOverride.h"
#include "IBLResources.h"

#include "Tasks/RendererTask.h"
#include "Tasks/LightsManagerTask.h"
#include "Tasks/GeometryManagerTask.h"
#include "Tasks/SkinCacheTask.h"
#include "Tasks/MeshCullingTask.h"
#include "Tasks/LightCullingTask.h"
#include "Tasks/DepthPrepassTask.h"

#include <ankerl/unordered_dense.h>

namespace Eagle
{
	class StaticMeshComponent;
	class SkeletalMeshComponent;
	class SpriteComponent;
	class BillboardComponent;
	class TextComponent;
	class Text2DComponent;
	class Image2DComponent;
	class ParticleSystemComponent;
	class DecalComponent;

	class PointLightComponent;
	class SpotLightComponent;
	class RectLightComponent;
	class DirectionalLightComponent;

	class Texture2D;
	class StaticMesh;
	class Material;
	class AssetTextureCube;
	
	class Camera;

	class ParticleSystemTask;
	class RenderMeshesTask;
	class RenderSkeletalMeshesTask;
	class RenderLinesTask;
	class RenderLines2DTask;
	class RenderTrianglesTask;
	class RenderBillboardsTask;
	class ShadowPassTask;
	class PBRPassTask;
	class RenderTextUnlitTask;
	class RenderTextLitTask;
	class RenderText2DTask;
	class RenderImages2DTask;
	class RenderDecalsTask;
	class SSAOTask;
	class GTAOTask;
	class FogPassTask;
	class ScreenSpaceShadowsTask;
	class ScreenSpaceReflectionsTask;
	class OutlineTask;
	class SkyLightTask;
	class PostprocessingPassTask;
	class TransparencyTask;
	struct BillboardVertex;

	struct GBuffer
	{
		Ref<Image> Albedo;
		Ref<Image> Normals; // Packed Geometry Normals are stored in XY; Packed Shading Normals are stored in ZW
		Ref<Image> Emissive;
		Ref<Image> MaterialData; // R: Metallness; G: AO; B: Roughness; A: Used for blending of material data when decals are used
		Ref<Image> Flags; // R: Flags. Currently, used for `bReceivesDecals`
		Ref<Image> ObjectID;
		Ref<Image> Depth;
		Ref<Image> Motion;
		Ref<Image> HZBMin;

		void Init(const glm::uvec3& size);
		void InitOptional(const SceneRendererInternalState& optional, const glm::uvec3& size);
		void Resize(const glm::uvec3& size);
		void Clear(const Ref<CommandBuffer>& cmd);
		void PrepareForReading(const Ref<CommandBuffer>& cmd);
	};

	struct CameraData
	{
		glm::mat4 View;
		glm::mat4 InvViewProj;
		glm::mat4 ViewProj;
		glm::mat4 PrevViewProj;
		glm::mat4 Proj;
		glm::mat4 InvProj;
		glm::mat4 PrevProj;
		glm::mat4 PrevView;
		glm::mat4 ViewProjUnjittered;
		glm::mat4 PrevViewProjUnjittered;
		glm::mat4 ProjUnjittered;
		glm::mat4 PrevProjUnjittered;
	};

	class SceneRenderer : public std::enable_shared_from_this<SceneRenderer>
	{
	public:
		SceneRenderer(const glm::uvec2 size, const SceneRendererSettings& options = {});

		// @ts. The real time step of the frame
		// @gameTimeScale. Time scale of the scene. 0 while the game is paused
		void Render(Timestep ts, float gameTimeScale, const Camera* camera, const glm::mat4& viewMat, glm::vec3 viewPosition, glm::vec3 viewDirection);
		void SetOutputImage(const Ref<Image>& image);

		ImageSpecifications GetOutputImageSpecs() const; // Can be used to create an output image that can be used be the renderer (SetOutputImage)

		//---------------------------------- Render functions ----------------------------------
		// For these functions, Renderer copies required data from components
		// If 'bDirty' is false, passed data is ignored and last state is used to render.
		// Else buffers are cleared and required data from components is copied
		void SetMeshes(const std::vector<const StaticMeshComponent*>& meshes) { m_GeometryManagerTask->SetMeshes(meshes); }
		void SetSkeletalMeshes(const std::vector<SkeletalMeshComponent*>& meshes) { m_GeometryManagerTask->SetSkeletalMeshes(meshes); }
		void SetSprites(const std::vector<const SpriteComponent*>& sprites) { m_GeometryManagerTask->SetSprites(sprites); }
		void SetPointLights(const std::vector<const PointLightComponent*>& pointLights) { m_LightsManagerTask->SetPointLights(pointLights); }
		void SetSpotLights(const std::vector<const SpotLightComponent*>& spotLights) { m_LightsManagerTask->SetSpotLights(spotLights); }
		void SetRectLights(const std::vector<const RectLightComponent*>& rectLights) { m_LightsManagerTask->SetRectLights(rectLights); }
		void SetTexts(const std::vector<const TextComponent*>& texts) { m_GeometryManagerTask->SetTexts(texts); }
		void SetTexts2D(const std::vector<const Text2DComponent*>& texts);
		void SetImages2D(const std::vector<const Image2DComponent*>& images);

		void SetProjectUIScaleSettings(const UIScaleSettings& settings);
		const UIScaleSettings& GetProjectUIScaleSettings() const { return m_ProjectUIScaleSettings; }
		void SetUIScaleSettingsOverride(const std::optional<UIScaleSettings>& settings);
		const std::optional<UIScaleSettings>& GetUIScaleSettingsOverride() const { return m_UIScaleSettingsOverride; }

		const UIScaleSettings& GetUIScaleSettings() const { return m_UIScaleSettingsOverride ? *m_UIScaleSettingsOverride : m_ProjectUIScaleSettings; }
		const UIScaleSettings& GetUIScaleSettings_RT() const { return m_UIScaleSettings_RT; }
		float GetUIScale() const { return GetUIScaleSettings().GetScale(glm::vec2(m_Size)); }

		void SetDecals(const std::vector<const DecalComponent*>& decals);
		void AddParticleSystem(const ParticleSystemComponent& system, float timeScale);
		void UpdateParticleSystem(const ParticleSystemComponent& system);
		void RemoveParticleSystem(const ParticleSystemComponent& system, bool bForceImmediateRemoval);
		void UpdateParticleTransforms(const std::unordered_set<const ParticleSystemComponent*>& systems);
		void RemoveAllParticleSystems();
		// The particles of a system are simulated at the frame's time step multiplied by its time scale (0 - they're paused).
		// @systemTimeScales. Pairs of a system ID and its time scale. Only the ones that changed
		void SetParticleTimeScales(std::vector<std::pair<GUID, float>>&& systemTimeScales);
		//--------------------------------------------------------------------------------------
		//---------------------------------- Render functions ----------------------------------
		void SetBillboards(const std::vector<const BillboardComponent*>& billboards);
		void SetDebugLines(const std::vector<RendererLine>& lines);
		void SetDebugLines2D(const std::vector<RendererLine2D>& lines);
		void SetDebugTriangles(const std::vector<RendererTriangle>& triangles);
		void AddAdditionalBillboard(const Transform& worldTransform, const Ref<Texture2D>& texture, int entityID = -1); // For internal usage

		// `directionalLight` can be set to nullptr to disable directional light
		void SetDirectionalLight(const DirectionalLightComponent* directionalLight) { m_LightsManagerTask->SetDirectionalLight(directionalLight); }

		// Instead of using `SetMeshes` and triggering all buffers recollection/uploading
		// This function can be used to update transforms of meshes that were already set
		void UpdateMeshesTransforms(const std::vector<const StaticMeshComponent*>& meshes) { m_GeometryManagerTask->SetTransforms(meshes); }
		void UpdateSkeletalMeshesTransforms(const std::vector<const SkeletalMeshComponent*>& meshes) { m_GeometryManagerTask->SetTransforms(meshes); }
		void UpdateSpritesTransforms(const std::vector<const SpriteComponent*>& sprites) { m_GeometryManagerTask->SetTransforms(sprites); }
		void UpdateDecalsTransforms(const std::vector<const DecalComponent*>& decals);
		void UpdateTextsTransforms(const std::vector<const TextComponent*>& texts) { m_GeometryManagerTask->SetTransforms(texts); }

		void SetGridEnabled(bool bEnabled) { m_bGridEnabled = bEnabled; }

		void SetOutlines(ankerl::unordered_dense::map<uint32_t, OutlineSettings> outlines);

		void SetIsRuntime(bool bRuntime) { m_bIsRuntime = bRuntime; }
		bool IsRuntime() const { return m_bIsRuntime; }
		//--------------------------------------------------------------------------------------

		// @skyLight. Can be empty to disable it
		void SetSkyLight(const std::optional<SkyLightSettings>& skyLight);
		SkyLightType GetSkyLightType() const { return m_SkyLight.Type; }
		const Ref<AssetTextureCube>& GetSkybox() const { return m_SkyLight.IBL; }
		float GetSkyboxIntensity() const { return m_SkyLight.Intensity; }
		const SkySettings& GetSkySettings() const { return m_SkyLight.Sky; }
		bool IsSkyboxEnabled() const { return m_bSkyboxEnabled; }
		bool IsSkyUsed() const { return IsSkyboxEnabled() && GetSkyLightType() == SkyLightType::Sky; }
		IBL::Images GetIBL() const; // Render thread

		// If disabled, the sky light still lights the scene but it's not visible. Used by asset previews
		void SetRenderSkybox(bool bEnabled) { m_bRenderSkybox = bEnabled; }
		bool IsRenderSkyboxEnabled() const { return m_bRenderSkybox; }

		void SetGravity(const glm::vec3& gravity) { m_Gravity = gravity; }
		glm::vec3 GetGravity() const { return m_Gravity; }

		// The real time step of the frame that's being rendered
		float GetDeltaTime_RT() const { return m_DeltaTime; }
		// The time step of the game's world in the frame that's being rendered
		float GetGameDeltaTime_RT() const { return m_DeltaTime * m_GameTimeScale; }
		float GetGameTimeScale_RT() const { return m_GameTimeScale; }

		void SetOptions(const SceneRendererSettings& options);
		void SetViewportSize(const glm::uvec2 size);
		glm::uvec2 GetViewportSize() const { return m_Size; }
		float GetAspectRatio() const { return float(m_Size.x) / float(m_Size.y); }

		// Key -> Mesh ID (entity ID)
		void SetMeshesAnimationTransforms(ankerl::unordered_dense::map<uint32_t, std::vector<glm::mat4>>&& transforms);
		const ankerl::unordered_dense::map<uint32_t, std::vector<glm::mat4>>& GetMeshesAnimationTransforms_RT() const { return m_AnimationTransforms; }

		// Key - system ID; Value - transforms per emitter
		void SetSkeletalParticleAnimationTransforms(ankerl::unordered_dense::map<GUID, ankerl::unordered_dense::map<GUID, std::vector<glm::mat4>>>&& transforms);
		const auto& GetSkeletalParticleAnimationTransforms_RT() const { return m_SkeletalParticlesAnimationTransforms; }

		// ----------- Getters from other tasks -----------
		// TODO: Implement a proper Render graph with input-output connections between tasks
		const auto& GetStaticMeshesDrawData() const { return m_GeometryManagerTask->GetStaticMeshesDrawData(); }
		const auto& GetStaticMeshesBuffers() const { return m_GeometryManagerTask->GetStaticMeshesBuffers(); }

		const auto& GetSkeletalMeshesDrawData() const { return m_GeometryManagerTask->GetSkeletalMeshesDrawData(); }
		const auto& GetSkeletalMeshesBuffers() const { return m_GeometryManagerTask->GetSkeletalMeshesBuffers(); }
		const auto& GetSkeletalMeshes() const { return m_GeometryManagerTask->GetSkeletalMeshes(); }
		const auto& GetSkinnedPositions() const { return m_SkinCacheTask->GetSkinnedPositions(); }
		const auto& GetSkinnedVertexAttributes() const { return m_SkinCacheTask->GetSkinnedVertexAttributes(); }
		const auto& GetSkinnedAABBs() const { return m_SkinCacheTask->GetSkinnedAABBs(); }
		const auto& GetPrevSkinnedVerticesPositions() const { return m_SkinCacheTask->GetPrevSkinnedVerticesPositions(); }

		const auto& GetMeshCullingTask() const { return m_MeshCullingTask; }
		const auto& GetCulledStaticMeshes() const { return m_MeshCullingTask->GetCulledStaticMeshes(); }
		const auto& GetCulledSkeletalMeshes() const { return m_MeshCullingTask->GetCulledSkeletalMeshes(); }

		const auto& GetLightCullingTask() const { return m_LightCullingTask; }

		const auto& GetPointLights() const { return m_LightsManagerTask->GetPointLights(); }
		const auto& GetSpotLights() const { return m_LightsManagerTask->GetSpotLights(); }
		const auto& GetRectLights() const { return m_LightsManagerTask->GetRectLights(); }
		const auto& GetPointLightIDs() const { return m_LightsManagerTask->GetPointLightIDs(); }
		const auto& GetSpotLightIDs() const { return m_LightsManagerTask->GetSpotLightIDs(); }
		const auto& GetRectLightIDs() const { return m_LightsManagerTask->GetRectLightIDs(); }
		const auto& GetCulledPointLights() const { return m_LightCullingTask->GetCulledPointLights(); }
		const auto& GetCulledSpotLights() const { return m_LightCullingTask->GetCulledSpotLights(); }
		const auto& GetCulledRectLights() const { return m_LightCullingTask->GetCulledRectLights(); }
		const auto& GetDirectionalLight() const { return m_LightsManagerTask->GetDirectionalLight(); }
		const auto& GetLightMatrices() const { return m_LightsManagerTask->GetLightMatrices(); }
		const auto& GetPointLightMatrices() const { return m_LightsManagerTask->GetPointLightMatrices(); }
		const auto& GetRectLightMatrices() const { return m_LightsManagerTask->GetRectLightMatrices(); }
		bool HasDirectionalLight() const { return m_LightsManagerTask->HasDirectionalLight(); }
		glm::vec3 GetSunDirection() const { return HasDirectionalLight() ? -GetDirectionalLight().Direction : glm::vec3(0.f, 1.f, 0.f); } // Render thread
		float GetSunRadius() const { return HasDirectionalLight() ? glm::atan(GetDirectionalLight().TanHalfSourceAngle) : glm::radians(0.5357f) * 0.5f; } // Render thread. In radians
		glm::vec3 GetCloudsOffset() const { return m_CloudsOffset; } // Render thread
		bool HasVolumetricLights() const { return m_LightsManagerTask->HasVolumetricLights(); }

		const Ref<Buffer>& GetPointLightsBuffer() const { return m_LightsManagerTask->GetPointLightsBuffer(); }
		const Ref<Buffer>& GetSpotLightsBuffer() const { return m_LightsManagerTask->GetSpotLightsBuffer(); }
		const Ref<Buffer>& GetRectLightsBuffer() const { return m_LightsManagerTask->GetRectLightsBuffer(); }
		const Ref<Buffer>& GetDirectionalLightBuffer() const { return m_LightsManagerTask->GetDirectionalLightBuffer(); }
		const Ref<Buffer>& GetLightMatricesBuffer() const { return m_LightsManagerTask->GetLightMatricesBuffer(); }

		const Ref<Buffer>& GetMeshTransformsBuffer() const { return m_GeometryManagerTask->GetMeshesTransformBuffer(); }
		const Ref<Buffer>& GetMeshPrevTransformsBuffer() const { return m_GeometryManagerTask->GetMeshesPrevTransformBuffer(); }

		const Ref<Buffer>& GetSkeletalMeshTransformsBuffer() const { return m_GeometryManagerTask->GetSkeletalMeshesTransformBuffer(); }
		const std::vector<std::vector<glm::mat4>>& GetAnimationTransforms() const { return m_GeometryManagerTask->GetAnimationTransforms(); }
		const std::vector<Ref<Buffer>>& GetAnimationTransformsBuffers() const { return m_GeometryManagerTask->GetAnimationTransformsBuffers(); }

		const auto& GetSingleSidedSpritesRenderData() const { return m_GeometryManagerTask->GetSingleSidedSpritesRenderData(); }
		const auto& GetDoubleSidedSpritesRenderData() const { return m_GeometryManagerTask->GetDoubleSidedSpritesRenderData(); }
		const Ref<Buffer>& GetSpritesTransformsBuffer() const { return m_GeometryManagerTask->GetSpritesTransformBuffer(); }
		const Ref<Buffer>& GetSpritesPrevTransformBuffer() const { return m_GeometryManagerTask->GetSpritesPrevTransformBuffer(); }

		const auto& GetSingleSidedTextsRenderData() const { return m_GeometryManagerTask->GetSingleSidedTextsRenderData(); }
		const auto& GetDoubleSidedTextsRenderData() const { return m_GeometryManagerTask->GetDoubleSidedTextsRenderData(); }
		const auto& GetSingleSidedUnlitTextsRenderData() const { return m_GeometryManagerTask->GetSingleSidedUnlitTextsRenderData(); }
		const auto& GetDoubleSidedUnlitTextsRenderData() const { return m_GeometryManagerTask->GetDoubleSidedUnlitTextsRenderData(); }
		const Ref<Buffer>& GetTextsTransformsBuffer() const { return m_GeometryManagerTask->GetTextsTransformBuffer(); }
		const Ref<Buffer>& GetTextsPrevTransformBuffer() const { return m_GeometryManagerTask->GetTextsPrevTransformBuffer(); }
		const std::vector<Ref<Texture2D>>& GetAtlases() const { return m_GeometryManagerTask->GetAtlases(); }
		uint64_t GetGeometryVersion() const { return m_GeometryManagerTask->GetVersion(); }
		uint64_t GetSkeletalMeshesVersion() const { return m_GeometryManagerTask->GetSkeletalMeshesVersion(); }

		const std::vector<BillboardVertex>& GetBillboardsVertices() const;
		const Ref<Buffer>& GetBillboardsVertexBuffer() const;
		const Ref<Buffer>& GetBillboardsIndexBuffer() const;

		const Ref<ParticleSystemTask>& GetParticleSystemTask() const { return m_ParticleTask; }
		const Ref<TransparencyTask>& GetTransparencyTask() const { return m_TransparencyTask; }
		const Ref<RenderLinesTask>& GetRenderLinesTask() const { return m_RenderLinesTask; }
		const Ref<RenderTrianglesTask>& GetRenderTrianglesTask() const { return m_RenderTrianglesTask; }

		// Geometry whose data is ready to be rendered this frame
		DepthPrepassGeometry GetPreparedGeometry() const { return m_PreparedGeometry; }

		// Shadow maps of point & rect lights
		const std::vector<Ref<Image>>& GetCubeShadowMaps() const;
		const std::vector<Ref<Image>>& GetCubeShadowMapsColored() const;
		const std::vector<Ref<Image>>& GetCubeShadowMapsColoredDepth() const;

		const std::vector<Ref<Image>>& GetSpotLightShadowMaps() const;
		const std::vector<Ref<Image>>& GetSpotLightShadowMapsColored() const;
		const std::vector<Ref<Image>>& GetSpotLightShadowMapsColoredDepth() const;

		const std::vector<Ref<Image>>& GetDirectionalLightShadowMaps() const;
		const std::vector<Ref<Image>>& GetDirectionalLightShadowMapsColored() const;
		const std::vector<Ref<Image>>& GetDirectionalLightShadowMapsColoredDepth() const;

		const Ref<Sampler>& GetShadowMapPCFSampler() const;
		const Ref<Sampler>& GetShadowMapPointSampler() const;
		const Ref<Sampler>& GetColoredShadowMapSampler() const;

		const Ref<Buffer>& GetFogDataBuffer() const;

		// Contains View Matrix, InvVP
		const Ref<Buffer>& GetCameraMatricesBuffer() const { return m_CameraDataBuffer; }
		const Ref<Image>& GetSMDistribution() const;

		Ref<Image> GetSSAOResult() const;
		Ref<Image> GetGTAOResult() const;
		Ref<Image> GetGTAOBentNormals() const;
		Ref<Image> GetAOResult() const; // `nullptr` if AO is disabled
		const Ref<Image>& GetScreenSpaceShadows() const;
		float GetSSRRoughnessThreshold() const;
		// ------------------------------------------------

		const GBuffer& GetGBuffer() const { return m_GBuffer; }
		GBuffer& GetGBuffer() { return m_GBuffer; }

		// ------------------ Object picking ------------------
		// Instead of copying the whole ObjectID image to CPU memory every frame, only the requested pixels are copied
		// (the one under the mouse + whatever was queried recently) into a tiny per-frame-in-flight readback buffer.
		// All of these are main-thread only and never stall

		// Picks up the readback of the frame that `RenderManager::BeginFrame()` has just waited for.
		// Must be called between `RenderManager::BeginFrame()` and `RenderManager::EndFrame()`
		void ResolveObjectPicking();

		// Viewport-relative mouse position. `std::nullopt` if the mouse is outside of the viewport
		void SetMousePickCoord(std::optional<glm::ivec2> coord) { m_MousePickCoord = coord; }
		const std::optional<glm::ivec2>& GetMousePickCoord() const { return m_MousePickCoord; }

		// Returns false if it's not known yet
		bool GetObjectIDUnderMouse(int32_t& outObjectID) const;

		// ObjectID at an arbitrary viewport coord. Returns false if it's not known yet.
		// Querying a coord keeps it being read back for the next `s_PickRequestLifetime` frames,
		// so polling the same coord every frame only misses during the first `FramesInFlight` frames
		bool GetObjectIDAt(glm::ivec2 coord, int32_t& outObjectID);

		// Same as `GetObjectIDAt()`, but checks if it's from a frame rendered at `minFrame` or later.
		// For example, for a click: the result is for the clicked pixel after the click, even if the mouse moved since.
		// Returns false if it's not known yet
		bool GetObjectIDAtSince(glm::ivec2 coord, uint64_t minFrame, int32_t& outObjectID);
		// ----------------------------------------------------
		const Ref<Image>& GetOutput() const { return m_FinalImage; }
		const Ref<Image>& GetHDROutput() const { return m_HDRRTImage; }
		const Ref<Buffer>& GetExposureBuffer() const; // [0] - exposure

		const SceneRendererSettings& GetOptions_RT() const { return m_Options_RT; }
		const SceneRendererSettings& GetOptions() const { return m_Options; }

		// What is actually used for rendering. The settings above with the post process override applied on top
		const SceneRendererSettings& GetEffectiveOptions() const { return m_EffectiveOptions; }

		// Per-property override of the post process settings.
		// Properties that aren't part of `postProcess` keep whatever the base settings say.
		// @owner. Identifies the requester, so releasing can't steal the override from someone else
		void SetPostProcessOverride(const GUID& owner, const PostProcessOverride& postProcess);
		void ClearPostProcessOverride(const GUID& owner);
		void ClearPostProcessOverride();
		bool IsPostProcessOverridden() const { return !m_PostProcessOverride.IsEmpty(); }
		const GUID& GetPostProcessOverrideOwner() const { return m_PostProcessOverrideOwner; }

		const CameraData& GetCameraMatrices() const { return m_CameraMatrices; }
		const glm::mat4& GetViewMatrix() const { return m_CameraMatrices.View; }
		const glm::mat4& GetProjectionMatrix() const { return m_CameraMatrices.Proj; }
		const glm::mat4& GetViewProjection() const { return m_CameraMatrices.ViewProj; }
		const glm::mat4& GetInverseViewProjection() const { return m_CameraMatrices.InvViewProj; }
		const glm::vec3 GetViewPosition() const { return m_ViewPos; }
		const glm::vec3 GetViewDirection() const { return m_ViewDir; }
		float GetPhotoLinearScale() const { return m_PhotoLinearScale; }
		float GetZNear() const { return m_ZNear; }
		float GetZFar() const { return m_ZFar; }
		float GetFOV() const { return m_CameraFOV; }
		bool IsPerspectiveCamera() const { return m_bPerspectiveCamera; }

		// Needs to be called every frame
		void SetDebugFrustumCulling(const glm::vec3& cameraPos, const glm::mat4& view, const Camera& camera, float aspectRatio);

		// Forces all meshes to use the specified LOD (if a mesh has fewer LODs, its last one is used).
		// -1 - LODs are selected based on their size on the screen (default)
		void SetForcedLOD(int32_t lod);
		int32_t GetForcedLOD() const { return m_ForcedLOD; }
		int32_t GetForcedLOD_RT() const { return m_ForcedLOD_RT; }
		const CullingFrustumData& GetCullingFrustumData() const { return m_CullingData; }

		const Ref<Buffer>& GetCullingCameraBuffer() const { return m_DebugCullingCameraBuffer ? m_DebugCullingCameraBuffer : m_CameraDataBuffer; }
		const Ref<Image>& GetCullingDepth() const { return m_DebugCullingDepth ? m_DebugCullingDepth : m_GBuffer.Depth; }

		// Prev frame data
		const glm::mat4& GetPrevViewMatrix() const { return m_PrevView; }
		const glm::mat4& GetPrevProjectionMatrix() const { return m_PrevProjection; }
		const glm::mat4& GetPrevViewProjection() const { return m_PrevViewProjection; }

		const std::vector<glm::mat4>& GetCascadeProjections() const { return m_CameraCascadeProjections; }
		const std::vector<float>& GetCascadeFarPlanes() const { return m_CameraCascadeFarPlanes; }
		float GetShadowMaxDistance() const { return m_MaxShadowDistance; }

		bool IsProjectionFlipped() const { return m_bProjectionFlipped; }

	public:
		RenderStats& GetStats() { return m_Stats[m_FrameIndex]; }
		const RenderStats& GetStats() const { return m_Stats[m_FrameIndex]; }
		const RenderStats& GetStats_MT() const { return m_Stats_MT; }

	private:
		void InitWithOptions();
		void UpdateSkyLight(const Ref<CommandBuffer>& cmd);
		void ApplyUIScaleSettings(); // Sends the settings in use to the render thread
		void UpdateDebugCulling(const Ref<CommandBuffer>& cmd, bool bEnable);

		// Recomputes options from the base settings plus the post process override
		void RecalculateOptions();

		void RequestPick(glm::ivec2 coord);

	private:
		Ref<SkinCacheTask> m_SkinCacheTask;
		Ref<GeometryManagerTask> m_GeometryManagerTask;
		Ref<RenderMeshesTask> m_RenderMeshesTask;
		Ref<RenderSkeletalMeshesTask> m_RenderSkeletalMeshesTask;
		Ref<RendererTask> m_RenderSpritesTask;
		Ref<RenderDecalsTask> m_RenderDecalsTask;
		Ref<RenderTextLitTask> m_RenderLitTextTask;
		Ref<RenderTextUnlitTask> m_RenderUnlitTextTask;
		Ref<LightsManagerTask> m_LightsManagerTask;
		Ref<RenderLinesTask> m_RenderLinesTask;
		Ref<RenderLines2DTask> m_RenderLines2DTask;
		Ref<RenderTrianglesTask> m_RenderTrianglesTask;
		Ref<RendererTask> m_TAATask;
		Ref<RendererTask> m_MSAATask;
		Ref<RendererTask> m_FXAATask;
		Ref<RenderBillboardsTask> m_RenderBillboardsTask;
		Ref<PBRPassTask> m_PBRPassTask;
		Ref<ShadowPassTask> m_ShadowPassTask;
		Ref<RendererTask> m_BloomTask;
		Ref<RendererTask> m_SkyboxPassTask;
		Ref<SkyLightTask> m_SkyLightTask;
		Ref<PostprocessingPassTask> m_PostProcessingPassTask;
		Ref<SSAOTask> m_SSAOTask;
		Ref<GTAOTask> m_GTAOTask;
		Ref<RendererTask> m_GridTask;
		Ref<TransparencyTask> m_TransparencyTask;
		Ref<RenderText2DTask> m_Text2DTask;
		Ref<RenderImages2DTask> m_Images2DTask;
		UIScaleSettings m_ProjectUIScaleSettings;
		std::optional<UIScaleSettings> m_UIScaleSettingsOverride;
		UIScaleSettings m_UIScaleSettings_RT;
		Ref<RendererTask> m_VolumetricTask;
		Ref<FogPassTask> m_FogTask;
		Ref<ParticleSystemTask> m_ParticleTask;
		Ref<RendererTask> m_DOFTask;
		Ref<RendererTask> m_MotionBlurTask;
		Ref<ScreenSpaceReflectionsTask> m_ScreenSpaceReflectionsTask;
		Ref<MeshCullingTask> m_MeshCullingTask;
		Ref<LightCullingTask> m_LightCullingTask;
		Ref<ScreenSpaceShadowsTask> m_ScreenSpaceShadows;
		Ref<RendererTask> m_HZBMinTask;
		Ref<OutlineTask> m_OutlineTask;
		Ref<DepthPrepassTask> m_DepthPrepassTask;
		
		Ref<Buffer> m_CameraDataBuffer;
		
		CullingFrustumData m_CullingData;
		// If set, these values will be used for frustum culling for debug/visualization purposes
		CullingFrustumData m_DebugCullingData;
		bool m_bUseDebugCullingFrustum = false;
		int32_t m_ForcedLOD = -1;
		int32_t m_ForcedLOD_RT = -1;
		
		// Occlusion culling from the debug culling camera's point of view
		Ref<Buffer> m_DebugCullingCameraBuffer;
		Ref<Image> m_DebugCullingDepth;
		Ref<DepthPrepassTask> m_DebugCullingDepthPrepassTask;

		GBuffer m_GBuffer;
		Ref<Image> m_FinalImage;
		Ref<Image> m_HDRRTImage; // Render target
		SkyLightSettings m_SkyLight;
		glm::dvec3 m_CloudsOffset = glm::dvec3(0.0); // Render thread. Double since it grows by tiny amounts
		bool m_bSkyboxEnabled = false;
		bool m_bRenderSkybox = true;

		ankerl::unordered_dense::map<uint32_t, std::vector<glm::mat4>> m_AnimationTransforms;
		ankerl::unordered_dense::map<GUID, ankerl::unordered_dense::map<GUID, std::vector<glm::mat4>>> m_SkeletalParticlesAnimationTransforms;

		CameraData m_CameraMatrices;
		glm::vec3 m_ViewPos = glm::vec3(0.f);
		glm::vec3 m_ViewDir = glm::vec3(0.f);

		// Prev frame data
		glm::mat4 m_PrevView = glm::mat4(1.f);
		glm::mat4 m_PrevProjection = glm::mat4(1.f);
		glm::mat4 m_PrevViewProjection = glm::mat4(1.f);
		bool m_bHasPrevCameraMatrices = false;
		DepthPrepassGeometry m_PreparedGeometry = DepthPrepassGeometry::None;

		std::vector<glm::mat4> m_CameraCascadeProjections = std::vector<glm::mat4>(EG_CASCADES_COUNT);
		std::vector<float> m_CameraCascadeFarPlanes = std::vector<float>(EG_CASCADES_COUNT);
		float m_MaxShadowDistance = 1.f;
		bool m_bProjectionFlipped = true;

		glm::uvec2 m_Size = { 1, 1 };
		float m_PhotoLinearScale = 1.f;
		float m_ZNear = 1.f;
		glm::vec3 m_Gravity = glm::vec3(0);
		float m_DeltaTime = 0.f; // Render thread
		float m_GameTimeScale = 1.f; // Render thread
		float m_ZFar = 1.f;
		float m_CameraFOV = 1.f;
		bool m_bPerspectiveCamera = true;
		SceneRendererSettings m_Options_RT; // Render thread
		SceneRendererSettings m_Options;
		SceneRendererSettings m_EffectiveOptions; // `m_Options` plus the post process override. This is what gets rendered
		PostProcessOverride m_PostProcessOverride;
		GUID m_PostProcessOverrideOwner = GUID(0, 0);

		uint32_t m_FrameIndex = 0;

		bool m_bGridEnabled = false;
		bool m_bIsRuntime = false;

		RenderStats m_Stats[RendererConfig::FramesInFlight];
		RenderStats m_Stats_MT{};

		// ------------------ Object picking ------------------
		static constexpr uint32_t s_MaxPickRequests = 64;
		static constexpr uint64_t s_PickRequestLifetime = 60; // In frames

		struct PickReadbackSlot
		{
			Ref<Buffer> Readback; // `s_MaxPickRequests` int32's. GpuToCpu. Handled by the render thread
			std::array<glm::ivec2, s_MaxPickRequests> Coords{}; // Main thread copy of what was requested. [0] is the mouse if `bHasMouse`
			uint32_t CoordsCount = 0;
			uint64_t SubmittedFrame = 0;
			bool bHasMouse = false;
			bool bPending = false;
		};
		struct PickRequest
		{
			glm::ivec2 Coord;
			uint64_t LastRequestedFrame;
		};
		struct PickResult
		{
			glm::ivec2 Coord;
			int32_t ObjectID;
			uint64_t Frame;
		};

		// Main thread owns slot `RenderManager::GetCurrentFrameIndex_CPU()` between BeginFrame() and EndFrame().
		// The render thread only touches the slot of the frame it's recording.
		std::array<PickReadbackSlot, RendererConfig::FramesInFlight> m_PickSlots;
		std::vector<PickRequest> m_PickRequests; // At most `s_MaxPickRequests - 1` (-1 for the mouse), so that requests + mouse always fit
		std::vector<PickResult> m_PickResults;   // At most `s_MaxPickRequests`
		std::optional<glm::ivec2> m_MousePickCoord;
		std::optional<PickResult> m_MousePickResult;

		struct FrameData
		{
			glm::mat4 View;
			glm::mat4 Proj;
			glm::vec3 ViewPosition;
			glm::vec3 ViewDirection;
			bool bRenderGrid;
			SceneRendererSettings Options;
			std::vector<glm::mat4> CascadeProjections;
			std::vector<float> CascadeFarPlanes;
			float ShadowDistance;
			float CascadesSmoothTransitionAlpha;
			float ZNear;
			float ZFar;
			float CameraFOV;
			bool bProjectionFlipped;
			bool bPerspective;
			std::array<glm::ivec2, s_MaxPickRequests> PickCoords;
			uint32_t PickCoordsCount;
			uint32_t PickSlotIndex;
			Timestep DeltaTime;
			float GameTimeScale;
		};
		void Render_RT(const Ref<CommandBuffer>& cmd, FrameData& data);
	};
}
