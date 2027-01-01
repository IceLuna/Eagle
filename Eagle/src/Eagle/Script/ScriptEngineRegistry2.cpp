#include "egpch.h"
#include "ScriptEngineRegistry.h"
#include "ScriptWrappers.h"

#include <mono/jit/jit.h>

namespace Eagle
{
	void ScriptEngineRegistry::BindFunctions()
	{
		//Entity
		mono_add_internal_call("Eagle.Entity::GetParent_Native", Eagle::Script::Eagle_Entity_GetParent);
		mono_add_internal_call("Eagle.Entity::SetParent_Native", Eagle::Script::Eagle_Entity_SetParent);
		mono_add_internal_call("Eagle.Entity::SetParentBone_Native", Eagle::Script::Eagle_Entity_SetParentBone);
		mono_add_internal_call("Eagle.Entity::GetParentBone_Native", Eagle::Script::Eagle_Entity_GetParentBone);
		mono_add_internal_call("Eagle.Entity::SetInheritFlags_Native", Eagle::Script::Eagle_Entity_SetInheritFlags);
		mono_add_internal_call("Eagle.Entity::GetInheritFlags_Native", Eagle::Script::Eagle_Entity_GetInheritFlags);
		mono_add_internal_call("Eagle.Entity::GetChildren_Native", Eagle::Script::Eagle_Entity_GetChildren);
		mono_add_internal_call("Eagle.Entity::DestroyEntity_Native", Eagle::Script::Eagle_Entity_DestroyEntity);
		mono_add_internal_call("Eagle.Entity::AddComponent_Native", Eagle::Script::Eagle_Entity_AddComponent);
		mono_add_internal_call("Eagle.Entity::RemoveComponent_Native", Eagle::Script::Eagle_Entity_RemoveComponent);
		mono_add_internal_call("Eagle.Entity::HasComponent_Native", Eagle::Script::Eagle_Entity_HasComponent);
		mono_add_internal_call("Eagle.Entity::AddUserComponent_Native", Eagle::Script::Eagle_Entity_AddUserComponent);
		mono_add_internal_call("Eagle.Entity::RemoveUserComponent_Native", Eagle::Script::Eagle_Entity_RemoveUserComponent);
		mono_add_internal_call("Eagle.Entity::HasUserComponent_Native", Eagle::Script::Eagle_Entity_HasUserComponent);
		mono_add_internal_call("Eagle.Entity::GetUserComponent_Native", Eagle::Script::Eagle_Entity_GetUserComponent);
		mono_add_internal_call("Eagle.Entity::IsValid_Native", Eagle::Script::Eagle_Entity_IsValid);
		mono_add_internal_call("Eagle.Entity::IsPendingDestroy_Native", Eagle::Script::Eagle_Entity_IsPendingDestroy);
		mono_add_internal_call("Eagle.Entity::GetEntityName_Native", Eagle::Script::Eagle_Entity_GetEntityName);
		mono_add_internal_call("Eagle.Entity::GetForwardVector_Native", Eagle::Script::Eagle_Entity_GetForwardVector);
		mono_add_internal_call("Eagle.Entity::GetRightVector_Native", Eagle::Script::Eagle_Entity_GetRightVector);
		mono_add_internal_call("Eagle.Entity::GetUpVector_Native", Eagle::Script::Eagle_Entity_GetUpVector);
		mono_add_internal_call("Eagle.Entity::GetChildrenByName_Native", Eagle::Script::Eagle_Entity_GetChildrenByName);
		mono_add_internal_call("Eagle.Entity::IsMouseHovered_Native", Eagle::Script::Eagle_Entity_IsMouseHovered);
		mono_add_internal_call("Eagle.Entity::IsMouseHoveredByCoord_Native", Eagle::Script::Eagle_Entity_IsMouseHoveredByCoord);
		mono_add_internal_call("Eagle.Entity::SetTag_Native", Eagle::Script::Eagle_Entity_SetTag);
		mono_add_internal_call("Eagle.Entity::GetTag_Native", Eagle::Script::Eagle_Entity_GetTag);
		mono_add_internal_call("Eagle.Entity::SetOutline_Native", Eagle::Script::Eagle_Entity_SetOutline);
		mono_add_internal_call("Eagle.Entity::RemoveOutline_Native", Eagle::Script::Eagle_Entity_RemoveOutline);
		mono_add_internal_call("Eagle.Entity::HasOutline_Native", Eagle::Script::Eagle_Entity_HasOutline);
		mono_add_internal_call("Eagle.Entity::GetOutline_Native", Eagle::Script::Eagle_Entity_GetOutline);
		mono_add_internal_call("Eagle.Entity::SetProcessMode_Native", Eagle::Script::Eagle_Entity_SetProcessMode);
		mono_add_internal_call("Eagle.Entity::GetProcessMode_Native", Eagle::Script::Eagle_Entity_GetProcessMode);
		mono_add_internal_call("Eagle.Entity::SetTimeScale_Native", Eagle::Script::Eagle_Entity_SetTimeScale);
		mono_add_internal_call("Eagle.Entity::GetTimeScale_Native", Eagle::Script::Eagle_Entity_GetTimeScale);
		mono_add_internal_call("Eagle.Entity::SetSceneTimeScaleMode_Native", Eagle::Script::Eagle_Entity_SetSceneTimeScaleMode);
		mono_add_internal_call("Eagle.Entity::GetSceneTimeScaleMode_Native", Eagle::Script::Eagle_Entity_GetSceneTimeScaleMode);
		mono_add_internal_call("Eagle.Entity::SetInheritTimeScale_Native", Eagle::Script::Eagle_Entity_SetInheritTimeScale);
		mono_add_internal_call("Eagle.Entity::GetInheritTimeScale_Native", Eagle::Script::Eagle_Entity_GetInheritTimeScale);
		mono_add_internal_call("Eagle.Entity::IsProcessing_Native", Eagle::Script::Eagle_Entity_IsProcessing);
		mono_add_internal_call("Eagle.Entity::GetEffectiveTimeScale_Native", Eagle::Script::Eagle_Entity_GetEffectiveTimeScale);

		// EntityPicker
		mono_add_internal_call("Eagle.EntityPicker::GetEntityAt_Native", Eagle::Script::Eagle_EntityPicker_GetEntityAt);
		mono_add_internal_call("Eagle.EntityPicker::GetMouseCoord_Native", Eagle::Script::Eagle_EntityPicker_GetMouseCoord);

		//Input
		mono_add_internal_call("Eagle.Input::IsMouseButtonPressed_Native", Eagle::Script::Eagle_Input_IsMouseButtonPressed);
		mono_add_internal_call("Eagle.Input::IsKeyPressed_Native", Eagle::Script::Eagle_Input_IsKeyPressed);
		mono_add_internal_call("Eagle.Input::GetMousePosition_Native", Eagle::Script::Eagle_Input_GetMousePosition);
		mono_add_internal_call("Eagle.Input::GetMousePositionInViewport_Native", Eagle::Script::Eagle_Input_GetMousePositionInViewport);
		mono_add_internal_call("Eagle.Input::SetMousePosition_Native", Eagle::Script::Eagle_Input_SetMousePosition);
		mono_add_internal_call("Eagle.Input::SetMousePositionInViewport_Native", Eagle::Script::Eagle_Input_SetMousePositionInViewport);
		mono_add_internal_call("Eagle.Input::SetCursorMode_Native", Eagle::Script::Eagle_Input_SetCursorMode);
		mono_add_internal_call("Eagle.Input::GetCursorMode_Native", Eagle::Script::Eagle_Input_GetCursorMode);

		// Renderer
		mono_add_internal_call("Eagle.Renderer::GetFrameNumber_Native", Eagle::Script::Eagle_Renderer_GetFrameNumber);
		mono_add_internal_call("Eagle.Renderer::GetGPUInfo_Native", Eagle::Script::Eagle_Renderer_GetGPUInfo);
		mono_add_internal_call("Eagle.Renderer::GetVRAMUsage_Native", Eagle::Script::Eagle_Renderer_GetVRAMUsage);
		mono_add_internal_call("Eagle.Renderer::SetFogSettings_Native", Eagle::Script::Eagle_Renderer_SetFogSettings);
		mono_add_internal_call("Eagle.Renderer::GetFogSettings_Native", Eagle::Script::Eagle_Renderer_GetFogSettings);
		mono_add_internal_call("Eagle.Renderer::SetBloomSettings_Native", Eagle::Script::Eagle_Renderer_SetBloomSettings);
		mono_add_internal_call("Eagle.Renderer::GetBloomSettings_Native", Eagle::Script::Eagle_Renderer_GetBloomSettings);
		mono_add_internal_call("Eagle.Renderer::SetSSAOSettings_Native", Eagle::Script::Eagle_Renderer_SetSSAOSettings);
		mono_add_internal_call("Eagle.Renderer::GetSSAOSettings_Native", Eagle::Script::Eagle_Renderer_GetSSAOSettings);
		mono_add_internal_call("Eagle.Renderer::SetGTAOSettings_Native", Eagle::Script::Eagle_Renderer_SetGTAOSettings);
		mono_add_internal_call("Eagle.Renderer::GetGTAOSettings_Native", Eagle::Script::Eagle_Renderer_GetGTAOSettings);
		mono_add_internal_call("Eagle.Renderer::SetPhotoLinearTonemappingSettings_Native", Eagle::Script::Eagle_Renderer_SetPhotoLinearTonemappingSettings);
		mono_add_internal_call("Eagle.Renderer::GetPhotoLinearTonemappingSettings_Native", Eagle::Script::Eagle_Renderer_GetPhotoLinearTonemappingSettings);
		mono_add_internal_call("Eagle.Renderer::SetMSAASettings_Native", Eagle::Script::Eagle_Renderer_SetMSAASettings);
		mono_add_internal_call("Eagle.Renderer::GetMSAASettings_Native", Eagle::Script::Eagle_Renderer_GetMSAASettings);
		mono_add_internal_call("Eagle.Renderer::SetDepthPrepassSettings_Native", Eagle::Script::Eagle_Renderer_SetDepthPrepassSettings);
		mono_add_internal_call("Eagle.Renderer::GetDepthPrepassSettings_Native", Eagle::Script::Eagle_Renderer_GetDepthPrepassSettings);
		mono_add_internal_call("Eagle.Renderer::SetFilmicTonemappingSettings_Native", Eagle::Script::Eagle_Renderer_SetFilmicTonemappingSettings);
		mono_add_internal_call("Eagle.Renderer::GetFilmicTonemappingSettings_Native", Eagle::Script::Eagle_Renderer_GetFilmicTonemappingSettings);
		mono_add_internal_call("Eagle.Renderer::SetAgXTonemappingSettings_Native", Eagle::Script::Eagle_Renderer_SetAgXTonemappingSettings);
		mono_add_internal_call("Eagle.Renderer::GetAgXTonemappingSettings_Native", Eagle::Script::Eagle_Renderer_GetAgXTonemappingSettings);
		mono_add_internal_call("Eagle.Renderer::GetGamma_Native", Eagle::Script::Eagle_Renderer_GetGamma);
		mono_add_internal_call("Eagle.Renderer::SetGamma_Native", Eagle::Script::Eagle_Renderer_SetGamma);
		mono_add_internal_call("Eagle.Renderer::GetExposure_Native", Eagle::Script::Eagle_Renderer_GetExposure);
		mono_add_internal_call("Eagle.Renderer::SetExposure_Native", Eagle::Script::Eagle_Renderer_SetExposure);
		mono_add_internal_call("Eagle.Renderer::GetBlackOut_Native", Eagle::Script::Eagle_Renderer_GetBlackOut);
		mono_add_internal_call("Eagle.Renderer::SetBlackOut_Native", Eagle::Script::Eagle_Renderer_SetBlackOut);
		mono_add_internal_call("Eagle.Renderer::GetLineWidth_Native", Eagle::Script::Eagle_Renderer_GetLineWidth);
		mono_add_internal_call("Eagle.Renderer::SetLineWidth_Native", Eagle::Script::Eagle_Renderer_SetLineWidth);
		mono_add_internal_call("Eagle.Renderer::SetTonemappingMethod_Native", Eagle::Script::Eagle_Renderer_SetTonemappingMethod);
		mono_add_internal_call("Eagle.Renderer::GetTonemappingMethod_Native", Eagle::Script::Eagle_Renderer_GetTonemappingMethod);
		mono_add_internal_call("Eagle.Renderer::SetAAMethod_Native", Eagle::Script::Eagle_Renderer_SetAAMethod);
		mono_add_internal_call("Eagle.Renderer::GetAAMethod_Native", Eagle::Script::Eagle_Renderer_GetAAMethod);
		mono_add_internal_call("Eagle.Renderer::SetGeometricSpecularAAEnabled_Native", Eagle::Script::Eagle_Renderer_SetGeometicSpecularAAEnabled);
		mono_add_internal_call("Eagle.Renderer::IsGeometricSpecularAAEnabled_Native", Eagle::Script::Eagle_Renderer_IsGeometricSpecularAAEnabled);
		mono_add_internal_call("Eagle.Renderer::GetLODDistanceScale_Native", Eagle::Script::Eagle_Renderer_GetLODDistanceScale);
		mono_add_internal_call("Eagle.Renderer::SetLODDistanceScale_Native", Eagle::Script::Eagle_Renderer_SetLODDistanceScale);
		mono_add_internal_call("Eagle.Renderer::IsOcclusionCullingEnabled_Native", Eagle::Script::Eagle_Renderer_IsOcclusionCullingEnabled);
		mono_add_internal_call("Eagle.Renderer::SetOcclusionCullingEnabled_Native", Eagle::Script::Eagle_Renderer_SetOcclusionCullingEnabled);
		mono_add_internal_call("Eagle.Renderer::IsDitheringEnabled_Native", Eagle::Script::Eagle_Renderer_IsDitheringEnabled);
		mono_add_internal_call("Eagle.Renderer::SetDitheringEnabled_Native", Eagle::Script::Eagle_Renderer_SetDitheringEnabled);
		mono_add_internal_call("Eagle.Renderer::GetAO_Native", Eagle::Script::Eagle_Renderer_GetAO);
		mono_add_internal_call("Eagle.Renderer::SetAO_Native", Eagle::Script::Eagle_Renderer_SetAO);
		mono_add_internal_call("Eagle.Renderer::SetVSyncEnabled_Native", Eagle::Script::Eagle_Renderer_SetVSyncEnabled);
		mono_add_internal_call("Eagle.Renderer::GetVSyncEnabled_Native", Eagle::Script::Eagle_Renderer_GetVSyncEnabled);
		mono_add_internal_call("Eagle.Renderer::SetPCSSEnabled_Native", Eagle::Script::Eagle_Renderer_SetPCSSEnabled);
		mono_add_internal_call("Eagle.Renderer::GetPCSSEnabled_Native", Eagle::Script::Eagle_Renderer_GetPCSSEnabled);
		mono_add_internal_call("Eagle.Renderer::SetCSMSmoothTransitionEnabled_Native", Eagle::Script::Eagle_Renderer_SetCSMSmoothTransitionEnabled);
		mono_add_internal_call("Eagle.Renderer::GetCSMSmoothTransitionEnabled_Native", Eagle::Script::Eagle_Renderer_GetCSMSmoothTransitionEnabled);
		mono_add_internal_call("Eagle.Renderer::SetVisualizeCascades_Native", Eagle::Script::Eagle_Renderer_SetVisualizeCascades);
		mono_add_internal_call("Eagle.Renderer::GetVisualizeCascades_Native", Eagle::Script::Eagle_Renderer_GetVisualizeCascades);
		mono_add_internal_call("Eagle.Renderer::SetVisualizeLightTiles_Native", Eagle::Script::Eagle_Renderer_SetVisualizeLightTiles);
		mono_add_internal_call("Eagle.Renderer::GetVisualizeLightTiles_Native", Eagle::Script::Eagle_Renderer_GetVisualizeLightTiles);
		mono_add_internal_call("Eagle.Renderer::SetTransparencyLayers_Native", Eagle::Script::Eagle_Renderer_SetTransparencyLayers);
		mono_add_internal_call("Eagle.Renderer::GetTransparencyLayers_Native", Eagle::Script::Eagle_Renderer_GetTransparencyLayers);
		mono_add_internal_call("Eagle.Renderer::SetVolumetricLightsSettings_Native", Eagle::Script::Eagle_Renderer_SetVolumetricLightsSettings);
		mono_add_internal_call("Eagle.Renderer::GetVolumetricLightsSettings_Native", Eagle::Script::Eagle_Renderer_GetVolumetricLightsSettings);
		mono_add_internal_call("Eagle.Renderer::GetShadowMapsSettings_Native", Eagle::Script::Eagle_Renderer_GetShadowMapsSettings);
		mono_add_internal_call("Eagle.Renderer::GetScreenSpaceShadowsSettings_Native", Eagle::Script::Eagle_Renderer_GetScreenSpaceShadowsSettings);
		mono_add_internal_call("Eagle.Renderer::GetDepthOfFieldSettings_Native", Eagle::Script::Eagle_Renderer_GetDepthOfFieldSettings);
		mono_add_internal_call("Eagle.Renderer::GetMotionBlurSettings_Native", Eagle::Script::Eagle_Renderer_GetMotionBlurSettings);
		mono_add_internal_call("Eagle.Renderer::GetAutoExposureSettings_Native", Eagle::Script::Eagle_Renderer_GetAutoExposureSettings);
		mono_add_internal_call("Eagle.Renderer::GetScreenSpaceReflectionsSettings_Native", Eagle::Script::Eagle_Renderer_GetScreenSpaceReflectionsSettings);
		mono_add_internal_call("Eagle.Renderer::GetLensSettings_Native", Eagle::Script::Eagle_Renderer_GetLensSettings);
		mono_add_internal_call("Eagle.Renderer::SetShadowMapsSettings_Native", Eagle::Script::Eagle_Renderer_SetShadowMapsSettings);
		mono_add_internal_call("Eagle.Renderer::SetScreenSpaceShadowsSettings_Native", Eagle::Script::Eagle_Renderer_SetScreenSpaceShadowsSettings);
		mono_add_internal_call("Eagle.Renderer::SetDepthOfFieldSettings_Native", Eagle::Script::Eagle_Renderer_SetDepthOfFieldSettings);
		mono_add_internal_call("Eagle.Renderer::SetMotionBlurSettings_Native", Eagle::Script::Eagle_Renderer_SetMotionBlurSettings);
		mono_add_internal_call("Eagle.Renderer::SetAutoExposureSettings_Native", Eagle::Script::Eagle_Renderer_SetAutoExposureSettings);
		mono_add_internal_call("Eagle.Renderer::SetScreenSpaceReflectionsSettings_Native", Eagle::Script::Eagle_Renderer_SetScreenSpaceReflectionsSettings);
		mono_add_internal_call("Eagle.Renderer::SetLensSettings_Native", Eagle::Script::Eagle_Renderer_SetLensSettings);
		mono_add_internal_call("Eagle.Renderer::SetTranslucentShadowsEnabled_Native", Eagle::Script::Eagle_Renderer_SetTranslucentShadowsEnabled);
		mono_add_internal_call("Eagle.Renderer::GetTranslucentShadowsEnabled_Native", Eagle::Script::Eagle_Renderer_GetTranslucentShadowsEnabled);
		mono_add_internal_call("Eagle.Renderer::GetCameraTransform_Native", Eagle::Script::Eagle_Renderer_GetCameraTransform);
		mono_add_internal_call("Eagle.Renderer::GetViewportSize_Native", Eagle::Script::Eagle_Renderer_GetViewportSize);
		mono_add_internal_call("Eagle.Renderer::SetUIScaleSettings_Native", Eagle::Script::Eagle_Renderer_SetUIScaleSettings);
		mono_add_internal_call("Eagle.Renderer::GetUIScaleSettings_Native", Eagle::Script::Eagle_Renderer_GetUIScaleSettings);
		mono_add_internal_call("Eagle.Renderer::ResetUIScaleSettings_Native", Eagle::Script::Eagle_Renderer_ResetUIScaleSettings);
		mono_add_internal_call("Eagle.Renderer::GetUIScale_Native", Eagle::Script::Eagle_Renderer_GetUIScale);
		mono_add_internal_call("Eagle.Renderer::SetObjectPickingEnabled_Native", Eagle::Script::Eagle_Renderer_SetObjectPickingEnabled);
		mono_add_internal_call("Eagle.Renderer::IsObjectPickingEnabled_Native", Eagle::Script::Eagle_Renderer_IsObjectPickingEnabled);
		mono_add_internal_call("Eagle.Renderer::Set2DObjectPickingEnabled_Native", Eagle::Script::Eagle_Renderer_Set2DObjectPickingEnabled);
		mono_add_internal_call("Eagle.Renderer::Is2DObjectPickingEnabled_Native", Eagle::Script::Eagle_Renderer_Is2DObjectPickingEnabled);
		mono_add_internal_call("Eagle.Renderer::SetSortOpaqueParticlesEnabled_Native", Eagle::Script::Eagle_Renderer_SetSortOpaqueParticlesEnabled);
		mono_add_internal_call("Eagle.Renderer::IsSortOpaqueParticlesEnabled_Native", Eagle::Script::Eagle_Renderer_IsSortOpaqueParticlesEnabled);
		mono_add_internal_call("Eagle.Renderer::SetMaxParticlesBudget_Native", Eagle::Script::Eagle_Renderer_SetMaxParticlesBudget);
		mono_add_internal_call("Eagle.Renderer::GetMaxParticlesBudget_Native", Eagle::Script::Eagle_Renderer_GetMaxParticlesBudget);
		mono_add_internal_call("Eagle.Renderer::SetSkyLightUpdateFrames_Native", Eagle::Script::Eagle_Renderer_SetSkyLightUpdateFrames);
		mono_add_internal_call("Eagle.Renderer::GetSkyLightUpdateFrames_Native", Eagle::Script::Eagle_Renderer_GetSkyLightUpdateFrames);
		mono_add_internal_call("Eagle.Renderer::SetSkyLightUpdateInterval_Native", Eagle::Script::Eagle_Renderer_SetSkyLightUpdateInterval);
		mono_add_internal_call("Eagle.Renderer::GetSkyLightUpdateInterval_Native", Eagle::Script::Eagle_Renderer_GetSkyLightUpdateInterval);
		mono_add_internal_call("Eagle.Renderer::SetDebugLinesDepthTestEnabled_Native", Eagle::Script::Eagle_Renderer_SetDebugLinesDepthTestEnabled);
		mono_add_internal_call("Eagle.Renderer::IsDebugLinesDepthTestEnabled_Native", Eagle::Script::Eagle_Renderer_IsDebugLinesDepthTestEnabled);
		mono_add_internal_call("Eagle.Renderer::DrawLine_Native", Eagle::Script::Eagle_Renderer_DrawLine);
		mono_add_internal_call("Eagle.Renderer::DrawTriangle_Native", Eagle::Script::Eagle_Renderer_DrawTriangle);
		mono_add_internal_call("Eagle.Renderer::DrawArrow_Native", Eagle::Script::Eagle_Renderer_DrawArrow);
		mono_add_internal_call("Eagle.Renderer::DrawAABB_Native", Eagle::Script::Eagle_Renderer_DrawAABB);
		mono_add_internal_call("Eagle.Renderer::DrawBox_Native", Eagle::Script::Eagle_Renderer_DrawBox);
		mono_add_internal_call("Eagle.Renderer::DrawCone_Native", Eagle::Script::Eagle_Renderer_DrawCone);

		mono_add_internal_call("Eagle.AgXTonemappingSettings::GetDefaultLook_Native", Eagle::Script::Eagle_AgXTonemapping_GetDefaultLook);
		mono_add_internal_call("Eagle.AgXTonemappingSettings::GetGoldenLook_Native", Eagle::Script::Eagle_AgXTonemapping_GetGoldenLook);
		mono_add_internal_call("Eagle.AgXTonemappingSettings::GetPunchyLook_Native", Eagle::Script::Eagle_AgXTonemapping_GetPunchyLook);

		mono_add_internal_call("Eagle.GTAOSettings::GetQuality_Low_Native", Eagle::Script::Eagle_GTAO_GetQuality_Low);
		mono_add_internal_call("Eagle.GTAOSettings::GetQuality_Medium_Native", Eagle::Script::Eagle_GTAO_GetQuality_Medium);
		mono_add_internal_call("Eagle.GTAOSettings::GetQuality_High_Native", Eagle::Script::Eagle_GTAO_GetQuality_High);
		mono_add_internal_call("Eagle.GTAOSettings::GetQuality_Ultra_Native", Eagle::Script::Eagle_GTAO_GetQuality_Ultra);

		// Log
		mono_add_internal_call("Eagle.Log::Trace_Native", Eagle::Script::Eagle_Log_Trace);
		mono_add_internal_call("Eagle.Log::Info_Native", Eagle::Script::Eagle_Log_Info);
		mono_add_internal_call("Eagle.Log::Warn_Native", Eagle::Script::Eagle_Log_Warn);
		mono_add_internal_call("Eagle.Log::Error_Native", Eagle::Script::Eagle_Log_Error);
		mono_add_internal_call("Eagle.Log::Critical_Native", Eagle::Script::Eagle_Log_Critical);

		// Entity transforms
		mono_add_internal_call("Eagle.Entity::GetWorldTransform_Native", Eagle::Script::Eagle_Entity_GetWorldTransform);
		mono_add_internal_call("Eagle.Entity::GetWorldLocation_Native", Eagle::Script::Eagle_Entity_GetWorldLocation);
		mono_add_internal_call("Eagle.Entity::GetWorldRotation_Native", Eagle::Script::Eagle_Entity_GetWorldRotation);
		mono_add_internal_call("Eagle.Entity::GetWorldScale_Native", Eagle::Script::Eagle_Entity_GetWorldScale);
		mono_add_internal_call("Eagle.Entity::SetWorldTransform_Native", Eagle::Script::Eagle_Entity_SetWorldTransform);
		mono_add_internal_call("Eagle.Entity::SetWorldLocation_Native", Eagle::Script::Eagle_Entity_SetWorldLocation);
		mono_add_internal_call("Eagle.Entity::SetWorldRotation_Native", Eagle::Script::Eagle_Entity_SetWorldRotation);
		mono_add_internal_call("Eagle.Entity::SetWorldScale_Native", Eagle::Script::Eagle_Entity_SetWorldScale);
		mono_add_internal_call("Eagle.Entity::GetRelativeTransform_Native", Eagle::Script::Eagle_Entity_GetRelativeTransform);
		mono_add_internal_call("Eagle.Entity::GetRelativeLocation_Native", Eagle::Script::Eagle_Entity_GetRelativeLocation);
		mono_add_internal_call("Eagle.Entity::GetRelativeRotation_Native", Eagle::Script::Eagle_Entity_GetRelativeRotation);
		mono_add_internal_call("Eagle.Entity::GetRelativeScale_Native", Eagle::Script::Eagle_Entity_GetRelativeScale);
		mono_add_internal_call("Eagle.Entity::SetRelativeTransform_Native", Eagle::Script::Eagle_Entity_SetRelativeTransform);
		mono_add_internal_call("Eagle.Entity::SetRelativeLocation_Native", Eagle::Script::Eagle_Entity_SetRelativeLocation);
		mono_add_internal_call("Eagle.Entity::SetRelativeRotation_Native", Eagle::Script::Eagle_Entity_SetRelativeRotation);
		mono_add_internal_call("Eagle.Entity::SetRelativeScale_Native", Eagle::Script::Eagle_Entity_SetRelativeScale);

		//Scene Component
		mono_add_internal_call("Eagle.SceneComponent::GetWorldTransform_Native", Eagle::Script::Eagle_SceneComponent_GetWorldTransform);
		mono_add_internal_call("Eagle.SceneComponent::GetWorldLocation_Native", Eagle::Script::Eagle_SceneComponent_GetWorldLocation);
		mono_add_internal_call("Eagle.SceneComponent::GetWorldRotation_Native", Eagle::Script::Eagle_SceneComponent_GetWorldRotation);
		mono_add_internal_call("Eagle.SceneComponent::GetWorldScale_Native", Eagle::Script::Eagle_SceneComponent_GetWorldScale);
		mono_add_internal_call("Eagle.SceneComponent::SetWorldTransform_Native", Eagle::Script::Eagle_SceneComponent_SetWorldTransform);
		mono_add_internal_call("Eagle.SceneComponent::SetWorldLocation_Native", Eagle::Script::Eagle_SceneComponent_SetWorldLocation);
		mono_add_internal_call("Eagle.SceneComponent::SetWorldRotation_Native", Eagle::Script::Eagle_SceneComponent_SetWorldRotation);
		mono_add_internal_call("Eagle.SceneComponent::SetWorldScale_Native", Eagle::Script::Eagle_SceneComponent_SetWorldScale);

		mono_add_internal_call("Eagle.SceneComponent::GetRelativeTransform_Native", Eagle::Script::Eagle_SceneComponent_GetRelativeTransform);
		mono_add_internal_call("Eagle.SceneComponent::GetRelativeLocation_Native", Eagle::Script::Eagle_SceneComponent_GetRelativeLocation);
		mono_add_internal_call("Eagle.SceneComponent::GetRelativeRotation_Native", Eagle::Script::Eagle_SceneComponent_GetRelativeRotation);
		mono_add_internal_call("Eagle.SceneComponent::GetRelativeScale_Native", Eagle::Script::Eagle_SceneComponent_GetRelativeScale);
		mono_add_internal_call("Eagle.SceneComponent::SetRelativeTransform_Native", Eagle::Script::Eagle_SceneComponent_SetRelativeTransform);
		mono_add_internal_call("Eagle.SceneComponent::SetRelativeLocation_Native", Eagle::Script::Eagle_SceneComponent_SetRelativeLocation);
		mono_add_internal_call("Eagle.SceneComponent::SetRelativeRotation_Native", Eagle::Script::Eagle_SceneComponent_SetRelativeRotation);
		mono_add_internal_call("Eagle.SceneComponent::SetRelativeScale_Native", Eagle::Script::Eagle_SceneComponent_SetRelativeScale);

		mono_add_internal_call("Eagle.SceneComponent::GetForwardVector_Native", Eagle::Script::Eagle_SceneComponent_GetForwardVector);
		mono_add_internal_call("Eagle.SceneComponent::GetRightVector_Native", Eagle::Script::Eagle_SceneComponent_GetRightVector);
		mono_add_internal_call("Eagle.SceneComponent::GetUpVector_Native", Eagle::Script::Eagle_SceneComponent_GetUpVector);

		//Light Component
		mono_add_internal_call("Eagle.LightComponent::GetLightColor_Native", Eagle::Script::Eagle_LightComponent_GetLightColor);
		mono_add_internal_call("Eagle.LightComponent::GetIntensity_Native", Eagle::Script::Eagle_LightComponent_GetIntensity);
		mono_add_internal_call("Eagle.LightComponent::GetVolumetricFogIntensity_Native", Eagle::Script::Eagle_LightComponent_GetVolumetricFogIntensity);
		mono_add_internal_call("Eagle.LightComponent::GetAffectsWorld_Native", Eagle::Script::Eagle_LightComponent_GetAffectsWorld);
		mono_add_internal_call("Eagle.LightComponent::GetCastsShadows_Native", Eagle::Script::Eagle_LightComponent_GetCastsShadows);
		mono_add_internal_call("Eagle.LightComponent::SetLightColor_Native", Eagle::Script::Eagle_LightComponent_SetLightColor);
		mono_add_internal_call("Eagle.LightComponent::SetIntensity_Native", Eagle::Script::Eagle_LightComponent_SetIntensity);
		mono_add_internal_call("Eagle.LightComponent::SetVolumetricFogIntensity_Native", Eagle::Script::Eagle_LightComponent_SetVolumetricFogIntensity);
		mono_add_internal_call("Eagle.LightComponent::SetAffectsWorld_Native", Eagle::Script::Eagle_LightComponent_SetAffectsWorld);
		mono_add_internal_call("Eagle.LightComponent::SetCastsShadows_Native", Eagle::Script::Eagle_LightComponent_SetCastsShadows);
		mono_add_internal_call("Eagle.LightComponent::GetIsVolumetricLight_Native", Eagle::Script::Eagle_LightComponent_GetIsVolumetricLight);
		mono_add_internal_call("Eagle.LightComponent::SetIsVolumetricLight_Native", Eagle::Script::Eagle_LightComponent_SetIsVolumetricLight);
		
		//PointLight Component
		mono_add_internal_call("Eagle.PointLightComponent::GetRadius_Native", Eagle::Script::Eagle_PointLightComponent_GetRadius);
		mono_add_internal_call("Eagle.PointLightComponent::SetRadius_Native", Eagle::Script::Eagle_PointLightComponent_SetRadius);
		mono_add_internal_call("Eagle.PointLightComponent::GetSourceRadius_Native", Eagle::Script::Eagle_PointLightComponent_GetSourceRadius);
		mono_add_internal_call("Eagle.PointLightComponent::SetSourceRadius_Native", Eagle::Script::Eagle_PointLightComponent_SetSourceRadius);
		mono_add_internal_call("Eagle.PointLightComponent::GetIndirectIntensity_Native", Eagle::Script::Eagle_PointLightComponent_GetIndirectIntensity);
		mono_add_internal_call("Eagle.PointLightComponent::SetIndirectIntensity_Native", Eagle::Script::Eagle_PointLightComponent_SetIndirectIntensity);

		//SpotLight Component
		mono_add_internal_call("Eagle.SpotLightComponent::GetInnerCutoffAngle_Native", Eagle::Script::Eagle_SpotLightComponent_GetInnerCutoffAngle);
		mono_add_internal_call("Eagle.SpotLightComponent::GetOuterCutoffAngle_Native", Eagle::Script::Eagle_SpotLightComponent_GetOuterCutoffAngle);
		mono_add_internal_call("Eagle.SpotLightComponent::SetInnerCutoffAngle_Native", Eagle::Script::Eagle_SpotLightComponent_SetInnerCutoffAngle);
		mono_add_internal_call("Eagle.SpotLightComponent::SetOuterCutoffAngle_Native", Eagle::Script::Eagle_SpotLightComponent_SetOuterCutoffAngle);
		mono_add_internal_call("Eagle.SpotLightComponent::SetDistance_Native", Eagle::Script::Eagle_SpotLightComponent_SetDistance);
		mono_add_internal_call("Eagle.SpotLightComponent::GetDistance_Native", Eagle::Script::Eagle_SpotLightComponent_GetDistance);
		mono_add_internal_call("Eagle.SpotLightComponent::GetSourceRadius_Native", Eagle::Script::Eagle_SpotLightComponent_GetSourceRadius);
		mono_add_internal_call("Eagle.SpotLightComponent::SetSourceRadius_Native", Eagle::Script::Eagle_SpotLightComponent_SetSourceRadius);

		// RectLight Component
		mono_add_internal_call("Eagle.RectLightComponent::GetWidth_Native", Eagle::Script::Eagle_RectLightComponent_GetWidth);
		mono_add_internal_call("Eagle.RectLightComponent::SetWidth_Native", Eagle::Script::Eagle_RectLightComponent_SetWidth);
		mono_add_internal_call("Eagle.RectLightComponent::GetHeight_Native", Eagle::Script::Eagle_RectLightComponent_GetHeight);
		mono_add_internal_call("Eagle.RectLightComponent::SetHeight_Native", Eagle::Script::Eagle_RectLightComponent_SetHeight);
		mono_add_internal_call("Eagle.RectLightComponent::GetRange_Native", Eagle::Script::Eagle_RectLightComponent_GetRange);
		mono_add_internal_call("Eagle.RectLightComponent::SetRange_Native", Eagle::Script::Eagle_RectLightComponent_SetRange);
		mono_add_internal_call("Eagle.RectLightComponent::GetIndirectIntensity_Native", Eagle::Script::Eagle_RectLightComponent_GetIndirectIntensity);
		mono_add_internal_call("Eagle.RectLightComponent::SetIndirectIntensity_Native", Eagle::Script::Eagle_RectLightComponent_SetIndirectIntensity);
		mono_add_internal_call("Eagle.RectLightComponent::GetTwoSided_Native", Eagle::Script::Eagle_RectLightComponent_GetTwoSided);
		mono_add_internal_call("Eagle.RectLightComponent::SetTwoSided_Native", Eagle::Script::Eagle_RectLightComponent_SetTwoSided);
		
		// DirectionalLightComponent
		mono_add_internal_call("Eagle.DirectionalLightComponent::GetAmbient_Native", Eagle::Script::Eagle_DirectionalLightComponent_GetAmbient);
		mono_add_internal_call("Eagle.DirectionalLightComponent::SetAmbient_Native", Eagle::Script::Eagle_DirectionalLightComponent_SetAmbient);
		mono_add_internal_call("Eagle.DirectionalLightComponent::GetCastsScreenSpaceShadows_Native", Eagle::Script::Eagle_DirectionalLightComponent_GetCastsScreenSpaceShadows);
		mono_add_internal_call("Eagle.DirectionalLightComponent::SetCastsScreenSpaceShadows_Native", Eagle::Script::Eagle_DirectionalLightComponent_SetCastsScreenSpaceShadows);
		mono_add_internal_call("Eagle.DirectionalLightComponent::GetSourceAngle_Native", Eagle::Script::Eagle_DirectionalLightComponent_GetSourceAngle);
		mono_add_internal_call("Eagle.DirectionalLightComponent::SetSourceAngle_Native", Eagle::Script::Eagle_DirectionalLightComponent_SetSourceAngle);

		// SkyLightComponent
		mono_add_internal_call("Eagle.SkyLightComponent::GetAffectsWorld_Native", Eagle::Script::Eagle_SkyLightComponent_GetAffectsWorld);
		mono_add_internal_call("Eagle.SkyLightComponent::SetAffectsWorld_Native", Eagle::Script::Eagle_SkyLightComponent_SetAffectsWorld);
		mono_add_internal_call("Eagle.SkyLightComponent::GetType_Native", Eagle::Script::Eagle_SkyLightComponent_GetType);
		mono_add_internal_call("Eagle.SkyLightComponent::SetType_Native", Eagle::Script::Eagle_SkyLightComponent_SetType);
		mono_add_internal_call("Eagle.SkyLightComponent::GetIBL_Native", Eagle::Script::Eagle_SkyLightComponent_GetIBL);
		mono_add_internal_call("Eagle.SkyLightComponent::SetIBL_Native", Eagle::Script::Eagle_SkyLightComponent_SetIBL);
		mono_add_internal_call("Eagle.SkyLightComponent::GetIntensity_Native", Eagle::Script::Eagle_SkyLightComponent_GetIntensity);
		mono_add_internal_call("Eagle.SkyLightComponent::SetIntensity_Native", Eagle::Script::Eagle_SkyLightComponent_SetIntensity);
		mono_add_internal_call("Eagle.SkyLightComponent::GetSkySettings_Native", Eagle::Script::Eagle_SkyLightComponent_GetSkySettings);
		mono_add_internal_call("Eagle.SkyLightComponent::SetSkySettings_Native", Eagle::Script::Eagle_SkyLightComponent_SetSkySettings);

		//StaticMeshComponent
		mono_add_internal_call("Eagle.StaticMeshComponent::SetMesh_Native", Eagle::Script::Eagle_StaticMeshComponent_SetMesh);
		mono_add_internal_call("Eagle.StaticMeshComponent::GetMesh_Native", Eagle::Script::Eagle_StaticMeshComponent_GetMesh);
		mono_add_internal_call("Eagle.StaticMeshComponent::GetMaterial_Native", Eagle::Script::Eagle_StaticMeshComponent_GetMaterial);
		mono_add_internal_call("Eagle.StaticMeshComponent::SetMaterial_Native", Eagle::Script::Eagle_StaticMeshComponent_SetMaterial);
		mono_add_internal_call("Eagle.StaticMeshComponent::GetMaterialsSlotsCount_Native", Eagle::Script::Eagle_StaticMeshComponent_GetMaterialsSlotsCount);
		mono_add_internal_call("Eagle.StaticMeshComponent::SetCastsShadows_Native", Eagle::Script::Eagle_StaticMeshComponent_SetCastsShadows);
		mono_add_internal_call("Eagle.StaticMeshComponent::DoesCastShadows_Native", Eagle::Script::Eagle_StaticMeshComponent_DoesCastShadows);
		mono_add_internal_call("Eagle.StaticMeshComponent::SetReceivesDecals_Native", Eagle::Script::Eagle_StaticMeshComponent_SetReceivesDecals);
		mono_add_internal_call("Eagle.StaticMeshComponent::DoesReceiveDecals_Native", Eagle::Script::Eagle_StaticMeshComponent_DoesReceiveDecals);
		mono_add_internal_call("Eagle.StaticMeshComponent::SetVisible_Native", Eagle::Script::Eagle_StaticMeshComponent_SetVisible);
		mono_add_internal_call("Eagle.StaticMeshComponent::IsVisible_Native", Eagle::Script::Eagle_StaticMeshComponent_IsVisible);

		//SkeletalMeshComponent
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetMesh_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetMesh);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetMesh_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetMesh);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetMaterial_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetMaterial);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetMaterial_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetMaterial);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimation_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimation);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimation_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimation);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetMaterialsSlotsCount_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetMaterialsSlotsCount);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetCastsShadows_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetCastsShadows);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::DoesCastShadows_Native", Eagle::Script::Eagle_SkeletalMeshComponent_DoesCastShadows);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimType_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimType);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimType_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimType);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetReceivesDecals_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetReceivesDecals);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::DoesReceiveDecals_Native", Eagle::Script::Eagle_SkeletalMeshComponent_DoesReceiveDecals);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetVisible_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetVisible);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::IsVisible_Native", Eagle::Script::Eagle_SkeletalMeshComponent_IsVisible);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimationGraph_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimationGraph);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimationGraph_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimationGraph);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::IsRootMotionLockFlagSet_Native", Eagle::Script::Eagle_SkeletalMeshComponent_IsRootMotionLockFlagSet);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRootMotionLockFlagBool_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRootMotionLockFlagBool);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRootMotionLockFlag_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRootMotionLockFlag);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRootMotionLockFlags_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRootMotionLockFlags);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetApplyRootMotion_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetApplyRootMotion);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetApplyRootMotion_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetApplyRootMotion);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::WasRootMotionApplied_Native", Eagle::Script::Eagle_SkeletalMeshComponent_WasRootMotionApplied);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRootMotion_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRootMotion);

		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetClipPlayTime_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetClipPlayTime);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetClipPlaybackSpeed_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetClipPlaybackSpeed);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetIsClipLooping_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetIsClipLooping);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetClipPlayTime_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetClipPlayTime);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetClipPlaybackSpeed_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetClipPlaybackSpeed);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::IsClipLooping_Native", Eagle::Script::Eagle_SkeletalMeshComponent_IsClipLooping);

		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimGraphVariableBool_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimGraphVariableBool);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimGraphVariableInt_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimGraphVariableInt);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimGraphVariableFloat_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimGraphVariableFloat);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimGraphVariableAnim_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimGraphVariableAnim);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimGraphVariableString_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimGraphVariableString);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetAnimGraphVariableVec4_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetAnimGraphVariableVec4);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimGraphVariableBool_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimGraphVariableBool);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimGraphVariableInt_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimGraphVariableInt);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimGraphVariableFloat_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimGraphVariableFloat);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimGraphVariableAnim_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimGraphVariableAnim);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimGraphVariableString_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimGraphVariableString);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetAnimGraphVariableVec4_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetAnimGraphVariableVec4);

		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRagdollEnabled_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRagdollEnabled);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::IsRagdollEnabled_Native", Eagle::Script::Eagle_SkeletalMeshComponent_IsRagdollEnabled);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRagdollRootBoneWorldTransform_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRagdollRootBoneWorldTransform);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRagdollBoneWorldTransform_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRagdollBoneWorldTransform);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetBoneWorldTransform_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetBoneWorldTransform);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetBoneWorldLocation_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetBoneWorldLocation);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetBoneWorldRotation_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetBoneWorldRotation);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetBoneWorldScale_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetBoneWorldScale);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRagdollCollisionVisible_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRagdollCollisionVisible);

		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRagdollLinearVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRagdollLinearVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRagdollAngularVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRagdollAngularVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRagdollLinearVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRagdollLinearVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRagdollAngularVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRagdollAngularVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::AddRagdollForce_Native", Eagle::Script::Eagle_SkeletalMeshComponent_AddRagdollForce);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::AddRagdollForceAtLocation_Native", Eagle::Script::Eagle_SkeletalMeshComponent_AddRagdollForceAtLocation);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::AddRagdollTorque_Native", Eagle::Script::Eagle_SkeletalMeshComponent_AddRagdollTorque);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRagdollBoneLinearVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRagdollBoneLinearVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::SetRagdollBoneAngularVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_SetRagdollBoneAngularVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRagdollBoneLinearVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRagdollBoneLinearVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::GetRagdollBoneAngularVelocity_Native", Eagle::Script::Eagle_SkeletalMeshComponent_GetRagdollBoneAngularVelocity);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::AddRagdollBoneForce_Native", Eagle::Script::Eagle_SkeletalMeshComponent_AddRagdollBoneForce);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::AddRagdollBoneForceAtLocation_Native", Eagle::Script::Eagle_SkeletalMeshComponent_AddRagdollBoneForceAtLocation);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::AddRagdollBoneTorque_Native", Eagle::Script::Eagle_SkeletalMeshComponent_AddRagdollBoneTorque);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::PutRagdollToSleep_Native", Eagle::Script::Eagle_SkeletalMeshComponent_PutRagdollToSleep);
		mono_add_internal_call("Eagle.SkeletalMeshComponent::WakeUpRagdoll_Native", Eagle::Script::Eagle_SkeletalMeshComponent_WakeUpRagdoll);

		//Sound
		mono_add_internal_call("Eagle.Sound::SetSettings_Native", Eagle::Script::Eagle_Sound_SetSettings);
		mono_add_internal_call("Eagle.Sound::GetSettings_Native", Eagle::Script::Eagle_Sound_GetSettings);
		mono_add_internal_call("Eagle.Sound::Play_Native", Eagle::Script::Eagle_Sound_Play);
		mono_add_internal_call("Eagle.Sound::Stop_Native", Eagle::Script::Eagle_Sound_Stop);
		mono_add_internal_call("Eagle.Sound::SetPaused_Native", Eagle::Script::Eagle_Sound_SetPaused);
		mono_add_internal_call("Eagle.Sound::IsPlaying_Native", Eagle::Script::Eagle_Sound_IsPlaying);
		mono_add_internal_call("Eagle.Sound::SetPosition_Native", Eagle::Script::Eagle_Sound_SetPosition);
		mono_add_internal_call("Eagle.Sound::GetPosition_Native", Eagle::Script::Eagle_Sound_GetPosition);
		mono_add_internal_call("Eagle.Sound::SetFFTEnabled_Native", Eagle::Script::Eagle_Sound_SetFFTEnabled);
		mono_add_internal_call("Eagle.Sound::IsFFTEnabled_Native", Eagle::Script::Eagle_Sound_IsFFTEnabled);
		mono_add_internal_call("Eagle.Sound::SetFFTSamples_Native", Eagle::Script::Eagle_Sound_SetFFTSamples);
		mono_add_internal_call("Eagle.Sound::GetFFTSamples_Native", Eagle::Script::Eagle_Sound_GetFFTSamples);
		mono_add_internal_call("Eagle.Sound::SetFFTType_Native", Eagle::Script::Eagle_Sound_SetFFTType);
		mono_add_internal_call("Eagle.Sound::GetFFTType_Native", Eagle::Script::Eagle_Sound_GetFFTType);
		mono_add_internal_call("Eagle.Sound::GetSpectrumData_Native", Eagle::Script::Eagle_Sound_GetSpectrumData);
		mono_add_internal_call("Eagle.Sound::GetSampleRate_Native", Eagle::Script::Eagle_Sound_GetSampleRate);
		mono_add_internal_call("Eagle.Sound::GetSpectrumSampleRate_Native", Eagle::Script::Eagle_Sound_GetSpectrumSampleRate);
		mono_add_internal_call("Eagle.Sound::GetChannelsCount_Native", Eagle::Script::Eagle_Sound_GetChannelsCount);

		//Sound2D
		mono_add_internal_call("Eagle.Sound2D::Create_Native", Eagle::Script::Eagle_Sound2D_Create);

		//Sound3D
		mono_add_internal_call("Eagle.Sound3D::Create_Native", Eagle::Script::Eagle_Sound3D_Create);
		mono_add_internal_call("Eagle.Sound3D::SetMinDistance_Native", Eagle::Script::Eagle_Sound3D_SetMinDistance);
		mono_add_internal_call("Eagle.Sound3D::SetMaxDistance_Native", Eagle::Script::Eagle_Sound3D_SetMaxDistance);
		mono_add_internal_call("Eagle.Sound3D::SetMinMaxDistance_Native", Eagle::Script::Eagle_Sound3D_SetMinMaxDistance);
		mono_add_internal_call("Eagle.Sound3D::SetWorldPosition_Native", Eagle::Script::Eagle_Sound3D_SetWorldPosition);
		mono_add_internal_call("Eagle.Sound3D::SetVelocity_Native", Eagle::Script::Eagle_Sound3D_SetVelocity);
		mono_add_internal_call("Eagle.Sound3D::SetRollOffModel_Native", Eagle::Script::Eagle_Sound3D_SetRollOffModel);
		mono_add_internal_call("Eagle.Sound3D::GetMinDistance_Native", Eagle::Script::Eagle_Sound3D_GetMinDistance);
		mono_add_internal_call("Eagle.Sound3D::GetMaxDistance_Native", Eagle::Script::Eagle_Sound3D_GetMaxDistance);
		mono_add_internal_call("Eagle.Sound3D::GetWorldPosition_Native", Eagle::Script::Eagle_Sound3D_GetWorldPosition);
		mono_add_internal_call("Eagle.Sound3D::GetVelocity_Native", Eagle::Script::Eagle_Sound3D_GetVelocity);
		mono_add_internal_call("Eagle.Sound3D::GetRollOffModel_Native", Eagle::Script::Eagle_Sound3D_GetRollOffModel);

		//AudioComponent
		mono_add_internal_call("Eagle.AudioComponent::SetMinDistance_Native", Eagle::Script::Eagle_AudioComponent_SetMinDistance);
		mono_add_internal_call("Eagle.AudioComponent::SetMaxDistance_Native", Eagle::Script::Eagle_AudioComponent_SetMaxDistance);
		mono_add_internal_call("Eagle.AudioComponent::SetMinMaxDistance_Native", Eagle::Script::Eagle_AudioComponent_SetMinMaxDistance);
		mono_add_internal_call("Eagle.AudioComponent::SetRollOffModel_Native", Eagle::Script::Eagle_AudioComponent_SetRollOffModel);
		mono_add_internal_call("Eagle.AudioComponent::SetVolume_Native", Eagle::Script::Eagle_AudioComponent_SetVolume);
		mono_add_internal_call("Eagle.AudioComponent::SetPitch_Native", Eagle::Script::Eagle_AudioComponent_SetPitch);
		mono_add_internal_call("Eagle.AudioComponent::SetLoopCount_Native", Eagle::Script::Eagle_AudioComponent_SetLoopCount);
		mono_add_internal_call("Eagle.AudioComponent::SetLooping_Native", Eagle::Script::Eagle_AudioComponent_SetLooping);
		mono_add_internal_call("Eagle.AudioComponent::SetMuted_Native", Eagle::Script::Eagle_AudioComponent_SetMuted);
		mono_add_internal_call("Eagle.AudioComponent::SetAudioAsset_Native", Eagle::Script::Eagle_AudioComponent_SetAudioAsset);
		mono_add_internal_call("Eagle.AudioComponent::GetAudioAsset_Native", Eagle::Script::Eagle_AudioComponent_GetAudioAsset);
		mono_add_internal_call("Eagle.AudioComponent::SetStreaming_Native", Eagle::Script::Eagle_AudioComponent_SetStreaming);
		mono_add_internal_call("Eagle.AudioComponent::Play_Native", Eagle::Script::Eagle_AudioComponent_Play);
		mono_add_internal_call("Eagle.AudioComponent::Stop_Native", Eagle::Script::Eagle_AudioComponent_Stop);
		mono_add_internal_call("Eagle.AudioComponent::SetPaused_Native", Eagle::Script::Eagle_AudioComponent_SetPaused);
		mono_add_internal_call("Eagle.AudioComponent::SetDopplerEffectEnabled_Native", Eagle::Script::Eagle_AudioComponent_SetDopplerEffectEnabled);
		mono_add_internal_call("Eagle.AudioComponent::GetMinDistance_Native", Eagle::Script::Eagle_AudioComponent_GetMinDistance);
		mono_add_internal_call("Eagle.AudioComponent::GetMaxDistance_Native", Eagle::Script::Eagle_AudioComponent_GetMaxDistance);
		mono_add_internal_call("Eagle.AudioComponent::GetRollOffModel_Native", Eagle::Script::Eagle_AudioComponent_GetRollOffModel);
		mono_add_internal_call("Eagle.AudioComponent::GetVolume_Native", Eagle::Script::Eagle_AudioComponent_GetVolume);
		mono_add_internal_call("Eagle.AudioComponent::GetPitch_Native", Eagle::Script::Eagle_AudioComponent_GetPitch);
		mono_add_internal_call("Eagle.AudioComponent::GetLoopCount_Native", Eagle::Script::Eagle_AudioComponent_GetLoopCount);
		mono_add_internal_call("Eagle.AudioComponent::IsLooping_Native", Eagle::Script::Eagle_AudioComponent_IsLooping);
		mono_add_internal_call("Eagle.AudioComponent::IsMuted_Native", Eagle::Script::Eagle_AudioComponent_IsMuted);
		mono_add_internal_call("Eagle.AudioComponent::IsStreaming_Native", Eagle::Script::Eagle_AudioComponent_IsStreaming);
		mono_add_internal_call("Eagle.AudioComponent::IsPlaying_Native", Eagle::Script::Eagle_AudioComponent_IsPlaying);
		mono_add_internal_call("Eagle.AudioComponent::IsDopplerEffectEnabled_Native", Eagle::Script::Eagle_AudioComponent_IsDopplerEffectEnabled);
		mono_add_internal_call("Eagle.AudioComponent::SetFFTEnabled_Native", Eagle::Script::Eagle_AudioComponent_SetFFTEnabled);
		mono_add_internal_call("Eagle.AudioComponent::IsFFTEnabled_Native", Eagle::Script::Eagle_AudioComponent_IsFFTEnabled);
		mono_add_internal_call("Eagle.AudioComponent::SetFFTSamples_Native", Eagle::Script::Eagle_AudioComponent_SetFFTSamples);
		mono_add_internal_call("Eagle.AudioComponent::GetFFTSamples_Native", Eagle::Script::Eagle_AudioComponent_GetFFTSamples);
		mono_add_internal_call("Eagle.AudioComponent::SetFFTType_Native", Eagle::Script::Eagle_AudioComponent_SetFFTType);
		mono_add_internal_call("Eagle.AudioComponent::GetFFTType_Native", Eagle::Script::Eagle_AudioComponent_GetFFTType);
		mono_add_internal_call("Eagle.AudioComponent::GetSpectrumData_Native", Eagle::Script::Eagle_AudioComponent_GetSpectrumData);
		mono_add_internal_call("Eagle.AudioComponent::GetSampleRate_Native", Eagle::Script::Eagle_AudioComponent_GetSampleRate);
		mono_add_internal_call("Eagle.AudioComponent::SetPosition_Native", Eagle::Script::Eagle_AudioComponent_SetPosition);
		mono_add_internal_call("Eagle.AudioComponent::GetPosition_Native", Eagle::Script::Eagle_AudioComponent_GetPosition);
		mono_add_internal_call("Eagle.AudioComponent::SetIs3D_Native", Eagle::Script::Eagle_AudioComponent_SetIs3D);
		mono_add_internal_call("Eagle.AudioComponent::Is3D_Native", Eagle::Script::Eagle_AudioComponent_Is3D);
		mono_add_internal_call("Eagle.AudioComponent::SetPan_Native", Eagle::Script::Eagle_AudioComponent_SetPan);
		mono_add_internal_call("Eagle.AudioComponent::GetPan_Native", Eagle::Script::Eagle_AudioComponent_GetPan);
		mono_add_internal_call("Eagle.AudioComponent::GetChannelsCount_Native", Eagle::Script::Eagle_AudioComponent_GetChannelsCount);

		//RigidBodyComponent
		mono_add_internal_call("Eagle.RigidBodyComponent::SetBodyType_Native", Eagle::Script::Eagle_RigidBodyComponent_SetBodyType);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetBodyType_Native", Eagle::Script::Eagle_RigidBodyComponent_GetBodyType);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetCollisionDetectionType_Native", Eagle::Script::Eagle_RigidBodyComponent_SetCollisionDetectionType);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetCollisionDetectionType_Native", Eagle::Script::Eagle_RigidBodyComponent_GetCollisionDetectionType);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetPositionSolverIterations_Native", Eagle::Script::Eagle_RigidBodyComponent_SetPositionSolverIterations);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetVelocitySolverIterations_Native", Eagle::Script::Eagle_RigidBodyComponent_SetVelocitySolverIterations);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetPositionSolverIterations_Native", Eagle::Script::Eagle_RigidBodyComponent_GetPositionSolverIterations);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetVelocitySolverIterations_Native", Eagle::Script::Eagle_RigidBodyComponent_GetVelocitySolverIterations);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetMass_Native", Eagle::Script::Eagle_RigidBodyComponent_SetMass);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetMass_Native", Eagle::Script::Eagle_RigidBodyComponent_GetMass);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetCenterOfMass_Native", Eagle::Script::Eagle_RigidBodyComponent_SetCenterOfMass);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetCenterOfMass_Native", Eagle::Script::Eagle_RigidBodyComponent_GetCenterOfMass);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetLinearDamping_Native", Eagle::Script::Eagle_RigidBodyComponent_SetLinearDamping);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetLinearDamping_Native", Eagle::Script::Eagle_RigidBodyComponent_GetLinearDamping);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetAngularDamping_Native", Eagle::Script::Eagle_RigidBodyComponent_SetAngularDamping);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetAngularDamping_Native", Eagle::Script::Eagle_RigidBodyComponent_GetAngularDamping);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetEnableGravity_Native", Eagle::Script::Eagle_RigidBodyComponent_SetEnableGravity);
		mono_add_internal_call("Eagle.RigidBodyComponent::IsGravityEnabled_Native", Eagle::Script::Eagle_RigidBodyComponent_IsGravityEnabled);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetIsKinematic_Native", Eagle::Script::Eagle_RigidBodyComponent_SetIsKinematic);
		mono_add_internal_call("Eagle.RigidBodyComponent::IsKinematic_Native", Eagle::Script::Eagle_RigidBodyComponent_IsKinematic);
		mono_add_internal_call("Eagle.RigidBodyComponent::WakeUp_Native", Eagle::Script::Eagle_RigidBodyComponent_WakeUp);
		mono_add_internal_call("Eagle.RigidBodyComponent::PutToSleep_Native", Eagle::Script::Eagle_RigidBodyComponent_PutToSleep);
		mono_add_internal_call("Eagle.RigidBodyComponent::AddForce_Native", Eagle::Script::Eagle_RigidBodyComponent_AddForce);
		mono_add_internal_call("Eagle.RigidBodyComponent::AddForceAtLocation_Native", Eagle::Script::Eagle_RigidBodyComponent_AddForceAtLocation);
		mono_add_internal_call("Eagle.RigidBodyComponent::AddTorque_Native", Eagle::Script::Eagle_RigidBodyComponent_AddTorque);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetLinearVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_GetLinearVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetLinearVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_SetLinearVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetAngularVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_GetAngularVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetAngularVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_SetAngularVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetMaxLinearVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_GetMaxLinearVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetMaxLinearVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_SetMaxLinearVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetMaxAngularVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_GetMaxAngularVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetMaxAngularVelocity_Native", Eagle::Script::Eagle_RigidBodyComponent_SetMaxAngularVelocity);
		mono_add_internal_call("Eagle.RigidBodyComponent::IsDynamic_Native", Eagle::Script::Eagle_RigidBodyComponent_IsDynamic);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetKinematicTarget_Native", Eagle::Script::Eagle_RigidBodyComponent_GetKinematicTarget);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetKinematicTargetLocation_Native", Eagle::Script::Eagle_RigidBodyComponent_GetKinematicTargetLocation);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetKinematicTargetRotation_Native", Eagle::Script::Eagle_RigidBodyComponent_GetKinematicTargetRotation);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetKinematicTarget_Native", Eagle::Script::Eagle_RigidBodyComponent_SetKinematicTarget);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetKinematicTargetLocation_Native", Eagle::Script::Eagle_RigidBodyComponent_SetKinematicTargetLocation);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetKinematicTargetRotation_Native", Eagle::Script::Eagle_RigidBodyComponent_SetKinematicTargetRotation);
		mono_add_internal_call("Eagle.RigidBodyComponent::IsLockFlagSet_Native", Eagle::Script::Eagle_RigidBodyComponent_IsLockFlagSet);
		mono_add_internal_call("Eagle.RigidBodyComponent::GetLockFlags_Native", Eagle::Script::Eagle_RigidBodyComponent_GetLockFlags);
		mono_add_internal_call("Eagle.RigidBodyComponent::SetLockFlag_Native", Eagle::Script::Eagle_RigidBodyComponent_SetLockFlag);

		// CharacterControllerComponent
		mono_add_internal_call("Eagle.CharacterControllerComponent::Move_Native", Eagle::Script::Eagle_CharacterControllerComponent_Move);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetSlopeLimit_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetSlopeLimit);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetSlopeLimit_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetSlopeLimit);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetContactOffset_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetContactOffset);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetContactOffset_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetContactOffset);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetStepOffset_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetStepOffset);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetStepOffset_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetStepOffset);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetPhysicsMaterialAsset_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetPhysicsMaterialAsset);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetPhysicsMaterialAsset_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetPhysicsMaterialAsset);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetShapeType_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetShapeType);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetShapeType_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetShapeType);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetCapsuleClimbingMode_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetCapsuleClimbingMode);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetCapsuleClimbingMode_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetCapsuleClimbingMode);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetCapsuleRadius_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetCapsuleRadius);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetCapsuleRadius_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetCapsuleRadius);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetCapsuleHeight_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetCapsuleHeight);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetCapsuleHeight_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetCapsuleHeight);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetBoxSize_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetBoxSize);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetBoxSize_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetBoxSize);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetControllerWorldLocation_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetControllerWorldLocation);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetControllerFootWorldLocation_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetControllerFootWorldLocation);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetShowCollision_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetShowCollision);
		mono_add_internal_call("Eagle.CharacterControllerComponent::IsCollisionVisible_Native", Eagle::Script::Eagle_CharacterControllerComponent_IsCollisionVisible);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetCollisionGroup_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetCollisionGroup);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetCollisionGroup_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetCollisionGroup);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetInteractingCollisionGroup_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetInteractingCollisionGroup);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetInteractingCollisionGroup_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetInteractingCollisionGroup);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetControllerUpDirection_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetControllerUpDirection);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetControllerUpDirection_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetControllerUpDirection);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetDoesCollideWithOtherControllers_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetDoesCollideWithOtherControllers);
		mono_add_internal_call("Eagle.CharacterControllerComponent::DoesCollideWithOtherControllers_Native", Eagle::Script::Eagle_CharacterControllerComponent_DoesCollideWithOtherControllers);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetMoveWholeEntity_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetMoveWholeEntity);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetMoveWholeEntity_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetMoveWholeEntity);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetUseFootLocation_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetUseFootLocation);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetUseFootLocation_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetUseFootLocation);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetApplyGravity_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetApplyGravity);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetApplyGravity_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetApplyGravity);
		mono_add_internal_call("Eagle.CharacterControllerComponent::SetVerticalVelocity_Native", Eagle::Script::Eagle_CharacterControllerComponent_SetVerticalVelocity);
		mono_add_internal_call("Eagle.CharacterControllerComponent::GetVerticalVelocity_Native", Eagle::Script::Eagle_CharacterControllerComponent_GetVerticalVelocity);
		mono_add_internal_call("Eagle.CharacterControllerComponent::IsGrounded_Native", Eagle::Script::Eagle_CharacterControllerComponent_IsGrounded);

		//BaseColliderComponent
		mono_add_internal_call("Eagle.BaseColliderComponent::SetCollisionGroup_Native", Eagle::Script::Eagle_BaseColliderComponent_SetCollisionGroup);
		mono_add_internal_call("Eagle.BaseColliderComponent::GetCollisionGroup_Native", Eagle::Script::Eagle_BaseColliderComponent_GetCollisionGroup);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetInteractingCollisionGroup_Native", Eagle::Script::Eagle_BaseColliderComponent_SetInteractingCollisionGroup);
		mono_add_internal_call("Eagle.BaseColliderComponent::GetInteractingCollisionGroup_Native", Eagle::Script::Eagle_BaseColliderComponent_GetInteractingCollisionGroup);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetIsTrigger_Native", Eagle::Script::Eagle_BaseColliderComponent_SetIsTrigger);
		mono_add_internal_call("Eagle.BaseColliderComponent::IsTrigger_Native", Eagle::Script::Eagle_BaseColliderComponent_IsTrigger);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetCollisionEnabled_Native", Eagle::Script::Eagle_BaseColliderComponent_SetCollisionEnabled);
		mono_add_internal_call("Eagle.BaseColliderComponent::IsCollisionEnabled_Native", Eagle::Script::Eagle_BaseColliderComponent_IsCollisionEnabled);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetCollisionVisible_Native", Eagle::Script::Eagle_BaseColliderComponent_SetCollisionVisible);
		mono_add_internal_call("Eagle.BaseColliderComponent::IsCollisionVisible_Native", Eagle::Script::Eagle_BaseColliderComponent_IsCollisionVisible);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetPhysicsMaterial_Native", Eagle::Script::Eagle_BaseColliderComponent_SetPhysicsMaterial);
		mono_add_internal_call("Eagle.BaseColliderComponent::GetPhysicsMaterial_Native", Eagle::Script::Eagle_BaseColliderComponent_GetPhysicsMaterial);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetAffectsNavMeshBuild_Native", Eagle::Script::Eagle_BaseColliderComponent_SetAffectsNavMeshBuild);
		mono_add_internal_call("Eagle.BaseColliderComponent::DoesAffectNavMeshBuild_Native", Eagle::Script::Eagle_BaseColliderComponent_DoesAffectNavMeshBuild);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetNavAreaID_Native", Eagle::Script::Eagle_BaseColliderComponent_SetNavAreaID);
		mono_add_internal_call("Eagle.BaseColliderComponent::GetNavAreaID_Native", Eagle::Script::Eagle_BaseColliderComponent_GetNavAreaID);
		mono_add_internal_call("Eagle.BaseColliderComponent::SetIsObstacle_Native", Eagle::Script::Eagle_BaseColliderComponent_SetIsObstacle);
		mono_add_internal_call("Eagle.BaseColliderComponent::IsObstacle_Native", Eagle::Script::Eagle_BaseColliderComponent_IsObstacle);

		//BoxColliderComponent
		mono_add_internal_call("Eagle.BoxColliderComponent::SetSize_Native", Eagle::Script::Eagle_BoxColliderComponent_SetSize);
		mono_add_internal_call("Eagle.BoxColliderComponent::GetSize_Native", Eagle::Script::Eagle_BoxColliderComponent_GetSize);

		//SphereColliderComponent
		mono_add_internal_call("Eagle.SphereColliderComponent::SetRadius_Native", Eagle::Script::Eagle_SphereColliderComponent_SetRadius);
		mono_add_internal_call("Eagle.SphereColliderComponent::GetRadius_Native", Eagle::Script::Eagle_SphereColliderComponent_GetRadius);

		//CapsuleColliderComponent
		mono_add_internal_call("Eagle.CapsuleColliderComponent::SetRadius_Native", Eagle::Script::Eagle_CapsuleColliderComponent_SetRadius);
		mono_add_internal_call("Eagle.CapsuleColliderComponent::GetRadius_Native", Eagle::Script::Eagle_CapsuleColliderComponent_GetRadius);
		mono_add_internal_call("Eagle.CapsuleColliderComponent::SetHeight_Native", Eagle::Script::Eagle_CapsuleColliderComponent_SetHeight);
		mono_add_internal_call("Eagle.CapsuleColliderComponent::GetHeight_Native", Eagle::Script::Eagle_CapsuleColliderComponent_GetHeight);

		//MeshColliderComponent
		mono_add_internal_call("Eagle.MeshColliderComponent::SetIsConvex_Native", Eagle::Script::Eagle_MeshColliderComponent_SetIsConvex);
		mono_add_internal_call("Eagle.MeshColliderComponent::IsConvex_Native", Eagle::Script::Eagle_MeshColliderComponent_IsConvex);
		mono_add_internal_call("Eagle.MeshColliderComponent::SetIsTwoSided_Native", Eagle::Script::Eagle_MeshColliderComponent_SetIsTwoSided);
		mono_add_internal_call("Eagle.MeshColliderComponent::IsTwoSided_Native", Eagle::Script::Eagle_MeshColliderComponent_IsTwoSided);
		mono_add_internal_call("Eagle.MeshColliderComponent::SetCollisionMesh_Native", Eagle::Script::Eagle_MeshColliderComponent_SetCollisionMesh);
		mono_add_internal_call("Eagle.MeshColliderComponent::GetCollisionMesh_Native", Eagle::Script::Eagle_MeshColliderComponent_GetCollisionMesh);

		// Camera Component
		mono_add_internal_call("Eagle.CameraComponent::SetIsPrimary_Native", Eagle::Script::Eagle_CameraComponent_SetIsPrimary);
		mono_add_internal_call("Eagle.CameraComponent::GetIsPrimary_Native", Eagle::Script::Eagle_CameraComponent_GetIsPrimary);
		mono_add_internal_call("Eagle.CameraComponent::SetPerspectiveVerticalFOV_Native", Eagle::Script::Eagle_CameraComponent_SetPerspectiveVerticalFOV);
		mono_add_internal_call("Eagle.CameraComponent::GetPerspectiveVerticalFOV_Native", Eagle::Script::Eagle_CameraComponent_GetPerspectiveVerticalFOV);
		mono_add_internal_call("Eagle.CameraComponent::SetPerspectiveNearClip_Native", Eagle::Script::Eagle_CameraComponent_SetPerspectiveNearClip);
		mono_add_internal_call("Eagle.CameraComponent::GetPerspectiveNearClip_Native", Eagle::Script::Eagle_CameraComponent_GetPerspectiveNearClip);
		mono_add_internal_call("Eagle.CameraComponent::SetPerspectiveFarClip_Native", Eagle::Script::Eagle_CameraComponent_SetPerspectiveFarClip);
		mono_add_internal_call("Eagle.CameraComponent::GetPerspectiveFarClip_Native", Eagle::Script::Eagle_CameraComponent_GetPerspectiveFarClip);
		mono_add_internal_call("Eagle.CameraComponent::SetShadowFarClip_Native", Eagle::Script::Eagle_CameraComponent_SetShadowFarClip);
		mono_add_internal_call("Eagle.CameraComponent::GetShadowFarClip_Native", Eagle::Script::Eagle_CameraComponent_GetShadowFarClip);
		mono_add_internal_call("Eagle.CameraComponent::SetDirLightShadowFarClip_Native", Eagle::Script::Eagle_CameraComponent_SetDirLightShadowFarClip);
		mono_add_internal_call("Eagle.CameraComponent::GetDirLightShadowFarClip_Native", Eagle::Script::Eagle_CameraComponent_GetDirLightShadowFarClip);
		mono_add_internal_call("Eagle.CameraComponent::SetCascadesSplitAlpha_Native", Eagle::Script::Eagle_CameraComponent_SetCascadesSplitAlpha);
		mono_add_internal_call("Eagle.CameraComponent::GetCascadesSplitAlpha_Native", Eagle::Script::Eagle_CameraComponent_GetCascadesSplitAlpha);
		mono_add_internal_call("Eagle.CameraComponent::GetCascadesSmoothTransitionAlpha_Native", Eagle::Script::Eagle_CameraComponent_GetCascadesSmoothTransitionAlpha);
		mono_add_internal_call("Eagle.CameraComponent::SetCascadesSmoothTransitionAlpha_Native", Eagle::Script::Eagle_CameraComponent_SetCascadesSmoothTransitionAlpha);
		mono_add_internal_call("Eagle.CameraComponent::GetCameraProjectionMode_Native", Eagle::Script::Eagle_CameraComponent_GetCameraProjectionMode);
		mono_add_internal_call("Eagle.CameraComponent::SetCameraProjectionMode_Native", Eagle::Script::Eagle_CameraComponent_SetCameraProjectionMode);
		mono_add_internal_call("Eagle.CameraComponent::GetAspectRatio_Native", Eagle::Script::Eagle_CameraComponent_GetAspectRatio);

		// Reverb component
		mono_add_internal_call("Eagle.ReverbComponent::IsActive_Native", Eagle::Script::Eagle_ReverbComponent_IsActive);
		mono_add_internal_call("Eagle.ReverbComponent::SetIsActive_Native", Eagle::Script::Eagle_ReverbComponent_SetIsActive);
		mono_add_internal_call("Eagle.ReverbComponent::GetReverbPreset_Native", Eagle::Script::Eagle_ReverbComponent_GetReverbPreset);
		mono_add_internal_call("Eagle.ReverbComponent::SetReverbPreset_Native", Eagle::Script::Eagle_ReverbComponent_SetReverbPreset);
		mono_add_internal_call("Eagle.ReverbComponent::GetMinDistance_Native", Eagle::Script::Eagle_ReverbComponent_GetMinDistance);
		mono_add_internal_call("Eagle.ReverbComponent::SetMinDistance_Native", Eagle::Script::Eagle_ReverbComponent_SetMinDistance);
		mono_add_internal_call("Eagle.ReverbComponent::GetMaxDistance_Native", Eagle::Script::Eagle_ReverbComponent_GetMaxDistance);
		mono_add_internal_call("Eagle.ReverbComponent::SetMaxDistance_Native", Eagle::Script::Eagle_ReverbComponent_SetMaxDistance);

		// Text Component
		mono_add_internal_call("Eagle.TextComponent::GetText_Native", Eagle::Script::Eagle_TextComponent_GetText);
		mono_add_internal_call("Eagle.TextComponent::SetText_Native", Eagle::Script::Eagle_TextComponent_SetText);
		mono_add_internal_call("Eagle.TextComponent::GetColor_Native", Eagle::Script::Eagle_TextComponent_GetColor);
		mono_add_internal_call("Eagle.TextComponent::SetColor_Native", Eagle::Script::Eagle_TextComponent_SetColor);
		mono_add_internal_call("Eagle.TextComponent::GetOpacity_Native", Eagle::Script::Eagle_TextComponent_GetOpacity);
		mono_add_internal_call("Eagle.TextComponent::SetOpacity_Native", Eagle::Script::Eagle_TextComponent_SetOpacity);
		mono_add_internal_call("Eagle.TextComponent::GetLineSpacing_Native", Eagle::Script::Eagle_TextComponent_GetLineSpacing);
		mono_add_internal_call("Eagle.TextComponent::SetLineSpacing_Native", Eagle::Script::Eagle_TextComponent_SetLineSpacing);
		mono_add_internal_call("Eagle.TextComponent::GetLetterSpacing_Native", Eagle::Script::Eagle_TextComponent_GetLetterSpacing);
		mono_add_internal_call("Eagle.TextComponent::SetLetterSpacing_Native", Eagle::Script::Eagle_TextComponent_SetLetterSpacing);
		mono_add_internal_call("Eagle.TextComponent::GetMaxWidth_Native", Eagle::Script::Eagle_TextComponent_GetMaxWidth);
		mono_add_internal_call("Eagle.TextComponent::SetMaxWidth_Native", Eagle::Script::Eagle_TextComponent_SetMaxWidth);
		mono_add_internal_call("Eagle.TextComponent::GetAlignment_Native", Eagle::Script::Eagle_TextComponent_GetAlignment);
		mono_add_internal_call("Eagle.TextComponent::SetAlignment_Native", Eagle::Script::Eagle_TextComponent_SetAlignment);
		mono_add_internal_call("Eagle.TextComponent::GetIsLit_Native", Eagle::Script::Eagle_TextComponent_GetIsLit);
		mono_add_internal_call("Eagle.TextComponent::SetIsLit_Native", Eagle::Script::Eagle_TextComponent_SetIsLit);
		mono_add_internal_call("Eagle.TextComponent::SetCastsShadows_Native", Eagle::Script::Eagle_TextComponent_SetCastsShadows);
		mono_add_internal_call("Eagle.TextComponent::DoesCastShadows_Native", Eagle::Script::Eagle_TextComponent_DoesCastShadows);
		mono_add_internal_call("Eagle.TextComponent::SetFont_Native", Eagle::Script::Eagle_TextComponent_SetFont);
		mono_add_internal_call("Eagle.TextComponent::GetFont_Native", Eagle::Script::Eagle_TextComponent_GetFont);
		mono_add_internal_call("Eagle.TextComponent::SetMaterial_Native", Eagle::Script::Eagle_TextComponent_SetMaterial);
		mono_add_internal_call("Eagle.TextComponent::GetMaterial_Native", Eagle::Script::Eagle_TextComponent_GetMaterial);
		mono_add_internal_call("Eagle.TextComponent::SetReceivesDecals_Native", Eagle::Script::Eagle_TextComponent_SetReceivesDecals);
		mono_add_internal_call("Eagle.TextComponent::DoesReceiveDecals_Native", Eagle::Script::Eagle_TextComponent_DoesReceiveDecals);
		mono_add_internal_call("Eagle.TextComponent::SetVisible_Native", Eagle::Script::Eagle_TextComponent_SetVisible);
		mono_add_internal_call("Eagle.TextComponent::IsVisible_Native", Eagle::Script::Eagle_TextComponent_IsVisible);
		mono_add_internal_call("Eagle.TextComponent::SetDoubleSided_Native", Eagle::Script::Eagle_TextComponent_SetDoubleSided);
		mono_add_internal_call("Eagle.TextComponent::IsDoubleSided_Native", Eagle::Script::Eagle_TextComponent_IsDoubleSided);

		// Text2D Component
		mono_add_internal_call("Eagle.Text2DComponent::GetText_Native", Eagle::Script::Eagle_Text2DComponent_GetText);
		mono_add_internal_call("Eagle.Text2DComponent::SetText_Native", Eagle::Script::Eagle_Text2DComponent_SetText);
		mono_add_internal_call("Eagle.Text2DComponent::GetColor_Native", Eagle::Script::Eagle_Text2DComponent_GetColor);
		mono_add_internal_call("Eagle.Text2DComponent::SetColor_Native", Eagle::Script::Eagle_Text2DComponent_SetColor);
		mono_add_internal_call("Eagle.Text2DComponent::GetTint_Native", Eagle::Script::Eagle_Text2DComponent_GetTint);
		mono_add_internal_call("Eagle.Text2DComponent::SetTint_Native", Eagle::Script::Eagle_Text2DComponent_SetTint);
		mono_add_internal_call("Eagle.Text2DComponent::GetLineSpacing_Native", Eagle::Script::Eagle_Text2DComponent_GetLineSpacing);
		mono_add_internal_call("Eagle.Text2DComponent::SetLineSpacing_Native", Eagle::Script::Eagle_Text2DComponent_SetLineSpacing);
		mono_add_internal_call("Eagle.Text2DComponent::GetLetterSpacing_Native", Eagle::Script::Eagle_Text2DComponent_GetLetterSpacing);
		mono_add_internal_call("Eagle.Text2DComponent::SetLetterSpacing_Native", Eagle::Script::Eagle_Text2DComponent_SetLetterSpacing);
		mono_add_internal_call("Eagle.Text2DComponent::GetMaxWidth_Native", Eagle::Script::Eagle_Text2DComponent_GetMaxWidth);
		mono_add_internal_call("Eagle.Text2DComponent::SetMaxWidth_Native", Eagle::Script::Eagle_Text2DComponent_SetMaxWidth);
		mono_add_internal_call("Eagle.Text2DComponent::SetOpacity_Native", Eagle::Script::Eagle_Text2DComponent_SetOpacity);
		mono_add_internal_call("Eagle.Text2DComponent::GetOpacity_Native", Eagle::Script::Eagle_Text2DComponent_GetOpacity);
		mono_add_internal_call("Eagle.Text2DComponent::SetEffects_Native", Eagle::Script::Eagle_Text2DComponent_SetEffects);
		mono_add_internal_call("Eagle.Text2DComponent::GetEffects_Native", Eagle::Script::Eagle_Text2DComponent_GetEffects);
		mono_add_internal_call("Eagle.Text2DComponent::SetRotation_Native", Eagle::Script::Eagle_Text2DComponent_SetRotation);
		mono_add_internal_call("Eagle.Text2DComponent::GetRotation_Native", Eagle::Script::Eagle_Text2DComponent_GetRotation);
		mono_add_internal_call("Eagle.Text2DComponent::SetAnchor_Native", Eagle::Script::Eagle_Text2DComponent_SetAnchor);
		mono_add_internal_call("Eagle.Text2DComponent::GetAnchor_Native", Eagle::Script::Eagle_Text2DComponent_GetAnchor);
		mono_add_internal_call("Eagle.Text2DComponent::SetPivot_Native", Eagle::Script::Eagle_Text2DComponent_SetPivot);
		mono_add_internal_call("Eagle.Text2DComponent::GetPivot_Native", Eagle::Script::Eagle_Text2DComponent_GetPivot);
		mono_add_internal_call("Eagle.Text2DComponent::SetOffset_Native", Eagle::Script::Eagle_Text2DComponent_SetOffset);
		mono_add_internal_call("Eagle.Text2DComponent::GetOffset_Native", Eagle::Script::Eagle_Text2DComponent_GetOffset);
		mono_add_internal_call("Eagle.Text2DComponent::SetFontSize_Native", Eagle::Script::Eagle_Text2DComponent_SetFontSize);
		mono_add_internal_call("Eagle.Text2DComponent::GetFontSize_Native", Eagle::Script::Eagle_Text2DComponent_GetFontSize);
		mono_add_internal_call("Eagle.Text2DComponent::SetAlignment_Native", Eagle::Script::Eagle_Text2DComponent_SetAlignment);
		mono_add_internal_call("Eagle.Text2DComponent::GetAlignment_Native", Eagle::Script::Eagle_Text2DComponent_GetAlignment);
		mono_add_internal_call("Eagle.Text2DComponent::SetIsVisible_Native", Eagle::Script::Eagle_Text2DComponent_SetIsVisible);
		mono_add_internal_call("Eagle.Text2DComponent::IsVisible_Native", Eagle::Script::Eagle_Text2DComponent_IsVisible);
		mono_add_internal_call("Eagle.Text2DComponent::SetFont_Native", Eagle::Script::Eagle_Text2DComponent_SetFont);
		mono_add_internal_call("Eagle.Text2DComponent::GetFont_Native", Eagle::Script::Eagle_Text2DComponent_GetFont);
		mono_add_internal_call("Eagle.Text2DComponent::SetPivotFollowsAnchor_Native", Eagle::Script::Eagle_Text2DComponent_SetPivotFollowsAnchor);
		mono_add_internal_call("Eagle.Text2DComponent::DoesPivotFollowAnchor_Native", Eagle::Script::Eagle_Text2DComponent_DoesPivotFollowAnchor);
		mono_add_internal_call("Eagle.Text2DComponent::IsHitTestable_Native", Eagle::Script::Eagle_Text2DComponent_IsHitTestable);
		mono_add_internal_call("Eagle.Text2DComponent::SetIsHitTestable_Native", Eagle::Script::Eagle_Text2DComponent_SetIsHitTestable);

		// Image2D Component
		mono_add_internal_call("Eagle.Image2DComponent::GetTexture_Native", Eagle::Script::Eagle_Image2DComponent_GetTexture);
		mono_add_internal_call("Eagle.Image2DComponent::SetTexture_Native", Eagle::Script::Eagle_Image2DComponent_SetTexture);
		mono_add_internal_call("Eagle.Image2DComponent::GetTint_Native", Eagle::Script::Eagle_Image2DComponent_GetTint);
		mono_add_internal_call("Eagle.Image2DComponent::SetTint_Native", Eagle::Script::Eagle_Image2DComponent_SetTint);
		mono_add_internal_call("Eagle.Image2DComponent::SetOpacity_Native", Eagle::Script::Eagle_Image2DComponent_SetOpacity);
		mono_add_internal_call("Eagle.Image2DComponent::GetOpacity_Native", Eagle::Script::Eagle_Image2DComponent_GetOpacity);
		mono_add_internal_call("Eagle.Image2DComponent::SetRotation_Native", Eagle::Script::Eagle_Image2DComponent_SetRotation);
		mono_add_internal_call("Eagle.Image2DComponent::GetRotation_Native", Eagle::Script::Eagle_Image2DComponent_GetRotation);
		mono_add_internal_call("Eagle.Image2DComponent::SetAnchor_Native", Eagle::Script::Eagle_Image2DComponent_SetAnchor);
		mono_add_internal_call("Eagle.Image2DComponent::GetAnchor_Native", Eagle::Script::Eagle_Image2DComponent_GetAnchor);
		mono_add_internal_call("Eagle.Image2DComponent::SetPivot_Native", Eagle::Script::Eagle_Image2DComponent_SetPivot);
		mono_add_internal_call("Eagle.Image2DComponent::GetPivot_Native", Eagle::Script::Eagle_Image2DComponent_GetPivot);
		mono_add_internal_call("Eagle.Image2DComponent::SetOffset_Native", Eagle::Script::Eagle_Image2DComponent_SetOffset);
		mono_add_internal_call("Eagle.Image2DComponent::GetOffset_Native", Eagle::Script::Eagle_Image2DComponent_GetOffset);
		mono_add_internal_call("Eagle.Image2DComponent::SetSize_Native", Eagle::Script::Eagle_Image2DComponent_SetSize);
		mono_add_internal_call("Eagle.Image2DComponent::GetSize_Native", Eagle::Script::Eagle_Image2DComponent_GetSize);
		mono_add_internal_call("Eagle.Image2DComponent::SetIsVisible_Native", Eagle::Script::Eagle_Image2DComponent_SetIsVisible);
		mono_add_internal_call("Eagle.Image2DComponent::IsVisible_Native", Eagle::Script::Eagle_Image2DComponent_IsVisible);
		mono_add_internal_call("Eagle.Image2DComponent::SetPivotFollowsAnchor_Native", Eagle::Script::Eagle_Image2DComponent_SetPivotFollowsAnchor);
		mono_add_internal_call("Eagle.Image2DComponent::DoesPivotFollowAnchor_Native", Eagle::Script::Eagle_Image2DComponent_DoesPivotFollowAnchor);
		mono_add_internal_call("Eagle.Image2DComponent::IsHitTestable_Native", Eagle::Script::Eagle_Image2DComponent_IsHitTestable);
		mono_add_internal_call("Eagle.Image2DComponent::SetIsHitTestable_Native", Eagle::Script::Eagle_Image2DComponent_SetIsHitTestable);

		// Billboard Component
		mono_add_internal_call("Eagle.BillboardComponent::SetTexture_Native", Eagle::Script::Eagle_BillboardComponent_SetTexture);
		mono_add_internal_call("Eagle.BillboardComponent::GetTexture_Native", Eagle::Script::Eagle_BillboardComponent_GetTexture);
		mono_add_internal_call("Eagle.BillboardComponent::SetVisible_Native", Eagle::Script::Eagle_BillboardComponent_SetVisible);
		mono_add_internal_call("Eagle.BillboardComponent::IsVisible_Native", Eagle::Script::Eagle_BillboardComponent_IsVisible);

		// Particle System Component
		mono_add_internal_call("Eagle.ParticleSystemComponent::Spawn_Native", Eagle::Script::Eagle_ParticleSystemComponent_Spawn);
		mono_add_internal_call("Eagle.ParticleSystemComponent::Destroy_Native", Eagle::Script::Eagle_ParticleSystemComponent_Destroy);
		mono_add_internal_call("Eagle.ParticleSystemComponent::SetAsset_Native", Eagle::Script::Eagle_ParticleSystemComponent_SetAsset);
		mono_add_internal_call("Eagle.ParticleSystemComponent::GetAsset_Native", Eagle::Script::Eagle_ParticleSystemComponent_GetAsset);
		mono_add_internal_call("Eagle.ParticleSystemComponent::DuplicatePose_Native", Eagle::Script::Eagle_ParticleSystemComponent_DuplicatePose);

		// Scene Sequence Component
		mono_add_internal_call("Eagle.SceneSequenceComponent::Play_Native", Eagle::Script::Eagle_SceneSequenceComponent_Play);
		mono_add_internal_call("Eagle.SceneSequenceComponent::Pause_Native", Eagle::Script::Eagle_SceneSequenceComponent_Pause);
		mono_add_internal_call("Eagle.SceneSequenceComponent::Stop_Native", Eagle::Script::Eagle_SceneSequenceComponent_Stop);
		mono_add_internal_call("Eagle.SceneSequenceComponent::IsPlaying_Native", Eagle::Script::Eagle_SceneSequenceComponent_IsPlaying);
		mono_add_internal_call("Eagle.SceneSequenceComponent::SetTime_Native", Eagle::Script::Eagle_SceneSequenceComponent_SetTime);
		mono_add_internal_call("Eagle.SceneSequenceComponent::GetTime_Native", Eagle::Script::Eagle_SceneSequenceComponent_GetTime);
		mono_add_internal_call("Eagle.SceneSequenceComponent::GetDuration_Native", Eagle::Script::Eagle_SceneSequenceComponent_GetDuration);
		mono_add_internal_call("Eagle.SceneSequenceComponent::SetPlayRate_Native", Eagle::Script::Eagle_SceneSequenceComponent_SetPlayRate);
		mono_add_internal_call("Eagle.SceneSequenceComponent::GetPlayRate_Native", Eagle::Script::Eagle_SceneSequenceComponent_GetPlayRate);
		mono_add_internal_call("Eagle.SceneSequenceComponent::SetDriveCamera_Native", Eagle::Script::Eagle_SceneSequenceComponent_SetDriveCamera);
		mono_add_internal_call("Eagle.SceneSequenceComponent::GetDriveCamera_Native", Eagle::Script::Eagle_SceneSequenceComponent_GetDriveCamera);
		mono_add_internal_call("Eagle.SceneSequenceComponent::SetAsset_Native", Eagle::Script::Eagle_SceneSequenceComponent_SetAsset);
		mono_add_internal_call("Eagle.SceneSequenceComponent::GetAsset_Native", Eagle::Script::Eagle_SceneSequenceComponent_GetAsset);

		// Decal Component
		mono_add_internal_call("Eagle.DecalComponent::SetMaterial_Native", Eagle::Script::Eagle_DecalComponent_SetMaterial);
		mono_add_internal_call("Eagle.DecalComponent::GetMaterial_Native", Eagle::Script::Eagle_DecalComponent_GetMaterial);
		mono_add_internal_call("Eagle.DecalComponent::SetAdjustAspectRatioEnabled_Native", Eagle::Script::Eagle_DecalComponent_SetAdjustAspectRatioEnabled);
		mono_add_internal_call("Eagle.DecalComponent::IsAdjustAspectRatioEnabled_Native", Eagle::Script::Eagle_DecalComponent_IsAdjustAspectRatioEnabled);
		mono_add_internal_call("Eagle.DecalComponent::SetSortPriority_Native", Eagle::Script::Eagle_DecalComponent_SetSortPriority);
		mono_add_internal_call("Eagle.DecalComponent::GetSortPriority_Native", Eagle::Script::Eagle_DecalComponent_GetSortPriority);
		mono_add_internal_call("Eagle.DecalComponent::SetVisible_Native", Eagle::Script::Eagle_DecalComponent_SetVisible);
		mono_add_internal_call("Eagle.DecalComponent::IsVisible_Native", Eagle::Script::Eagle_DecalComponent_IsVisible);

		// NavigationMesh Component
		mono_add_internal_call("Eagle.NavigationMeshComponent::Build_Native", Eagle::Script::Eagle_NavigationMeshComponent_Build);
		mono_add_internal_call("Eagle.NavigationMeshComponent::SetCrowdSettings_Native", Eagle::Script::Eagle_NavigationMeshComponent_SetCrowdSettings);
		mono_add_internal_call("Eagle.NavigationMeshComponent::GetCrowdSettings_Native", Eagle::Script::Eagle_NavigationMeshComponent_GetCrowdSettings);
		mono_add_internal_call("Eagle.NavigationMeshComponent::GetSettings_Native", Eagle::Script::Eagle_NavigationMeshComponent_GetSettings);
		mono_add_internal_call("Eagle.NavigationMeshComponent::SetSettings_Native", Eagle::Script::Eagle_NavigationMeshComponent_SetSettings);
		mono_add_internal_call("Eagle.NavigationMeshComponent::SetAutoRebuild_Native", Eagle::Script::Eagle_NavigationMeshComponent_SetAutoRebuild);
		mono_add_internal_call("Eagle.NavigationMeshComponent::GetAutoRebuild_Native", Eagle::Script::Eagle_NavigationMeshComponent_GetAutoRebuild);
		mono_add_internal_call("Eagle.NavigationMeshComponent::SetAgentTypeID_Native", Eagle::Script::Eagle_NavigationMeshComponent_SetAgentTypeID);
		mono_add_internal_call("Eagle.NavigationMeshComponent::GetAgentTypeID_Native", Eagle::Script::Eagle_NavigationMeshComponent_GetAgentTypeID);
		mono_add_internal_call("Eagle.NavigationMeshComponent::IsActive_Native", Eagle::Script::Eagle_NavigationMeshComponent_IsActive);

		// NavigationCrowdAgent Component
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::TeleportAgent_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_TeleportAgent);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::SetMoveTarget_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_SetMoveTarget);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::ResetMoveTarget_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_ResetMoveTarget);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::IsValid_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_IsValid);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::SetSettings_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_SetSettings);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetSettings_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetSettings);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetLocation_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetLocation);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetVelocity_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetVelocity);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetDesiredVelocity_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetDesiredVelocity);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::IsDrivenByRootMotion_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_IsDrivenByRootMotion);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::SetFaceMovementDirection_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_SetFaceMovementDirection);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetFaceMovementDirection_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetFaceMovementDirection);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::SetTurnRate_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_SetTurnRate);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetTurnRate_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetTurnRate);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetTargetState_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetTargetState);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::SetAgentTypeID_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_SetAgentTypeID);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetAgentTypeID_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetAgentTypeID);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetNavMeshAgentType_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetNavMeshAgentType);
		mono_add_internal_call("Eagle.NavigationCrowdAgentComponent::GetCurrentArea_Native", Eagle::Script::Eagle_NavigationCrowdAgentComponent_GetCurrentArea);

		// NavigationAreaVolumeComponent
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::SetAreaID_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_SetAreaID);
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::GetAreaID_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_GetAreaID);
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::SetHalfExtents_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_SetHalfExtents);
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::GetHalfExtents_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_GetHalfExtents);
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::SetAffectsAllAgentTypes_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_SetAffectsAllAgentTypes);
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::AffectsAllAgentTypes_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_AffectsAllAgentTypes);
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::SetAgentTypeIDs_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_SetAgentTypeIDs);
		mono_add_internal_call("Eagle.NavigationAreaVolumeComponent::GetAgentTypeIDs_Native", Eagle::Script::Eagle_NavigationAreaVolumeComponent_GetAgentTypeIDs);

		// AIPerceptionComponent
		mono_add_internal_call("Eagle.AIPerceptionComponent::GetSettings_Native", Eagle::Script::Eagle_AIPerceptionComponent_GetSettings);
		mono_add_internal_call("Eagle.AIPerceptionComponent::SetSettings_Native", Eagle::Script::Eagle_AIPerceptionComponent_SetSettings);
		mono_add_internal_call("Eagle.AIPerceptionComponent::GetEyeBone_Native", Eagle::Script::Eagle_AIPerceptionComponent_GetEyeBone);
		mono_add_internal_call("Eagle.AIPerceptionComponent::SetEyeBone_Native", Eagle::Script::Eagle_AIPerceptionComponent_SetEyeBone);
		mono_add_internal_call("Eagle.AIPerceptionComponent::GetKnownTargets_Native", Eagle::Script::Eagle_AIPerceptionComponent_GetKnownTargets);
		mono_add_internal_call("Eagle.AIPerceptionComponent::IsSeen_Native", Eagle::Script::Eagle_AIPerceptionComponent_IsSeen);
		mono_add_internal_call("Eagle.AIPerceptionComponent::IsKnown_Native", Eagle::Script::Eagle_AIPerceptionComponent_IsKnown);
		mono_add_internal_call("Eagle.AIPerceptionComponent::GetLastKnownLocation_Native", Eagle::Script::Eagle_AIPerceptionComponent_GetLastKnownLocation);
		mono_add_internal_call("Eagle.AIPerceptionComponent::GetStimulus_Native", Eagle::Script::Eagle_AIPerceptionComponent_GetStimulus);
		mono_add_internal_call("Eagle.AIPerceptionComponent::Forget_Native", Eagle::Script::Eagle_AIPerceptionComponent_Forget);
		mono_add_internal_call("Eagle.AIPerceptionComponent::ForgetAll_Native", Eagle::Script::Eagle_AIPerceptionComponent_ForgetAll);

		// AIPerceptionSourceComponent
		mono_add_internal_call("Eagle.AIPerceptionSourceComponent::GetSettings_Native", Eagle::Script::Eagle_AIPerceptionSourceComponent_GetSettings);
		mono_add_internal_call("Eagle.AIPerceptionSourceComponent::SetSettings_Native", Eagle::Script::Eagle_AIPerceptionSourceComponent_SetSettings);

		// AIPerception
		mono_add_internal_call("Eagle.AIPerception::ReportNoise_Native", Eagle::Script::Eagle_AIPerception_ReportNoise);
		mono_add_internal_call("Eagle.AIPerception::ReportDamage_Native", Eagle::Script::Eagle_AIPerception_ReportDamage);

		// Sprite Component
		mono_add_internal_call("Eagle.SpriteComponent::GetMaterial_Native", Eagle::Script::Eagle_SpriteComponent_GetMaterial);
		mono_add_internal_call("Eagle.SpriteComponent::SetMaterial_Native", Eagle::Script::Eagle_SpriteComponent_SetMaterial);
		mono_add_internal_call("Eagle.SpriteComponent::GetAtlasSpriteCoords_Native", Eagle::Script::Eagle_SpriteComponent_GetAtlasSpriteCoords);
		mono_add_internal_call("Eagle.SpriteComponent::SetAtlasSpriteCoords_Native", Eagle::Script::Eagle_SpriteComponent_SetAtlasSpriteCoords);
		mono_add_internal_call("Eagle.SpriteComponent::GetAtlasSpriteSize_Native", Eagle::Script::Eagle_SpriteComponent_GetAtlasSpriteSize);
		mono_add_internal_call("Eagle.SpriteComponent::SetAtlasSpriteSize_Native", Eagle::Script::Eagle_SpriteComponent_SetAtlasSpriteSize);
		mono_add_internal_call("Eagle.SpriteComponent::GetAtlasSpriteSizeCoef_Native", Eagle::Script::Eagle_SpriteComponent_GetAtlasSpriteSizeCoef);
		mono_add_internal_call("Eagle.SpriteComponent::SetAtlasSpriteSizeCoef_Native", Eagle::Script::Eagle_SpriteComponent_SetAtlasSpriteSizeCoef);
		mono_add_internal_call("Eagle.SpriteComponent::GetIsAtlas_Native", Eagle::Script::Eagle_SpriteComponent_GetIsAtlas);
		mono_add_internal_call("Eagle.SpriteComponent::SetIsAtlas_Native", Eagle::Script::Eagle_SpriteComponent_SetIsAtlas);
		mono_add_internal_call("Eagle.SpriteComponent::SetCastsShadows_Native", Eagle::Script::Eagle_SpriteComponent_SetCastsShadows);
		mono_add_internal_call("Eagle.SpriteComponent::DoesCastShadows_Native", Eagle::Script::Eagle_SpriteComponent_DoesCastShadows);
		mono_add_internal_call("Eagle.SpriteComponent::SetReceivesDecals_Native", Eagle::Script::Eagle_SpriteComponent_SetReceivesDecals);
		mono_add_internal_call("Eagle.SpriteComponent::DoesReceiveDecals_Native", Eagle::Script::Eagle_SpriteComponent_DoesReceiveDecals);
		mono_add_internal_call("Eagle.SpriteComponent::SetVisible_Native", Eagle::Script::Eagle_SpriteComponent_SetVisible);
		mono_add_internal_call("Eagle.SpriteComponent::IsVisible_Native", Eagle::Script::Eagle_SpriteComponent_IsVisible);

		// Project
		mono_add_internal_call("Eagle.Project::GetProjectPath_Native", Eagle::Script::Eagle_Project_GetProjectPath);
		mono_add_internal_call("Eagle.Project::GetBinariesPath_Native", Eagle::Script::Eagle_Project_GetBinariesPath);
		mono_add_internal_call("Eagle.Project::GetConfigPath_Native", Eagle::Script::Eagle_Project_GetConfigPath);
		mono_add_internal_call("Eagle.Project::GetCachePath_Native", Eagle::Script::Eagle_Project_GetCachePath);
		mono_add_internal_call("Eagle.Project::GetRendererCachePath_Native", Eagle::Script::Eagle_Project_GetRendererCachePath);
		mono_add_internal_call("Eagle.Project::GetSavedPath_Native", Eagle::Script::Eagle_Project_GetSavedPath);

		// SceneLoadRequest
		mono_add_internal_call("Eagle.SceneLoadRequest::GetProgress_Native", Eagle::Script::Eagle_SceneLoadRequest_GetProgress);
		mono_add_internal_call("Eagle.SceneLoadRequest::GetState_Native", Eagle::Script::Eagle_SceneLoadRequest_GetState);
		mono_add_internal_call("Eagle.SceneLoadRequest::GetSceneAssetGUID_Native", Eagle::Script::Eagle_SceneLoadRequest_GetSceneAssetGUID);
		mono_add_internal_call("Eagle.SceneLoadRequest::Activate_Native", Eagle::Script::Eagle_SceneLoadRequest_Activate);
		mono_add_internal_call("Eagle.SceneLoadRequest::Cancel_Native", Eagle::Script::Eagle_SceneLoadRequest_Cancel);

		// Scene
		mono_add_internal_call("Eagle.Scene::OpenScene_Native", Eagle::Script::Eagle_Scene_OpenScene);
		mono_add_internal_call("Eagle.Scene::OpenSceneAsync_Native", Eagle::Script::Eagle_Scene_OpenSceneAsync);
		mono_add_internal_call("Eagle.Scene::GetActiveSceneLoad_Native", Eagle::Script::Eagle_Scene_GetActiveSceneLoad);
		mono_add_internal_call("Eagle.Scene::QuitGame_Native", Eagle::Script::Eagle_Scene_QuitGame);
		mono_add_internal_call("Eagle.Scene::SetPaused_Native", Eagle::Script::Eagle_Scene_SetPaused);
		mono_add_internal_call("Eagle.Scene::IsPaused_Native", Eagle::Script::Eagle_Scene_IsPaused);
		mono_add_internal_call("Eagle.Scene::SetTimeScale_Native", Eagle::Script::Eagle_Scene_SetTimeScale);
		mono_add_internal_call("Eagle.Scene::GetTimeScale_Native", Eagle::Script::Eagle_Scene_GetTimeScale);
		mono_add_internal_call("Eagle.Scene::GetUIEntityAt_Native", Eagle::Script::Eagle_Scene_GetUIEntityAt);
		mono_add_internal_call("Eagle.Scene::GetHoveredUIEntity_Native", Eagle::Script::Eagle_Scene_GetHoveredUIEntity);
		mono_add_internal_call("Eagle.Scene::Raycast_Native", Eagle::Script::Eagle_Scene_Raycast);
		mono_add_internal_call("Eagle.Scene::OverlapBox_Native", Eagle::Script::Eagle_Scene_OverlapBox);
		mono_add_internal_call("Eagle.Scene::OverlapCapsule_Native", Eagle::Script::Eagle_Scene_OverlapCapsule);
		mono_add_internal_call("Eagle.Scene::OverlapSphere_Native", Eagle::Script::Eagle_Scene_OverlapSphere);
		mono_add_internal_call("Eagle.Scene::SweepBox_Native", Eagle::Script::Eagle_Scene_SweepBox);
		mono_add_internal_call("Eagle.Scene::SweepCapsule_Native", Eagle::Script::Eagle_Scene_SweepCapsule);
		mono_add_internal_call("Eagle.Scene::SweepSphere_Native", Eagle::Script::Eagle_Scene_SweepSphere);
		mono_add_internal_call("Eagle.Scene::SetGravity_Native", Eagle::Script::Eagle_Scene_SetGravity);
		mono_add_internal_call("Eagle.Scene::GetGravity_Native", Eagle::Script::Eagle_Scene_GetGravity);
		mono_add_internal_call("Eagle.Scene::GetAllEntitiesWithComponent_Native", Eagle::Script::Eagle_Scene_GetAllEntitiesWithComponent);
		mono_add_internal_call("Eagle.Scene::SpawnEntity_Native", Eagle::Script::Eagle_Scene_SpawnEntity);
		mono_add_internal_call("Eagle.Scene::SpawnEntityFromAsset_Native", Eagle::Script::Eagle_Scene_SpawnEntityFromAsset);
		mono_add_internal_call("Eagle.Scene::SpawnParticleSystem_Native", Eagle::Script::Eagle_Scene_SpawnParticleSystem);

		// Navigation
		mono_add_internal_call("Eagle.Navigation::FindStraightPath_Native", Eagle::Script::Eagle_Navigation_FindStraightPath);
		mono_add_internal_call("Eagle.Navigation::FindSmoothPath_Native", Eagle::Script::Eagle_Navigation_FindSmoothPath);
		mono_add_internal_call("Eagle.Navigation::FindDistanceToWall_Native", Eagle::Script::Eagle_Navigation_FindDistanceToWall);
		mono_add_internal_call("Eagle.Navigation::FindRandomPoint_Native", Eagle::Script::Eagle_Navigation_FindRandomPoint);
		mono_add_internal_call("Eagle.Navigation::FindRandomPointInCircle_Native", Eagle::Script::Eagle_Navigation_FindRandomPointInCircle);
		mono_add_internal_call("Eagle.Navigation::IsValidPoint_Native", Eagle::Script::Eagle_Navigation_IsValidPoint);
		mono_add_internal_call("Eagle.Navigation::FindNearestPoint_Native", Eagle::Script::Eagle_Navigation_FindNearestPoint);
		mono_add_internal_call("Eagle.Navigation::HasCompletePath_Native", Eagle::Script::Eagle_Navigation_HasCompletePath);
		mono_add_internal_call("Eagle.Navigation::GetSearchHalfExtents_Native", Eagle::Script::Eagle_Navigation_GetSearchHalfExtents);
		mono_add_internal_call("Eagle.Navigation::GetSettings_Native", Eagle::Script::Eagle_Navigation_GetSettings);

		// NavAgentType
		mono_add_internal_call("Eagle.NavAgentType::GetDefaultID_Native", Eagle::Script::Eagle_NavAgentType_GetDefaultID);
		mono_add_internal_call("Eagle.NavAgentType::GetIDByName_Native", Eagle::Script::Eagle_NavAgentType_GetIDByName);
		mono_add_internal_call("Eagle.NavAgentType::IsValid_Native", Eagle::Script::Eagle_NavAgentType_IsValid);
		mono_add_internal_call("Eagle.NavAgentType::GetName_Native", Eagle::Script::Eagle_NavAgentType_GetName);
		mono_add_internal_call("Eagle.NavAgentType::GetInfo_Native", Eagle::Script::Eagle_NavAgentType_GetInfo);
		mono_add_internal_call("Eagle.NavAgentType::ResolveAuto_Native", Eagle::Script::Eagle_NavAgentType_ResolveAuto);
		mono_add_internal_call("Eagle.NavAgentType::GetAreaCost_Native", Eagle::Script::Eagle_NavAgentType_GetAreaCost);
		mono_add_internal_call("Eagle.NavAgentType::IsAreaBlocked_Native", Eagle::Script::Eagle_NavAgentType_IsAreaBlocked);

		// NavArea
		mono_add_internal_call("Eagle.NavArea::GetIDByName_Native", Eagle::Script::Eagle_NavArea_GetIDByName);
		mono_add_internal_call("Eagle.NavArea::IsValid_Native", Eagle::Script::Eagle_NavArea_IsValid);
		mono_add_internal_call("Eagle.NavArea::GetName_Native", Eagle::Script::Eagle_NavArea_GetName);
		mono_add_internal_call("Eagle.NavArea::GetInfo_Native", Eagle::Script::Eagle_NavArea_GetInfo);

		// NavMesh
		mono_add_internal_call("Eagle.NavMesh::HasNavMesh_Native", Eagle::Script::Eagle_NavMesh_HasNavMesh);
		mono_add_internal_call("Eagle.NavMesh::SetCrowdMoveTarget_Native", Eagle::Script::Eagle_NavMesh_SetCrowdMoveTarget);
		mono_add_internal_call("Eagle.NavMesh::ResetCrowdMoveTarget_Native", Eagle::Script::Eagle_NavMesh_ResetCrowdMoveTarget);
		mono_add_internal_call("Eagle.NavMesh::GetAreaAt_Native", Eagle::Script::Eagle_NavMesh_GetAreaAt);
		mono_add_internal_call("Eagle.NavMesh::IsAreaBlocked_Native", Eagle::Script::Eagle_NavMesh_IsAreaBlocked);
		mono_add_internal_call("Eagle.NavMesh::SetAreaBlocked_Native", Eagle::Script::Eagle_NavMesh_SetAreaBlocked);
		mono_add_internal_call("Eagle.NavMesh::ResetAreaBlocked_Native", Eagle::Script::Eagle_NavMesh_ResetAreaBlocked);
		mono_add_internal_call("Eagle.NavMesh::ResetAreasBlocked_Native", Eagle::Script::Eagle_NavMesh_ResetAreasBlocked);

		// CrowdNavigation
		mono_add_internal_call("Eagle.CrowdNavigation::SetMoveTarget_Native", Eagle::Script::Eagle_CrowdNavigation_SetMoveTarget);
		mono_add_internal_call("Eagle.CrowdNavigation::ResetMoveTarget_Native", Eagle::Script::Eagle_CrowdNavigation_ResetMoveTarget);

		// Script Component
		mono_add_internal_call("Eagle.ScriptComponent::SetScript_Native", Eagle::Script::Eagle_ScriptComponent_SetScript);
		mono_add_internal_call("Eagle.ScriptComponent::GetScriptType_Native", Eagle::Script::Eagle_ScriptComponent_GetScriptType);
		mono_add_internal_call("Eagle.ScriptComponent::GetInstance_Native", Eagle::Script::Eagle_ScriptComponent_GetInstance);

		// Asset
		mono_add_internal_call("Eagle.Asset::Get_Native", Eagle::Script::Eagle_Asset_Get);
		mono_add_internal_call("Eagle.Asset::GetPath_Native", Eagle::Script::Eagle_Asset_GetPath);
		mono_add_internal_call("Eagle.Asset::GetAssetType_Native", Eagle::Script::Eagle_Asset_GetAssetType);

		// AssetTexture2D
		mono_add_internal_call("Eagle.AssetTexture2D::SetAnisotropy_Native", Eagle::Script::Eagle_AssetTexture2D_SetAnisotropy);
		mono_add_internal_call("Eagle.AssetTexture2D::GetAnisotropy_Native", Eagle::Script::Eagle_AssetTexture2D_GetAnisotropy);
		mono_add_internal_call("Eagle.AssetTexture2D::SetFilterMode_Native", Eagle::Script::Eagle_AssetTexture2D_SetFilterMode);
		mono_add_internal_call("Eagle.AssetTexture2D::GetFilterMode_Native", Eagle::Script::Eagle_AssetTexture2D_GetFilterMode);
		mono_add_internal_call("Eagle.AssetTexture2D::SetAddressMode_Native", Eagle::Script::Eagle_AssetTexture2D_SetAddressMode);
		mono_add_internal_call("Eagle.AssetTexture2D::GetAddressMode_Native", Eagle::Script::Eagle_AssetTexture2D_GetAddressMode);
		mono_add_internal_call("Eagle.AssetTexture2D::SetMipsCount_Native", Eagle::Script::Eagle_AssetTexture2D_SetMipsCount);
		mono_add_internal_call("Eagle.AssetTexture2D::GetMipsCount_Native", Eagle::Script::Eagle_AssetTexture2D_GetMipsCount);
		mono_add_internal_call("Eagle.AssetTexture2D::SetFormat_Native", Eagle::Script::Eagle_AssetTexture2D_SetFormat);
		mono_add_internal_call("Eagle.AssetTexture2D::SetIsNormalMap_Native", Eagle::Script::Eagle_AssetTexture2D_SetIsNormalMap);
		mono_add_internal_call("Eagle.AssetTexture2D::SetCompression_Native", Eagle::Script::Eagle_AssetTexture2D_SetCompression);
		mono_add_internal_call("Eagle.AssetTexture2D::GetFormat_Native", Eagle::Script::Eagle_AssetTexture2D_GetFormat);
		mono_add_internal_call("Eagle.AssetTexture2D::IsNormalMap_Native", Eagle::Script::Eagle_AssetTexture2D_IsNormalMap);
		mono_add_internal_call("Eagle.AssetTexture2D::GetCompressionQuality_Native", Eagle::Script::Eagle_AssetTexture2D_GetCompressionQuality);

		// AssetTextureCube
		mono_add_internal_call("Eagle.AssetTextureCube::SetLayerSize_Native", Eagle::Script::Eagle_AssetTextureCube_SetLayerSize);
		mono_add_internal_call("Eagle.AssetTextureCube::SetPrefilterSize_Native", Eagle::Script::Eagle_AssetTextureCube_SetPrefilterSize);
		mono_add_internal_call("Eagle.AssetTextureCube::SetFormat_Native", Eagle::Script::Eagle_AssetTextureCube_SetFormat);
		mono_add_internal_call("Eagle.AssetTextureCube::SetCompressed_Native", Eagle::Script::Eagle_AssetTextureCube_SetCompressed);
		mono_add_internal_call("Eagle.AssetTextureCube::GetLayerSize_Native", Eagle::Script::Eagle_AssetTextureCube_GetLayerSize);
		mono_add_internal_call("Eagle.AssetTextureCube::GetPrefilterSize_Native", Eagle::Script::Eagle_AssetTextureCube_GetPrefilterSize);
		mono_add_internal_call("Eagle.AssetTextureCube::GetFormat_Native", Eagle::Script::Eagle_AssetTextureCube_GetFormat);
		mono_add_internal_call("Eagle.AssetTextureCube::IsCompressed_Native", Eagle::Script::Eagle_AssetTextureCube_IsCompressed);

		// AssetMaterial
		mono_add_internal_call("Eagle.AssetMaterial::GetMaterial_Native", Eagle::Script::Eagle_AssetMaterial_GetMaterial);
		mono_add_internal_call("Eagle.AssetMaterial::SetMaterial_Native", Eagle::Script::Eagle_AssetMaterial_SetMaterial);
		mono_add_internal_call("Eagle.AssetMaterial::Create_Native", Eagle::Script::Eagle_AssetMaterial_Create);
		mono_add_internal_call("Eagle.AssetMaterial::CreateFromAsset_Native", Eagle::Script::Eagle_AssetMaterial_CreateFromAsset);

		// AssetAudio
		mono_add_internal_call("Eagle.AssetAudio::GetVolume_Native", Eagle::Script::Eagle_AssetAudio_GetVolume);
		mono_add_internal_call("Eagle.AssetAudio::SetVolume_Native", Eagle::Script::Eagle_AssetAudio_SetVolume);
		mono_add_internal_call("Eagle.AssetAudio::GetPitch_Native", Eagle::Script::Eagle_AssetAudio_GetPitch);
		mono_add_internal_call("Eagle.AssetAudio::SetPitch_Native", Eagle::Script::Eagle_AssetAudio_SetPitch);
		mono_add_internal_call("Eagle.AssetAudio::SetSoundGroup_Native", Eagle::Script::Eagle_AssetAudio_SetSoundGroup);
		mono_add_internal_call("Eagle.AssetAudio::GetSoundGroup_Native", Eagle::Script::Eagle_AssetAudio_GetSoundGroup);
		mono_add_internal_call("Eagle.AssetAudio::SetPan_Native", Eagle::Script::Eagle_AssetAudio_SetPan);
		mono_add_internal_call("Eagle.AssetAudio::GetPan_Native", Eagle::Script::Eagle_AssetAudio_GetPan);

		// AssetPhysicsMaterial
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::SetStaticFriction_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_SetStaticFriction);
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::SetDynamicFriction_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_SetDynamicFriction);
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::SetBounciness_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_SetBounciness);
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::GetStaticFriction_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_GetStaticFriction);
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::GetDynamicFriction_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_GetDynamicFriction);
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::GetBounciness_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_GetBounciness);
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::Create_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_Create);
		mono_add_internal_call("Eagle.AssetPhysicsMaterial::CreateFromAsset_Native", Eagle::Script::Eagle_AssetPhysicsMaterial_CreateFromAsset);

		// AssetSoundGroup
		mono_add_internal_call("Eagle.AssetSoundGroup::Stop_Native", Eagle::Script::Eagle_AssetSoundGroup_Stop);
		mono_add_internal_call("Eagle.AssetSoundGroup::SetPaused_Native", Eagle::Script::Eagle_AssetSoundGroup_SetPaused);
		mono_add_internal_call("Eagle.AssetSoundGroup::SetVolume_Native", Eagle::Script::Eagle_AssetSoundGroup_SetVolume);
		mono_add_internal_call("Eagle.AssetSoundGroup::SetMuted_Native", Eagle::Script::Eagle_AssetSoundGroup_SetMuted);
		mono_add_internal_call("Eagle.AssetSoundGroup::SetPitch_Native", Eagle::Script::Eagle_AssetSoundGroup_SetPitch);
		mono_add_internal_call("Eagle.AssetSoundGroup::GetVolume_Native", Eagle::Script::Eagle_AssetSoundGroup_GetVolume);
		mono_add_internal_call("Eagle.AssetSoundGroup::GetPitch_Native", Eagle::Script::Eagle_AssetSoundGroup_GetPitch);
		mono_add_internal_call("Eagle.AssetSoundGroup::IsPaused_Native", Eagle::Script::Eagle_AssetSoundGroup_IsPaused);
		mono_add_internal_call("Eagle.AssetSoundGroup::IsMuted_Native", Eagle::Script::Eagle_AssetSoundGroup_IsMuted);

		// AssetAnimation
		mono_add_internal_call("Eagle.AssetAnimation::SetRootMotionMode_Native", Eagle::Script::Eagle_AssetAnimation_SetRootMotionMode);
		mono_add_internal_call("Eagle.AssetAnimation::GetDuration_Native", Eagle::Script::Eagle_AssetAnimation_GetDuration);
		mono_add_internal_call("Eagle.AssetAnimation::GetTicksPerSecond_Native", Eagle::Script::Eagle_AssetAnimation_GetTicksPerSecond);
		mono_add_internal_call("Eagle.AssetAnimation::AddAnimationEvent_Native", Eagle::Script::Eagle_AssetAnimation_AddAnimationEvent);
		mono_add_internal_call("Eagle.AssetAnimation::RemoveAnimationEvent_Native", Eagle::Script::Eagle_AssetAnimation_RemoveAnimationEvent);
		mono_add_internal_call("Eagle.AssetAnimation::HasAnimationEvent_Native", Eagle::Script::Eagle_AssetAnimation_HasAnimationEvent);

		// AssetParticleSystem
		mono_add_internal_call("Eagle.AssetParticleSystem::GetEmittersCount_Native", Eagle::Script::Eagle_AssetParticleSystem_GetEmittersCount);
		mono_add_internal_call("Eagle.AssetParticleSystem::RemoveEmitters_Native", Eagle::Script::Eagle_AssetParticleSystem_RemoveEmitters);
		mono_add_internal_call("Eagle.AssetParticleSystem::SetEmitters_Prepare_Native", Eagle::Script::Eagle_AssetParticleSystem_SetEmitters_Prepare);
		mono_add_internal_call("Eagle.AssetParticleSystem::SetEmitters_Finish_Native", Eagle::Script::Eagle_AssetParticleSystem_SetEmitters_Finish);
		mono_add_internal_call("Eagle.AssetParticleSystem::SetEmitter_Native", Eagle::Script::Eagle_AssetParticleSystem_SetEmitter);
		mono_add_internal_call("Eagle.AssetParticleSystem::GetEmitter_Native", Eagle::Script::Eagle_AssetParticleSystem_GetEmitter);
		mono_add_internal_call("Eagle.AssetParticleSystem::Create_Native", Eagle::Script::Eagle_AssetParticleSystem_Create);

		// AssetBehaviorGraph
		mono_add_internal_call("Eagle.AssetBehaviorGraph::CreateTaskManager_Native", Eagle::Script::Eagle_AssetBehaviorGraph_CreateTaskManager);

		// ParticleEmitter
		mono_add_internal_call("Eagle.ParticleEmitter::GetMaxSpawnRate_Native", Eagle::Script::Eagle_ParticleEmitter_GetMaxSpawnRate);

		// Math
		mono_add_internal_call("Eagle.Mathf::GetForwardVector_Native", Eagle::Script::Eagle_Math_GetForwardVector);
		mono_add_internal_call("Eagle.Mathf::GetUpVector_Native", Eagle::Script::Eagle_Math_GetUpVector);
		mono_add_internal_call("Eagle.Mathf::GetRightVector_Native", Eagle::Script::Eagle_Math_GetRightVector);
		mono_add_internal_call("Eagle.Mathf::GetDirectionToPixel_Native", Eagle::Script::Eagle_Math_GetDirectionToPixel);
		mono_add_internal_call("Eagle.Mathf::CalculateDirection_Native", Eagle::Script::Eagle_Math_CalculateDirection);
		mono_add_internal_call("Eagle.Mathf::SlerpQuat_Native", Eagle::Script::Eagle_Math_SlerpQuat);
		mono_add_internal_call("Eagle.Mathf::LookAt_Native", Eagle::Script::Eagle_Math_LookAt);
		mono_add_internal_call("Eagle.Mathf::LookAtY_Native", Eagle::Script::Eagle_Math_LookAtY);
		mono_add_internal_call("Eagle.Mathf::UpAt_Native", Eagle::Script::Eagle_Math_UpAt);

		// Quat
		mono_add_internal_call("Eagle.Quat::Mul_Native", Eagle::Script::Eagle_Quat_Mul);
		mono_add_internal_call("Eagle.Quat::EulerAngles_Native", Eagle::Script::Eagle_Quat_EulerAngles);
		mono_add_internal_call("Eagle.Quat::FromEulerAngles_Native", Eagle::Script::Eagle_Quat_FromEulerAngles);
	}
}
