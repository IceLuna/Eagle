#pragma once

#include "Eagle/Components/Components.h"
#include "Eagle/Physics/PhysicsEngine.h"
#include "Eagle/Input/Input.h"

extern "C" {
	typedef struct _MonoString MonoString;
	typedef struct _MonoArray MonoArray;
	typedef struct _MonoReflectionType MonoReflectionType;
}

namespace Eagle::AINavigation
{
	struct AgentSettings;
	struct CrowdSettings;
}

namespace Eagle::Script
{
	// C# `EntityPicker.PickStatus`
	enum class EntityPickStatus : int32_t
	{
		Pending,
		Ready,
		Failed
	};

	// Entity
	MonoObject* Eagle_Entity_GetParent(GUID entityID);
	void Eagle_Entity_SetParent(GUID entityID, GUID parentID, MonoString* boneName);
	void Eagle_Entity_SetParentBone(GUID entityID, MonoString* boneName);
	MonoString* Eagle_Entity_GetParentBone(GUID entityID);
	void Eagle_Entity_SetInheritFlags(GUID entityID, TransformInheritFlag flags);
	TransformInheritFlag Eagle_Entity_GetInheritFlags(GUID entityID);
	MonoArray* Eagle_Entity_GetChildren(GUID entityID);
	void Eagle_Entity_DestroyEntity(GUID entityID, bool bDestroyChildren);
	void Eagle_Entity_AddComponent(GUID entityID, void* type);
	void Eagle_Entity_RemoveComponent(GUID entityID, void* type);
	bool Eagle_Entity_HasComponent(GUID entityID, void* type);
	bool Eagle_Entity_AddUserComponent(GUID entityID, MonoObject* component);
	void Eagle_Entity_RemoveUserComponent(GUID entityID, void* type);
	bool Eagle_Entity_HasUserComponent(GUID entityID, void* type);
	MonoObject* Eagle_Entity_GetUserComponent(GUID entityID, void* type);
	bool Eagle_Entity_IsValid(GUID entityID);
	bool Eagle_Entity_IsPendingDestroy(GUID entityID);
	MonoString* Eagle_Entity_GetEntityName(GUID entityID);
	void Eagle_Entity_GetForwardVector(GUID entityID, glm::vec3* result);
	void Eagle_Entity_GetRightVector(GUID entityID, glm::vec3* result);
	void Eagle_Entity_GetUpVector(GUID entityID, glm::vec3* result);
	MonoObject* Eagle_Entity_GetChildrenByName(GUID entityID, MonoString* name);
	bool Eagle_Entity_IsMouseHovered(GUID entity);
	bool Eagle_Entity_IsMouseHoveredByCoord(GUID entity, const glm::vec2* pos);

	void Eagle_Entity_GetWorldTransform(GUID entityID, Transform* outTransform);
	void Eagle_Entity_GetWorldLocation(GUID entityID, glm::vec3* outLocation);
	void Eagle_Entity_GetWorldRotation(GUID entityID, Rotator* outRotation);
	void Eagle_Entity_GetWorldScale(GUID entityID, glm::vec3* outScale);
	void Eagle_Entity_SetWorldTransform(GUID entityID, const Transform* inTransform, PhysicsMove physicsMove);
	void Eagle_Entity_SetWorldLocation(GUID entityID, const glm::vec3* inLocation, PhysicsMove physicsMove);
	void Eagle_Entity_SetWorldRotation(GUID entityID, const Rotator* inRotation, PhysicsMove physicsMove);
	void Eagle_Entity_SetWorldScale(GUID entityID, const glm::vec3* inScale, PhysicsMove physicsMove);

	void Eagle_Entity_GetRelativeTransform(GUID entityID, Transform* outTransform);
	void Eagle_Entity_GetRelativeLocation(GUID entityID, glm::vec3* outLocation);
	void Eagle_Entity_GetRelativeRotation(GUID entityID, Rotator* outRotation);
	void Eagle_Entity_GetRelativeScale(GUID entityID, glm::vec3* outScale);
	void Eagle_Entity_SetRelativeTransform(GUID entityID, const Transform* inTransform, PhysicsMove physicsMove);
	void Eagle_Entity_SetRelativeLocation(GUID entityID, const glm::vec3* inLocation, PhysicsMove physicsMove);
	void Eagle_Entity_SetRelativeRotation(GUID entityID, const Rotator* inRotation, PhysicsMove physicsMove);
	void Eagle_Entity_SetRelativeScale(GUID entityID, const glm::vec3* inScale, PhysicsMove physicsMove);

	void Eagle_Entity_SetTag(GUID entityID, MonoString* monoTag);
	MonoString* Eagle_Entity_GetTag(GUID entityID);
	void Eagle_Entity_SetOutline(GUID entityID, const glm::vec4* color, OutlineMode mode, float thickness, float hiddenOpacity);
	void Eagle_Entity_RemoveOutline(GUID entityID);
	bool Eagle_Entity_HasOutline(GUID entityID);
	bool Eagle_Entity_GetOutline(GUID entityID, glm::vec4* outColor, OutlineMode* outMode, float* outThickness, float* outHiddenOpacity);
	void Eagle_Entity_SetProcessMode(GUID entityID, ProcessMode mode);
	ProcessMode Eagle_Entity_GetProcessMode(GUID entityID);
	void Eagle_Entity_SetSceneTimeScaleMode(GUID entityID, SceneTimeScaleMode mode);
	SceneTimeScaleMode Eagle_Entity_GetSceneTimeScaleMode(GUID entityID);
	void Eagle_Entity_SetTimeScale(GUID entityID, float timeScale);
	float Eagle_Entity_GetTimeScale(GUID entityID);
	void Eagle_Entity_SetInheritTimeScale(GUID entityID, bool bInherit);
	bool Eagle_Entity_GetInheritTimeScale(GUID entityID);
	bool Eagle_Entity_IsProcessing(GUID entityID);
	float Eagle_Entity_GetEffectiveTimeScale(GUID entityID);

	// Entity Picker
	EntityPickStatus Eagle_EntityPicker_GetEntityAt(const glm::vec2* coord, uint64_t minFrame, MonoObject** outEntity);
	void Eagle_EntityPicker_GetMouseCoord(glm::vec2* outCoord);

	// Input
	bool Eagle_Input_IsMouseButtonPressed(Mouse button);
	bool Eagle_Input_IsKeyPressed(Key keyCode);
	void Eagle_Input_GetMousePosition(glm::vec2* outPosition);
	void Eagle_Input_GetMousePositionInViewport(glm::vec2* outPosition);
	void Eagle_Input_SetCursorMode(CursorMode mode);
	CursorMode Eagle_Input_GetCursorMode();
	void Eagle_Input_SetMousePosition(const glm::vec2* position);
	void Eagle_Input_SetMousePositionInViewport(const glm::vec2* position);

	// SceneComponent
	void Eagle_SceneComponent_GetWorldTransform(GUID entityID, void* type, Transform* outTransform);
	void Eagle_SceneComponent_GetWorldLocation(GUID entityID, void* type, glm::vec3* outLocation);
	void Eagle_SceneComponent_GetWorldRotation(GUID entityID, void* type, Rotator* outRotation);
	void Eagle_SceneComponent_GetWorldScale(GUID entityID, void* type, glm::vec3* outScale);
	void Eagle_SceneComponent_SetWorldTransform(GUID entityID, void* type, const Transform* inTransform);
	void Eagle_SceneComponent_SetWorldLocation(GUID entityID, void* type, const glm::vec3* inLocation);
	void Eagle_SceneComponent_SetWorldRotation(GUID entityID, void* type, const Rotator* inRotation);
	void Eagle_SceneComponent_SetWorldScale(GUID entityID, void* type, const glm::vec3* inScale);

	void Eagle_SceneComponent_GetRelativeTransform(GUID entityID, void* type, Transform* outTransform);
	void Eagle_SceneComponent_GetRelativeLocation(GUID entityID, void* type, glm::vec3* outLocation);
	void Eagle_SceneComponent_GetRelativeRotation(GUID entityID, void* type, Rotator* outRotation);
	void Eagle_SceneComponent_GetRelativeScale(GUID entityID, void* type, glm::vec3* outScale);
	void Eagle_SceneComponent_SetRelativeTransform(GUID entityID, void* type, const Transform* inTransform);
	void Eagle_SceneComponent_SetRelativeLocation(GUID entityID, void* type, const glm::vec3* inLocation);
	void Eagle_SceneComponent_SetRelativeRotation(GUID entityID, void* type, const Rotator* inRotation);
	void Eagle_SceneComponent_SetRelativeScale(GUID entityID, void* type, const glm::vec3* inScale);

	void Eagle_SceneComponent_GetForwardVector(GUID entityID, void* type, glm::vec3* outVector);
	void Eagle_SceneComponent_GetRightVector(GUID entityID, void* type, glm::vec3* outVector);
	void Eagle_SceneComponent_GetUpVector(GUID entityID, void* type, glm::vec3* outVector);

	// LightComponent
	void Eagle_LightComponent_GetLightColor(GUID entityID, void* type, glm::vec3* outLightColor);
	bool Eagle_LightComponent_GetAffectsWorld(GUID entityID, void* type);
	void Eagle_LightComponent_SetLightColor(GUID entityID, void* type, glm::vec3* inLightColor);
	void Eagle_LightComponent_SetAffectsWorld(GUID entityID, void* type, bool bAffectsWorld);
	float Eagle_LightComponent_GetIntensity(GUID entityID, void* type);
	void Eagle_LightComponent_SetIntensity(GUID entityID, void* type, float inIntensity);
	float Eagle_LightComponent_GetVolumetricFogIntensity(GUID entityID, void* type);
	void Eagle_LightComponent_SetVolumetricFogIntensity(GUID entityID, void* type, float inIntensity);
	bool Eagle_LightComponent_GetCastsShadows(GUID entityID, void* type);
	void Eagle_LightComponent_SetCastsShadows(GUID entityID, void* type, bool value);
	bool Eagle_LightComponent_GetIsVolumetricLight(GUID entityID, void* type);
	void Eagle_LightComponent_SetIsVolumetricLight(GUID entityID, void* type, bool value);

	// PointLight Component
	float Eagle_PointLightComponent_GetRadius(GUID entityID);
	void Eagle_PointLightComponent_SetRadius(GUID entityID, float inRadius);
	float Eagle_PointLightComponent_GetSourceRadius(GUID entityID);
	void Eagle_PointLightComponent_SetSourceRadius(GUID entityID, float value);
	float Eagle_PointLightComponent_GetIndirectIntensity(GUID entityID);
	void Eagle_PointLightComponent_SetIndirectIntensity(GUID entityID, float value);

	// SpotLight Component
	float Eagle_SpotLightComponent_GetInnerCutoffAngle(GUID entityID);
	float Eagle_SpotLightComponent_GetOuterCutoffAngle(GUID entityID);
	float Eagle_SpotLightComponent_GetDistance(GUID entityID);
	void Eagle_SpotLightComponent_SetInnerCutoffAngle(GUID entityID, float inInnerCutoffAngle);
	void Eagle_SpotLightComponent_SetOuterCutoffAngle(GUID entityID, float inOuterCutoffAngle);
	void Eagle_SpotLightComponent_SetDistance(GUID entityID, float inDistance);
	float Eagle_SpotLightComponent_GetSourceRadius(GUID entityID);
	void Eagle_SpotLightComponent_SetSourceRadius(GUID entityID, float value);

	// RectLight Component
	float Eagle_RectLightComponent_GetWidth(GUID entityID);
	void Eagle_RectLightComponent_SetWidth(GUID entityID, float value);
	float Eagle_RectLightComponent_GetHeight(GUID entityID);
	void Eagle_RectLightComponent_SetHeight(GUID entityID, float value);
	float Eagle_RectLightComponent_GetRange(GUID entityID);
	void Eagle_RectLightComponent_SetRange(GUID entityID, float value);
	float Eagle_RectLightComponent_GetIndirectIntensity(GUID entityID);
	void Eagle_RectLightComponent_SetIndirectIntensity(GUID entityID, float value);
	bool Eagle_RectLightComponent_GetTwoSided(GUID entityID);
	void Eagle_RectLightComponent_SetTwoSided(GUID entityID, bool value);

	// DirectionalLightComponent
	void Eagle_DirectionalLightComponent_GetAmbient(GUID entityID, glm::vec3* outAmbient);
	void Eagle_DirectionalLightComponent_SetAmbient(GUID entityID, glm::vec3* inAmbient);
	bool Eagle_DirectionalLightComponent_GetCastsScreenSpaceShadows(GUID entityID);
	void Eagle_DirectionalLightComponent_SetCastsScreenSpaceShadows(GUID entityID, bool bCasts);
	float Eagle_DirectionalLightComponent_GetSourceAngle(GUID entityID);
	void Eagle_DirectionalLightComponent_SetSourceAngle(GUID entityID, float value);

	// SkyLightComponent
	bool Eagle_SkyLightComponent_GetAffectsWorld(GUID entityID);
	void Eagle_SkyLightComponent_SetAffectsWorld(GUID entityID, bool bAffectsWorld);
	SkyLightType Eagle_SkyLightComponent_GetType(GUID entityID);
	void Eagle_SkyLightComponent_SetType(GUID entityID, SkyLightType type);
	GUID Eagle_SkyLightComponent_GetIBL(GUID entityID);
	void Eagle_SkyLightComponent_SetIBL(GUID entityID, GUID assetID);
	float Eagle_SkyLightComponent_GetIntensity(GUID entityID);
	void Eagle_SkyLightComponent_SetIntensity(GUID entityID, float intensity);
	void Eagle_SkyLightComponent_GetSkySettings(GUID entityID, glm::vec3* cloudsColor, float* skyIntensity, float* cloudsIntensity, float* scattering, float* cirrus, float* cumulus, uint32_t* cumulusLayers, bool* bCirrus, bool* bCumulus, bool* bAffectsDirectionalLight, float* haze, glm::vec3* groundColor, glm::vec3* nightColor, float* sunSize, float* sunBrightness, float* windSpeed, float* windDirection, float* cloudsChangeSpeed, bool* bCloudsUpdateLighting);
	void Eagle_SkyLightComponent_SetSkySettings(GUID entityID, const glm::vec3* cloudsColor, float skyIntensity, float cloudsIntensity, float scattering, float cirrus, float cumulus, uint32_t cumulusLayers, bool bEnableCirrusClouds, bool bEnableCumulusClouds, bool bAffectsDirectionalLight, float haze, const glm::vec3* groundColor, const glm::vec3* nightColor, float sunSize, float sunBrightness, float windSpeed, float windDirection, float cloudsChangeSpeed, bool bCloudsUpdateLighting);

	// StaticMeshComponent
	void Eagle_StaticMeshComponent_SetMesh(GUID entityID, GUID guid);
	GUID Eagle_StaticMeshComponent_GetMesh(GUID entityID);
	void Eagle_StaticMeshComponent_GetMaterial(GUID entityID, uint32_t index, GUID* outAssetID);
	void Eagle_StaticMeshComponent_SetMaterial(GUID entityID, uint32_t index, GUID assetID);
	uint32_t Eagle_StaticMeshComponent_GetMaterialsSlotsCount(GUID entityID);
	void Eagle_StaticMeshComponent_SetCastsShadows(GUID entityID, bool value);
	bool Eagle_StaticMeshComponent_DoesCastShadows(GUID entityID);
	void Eagle_StaticMeshComponent_SetReceivesDecals(GUID entityID, bool value);
	bool Eagle_StaticMeshComponent_DoesReceiveDecals(GUID entityID);
	void Eagle_StaticMeshComponent_SetVisible(GUID entityID, bool value);
	bool Eagle_StaticMeshComponent_IsVisible(GUID entityID);

	// SkeletalMeshComponent
	void Eagle_SkeletalMeshComponent_SetMesh(GUID entityID, GUID guid);
	GUID Eagle_SkeletalMeshComponent_GetMesh(GUID entityID);
	void Eagle_SkeletalMeshComponent_GetMaterial(GUID entityID, uint32_t index, GUID* outAssetID);
	void Eagle_SkeletalMeshComponent_SetMaterial(GUID entityID, uint32_t index, GUID assetID);
	void Eagle_SkeletalMeshComponent_GetAnimation(GUID entityID, GUID* outAssetID);
	void Eagle_SkeletalMeshComponent_SetAnimation(GUID entityID, GUID assetID);
	void Eagle_SkeletalMeshComponent_GetAnimationGraph(GUID entityID, GUID* outAssetID);
	void Eagle_SkeletalMeshComponent_SetAnimationGraph(GUID entityID, GUID assetID);
	uint32_t Eagle_SkeletalMeshComponent_GetMaterialsSlotsCount(GUID entityID);
	void Eagle_SkeletalMeshComponent_SetCastsShadows(GUID entityID, bool value);
	bool Eagle_SkeletalMeshComponent_DoesCastShadows(GUID entityID);
	AnimationType Eagle_SkeletalMeshComponent_GetAnimType(GUID entityID);
	void Eagle_SkeletalMeshComponent_SetAnimType(GUID entityID, AnimationType value);
	void Eagle_SkeletalMeshComponent_SetReceivesDecals(GUID entityID, bool value);
	bool Eagle_SkeletalMeshComponent_DoesReceiveDecals(GUID entityID);
	void Eagle_SkeletalMeshComponent_SetVisible(GUID entityID, bool value);
	bool Eagle_SkeletalMeshComponent_IsVisible(GUID entityID);
	bool Eagle_SkeletalMeshComponent_IsRootMotionLockFlagSet(GUID entityID, RootMotionLockFlag value);
	void Eagle_SkeletalMeshComponent_SetRootMotionLockFlagBool(GUID entityID, RootMotionLockFlag flag, bool value);
	void Eagle_SkeletalMeshComponent_SetRootMotionLockFlag(GUID entityID, RootMotionLockFlag value);
	RootMotionLockFlag Eagle_SkeletalMeshComponent_GetRootMotionLockFlags(GUID entityID);
	void Eagle_SkeletalMeshComponent_SetApplyRootMotion(GUID entityID, bool value);
	bool Eagle_SkeletalMeshComponent_GetApplyRootMotion(GUID entityID);
	bool Eagle_SkeletalMeshComponent_WasRootMotionApplied(GUID entityID);
	void Eagle_SkeletalMeshComponent_GetRootMotion(GUID entityID, Transform* outRootMotion);

	void Eagle_SkeletalMeshComponent_SetClipPlayTime(GUID entityID, float value);
	void Eagle_SkeletalMeshComponent_SetClipPlaybackSpeed(GUID entityID, float value);
	void Eagle_SkeletalMeshComponent_SetIsClipLooping(GUID entityID, bool value);
	float Eagle_SkeletalMeshComponent_GetClipPlayTime(GUID entityID);
	float Eagle_SkeletalMeshComponent_GetClipPlaybackSpeed(GUID entityID);
	bool Eagle_SkeletalMeshComponent_IsClipLooping(GUID entityID);

	void Eagle_SkeletalMeshComponent_SetAnimGraphVariableBool(GUID entityID, MonoString* monoName, bool value);
	void Eagle_SkeletalMeshComponent_SetAnimGraphVariableInt(GUID entityID, MonoString* monoName, int value);
	void Eagle_SkeletalMeshComponent_SetAnimGraphVariableFloat(GUID entityID, MonoString* monoName, float value);
	void Eagle_SkeletalMeshComponent_SetAnimGraphVariableAnim(GUID entityID, MonoString* monoName, GUID animID);
	void Eagle_SkeletalMeshComponent_SetAnimGraphVariableString(GUID entityID, MonoString* monoName, MonoString* monoValue);
	void Eagle_SkeletalMeshComponent_SetAnimGraphVariableVec4(GUID entityID, MonoString* monoName, const glm::vec4* value);
	bool Eagle_SkeletalMeshComponent_GetAnimGraphVariableBool(GUID entityID, MonoString* monoName);
	int Eagle_SkeletalMeshComponent_GetAnimGraphVariableInt(GUID entityID, MonoString* monoName);
	float Eagle_SkeletalMeshComponent_GetAnimGraphVariableFloat(GUID entityID, MonoString* monoName);
	GUID Eagle_SkeletalMeshComponent_GetAnimGraphVariableAnim(GUID entityID, MonoString* monoName);
	MonoString* Eagle_SkeletalMeshComponent_GetAnimGraphVariableString(GUID entityID, MonoString* monoName);
	void Eagle_SkeletalMeshComponent_GetAnimGraphVariableVec4(GUID entityID, MonoString* monoName, glm::vec4* outResult);

	void Eagle_SkeletalMeshComponent_SetRagdollEnabled(GUID entityID, bool bEnabled);
	bool Eagle_SkeletalMeshComponent_IsRagdollEnabled(GUID entityID);
	void Eagle_SkeletalMeshComponent_GetRagdollBoneWorldTransform(GUID entityID, MonoString* monoName, Transform* result);
	void Eagle_SkeletalMeshComponent_GetRagdollRootBoneWorldTransform(GUID entityID, Transform* result);
	void Eagle_SkeletalMeshComponent_GetBoneWorldTransform(GUID entityID, MonoString* monoName, Transform* result);
	void Eagle_SkeletalMeshComponent_GetBoneWorldLocation(GUID entityID, MonoString* monoName, glm::vec3* result);
	void Eagle_SkeletalMeshComponent_GetBoneWorldRotation(GUID entityID, MonoString* monoName, Rotator* result);
	void Eagle_SkeletalMeshComponent_GetBoneWorldScale(GUID entityID, MonoString* monoName, glm::vec3* result);
	void Eagle_SkeletalMeshComponent_SetRagdollCollisionVisible(GUID entityID, bool bVisible);

	void Eagle_SkeletalMeshComponent_GetRagdollLinearVelocity(GUID entityID, glm::vec3* result);
	void Eagle_SkeletalMeshComponent_GetRagdollAngularVelocity(GUID entityID, glm::vec3* result);
	void Eagle_SkeletalMeshComponent_SetRagdollLinearVelocity(GUID entityID, const glm::vec3* velocity, bool bApplyToRootOnly);
	void Eagle_SkeletalMeshComponent_SetRagdollAngularVelocity(GUID entityID, const glm::vec3* velocity, bool bApplyToRootOnly);
	void Eagle_SkeletalMeshComponent_AddRagdollForce(GUID entityID, const glm::vec3* force, ForceMode forceMode, bool bApplyToRootOnly);
	void Eagle_SkeletalMeshComponent_AddRagdollForceAtLocation(GUID entityID, const glm::vec3* location, const glm::vec3* force, ForceMode forceMode, bool bApplyToRootOnly);
	void Eagle_SkeletalMeshComponent_AddRagdollTorque(GUID entityID, const glm::vec3* torque, ForceMode forceMode, bool bApplyToRootOnly);
	void Eagle_SkeletalMeshComponent_SetRagdollBoneLinearVelocity(GUID entityID, MonoString* boneName, const glm::vec3* velocity);
	void Eagle_SkeletalMeshComponent_SetRagdollBoneAngularVelocity(GUID entityID, MonoString* boneName, const glm::vec3* velocity);
	void Eagle_SkeletalMeshComponent_GetRagdollBoneLinearVelocity(GUID entityID, MonoString* boneName, glm::vec3* outVelocity);
	void Eagle_SkeletalMeshComponent_GetRagdollBoneAngularVelocity(GUID entityID, MonoString* boneName, glm::vec3* outVelocity);
	void Eagle_SkeletalMeshComponent_AddRagdollBoneForce(GUID entityID, MonoString* boneName, const glm::vec3* force, ForceMode forceMode);
	void Eagle_SkeletalMeshComponent_AddRagdollBoneForceAtLocation(GUID entityID, MonoString* boneName, const glm::vec3* location, const glm::vec3* force, ForceMode forceMode);
	void Eagle_SkeletalMeshComponent_AddRagdollBoneTorque(GUID entityID, MonoString* boneName, const glm::vec3* torque, ForceMode forceMode);
	void Eagle_SkeletalMeshComponent_PutRagdollToSleep(GUID entityID);
	void Eagle_SkeletalMeshComponent_WakeUpRagdoll(GUID entityID);

	// Sound
	void Eagle_Sound_SetSettings(GUID id, const SoundSettings* settings);
	void Eagle_Sound_GetSettings(GUID id, SoundSettings* outSettings);
	void Eagle_Sound_Play(GUID id);
	void Eagle_Sound_Stop(GUID id);
	void Eagle_Sound_SetPaused(GUID id, bool bPaused);
	bool Eagle_Sound_IsPlaying(GUID id);
	void Eagle_Sound_SetPosition(GUID id, uint32_t ms);
	uint32_t Eagle_Sound_GetPosition(GUID id);
	void Eagle_Sound_SetFFTEnabled(GUID id, bool value);
	bool Eagle_Sound_IsFFTEnabled(GUID id);
	void Eagle_Sound_SetFFTSamples(GUID id, uint32_t value);
	uint32_t Eagle_Sound_GetFFTSamples(GUID id);
	void Eagle_Sound_SetFFTType(GUID id, FFTWindowType value);
	FFTWindowType Eagle_Sound_GetFFTType(GUID id);
	bool Eagle_Sound_GetSpectrumData(GUID id, MonoArray* data, int channelIndex);
	float Eagle_Sound_GetSampleRate(GUID id);
	float Eagle_Sound_GetSpectrumSampleRate();
	int Eagle_Sound_GetChannelsCount(GUID id);

	// Sound2D
	GUID Eagle_Sound2D_Create(GUID assetID, const SoundSettings* settings);

	// Sound3D
	GUID Eagle_Sound3D_Create(GUID assetID, const glm::vec3* position, RollOffModel rolloff, const SoundSettings* settings);
	void Eagle_Sound3D_SetMinDistance(GUID id, float min);
	void Eagle_Sound3D_SetMaxDistance(GUID id, float max);
	void Eagle_Sound3D_SetMinMaxDistance(GUID id, float min, float max);
	void Eagle_Sound3D_SetWorldPosition(GUID id, const glm::vec3* position);
	void Eagle_Sound3D_SetVelocity(GUID id, const glm::vec3* velocity);
	void Eagle_Sound3D_SetRollOffModel(GUID id, RollOffModel rollOff);
	float Eagle_Sound3D_GetMinDistance(GUID id);
	float Eagle_Sound3D_GetMaxDistance(GUID id);
	void Eagle_Sound3D_GetWorldPosition(GUID id, glm::vec3* outPosition);
	void Eagle_Sound3D_GetVelocity(GUID id, glm::vec3* outVelocity);
	RollOffModel Eagle_Sound3D_GetRollOffModel(GUID id);

	// AudioComponent
	void Eagle_AudioComponent_SetMinDistance(GUID entityID, float minDistance);
	void Eagle_AudioComponent_SetMaxDistance(GUID entityID, float maxDistance);
	void Eagle_AudioComponent_SetMinMaxDistance(GUID entityID, float minDistance, float maxDistance);
	void Eagle_AudioComponent_SetRollOffModel(GUID entityID, RollOffModel rollOff);
	void Eagle_AudioComponent_SetVolume(GUID entityID, float volume);
	void Eagle_AudioComponent_SetPitch(GUID entityID, float pitch);
	void Eagle_AudioComponent_SetLoopCount(GUID entityID, int loopCount);
	void Eagle_AudioComponent_SetLooping(GUID entityID, bool bLooping);
	void Eagle_AudioComponent_SetMuted(GUID entityID, bool bMuted);
	void Eagle_AudioComponent_SetAudioAsset(GUID entityID, GUID assetID);
	void Eagle_AudioComponent_SetStreaming(GUID entityID, bool bStreaming);
	void Eagle_AudioComponent_Play(GUID entityID);
	void Eagle_AudioComponent_Stop(GUID entityID);
	void Eagle_AudioComponent_SetPaused(GUID entityID, bool bPaused);
	void Eagle_AudioComponent_SetDopplerEffectEnabled(GUID entityID, bool bEnable);
	float Eagle_AudioComponent_GetMinDistance(GUID entityID);
	float Eagle_AudioComponent_GetMaxDistance(GUID entityID);
	RollOffModel Eagle_AudioComponent_GetRollOffModel(GUID entityID);
	float Eagle_AudioComponent_GetVolume(GUID entityID);
	float Eagle_AudioComponent_GetPitch(GUID entityID);
	int Eagle_AudioComponent_GetLoopCount(GUID entityID);
	bool Eagle_AudioComponent_IsLooping(GUID entityID);
	bool Eagle_AudioComponent_IsMuted(GUID entityID);
	GUID Eagle_AudioComponent_GetAudioAsset(GUID entityID);
	bool Eagle_AudioComponent_IsStreaming(GUID entityID);
	bool Eagle_AudioComponent_IsPlaying(GUID entityID);
	bool Eagle_AudioComponent_IsDopplerEffectEnabled(GUID entityID);
	void Eagle_AudioComponent_SetFFTEnabled(GUID id, bool value);
	bool Eagle_AudioComponent_IsFFTEnabled(GUID id);
	void Eagle_AudioComponent_SetFFTSamples(GUID id, uint32_t value);
	uint32_t Eagle_AudioComponent_GetFFTSamples(GUID id);
	void Eagle_AudioComponent_SetFFTType(GUID id, FFTWindowType value);
	FFTWindowType Eagle_AudioComponent_GetFFTType(GUID id);
	bool Eagle_AudioComponent_GetSpectrumData(GUID entityID, MonoArray* data, int channelIndex);
	float Eagle_AudioComponent_GetSampleRate(GUID entityID);
	void Eagle_AudioComponent_SetPosition(GUID entityID, uint32_t ms);
	uint32_t Eagle_AudioComponent_GetPosition(GUID entityID);
	void Eagle_AudioComponent_SetIs3D(GUID entityID, bool value);
	bool Eagle_AudioComponent_Is3D(GUID entityID);
	void Eagle_AudioComponent_SetPan(GUID entityID, float pan);
	float Eagle_AudioComponent_GetPan(GUID entityID);
	int Eagle_AudioComponent_GetChannelsCount(GUID id);

	// RigidBodyComponent
	void Eagle_RigidBodyComponent_SetBodyType(GUID entityID, PhysicsBodyType type);
	PhysicsBodyType Eagle_RigidBodyComponent_GetBodyType(GUID entityID);
	void Eagle_RigidBodyComponent_SetCollisionDetectionType(GUID entityID, CollisionDetectionType type);
	CollisionDetectionType Eagle_RigidBodyComponent_GetCollisionDetectionType(GUID entityID);
	void Eagle_RigidBodyComponent_SetPositionSolverIterations(GUID entityID, uint32_t iterations);
	void Eagle_RigidBodyComponent_SetVelocitySolverIterations(GUID entityID, uint32_t iterations);
	uint32_t Eagle_RigidBodyComponent_GetPositionSolverIterations(GUID entityID);
	uint32_t Eagle_RigidBodyComponent_GetVelocitySolverIterations(GUID entityID);
	void Eagle_RigidBodyComponent_SetMass(GUID entityID, float mass);
	float Eagle_RigidBodyComponent_GetMass(GUID entityID);
	void Eagle_RigidBodyComponent_SetCenterOfMass(GUID entityID, const glm::vec3* location);
	void Eagle_RigidBodyComponent_GetCenterOfMass(GUID entityID, glm::vec3* result);
	void Eagle_RigidBodyComponent_SetLinearDamping(GUID entityID, float linearDamping);
	float Eagle_RigidBodyComponent_GetLinearDamping(GUID entityID);
	void Eagle_RigidBodyComponent_SetAngularDamping(GUID entityID, float angularDamping);
	float Eagle_RigidBodyComponent_GetAngularDamping(GUID entityID);
	void Eagle_RigidBodyComponent_SetEnableGravity(GUID entityID, bool bEnable);
	bool Eagle_RigidBodyComponent_IsGravityEnabled(GUID entityID);
	void Eagle_RigidBodyComponent_SetIsKinematic(GUID entityID, bool bKinematic);
	bool Eagle_RigidBodyComponent_IsKinematic(GUID entityID);
	void Eagle_RigidBodyComponent_WakeUp(GUID entityID);
	void Eagle_RigidBodyComponent_PutToSleep(GUID entityID);
	void Eagle_RigidBodyComponent_AddForce(GUID entityID, const glm::vec3* force, ForceMode forceMode);
	void Eagle_RigidBodyComponent_AddForceAtLocation(GUID entityID, const glm::vec3* location, const glm::vec3* force, ForceMode forceMode);
	void Eagle_RigidBodyComponent_AddTorque(GUID entityID, const glm::vec3* force, ForceMode forceMode);
	void Eagle_RigidBodyComponent_GetLinearVelocity(GUID entityID, glm::vec3* result);
	void Eagle_RigidBodyComponent_SetLinearVelocity(GUID entityID, const glm::vec3* velocity);
	void Eagle_RigidBodyComponent_GetAngularVelocity(GUID entityID, glm::vec3* result);
	void Eagle_RigidBodyComponent_SetAngularVelocity(GUID entityID, const glm::vec3* velocity);
	float Eagle_RigidBodyComponent_GetMaxLinearVelocity(GUID entityID);
	void Eagle_RigidBodyComponent_SetMaxLinearVelocity(GUID entityID, float maxVelocity);
	float Eagle_RigidBodyComponent_GetMaxAngularVelocity(GUID entityID);
	void Eagle_RigidBodyComponent_SetMaxAngularVelocity(GUID entityID, float maxVelocity);
	bool Eagle_RigidBodyComponent_IsDynamic(GUID entityID);
	bool Eagle_RigidBodyComponent_IsLockFlagSet(GUID entityID, ActorLockFlag flag);
	ActorLockFlag Eagle_RigidBodyComponent_GetLockFlags(GUID entityID);
	void Eagle_RigidBodyComponent_GetKinematicTarget(GUID entityID, Transform* outTransform);
	void Eagle_RigidBodyComponent_GetKinematicTargetLocation(GUID entityID, glm::vec3* outLocation);
	void Eagle_RigidBodyComponent_GetKinematicTargetRotation(GUID entityID, Rotator* outRotation);
	void Eagle_RigidBodyComponent_SetKinematicTarget(GUID entityID, const glm::vec3* location, const Rotator* rotation);
	void Eagle_RigidBodyComponent_SetKinematicTargetLocation(GUID entityID, const glm::vec3* location);
	void Eagle_RigidBodyComponent_SetKinematicTargetRotation(GUID entityID, const Rotator* rotation);
	void Eagle_RigidBodyComponent_SetLockFlag(GUID entityID, ActorLockFlag flag, bool value);

	// CharacterControllerComponent
	CharacterControllerCollisionFlags Eagle_CharacterControllerComponent_Move(GUID id, const glm::vec3* disp, float minDist, float elapsedTime);
	void Eagle_CharacterControllerComponent_SetSlopeLimit(GUID id, float degrees);
	float Eagle_CharacterControllerComponent_GetSlopeLimit(GUID id);
	void Eagle_CharacterControllerComponent_SetContactOffset(GUID id, float value);
	float Eagle_CharacterControllerComponent_GetContactOffset(GUID id);
	void Eagle_CharacterControllerComponent_SetStepOffset(GUID id, float value);
	float Eagle_CharacterControllerComponent_GetStepOffset(GUID id);
	void Eagle_CharacterControllerComponent_SetPhysicsMaterialAsset(GUID id, GUID value);
	GUID Eagle_CharacterControllerComponent_GetPhysicsMaterialAsset(GUID id);
	void Eagle_CharacterControllerComponent_SetShapeType(GUID id, CharacterControllerShape value);
	CharacterControllerShape Eagle_CharacterControllerComponent_GetShapeType(GUID id);
	void Eagle_CharacterControllerComponent_SetCapsuleClimbingMode(GUID id, CapsuleClimbingMode value);
	CapsuleClimbingMode Eagle_CharacterControllerComponent_GetCapsuleClimbingMode(GUID id);
	void Eagle_CharacterControllerComponent_SetCapsuleRadius(GUID id, float value);
	float Eagle_CharacterControllerComponent_GetCapsuleRadius(GUID id);
	void Eagle_CharacterControllerComponent_SetCapsuleHeight(GUID id, float value);
	float Eagle_CharacterControllerComponent_GetCapsuleHeight(GUID id);
	void Eagle_CharacterControllerComponent_SetBoxSize(GUID id, const glm::vec3* value);
	void Eagle_CharacterControllerComponent_GetBoxSize(GUID id, glm::vec3* value);
	void Eagle_CharacterControllerComponent_GetControllerWorldLocation(GUID id, glm::vec3* value);
	void Eagle_CharacterControllerComponent_GetControllerFootWorldLocation(GUID id, glm::vec3* value);
	void Eagle_CharacterControllerComponent_SetShowCollision(GUID id, bool value);
	bool Eagle_CharacterControllerComponent_IsCollisionVisible(GUID id);
	void Eagle_CharacterControllerComponent_SetCollisionGroup(GUID id, CollisionGroup value);
	CollisionGroup Eagle_CharacterControllerComponent_GetCollisionGroup(GUID id);
	void Eagle_CharacterControllerComponent_SetInteractingCollisionGroup(GUID id, CollisionGroup value);
	CollisionGroup Eagle_CharacterControllerComponent_GetInteractingCollisionGroup(GUID id);
	void Eagle_CharacterControllerComponent_SetControllerUpDirection(GUID id, const glm::vec3* value);
	void Eagle_CharacterControllerComponent_GetControllerUpDirection(GUID id, glm::vec3* result);
	void Eagle_CharacterControllerComponent_SetDoesCollideWithOtherControllers(GUID id, bool value);
	bool Eagle_CharacterControllerComponent_DoesCollideWithOtherControllers(GUID id);
	void Eagle_CharacterControllerComponent_SetMoveWholeEntity(GUID id, bool value);
	bool Eagle_CharacterControllerComponent_GetMoveWholeEntity(GUID id);
	void Eagle_CharacterControllerComponent_SetUseFootLocation(GUID id, bool value);
	bool Eagle_CharacterControllerComponent_GetUseFootLocation(GUID id);
	void Eagle_CharacterControllerComponent_SetApplyGravity(GUID id, bool value);
	bool Eagle_CharacterControllerComponent_GetApplyGravity(GUID id);
	void Eagle_CharacterControllerComponent_SetVerticalVelocity(GUID id, float value);
	float Eagle_CharacterControllerComponent_GetVerticalVelocity(GUID id);
	bool Eagle_CharacterControllerComponent_IsGrounded(GUID id);

	// BaseColliderComponent
	void Eagle_BaseColliderComponent_SetCollisionGroup(GUID entityID, void* type, CollisionGroup groups);
	CollisionGroup Eagle_BaseColliderComponent_GetCollisionGroup(GUID entityID, void* type);
	void Eagle_BaseColliderComponent_SetInteractingCollisionGroup(GUID entityID, void* type, CollisionGroup groups);
	CollisionGroup Eagle_BaseColliderComponent_GetInteractingCollisionGroup(GUID entityID, void* type);
	void Eagle_BaseColliderComponent_SetIsTrigger(GUID entityID, void* type, bool bTrigger);
	bool Eagle_BaseColliderComponent_IsTrigger(GUID entityID, void* type);
	void Eagle_BaseColliderComponent_SetCollisionEnabled(GUID entityID, void* type, bool bEnabled);
	bool Eagle_BaseColliderComponent_IsCollisionEnabled(GUID entityID, void* type);
	void Eagle_BaseColliderComponent_SetCollisionVisible(GUID entityID, void* type, bool bShow);
	bool Eagle_BaseColliderComponent_IsCollisionVisible(GUID entityID, void* type);
	GUID Eagle_BaseColliderComponent_GetPhysicsMaterial(GUID entityID, void* type);
	void Eagle_BaseColliderComponent_SetPhysicsMaterial(GUID entityID, void* type, GUID assetID);
	void Eagle_BaseColliderComponent_SetAffectsNavMeshBuild(GUID entityID, void* type, bool bAffects);
	bool Eagle_BaseColliderComponent_DoesAffectNavMeshBuild(GUID entityID, void* type);
	void Eagle_BaseColliderComponent_SetNavAreaID(GUID entityID, void* type, uint32_t areaID);
	uint32_t Eagle_BaseColliderComponent_GetNavAreaID(GUID entityID, void* type);
	void Eagle_BaseColliderComponent_SetIsObstacle(GUID entityID, void* type, bool bObstacle);
	bool Eagle_BaseColliderComponent_IsObstacle(GUID entityID, void* type);

	// BoxColliderComponent
	void Eagle_BoxColliderComponent_SetSize(GUID entityID, const glm::vec3* size);
	void Eagle_BoxColliderComponent_GetSize(GUID entityID, glm::vec3* outSize);

	// SphereColliderComponent
	void  Eagle_SphereColliderComponent_SetRadius(GUID entityID, float val);
	float Eagle_SphereColliderComponent_GetRadius(GUID entityID);

	// CapsuleColliderComponent
	void  Eagle_CapsuleColliderComponent_SetRadius(GUID entityID, float val);
	float Eagle_CapsuleColliderComponent_GetRadius(GUID entityID);
	void  Eagle_CapsuleColliderComponent_SetHeight(GUID entityID, float val);
	float Eagle_CapsuleColliderComponent_GetHeight(GUID entityID);

	// MeshColliderComponent
	void Eagle_MeshColliderComponent_SetIsConvex(GUID entityID, bool val);
	bool Eagle_MeshColliderComponent_IsConvex(GUID entityID);
	void Eagle_MeshColliderComponent_SetIsTwoSided(GUID entityID, bool val);
	bool Eagle_MeshColliderComponent_IsTwoSided(GUID entityID);
	void Eagle_MeshColliderComponent_SetCollisionMesh(GUID entityID, GUID meshGUID);
	GUID Eagle_MeshColliderComponent_GetCollisionMesh(GUID entityID);

	// Camera Component
	void Eagle_CameraComponent_SetIsPrimary(GUID entityID, bool val);
	bool Eagle_CameraComponent_GetIsPrimary(GUID entityID);
	float Eagle_CameraComponent_GetPerspectiveVerticalFOV(GUID entityID);
	void Eagle_CameraComponent_SetPerspectiveVerticalFOV(GUID entityID, float value);
	float Eagle_CameraComponent_GetPerspectiveNearClip(GUID entityID);
	void Eagle_CameraComponent_SetPerspectiveNearClip(GUID entityID, float value);
	float Eagle_CameraComponent_GetPerspectiveFarClip(GUID entityID);
	void Eagle_CameraComponent_SetPerspectiveFarClip(GUID entityID, float value);
	float Eagle_CameraComponent_GetShadowFarClip(GUID entityID);
	void Eagle_CameraComponent_SetShadowFarClip(GUID entityID, float value);
	float Eagle_CameraComponent_GetDirLightShadowFarClip(GUID entityID);
	void Eagle_CameraComponent_SetDirLightShadowFarClip(GUID entityID, float value);
	float Eagle_CameraComponent_GetCascadesSplitAlpha(GUID entityID);
	void Eagle_CameraComponent_SetCascadesSplitAlpha(GUID entityID, float value);
	float Eagle_CameraComponent_GetCascadesSmoothTransitionAlpha(GUID entityID);
	void Eagle_CameraComponent_SetCascadesSmoothTransitionAlpha(GUID entityID, float value);
	CameraProjectionMode Eagle_CameraComponent_GetCameraProjectionMode(GUID entityID);
	void Eagle_CameraComponent_SetCameraProjectionMode(GUID entityID, CameraProjectionMode value);
	float Eagle_CameraComponent_GetAspectRatio(GUID entityID);

	// Reverb Component
	bool Eagle_ReverbComponent_IsActive(GUID entityID);
	void Eagle_ReverbComponent_SetIsActive(GUID entityID, bool value);
	ReverbPreset Eagle_ReverbComponent_GetReverbPreset(GUID entityID);
	void Eagle_ReverbComponent_SetReverbPreset(GUID entityID, ReverbPreset value);
	float Eagle_ReverbComponent_GetMinDistance(GUID entityID);
	void Eagle_ReverbComponent_SetMinDistance(GUID entityID, float value);
	float Eagle_ReverbComponent_GetMaxDistance(GUID entityID);
	void Eagle_ReverbComponent_SetMaxDistance(GUID entityID, float value);

	// Text Component
	MonoString* Eagle_TextComponent_GetText(GUID entityID);
	void Eagle_TextComponent_SetText(GUID entityID, MonoString* value);
	void Eagle_TextComponent_GetColor(GUID entityID, glm::vec3* outValue);
	void Eagle_TextComponent_SetColor(GUID entityID, const glm::vec3* value);
	float Eagle_TextComponent_GetOpacity(GUID entityID);
	void Eagle_TextComponent_SetOpacity(GUID entityID, float value);
	float Eagle_TextComponent_GetLineSpacing(GUID entityID);
	void Eagle_TextComponent_SetLineSpacing(GUID entityID, float value);
	float Eagle_TextComponent_GetLetterSpacing(GUID entityID);
	void Eagle_TextComponent_SetLetterSpacing(GUID entityID, float value);
	float Eagle_TextComponent_GetMaxWidth(GUID entityID);
	void Eagle_TextComponent_SetMaxWidth(GUID entityID, float value);
	TextAlignment Eagle_TextComponent_GetAlignment(GUID entityID);
	void Eagle_TextComponent_SetAlignment(GUID entityID, TextAlignment value);
	void Eagle_TextComponent_SetIsLit(GUID entityID, bool value);
	bool Eagle_TextComponent_GetIsLit(GUID entityID);
	void Eagle_TextComponent_SetCastsShadows(GUID entityID, bool value);
	bool Eagle_TextComponent_DoesCastShadows(GUID entityID);
	GUID Eagle_TextComponent_GetFont(GUID entityID);
	void Eagle_TextComponent_SetFont(GUID entityID, GUID assetID);
	void Eagle_TextComponent_GetMaterial(GUID entityID, GUID* outAssetID);
	void Eagle_TextComponent_SetMaterial(GUID entityID, GUID assetID);
	void Eagle_TextComponent_SetReceivesDecals(GUID entityID, bool value);
	bool Eagle_TextComponent_DoesReceiveDecals(GUID entityID);
	void Eagle_TextComponent_SetVisible(GUID entityID, bool value);
	bool Eagle_TextComponent_IsVisible(GUID entityID);
	void Eagle_TextComponent_SetDoubleSided(GUID entityID, bool value);
	bool Eagle_TextComponent_IsDoubleSided(GUID entityID);

	// Text2D Component
	MonoString* Eagle_Text2DComponent_GetText(GUID entityID);
	void Eagle_Text2DComponent_SetText(GUID entityID, MonoString* value);
	void Eagle_Text2DComponent_GetColor(GUID entityID, glm::vec3* outColor);
	void Eagle_Text2DComponent_SetColor(GUID entityID, const glm::vec3* color);
	void Eagle_Text2DComponent_GetTint(GUID entityID, glm::vec3* outTint);
	void Eagle_Text2DComponent_SetTint(GUID entityID, const glm::vec3* tint);
	void Eagle_Text2DComponent_GetAnchor(GUID entityID, glm::vec2* outValue);
	void Eagle_Text2DComponent_SetAnchor(GUID entityID, const glm::vec2* value);
	void Eagle_Text2DComponent_GetPivot(GUID entityID, glm::vec2* outValue);
	void Eagle_Text2DComponent_SetPivot(GUID entityID, const glm::vec2* value);
	void Eagle_Text2DComponent_GetOffset(GUID entityID, glm::vec2* outValue);
	void Eagle_Text2DComponent_SetOffset(GUID entityID, const glm::vec2* value);
	float Eagle_Text2DComponent_GetFontSize(GUID entityID);
	void Eagle_Text2DComponent_SetFontSize(GUID entityID, float value);
	TextAlignment Eagle_Text2DComponent_GetAlignment(GUID entityID);
	void Eagle_Text2DComponent_SetAlignment(GUID entityID, TextAlignment value);
	float Eagle_Text2DComponent_GetRotation(GUID entityID);
	void Eagle_Text2DComponent_SetRotation(GUID entityID, float value);
	float Eagle_Text2DComponent_GetLineSpacing(GUID entityID);
	void Eagle_Text2DComponent_SetLineSpacing(GUID entityID, float value);
	float Eagle_Text2DComponent_GetLetterSpacing(GUID entityID);
	void Eagle_Text2DComponent_SetLetterSpacing(GUID entityID, float value);
	float Eagle_Text2DComponent_GetMaxWidth(GUID entityID);
	void Eagle_Text2DComponent_SetMaxWidth(GUID entityID, float value);
	void Eagle_Text2DComponent_SetOpacity(GUID entityID, float value);
	float Eagle_Text2DComponent_GetOpacity(GUID entityID);
	void Eagle_Text2DComponent_SetEffects(GUID entityID, const glm::vec4* outlineColor, float outlineWidth, const glm::vec4* glowColor, float glowSize,
		const glm::vec4* shadowColor, const glm::vec2* shadowOffset, float shadowSoftness, bool bOutline, bool bGlow, bool bShadow);
	void Eagle_Text2DComponent_GetEffects(GUID entityID, glm::vec4* outOutlineColor, float* outOutlineWidth, glm::vec4* outGlowColor, float* outGlowSize,
		glm::vec4* outShadowColor, glm::vec2* outShadowOffset, float* outShadowSoftness, bool* outbOutline, bool* outbGlow, bool* outbShadow);
	void Eagle_Text2DComponent_SetIsVisible(GUID entityID, bool value);
	bool Eagle_Text2DComponent_IsVisible(GUID entityID);
	GUID Eagle_Text2DComponent_GetFont(GUID entityID);
	void Eagle_Text2DComponent_SetFont(GUID entityID, GUID assetID);
	void Eagle_Text2DComponent_SetPivotFollowsAnchor(GUID entityID, bool value);
	bool Eagle_Text2DComponent_DoesPivotFollowAnchor(GUID entityID);
	bool Eagle_Text2DComponent_IsHitTestable(GUID entityID);
	void Eagle_Text2DComponent_SetIsHitTestable(GUID entityID, bool value);

	// Image2D Component
	void Eagle_Image2DComponent_SetTexture(GUID entityID, GUID textureID);
	GUID Eagle_Image2DComponent_GetTexture(GUID entityID);
	void Eagle_Image2DComponent_GetTint(GUID entityID, glm::vec3* outValue);
	void Eagle_Image2DComponent_SetTint(GUID entityID, const glm::vec3* value);
	void Eagle_Image2DComponent_GetAnchor(GUID entityID, glm::vec2* outValue);
	void Eagle_Image2DComponent_SetAnchor(GUID entityID, const glm::vec2* value);
	void Eagle_Image2DComponent_GetPivot(GUID entityID, glm::vec2* outValue);
	void Eagle_Image2DComponent_SetPivot(GUID entityID, const glm::vec2* value);
	void Eagle_Image2DComponent_GetOffset(GUID entityID, glm::vec2* outValue);
	void Eagle_Image2DComponent_SetOffset(GUID entityID, const glm::vec2* value);
	void Eagle_Image2DComponent_GetSize(GUID entityID, glm::vec2* outValue);
	void Eagle_Image2DComponent_SetSize(GUID entityID, const glm::vec2* value);
	float Eagle_Image2DComponent_GetRotation(GUID entityID);
	void Eagle_Image2DComponent_SetRotation(GUID entityID, float value);
	void Eagle_Image2DComponent_SetOpacity(GUID entityID, float value);
	float Eagle_Image2DComponent_GetOpacity(GUID entityID);
	void Eagle_Image2DComponent_SetIsVisible(GUID entityID, bool value);
	bool Eagle_Image2DComponent_IsVisible(GUID entityID);
	void Eagle_Image2DComponent_SetPivotFollowsAnchor(GUID entityID, bool value);
	bool Eagle_Image2DComponent_DoesPivotFollowAnchor(GUID entityID);
	bool Eagle_Image2DComponent_IsHitTestable(GUID entityID);
	void Eagle_Image2DComponent_SetIsHitTestable(GUID entityID, bool value);

	// Billboard Component
	void Eagle_BillboardComponent_SetTexture(GUID entityID, GUID textureID);
	GUID Eagle_BillboardComponent_GetTexture(GUID entityID);
	void Eagle_BillboardComponent_SetVisible(GUID entityID, bool value);
	bool Eagle_BillboardComponent_IsVisible(GUID entityID);

	// Sprite component
	void Eagle_SpriteComponent_GetMaterial(GUID entityID, GUID* outAssetID);
	void Eagle_SpriteComponent_SetMaterial(GUID entityID, GUID assetID);
	void Eagle_SpriteComponent_GetAtlasSpriteCoords(GUID entityID, glm::vec2* outValue);
	void Eagle_SpriteComponent_SetAtlasSpriteCoords(GUID entityID, const glm::vec2* value);
	void Eagle_SpriteComponent_GetAtlasSpriteSize(GUID entityID, glm::vec2* outValue);
	void Eagle_SpriteComponent_SetAtlasSpriteSize(GUID entityID, const glm::vec2* value);
	void Eagle_SpriteComponent_GetAtlasSpriteSizeCoef(GUID entityID, glm::vec2* outValue);
	void Eagle_SpriteComponent_SetAtlasSpriteSizeCoef(GUID entityID, const glm::vec2* value);
	bool Eagle_SpriteComponent_GetIsAtlas(GUID entityID);
	void Eagle_SpriteComponent_SetIsAtlas(GUID entityID, bool value);
	void Eagle_SpriteComponent_SetCastsShadows(GUID entityID, bool value);
	bool Eagle_SpriteComponent_DoesCastShadows(GUID entityID);
	void Eagle_SpriteComponent_SetReceivesDecals(GUID entityID, bool value);
	bool Eagle_SpriteComponent_DoesReceiveDecals(GUID entityID);
	void Eagle_SpriteComponent_SetVisible(GUID entityID, bool value);
	bool Eagle_SpriteComponent_IsVisible(GUID entityID);

	// Script Component
	void Eagle_ScriptComponent_SetScript(GUID entityID, void* type);
	MonoReflectionType* Eagle_ScriptComponent_GetScriptType(GUID entityID);
	MonoObject* Eagle_ScriptComponent_GetInstance(GUID entityID);

	// Particle System Component
	void Eagle_ParticleSystemComponent_Spawn(GUID entityID);
	void Eagle_ParticleSystemComponent_Destroy(GUID entityID, bool bForceImmediateRemoval);
	void Eagle_ParticleSystemComponent_SetAsset(GUID entityID, GUID assetGUID);
	GUID Eagle_ParticleSystemComponent_GetAsset(GUID entityID);
	void Eagle_ParticleSystemComponent_DuplicatePose(GUID entityID, uint32_t emitterIndex, GUID compEntityID);

	// Scene Sequence Component
	void Eagle_SceneSequenceComponent_Play(GUID entityID);
	void Eagle_SceneSequenceComponent_Pause(GUID entityID);
	void Eagle_SceneSequenceComponent_Stop(GUID entityID);
	bool Eagle_SceneSequenceComponent_IsPlaying(GUID entityID);
	void Eagle_SceneSequenceComponent_SetTime(GUID entityID, float time);
	float Eagle_SceneSequenceComponent_GetTime(GUID entityID);
	float Eagle_SceneSequenceComponent_GetDuration(GUID entityID);
	void Eagle_SceneSequenceComponent_SetPlayRate(GUID entityID, float rate);
	float Eagle_SceneSequenceComponent_GetPlayRate(GUID entityID);
	void Eagle_SceneSequenceComponent_SetDriveCamera(GUID entityID, bool value);
	bool Eagle_SceneSequenceComponent_GetDriveCamera(GUID entityID);
	void Eagle_SceneSequenceComponent_SetAsset(GUID entityID, GUID assetID);
	GUID Eagle_SceneSequenceComponent_GetAsset(GUID entityID);

	// Decal Component
	void Eagle_DecalComponent_SetMaterial(GUID entityID, GUID assetID);
	GUID Eagle_DecalComponent_GetMaterial(GUID entityID);
	void Eagle_DecalComponent_SetAdjustAspectRatioEnabled(GUID entityID, bool value);
	bool Eagle_DecalComponent_IsAdjustAspectRatioEnabled(GUID entityID);
	void Eagle_DecalComponent_SetSortPriority(GUID entityID, uint32_t value);
	uint32_t Eagle_DecalComponent_GetSortPriority(GUID entityID);
	void Eagle_DecalComponent_SetVisible(GUID entityID, bool value);
	bool Eagle_DecalComponent_IsVisible(GUID entityID);

	// NavigationMeshComponent
	bool Eagle_NavigationMeshComponent_Build(GUID entityID);
	void Eagle_NavigationMeshComponent_SetCrowdSettings(GUID entityID, const AINavigation::CrowdSettings* settings);
	void Eagle_NavigationMeshComponent_GetCrowdSettings(GUID entityID, AINavigation::CrowdSettings* settings);
	void Eagle_NavigationMeshComponent_SetSettings(GUID entityID, const AINavigation::MeshSettings* settings);
	void Eagle_NavigationMeshComponent_GetSettings(GUID entityID, AINavigation::MeshSettings* settings);
	void Eagle_NavigationMeshComponent_SetAutoRebuild(GUID entityID, bool value);
	bool Eagle_NavigationMeshComponent_GetAutoRebuild(GUID entityID);
	bool Eagle_NavigationMeshComponent_SetAgentTypeID(GUID entityID, uint32_t agentTypeID);
	uint32_t Eagle_NavigationMeshComponent_GetAgentTypeID(GUID entityID);
	bool Eagle_NavigationMeshComponent_IsActive(GUID entityID);

	// NavigationCrowdAgentComponent
	void Eagle_NavigationCrowdAgentComponent_TeleportAgent(GUID entityID, const glm::vec3* location);
	bool Eagle_NavigationCrowdAgentComponent_SetMoveTarget(GUID entityID, const glm::vec3* location, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	void Eagle_NavigationCrowdAgentComponent_ResetMoveTarget(GUID entityID);
	bool Eagle_NavigationCrowdAgentComponent_IsValid(GUID entityID);
	void Eagle_NavigationCrowdAgentComponent_SetSettings(GUID entityID, const AINavigation::AgentSettings* settings);
	void Eagle_NavigationCrowdAgentComponent_GetSettings(GUID entityID, AINavigation::AgentSettings* settings);
	bool Eagle_NavigationCrowdAgentComponent_GetLocation(GUID entityID, glm::vec3* location);
	bool Eagle_NavigationCrowdAgentComponent_GetVelocity(GUID entityID, glm::vec3* velocity);
	bool Eagle_NavigationCrowdAgentComponent_GetDesiredVelocity(GUID entityID, glm::vec3* velocity);
	bool Eagle_NavigationCrowdAgentComponent_IsDrivenByRootMotion(GUID entityID);
	void Eagle_NavigationCrowdAgentComponent_SetFaceMovementDirection(GUID entityID, bool value);
	bool Eagle_NavigationCrowdAgentComponent_GetFaceMovementDirection(GUID entityID);
	void Eagle_NavigationCrowdAgentComponent_SetTurnRate(GUID entityID, float value);
	float Eagle_NavigationCrowdAgentComponent_GetTurnRate(GUID entityID);
	MoveRequestState Eagle_NavigationCrowdAgentComponent_GetTargetState(GUID entityID);
	bool Eagle_NavigationCrowdAgentComponent_SetAgentTypeID(GUID entityID, uint32_t agentTypeID);
	uint32_t Eagle_NavigationCrowdAgentComponent_GetAgentTypeID(GUID entityID);
	uint32_t Eagle_NavigationCrowdAgentComponent_GetNavMeshAgentType(GUID entityID);
	bool Eagle_NavigationCrowdAgentComponent_GetCurrentArea(GUID entityID, uint32_t* outAreaID);

	// NavigationAreaVolumeComponent
	void Eagle_NavigationAreaVolumeComponent_SetAreaID(GUID entityID, uint32_t areaID);
	uint32_t Eagle_NavigationAreaVolumeComponent_GetAreaID(GUID entityID);
	void Eagle_NavigationAreaVolumeComponent_SetHalfExtents(GUID entityID, const glm::vec3* halfExtents);
	void Eagle_NavigationAreaVolumeComponent_GetHalfExtents(GUID entityID, glm::vec3* outHalfExtents);
	void Eagle_NavigationAreaVolumeComponent_SetAffectsAllAgentTypes(GUID entityID, bool bAll);
	bool Eagle_NavigationAreaVolumeComponent_AffectsAllAgentTypes(GUID entityID);
	void Eagle_NavigationAreaVolumeComponent_SetAgentTypeIDs(GUID entityID, MonoArray* agentTypeIDs);
	MonoArray* Eagle_NavigationAreaVolumeComponent_GetAgentTypeIDs(GUID entityID);

	// AIPerceptionComponent
	void Eagle_AIPerceptionComponent_GetSettings(GUID entityID, AIPerception::Settings* outSettings);
	void Eagle_AIPerceptionComponent_SetSettings(GUID entityID, const AIPerception::Settings* settings);
	MonoString* Eagle_AIPerceptionComponent_GetEyeBone(GUID entityID);
	void Eagle_AIPerceptionComponent_SetEyeBone(GUID entityID, MonoString* bone);
	MonoArray* Eagle_AIPerceptionComponent_GetKnownTargets(GUID entityID);
	bool Eagle_AIPerceptionComponent_IsSeen(GUID entityID, GUID targetID);
	bool Eagle_AIPerceptionComponent_IsKnown(GUID entityID, GUID targetID, uint32_t senses);
	bool Eagle_AIPerceptionComponent_GetLastKnownLocation(GUID entityID, GUID targetID, glm::vec3* outLocation);
	bool Eagle_AIPerceptionComponent_GetStimulus(GUID entityID, GUID targetID, uint32_t sense, bool* outSensed, glm::vec3* outLocation, float* outStrength, float* outAge);
	bool Eagle_AIPerceptionComponent_Forget(GUID entityID, GUID targetID);
	void Eagle_AIPerceptionComponent_ForgetAll(GUID entityID);

	// AIPerceptionSourceComponent
	void Eagle_AIPerceptionSourceComponent_GetSettings(GUID entityID, AIPerception::SourceSettings* outSettings);
	void Eagle_AIPerceptionSourceComponent_SetSettings(GUID entityID, const AIPerception::SourceSettings* settings);

	// AIPerception
	void Eagle_AIPerception_ReportNoise(const glm::vec3* location, float loudness, GUID instigatorID);
	void Eagle_AIPerception_ReportDamage(GUID victimID, GUID instigatorID, float amount, const glm::vec3* cameFrom, bool bCameFrom);

	// Renderer
	uint64_t Eagle_Renderer_GetFrameNumber();
	void Eagle_Renderer_GetGPUInfo(MonoString** vendor, MonoString** device, MonoString** driverVersion, MonoString** apiVersion, uint64_t* deviceVRAM, float* maxAnisotropy,
		bool* bTextureCompressionASTC_LDR, bool* bTextureCompressionETC2, bool* bTextureCompressionBC);
	void Eagle_Renderer_GetVRAMUsage(uint64_t* outUsed, uint64_t* outBudget, uint64_t* outTotal, bool* outbEstimated);
	void Eagle_Renderer_SetFogSettings(const glm::vec3* color, float minDistance, float maxDistance, float density, FogEquation equation, bool bEnabled);
	void Eagle_Renderer_GetFogSettings(glm::vec3* outcolor, float* outMinDistance, float* outMaxDistance, float* outDensity, FogEquation* outEquation, bool* outbEnabled);
	void Eagle_Renderer_SetBloomSettings(GUID dirt, float threashold, float intensity, float dirtIntensity, float knee, bool bEnabled);
	void Eagle_Renderer_GetBloomSettings(GUID* outDirtTexture, float* outThreashold, float* outIntensity, float* outDirtIntensity, float* outKnee, bool* outbEnabled);
	void Eagle_Renderer_SetSSAOSettings(uint32_t samples, float radius, float bias);
	void Eagle_Renderer_GetSSAOSettings(uint32_t* outSamples, float* outRadius, float* outBias);
	void Eagle_Renderer_SetGTAOSettings(uint32_t samples, uint32_t stepsPerSample, float radius, float fallollRange, bool bGenerateBentNormals, bool bHalfRes);
	void Eagle_Renderer_GetGTAOSettings(uint32_t* outSamples, uint32_t* outStepsPerSample, float* outRadius, float* outFalloffRange, bool* outGenerateBentNormals, bool* outHalfRes);
	void Eagle_Renderer_SetMSAASettings(MSAASamples samples, float edgeThreshold);
	void Eagle_Renderer_GetMSAASettings(MSAASamples* outSamples, float* outEdgeThreshold);
	void Eagle_Renderer_SetDepthPrepassSettings(bool bEnable, bool bIncludeMasked);
	void Eagle_Renderer_GetDepthPrepassSettings(bool* outEnable, bool* outIncludeMasked);
	void Eagle_Renderer_SetPhotoLinearTonemappingSettings(float sensitivity, float exposureTime, float fStop);
	void Eagle_Renderer_GetPhotoLinearTonemappingSettings(float* outSensitivity, float* outExposureTime, float* outfStop);
	void Eagle_Renderer_SetFilmicTonemappingSettings(float whitePoint);
	void Eagle_Renderer_GetFilmicTonemappingSettings(float* outWhitePoint);
	void Eagle_Renderer_SetAgXTonemappingSettings(const glm::vec3& slope, const glm::vec3& power, const glm::vec3& offset, float saturation);
	void Eagle_Renderer_GetAgXTonemappingSettings(glm::vec3* slope, glm::vec3* power, glm::vec3* offset, float* saturation);
	float Eagle_Renderer_GetGamma();
	void Eagle_Renderer_SetGamma(float value);
	float Eagle_Renderer_GetExposure();
	void Eagle_Renderer_SetExposure(float value);
	float Eagle_Renderer_GetBlackOut();
	void Eagle_Renderer_SetBlackOut(float value);
	float Eagle_Renderer_GetLineWidth();
	void Eagle_Renderer_SetLineWidth(float value);
	TonemappingMethod Eagle_Renderer_GetTonemappingMethod();
	void Eagle_Renderer_SetTonemappingMethod(TonemappingMethod value);
	AmbientOcclusion Eagle_Renderer_GetAO();
	void Eagle_Renderer_SetAO(AmbientOcclusion value);
	void Eagle_Renderer_SetVSyncEnabled(bool value);
	bool Eagle_Renderer_GetVSyncEnabled();
	void Eagle_Renderer_SetPCSSEnabled(bool value);
	bool Eagle_Renderer_GetPCSSEnabled();
	void Eagle_Renderer_SetCSMSmoothTransitionEnabled(bool value);
	bool Eagle_Renderer_GetCSMSmoothTransitionEnabled();
	void Eagle_Renderer_SetVisualizeCascades(bool value);
	bool Eagle_Renderer_GetVisualizeCascades();
	void Eagle_Renderer_SetVisualizeLightTiles(bool value);
	bool Eagle_Renderer_GetVisualizeLightTiles();
	void Eagle_Renderer_SetTransparencyLayers(uint32_t value);
	uint32_t Eagle_Renderer_GetTransparencyLayers();
	AAMethod Eagle_Renderer_GetAAMethod();
	void Eagle_Renderer_SetAAMethod(AAMethod value);
	bool Eagle_Renderer_IsGeometricSpecularAAEnabled();
	void Eagle_Renderer_SetGeometicSpecularAAEnabled(bool bEnabled);
	float Eagle_Renderer_GetLODDistanceScale();
	void Eagle_Renderer_SetLODDistanceScale(float value);
	bool Eagle_Renderer_IsOcclusionCullingEnabled();
	void Eagle_Renderer_SetOcclusionCullingEnabled(bool bEnabled);
	bool Eagle_Renderer_IsDitheringEnabled();
	void Eagle_Renderer_SetDitheringEnabled(bool bEnabled);
	void Eagle_Renderer_SetVolumetricLightsSettings(const glm::vec3* albedo, float anisotropy, float density, uint32_t samples, float maxScatteringDist, float fogSpeed, float fogScale, const glm::vec3* windDirection, bool bFogEnable, VolumetricLightsSettings::Resolution resolution, bool bEnable);
	void Eagle_Renderer_GetVolumetricLightsSettings(glm::vec3* albedo, float* anisotropy, float* density, uint32_t* outSamples, float* outMaxScatteringDist, float* fogSpeed, float* fogScale, glm::vec3* windDirection, bool* bFogEnable, VolumetricLightsSettings::Resolution* resolution, bool* bEnable);
	MonoArray* Eagle_Renderer_GetShadowMapsSettings(uint32_t* outPointLightSize, uint32_t* outSpotLightSize, uint32_t* outRectLightSize, bool* outbUse16BitDepth);
	void Eagle_Renderer_GetScreenSpaceShadowsSettings(uint32_t* samples, uint32_t* hardShadowSamples, uint32_t* fadeOutSamples, float* surfaceThickness, float* bilinearThreshold,
		float* shadowContrast, bool* bIgnoreEdgePixels, bool* bUsePrecisionOffset, bool* bBilinearSamplingOffsetMode, bool* bUseEarlyOut);
	void Eagle_Renderer_GetDepthOfFieldSettings(glm::vec2* apertureShape, float* apertureSize, float* focalLength, float* COCScale, float* maxCOC);
	void Eagle_Renderer_GetMotionBlurSettings(bool* bEnabled, uint32_t* numSamples, float* strength, float* noMotionBlurThreshold, float* lowMotionThreshold, bool* bUseCheapOnLowMotion);
	void Eagle_Renderer_GetAutoExposureSettings(float* minLogLum, float* maxLogLum, float* adaptationSpeed, float* adaptationKey, bool* bEnabled, bool* bHalfResolution);
	void Eagle_Renderer_GetScreenSpaceReflectionsSettings(float* varianceThreshold, float* depthBufferThickness, float* temporalStabilityFactor, float* roughnessThreshold,
		uint32_t* samplesPerQuad, uint32_t* maxTraversalIterations, uint32_t* minTraversalOccupancy, bool* bTemporalVarianceGuidedTracing, bool* bInfiniteMissRayLength, bool* bAdaptiveDepthThickness, bool* bEnabled);
	void Eagle_Renderer_GetLensSettings(bool* bChromaticAberration, bool* bVignette, bool* bFilmGrain, float* chromaticIntensity, float* vignetteIntensity, float* filmGrainScale, float* filmGrainAmount, float* filmGrainSeedUpdateRate);
	void Eagle_Renderer_SetShadowMapsSettings(uint32_t pointLightSize, uint32_t spotLightSize, uint32_t rectLightSize, MonoArray* dirLightSizes, bool bUse16BitDepth);
	void Eagle_Renderer_SetScreenSpaceShadowsSettings(uint32_t samples, uint32_t hardShadowSamples, uint32_t fadeOutSamples, float surfaceThickness, float bilinearThreshold,
		float shadowContrast, bool bIgnoreEdgePixels, bool bUsePrecisionOffset, bool bBilinearSamplingOffsetMode, bool bUseEarlyOut);
	void Eagle_Renderer_SetDepthOfFieldSettings(const glm::vec2* apertureShape, float apertureSize, float focalLength, float COCScale, float maxCOC);
	void Eagle_Renderer_SetMotionBlurSettings(bool bEnabled, uint32_t numSamples, float strength, float noMotionBlurThreshold, float lowMotionThreshold, bool bUseCheapOnLowMotion);
	void Eagle_Renderer_SetAutoExposureSettings(float minLogLum, float maxLogLum, float adaptationSpeed, float adaptationKey, bool bEnabled, bool bHalfResolution);
	void Eagle_Renderer_SetScreenSpaceReflectionsSettings(float varianceThreshold, float depthBufferThickness, float temporalStabilityFactor, float roughnessThreshold,
		uint32_t samplesPerQuad, uint32_t maxTraversalIterations, uint32_t minTraversalOccupancy, bool bTemporalVarianceGuidedTracing, bool bInfiniteMissRayLength, bool bAdaptiveDepthThickness, bool bEnabled);
	void Eagle_Renderer_SetLensSettings(bool bChromaticAberration, bool bVignette, bool bFilmGrain, float chromaticIntensity, float vignetteIntensity, float filmGrainScale, float filmGrainAmount, float filmGrainSeedUpdateRate);
	void Eagle_Renderer_SetTranslucentShadowsEnabled(bool value);
	bool Eagle_Renderer_GetTranslucentShadowsEnabled();
	void Eagle_Renderer_GetCameraTransform(Transform* outTransform);
	void Eagle_Renderer_GetViewportSize(glm::vec2* outSize);
	void Eagle_Renderer_SetUIScaleSettings(const glm::vec2* referenceResolution, UIScaleMode mode, float matchWidthOrHeight);
	void Eagle_Renderer_GetUIScaleSettings(glm::vec2* outReferenceResolution, UIScaleMode* outMode, float* outMatchWidthOrHeight);
	void Eagle_Renderer_ResetUIScaleSettings();
	float Eagle_Renderer_GetUIScale();
	void Eagle_Renderer_SetObjectPickingEnabled(bool value);
	bool Eagle_Renderer_IsObjectPickingEnabled();
	void Eagle_Renderer_Set2DObjectPickingEnabled(bool value);
	bool Eagle_Renderer_Is2DObjectPickingEnabled();
	void Eagle_Renderer_SetSortOpaqueParticlesEnabled(bool value);
	bool Eagle_Renderer_IsSortOpaqueParticlesEnabled();
	void Eagle_Renderer_SetMaxParticlesBudget(uint32_t value);
	uint32_t Eagle_Renderer_GetMaxParticlesBudget();
	void Eagle_Renderer_SetSkyLightUpdateFrames(uint32_t value);
	uint32_t Eagle_Renderer_GetSkyLightUpdateFrames();
	void Eagle_Renderer_SetSkyLightUpdateInterval(float value);
	float Eagle_Renderer_GetSkyLightUpdateInterval();
	void Eagle_Renderer_SetDebugLinesDepthTestEnabled(bool value);
	bool Eagle_Renderer_IsDebugLinesDepthTestEnabled();


	void Eagle_Renderer_DrawLine(const glm::vec3* startColor, const glm::vec3* endColor, const glm::vec3* start, const glm::vec3* end);
	void Eagle_Renderer_DrawTriangle(const glm::vec3* v0Location, const glm::vec3* v0Color, const glm::vec3* v1Location, const glm::vec3* v1Color, const glm::vec3* v2Location, const glm::vec3* v2Color);
	void Eagle_Renderer_DrawArrow(const glm::vec3* start, const glm::vec3* end, const glm::vec3* up);
	void Eagle_Renderer_DrawAABB(const AABB* aabb, const Transform* transform);
	void Eagle_Renderer_DrawBox(const AABB* aabb, const Transform* transform);
	void Eagle_Renderer_DrawCone(const glm::vec3* location, const glm::quat* rotation, float distance, float angleRad);

	// AgXTonemapping
	void Eagle_AgXTonemapping_GetDefaultLook(glm::vec3* slope, glm::vec3* power, glm::vec3* offset, float* saturation);
	void Eagle_AgXTonemapping_GetGoldenLook(glm::vec3* slope, glm::vec3* power, glm::vec3* offset, float* saturation);
	void Eagle_AgXTonemapping_GetPunchyLook(glm::vec3* slope, glm::vec3* power, glm::vec3* offset, float* saturation);

	// GTAO Quality settings
	void Eagle_GTAO_GetQuality_Low(uint32_t* samples, uint32_t* stepsPerSample, uint32_t* numOfBlurPasses);
	void Eagle_GTAO_GetQuality_Medium(uint32_t* samples, uint32_t* stepsPerSample, uint32_t* numOfBlurPasses);
	void Eagle_GTAO_GetQuality_High(uint32_t* samples, uint32_t* stepsPerSample, uint32_t* numOfBlurPasses);
	void Eagle_GTAO_GetQuality_Ultra(uint32_t* samples, uint32_t* stepsPerSample, uint32_t* numOfBlurPasses);

	// Project
	MonoString* Eagle_Project_GetProjectPath();
	MonoString* Eagle_Project_GetBinariesPath();
	MonoString* Eagle_Project_GetConfigPath();
	MonoString* Eagle_Project_GetContentPath();
	MonoString* Eagle_Project_GetCachePath();
	MonoString* Eagle_Project_GetRendererCachePath();
	MonoString* Eagle_Project_GetSavedPath();

	// SceneLoadRequest
	float Eagle_SceneLoadRequest_GetProgress(uint64_t id);
	int32_t Eagle_SceneLoadRequest_GetState(uint64_t id);
	GUID Eagle_SceneLoadRequest_GetSceneAssetGUID(uint64_t id);
	void Eagle_SceneLoadRequest_Activate(uint64_t id);
	void Eagle_SceneLoadRequest_Cancel(uint64_t id);

	// Scene
	void Eagle_Scene_OpenScene(GUID assetID);
	uint64_t Eagle_Scene_OpenSceneAsync(GUID assetID, bool bActivateWhenReady);
	uint64_t Eagle_Scene_GetActiveSceneLoad();
	void Eagle_Scene_QuitGame();
	void Eagle_Scene_SetPaused(bool bPaused);
	bool Eagle_Scene_IsPaused();
	void Eagle_Scene_SetTimeScale(float timeScale);
	float Eagle_Scene_GetTimeScale();
	MonoObject* Eagle_Scene_GetUIEntityAt(const glm::vec2* positionInViewport);
	MonoObject* Eagle_Scene_GetHoveredUIEntity();
	bool Eagle_Scene_Raycast(const glm::vec3* origin, const glm::vec3* dir, float maxDistance, PhysicsQueryType query, CollisionGroup collisionGroup, MonoArray* monoEntitiesToIgnore, MonoObject** outHitEntity, glm::vec3* outPosition, glm::vec3* outNormal, float* outDistance);
	MonoArray* Eagle_Scene_OverlapBox(const Transform* transform, const glm::vec3* boxHalfSize, PhysicsQueryType query, CollisionGroup collisionGroup, MonoArray* monoEntitiesToIgnore);
	MonoArray* Eagle_Scene_OverlapCapsule(const Transform* transform, float radius, float halfHeight, PhysicsQueryType query, CollisionGroup collisionGroup, MonoArray* monoEntitiesToIgnore);
	MonoArray* Eagle_Scene_OverlapSphere(const Transform* transform, float radius, PhysicsQueryType query, CollisionGroup collisionGroup, MonoArray* monoEntitiesToIgnore);
	MonoArray* Eagle_Scene_SweepBox(const Transform* transform, const glm::vec3* boxHalfSize, const glm::vec3* direction, float distance, PhysicsQueryType query, CollisionGroup collisionGroup, MonoArray* entitiesToIgnore);
	MonoArray* Eagle_Scene_SweepCapsule(const Transform* transform, float radius, float halfHeight, const glm::vec3* direction, float distance, PhysicsQueryType query, CollisionGroup collisionGroup, MonoArray* entitiesToIgnore);
	MonoArray* Eagle_Scene_SweepSphere(const Transform* transform, float radius, const glm::vec3* direction, float distance, PhysicsQueryType query, CollisionGroup collisionGroup, MonoArray* entitiesToIgnore);
	void Eagle_Scene_SetGravity(const glm::vec3* gravity);
	void Eagle_Scene_GetGravity(glm::vec3* gravity);
	MonoArray* Eagle_Scene_GetAllEntitiesWithComponent(void* type);
	GUID Eagle_Scene_SpawnEntity(MonoString* monoName);
	MonoObject* Eagle_Scene_SpawnEntityFromAsset(GUID assetID);
	GUID Eagle_Scene_SpawnParticleSystem(MonoString* monoName, const Transform* transform, GUID assetID, bool bAutoDestroy);

	// Navigation
	MonoArray* Eagle_Navigation_FindStraightPath(uint32_t agentTypeID, const glm::vec3* start, const glm::vec3* end, uint32_t maxPolys, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	MonoArray* Eagle_Navigation_FindSmoothPath(uint32_t agentTypeID, const glm::vec3* start, const glm::vec3* end, uint32_t maxPolys, uint32_t maxSmooth, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	bool Eagle_Navigation_FindDistanceToWall(uint32_t agentTypeID, const glm::vec3* pos, float maxRadius, glm::vec3* outHitPos, glm::vec3* outHitNormal, float* outHitDistance, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	bool Eagle_Navigation_FindRandomPoint(uint32_t agentTypeID, glm::vec3* outRandomPoint);
	bool Eagle_Navigation_FindRandomPointInCircle(uint32_t agentTypeID, const glm::vec3* pos, float radius, glm::vec3* outRandomPoint, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	bool Eagle_Navigation_FindNearestPoint(uint32_t agentTypeID, const glm::vec3* pos, glm::vec3* outNearestPoint, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	bool Eagle_Navigation_IsValidPoint(uint32_t agentTypeID, const glm::vec3* pos, glm::vec3* outNavMeshPoint);
	bool Eagle_Navigation_HasCompletePath(uint32_t agentTypeID, const glm::vec3* from, const glm::vec3* to, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	bool Eagle_Navigation_GetSearchHalfExtents(uint32_t agentTypeID, glm::vec3* outSearchExtents);
	bool Eagle_Navigation_GetSettings(uint32_t agentTypeID, AINavigation::MeshSettings* outSettings);

	// NavAgentType
	uint32_t Eagle_NavAgentType_GetDefaultID();
	uint32_t Eagle_NavAgentType_GetIDByName(MonoString* name);
	bool Eagle_NavAgentType_IsValid(uint32_t agentTypeID);
	MonoString* Eagle_NavAgentType_GetName(uint32_t agentTypeID);
	bool Eagle_NavAgentType_GetInfo(uint32_t agentTypeID, uint32_t* outID, glm::vec3* outDebugColor, float* outRadius, float* outHeight, float* outMaxClimb, float* outMaxSlope);
	uint32_t Eagle_NavAgentType_ResolveAuto(float agentRadius, float agentHeight);
	float Eagle_NavAgentType_GetAreaCost(uint32_t agentTypeID, uint32_t areaID);
	bool Eagle_NavAgentType_IsAreaBlocked(uint32_t agentTypeID, uint32_t areaID);

	// NavArea
	uint32_t Eagle_NavArea_GetIDByName(MonoString* name);
	bool Eagle_NavArea_IsValid(uint32_t areaID);
	MonoString* Eagle_NavArea_GetName(uint32_t areaID);
	bool Eagle_NavArea_GetInfo(uint32_t areaID, uint32_t* outID, float* outCost, glm::vec3* outDebugColor, bool* outBlocked);

	// NavMesh
	bool Eagle_NavMesh_HasNavMesh(uint32_t agentTypeID);
	bool Eagle_NavMesh_SetCrowdMoveTarget(uint32_t agentTypeID, const glm::vec3* target, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	void Eagle_NavMesh_ResetCrowdMoveTarget(uint32_t agentTypeID);
	bool Eagle_NavMesh_GetAreaAt(uint32_t agentTypeID, const glm::vec3* point, uint32_t* outAreaID, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	bool Eagle_NavMesh_IsAreaBlocked(uint32_t agentTypeID, uint32_t areaID);
	void Eagle_NavMesh_SetAreaBlocked(uint32_t agentTypeID, uint32_t areaID, bool bBlocked);
	void Eagle_NavMesh_ResetAreaBlocked(uint32_t agentTypeID, uint32_t areaID);
	void Eagle_NavMesh_ResetAreasBlocked(uint32_t agentTypeID);

	// CrowdNavigation. The crowds of all nav meshes
	bool Eagle_CrowdNavigation_SetMoveTarget(const glm::vec3* target, bool bCustomSearchExtents, const glm::vec3* searchHalfExtents);
	void Eagle_CrowdNavigation_ResetMoveTarget();

	// Log
	void Eagle_Log_Trace(MonoString* message);
	void Eagle_Log_Info(MonoString* message);
	void Eagle_Log_Warn(MonoString* message);
	void Eagle_Log_Error(MonoString* message);
	void Eagle_Log_Critical(MonoString* message);

	// Asset
	bool Eagle_Asset_Get(MonoString* path, AssetType* outType, GUID* outGUID);
	MonoString* Eagle_Asset_GetPath(GUID guid);
	AssetType Eagle_Asset_GetAssetType(GUID guid);

	// AssetTexture2D
	void Eagle_AssetTexture2D_SetAnisotropy(GUID id, float anisotropy);
	float Eagle_AssetTexture2D_GetAnisotropy(GUID id);
	void Eagle_AssetTexture2D_SetFilterMode(GUID id, FilterMode filterMode);
	FilterMode Eagle_AssetTexture2D_GetFilterMode(GUID id);
	void Eagle_AssetTexture2D_SetAddressMode(GUID id, AddressMode addressMode);
	AddressMode Eagle_AssetTexture2D_GetAddressMode(GUID id);
	void Eagle_AssetTexture2D_SetMipsCount(GUID id, uint32_t mipsCount);
	uint32_t Eagle_AssetTexture2D_GetMipsCount(GUID id);
	void Eagle_AssetTexture2D_SetFormat(GUID id, AssetTexture2DFormat value);
	void Eagle_AssetTexture2D_SetIsNormalMap(GUID id, bool value);
	void Eagle_AssetTexture2D_SetCompression(GUID id, TextureCompressor::Quality value);
	AssetTexture2DFormat Eagle_AssetTexture2D_GetFormat(GUID id);
	bool Eagle_AssetTexture2D_IsNormalMap(GUID id);
	TextureCompressor::Quality Eagle_AssetTexture2D_GetCompressionQuality(GUID id);

	// AssetTextureCube
	void Eagle_AssetTextureCube_SetLayerSize(GUID id, uint32_t value);
	void Eagle_AssetTextureCube_SetPrefilterSize(GUID id, uint32_t value);
	bool Eagle_AssetTextureCube_SetFormat(GUID id, AssetTextureCubeFormat value);
	bool Eagle_AssetTextureCube_SetCompressed(GUID id, bool bCompress);
	uint32_t Eagle_AssetTextureCube_GetLayerSize(GUID id);
	uint32_t Eagle_AssetTextureCube_GetPrefilterSize(GUID id);
	AssetTextureCubeFormat Eagle_AssetTextureCube_GetFormat(GUID id);
	bool Eagle_AssetTextureCube_IsCompressed(GUID id);

	// AssetMaterial
	GUID Eagle_AssetMaterial_Create();
	GUID Eagle_AssetMaterial_CreateFromAsset(GUID assetID);
	void Eagle_AssetMaterial_GetMaterial(GUID assetID,
		GUID* outAlbedoTexture, GUID* outMetalnessTexture, GUID* outNormalTexture, GUID* outRoughnessTexture, GUID* outAOTexture, GUID* outEmissiveTexture, GUID* outOpacityTexture, GUID* outOpacityMaskTexture,
		glm::vec3* albedo, float* metalness, float* roughness, float* ao, glm::vec3* emissive, float* opacity, float* opacityMask,
		bool* bUseAlbedoTexture, bool* bUseMetalnessTexture, bool* bUseRoughnessTexture, bool* bUseAOTexture, bool* bUseEmissiveTexture, bool* bUseOpacityTexture, bool* bUseOpacityMaskTexture,
		glm::vec4* outTint, glm::vec3* outEmissiveIntensity, glm::vec2* outTilingFactor, MaterialBlendMode* outBlendMode, bool* bDoubleSided,
		Material::TextureChannel* outMetalnessTextureChannel, Material::TextureChannel* outRoughnessTextureChannel, Material::TextureChannel* outAOTextureChannel,
		Material::TextureChannel* outOpacityTextureChannel, Material::TextureChannel* outOpacityMaskTextureChannel);

	void Eagle_AssetMaterial_SetMaterial(GUID assetID,
		GUID albedoTexture, GUID metalnessTexture, GUID normalTexture, GUID roughnessTexture, GUID aoTexture, GUID emissiveTexture, GUID opacityTexture, GUID opacityMaskTexture,
		const glm::vec3* albedo, float metalness, float roughness, float ao, const glm::vec3* emissive, float opacity, float opacityMask,
		bool bUseAlbedoTexture, bool bUseMetalnessTexture, bool bUseRoughnessTexture, bool bUseAOTexture, bool bUseEmissiveTexture, bool bUseOpacityTexture, bool bUseOpacityMaskTexture,
		const glm::vec4* tint, const glm::vec3* emissiveIntensity, const glm::vec2* tilingFactor, MaterialBlendMode blendMode, bool bDoubleSided,
		Material::TextureChannel metalnessTextureChannel, Material::TextureChannel roughnessTextureChannel, Material::TextureChannel aoTextureChannel,
		Material::TextureChannel opacityTextureChannel, Material::TextureChannel opacityMaskTextureChannel);

	// AssetAudio
	void Eagle_AssetAudio_SetVolume(GUID id, float volume);
	float Eagle_AssetAudio_GetVolume(GUID id);
	void Eagle_AssetAudio_SetPitch(GUID id, float pitch);
	float Eagle_AssetAudio_GetPitch(GUID id);
	void Eagle_AssetAudio_SetPan(GUID id, float pan);
	float Eagle_AssetAudio_GetPan(GUID id);
	void Eagle_AssetAudio_SetSoundGroup(GUID id, GUID soundGroupID);
	GUID Eagle_AssetAudio_GetSoundGroup(GUID id);

	// AssetPhysicsMaterial
	void Eagle_AssetPhysicsMaterial_SetDynamicFriction(GUID assetID, float value);
	void Eagle_AssetPhysicsMaterial_SetBounciness(GUID assetID, float value);
	void Eagle_AssetPhysicsMaterial_SetStaticFriction(GUID assetID, float value);
	float Eagle_AssetPhysicsMaterial_GetStaticFriction(GUID assetID);
	float Eagle_AssetPhysicsMaterial_GetDynamicFriction(GUID assetID);
	float Eagle_AssetPhysicsMaterial_GetBounciness(GUID assetID);
	GUID Eagle_AssetPhysicsMaterial_Create(float staticFriction, float dynamicFriction, float bounciness);
	GUID Eagle_AssetPhysicsMaterial_CreateFromAsset(GUID assetID);

	// AssetSoundGroup
	void Eagle_AssetSoundGroup_Stop(GUID assetID);
	void Eagle_AssetSoundGroup_SetPaused(GUID assetID, bool value);
	void Eagle_AssetSoundGroup_SetVolume(GUID assetID, float value);
	void Eagle_AssetSoundGroup_SetMuted(GUID assetID, bool value);
	void Eagle_AssetSoundGroup_SetPitch(GUID assetID, float value);
	float Eagle_AssetSoundGroup_GetVolume(GUID assetID);
	float Eagle_AssetSoundGroup_GetPitch(GUID assetID);
	bool Eagle_AssetSoundGroup_IsPaused(GUID assetID);
	bool Eagle_AssetSoundGroup_IsMuted(GUID assetID);

	// AssetAnimation
	void Eagle_AssetAnimation_SetRootMotionMode(GUID id, RootMotionMode mode);
	float Eagle_AssetAnimation_GetDuration(GUID id);
	float Eagle_AssetAnimation_GetTicksPerSecond(GUID id);
	void Eagle_AssetAnimation_AddAnimationEvent(GUID id, MonoString* name, float time);
	bool Eagle_AssetAnimation_RemoveAnimationEvent(GUID id, MonoString* name);
	bool Eagle_AssetAnimation_HasAnimationEvent(GUID id, MonoString* name);

	// AssetParticleSystem
	uint32_t Eagle_AssetParticleSystem_GetEmittersCount(GUID assetID);
	void Eagle_AssetParticleSystem_RemoveEmitters(GUID assetID);
	void* Eagle_AssetParticleSystem_SetEmitters_Prepare(GUID assetID, uint32_t count);
	void Eagle_AssetParticleSystem_SetEmitters_Finish(GUID assetID, void* data);
	GUID Eagle_AssetParticleSystem_Create();

	void Eagle_AssetParticleSystem_SetEmitter(void* data, uint32_t index,
		GUID texture, const glm::vec4* colorStart, const glm::vec4* colorEnd, float colorIntensityStart, float colorIntensityEnd, const glm::vec3* velocityMin, const glm::vec3* velocityMax,
		const glm::vec3* velocityCoefStart, const glm::vec3* velocityCoefEnd, ParticleEmitter::VelocitySpaceType velocitySpace, float rotationZStart, float rotationZEnd,
		const glm::vec2* sizeStart, const glm::vec2* sizeEnd, const glm::vec2* colliderSizeRatio, float lifetimeMin, float lifetimeMax,
		float bouncinessMin, float bouncinessMax, MonoString* name, const Transform* relativeTransform, const AABB* visibilityAABB,
		uint32_t loopCount, float loopDuration, uint32_t spawnRate, float fastForwardTo, float radialAcceleration, float tangentialAcceleration,
		float normalVelocityFactor, ParticleEmitter::EmissionShapeType emissionShape, const glm::vec3* sphereRadius, const glm::vec3* boxMin, const glm::vec3* boxMax,
		const glm::vec3* ringRadius, const glm::vec3* ringThickness, GUID meshAsset, ParticleEmitter::CollisionModeType collisionMode, const glm::uvec2* animationImagesNum,
		float animationSpeed, bool bDestroyImmediately, bool bEmit, bool bExplode, bool bApplyGravity, bool bAlphaBlending,
		bool bAdditive, bool bBlendAnimation, bool bFaceDirection);

	MonoString* Eagle_AssetParticleSystem_GetEmitter(GUID assetID, uint32_t index,
		GUID* texture, glm::vec4* colorStart, glm::vec4* colorEnd, float* colorIntensityStart, float* colorIntensityEnd, glm::vec3* velocityMin, glm::vec3* velocityMax,
		glm::vec3* velocityCoefStart, glm::vec3* velocityCoefEnd, ParticleEmitter::VelocitySpaceType* velocitySpace, float* rotationZStart, float* rotationZEnd,
		glm::vec2* sizeStart, glm::vec2* sizeEnd, glm::vec2* colliderSizeRatio, float* lifetimeMin, float* lifetimeMax,
		float* bouncinessMin, float* bouncinessMax, Transform* relativeTransform, AABB* visibilityAABB,
		uint32_t* loopCount, float* loopDuration, uint32_t* spawnRate, float* fastForwardTo, float* radialAcceleration, float* tangentialAcceleration,
		float* normalVelocityFactor, ParticleEmitter::EmissionShapeType* emissionShape, glm::vec3* sphereRadius, glm::vec3* boxMin, glm::vec3* boxMax,
		glm::vec3* ringRadius, glm::vec3* ringThickness, GUID* meshAsset, ParticleEmitter::CollisionModeType* collisionMode, glm::uvec2* animationImagesNum,
		float* animationSpeed, bool* bDestroyImmediately, bool* bEmit, bool* bExplode, bool* bApplyGravity, bool* bAlphaBlending,
		bool* bAdditive, bool* bBlendAnimation, bool* bFaceDirection);

	// AssetBehaviorGraph
	void Eagle_AssetBehaviorGraph_CreateTaskManager(GUID assetID, MonoObject** outTaskManager);

	// ParticleEmitter
	uint32_t Eagle_ParticleEmitter_GetMaxSpawnRate();

	// Math
	glm::vec3 Eagle_Math_GetForwardVector(const Rotator* rotator);
	glm::vec3 Eagle_Math_GetUpVector(const Rotator* rotator);
	glm::vec3 Eagle_Math_GetRightVector(const Rotator* rotator);
	float Eagle_Math_CalculateDirection(const glm::vec3* velocity, const Rotator* rotator);
	glm::quat Eagle_Math_SlerpQuat(const glm::quat* x, const glm::quat* y, float alpha);
	glm::quat Eagle_Math_LookAt(const glm::vec3* dir);
	glm::quat Eagle_Math_LookAtY(const glm::vec3* dir);
	glm::quat Eagle_Math_UpAt(const glm::vec3* dir);
	glm::vec3 Eagle_Math_GetDirectionToPixel(const glm::vec2* pixelCoord);

	// Quat
	glm::quat Eagle_Quat_Mul(const glm::quat& left, const glm::quat& right);
	glm::vec3 Eagle_Quat_EulerAngles(const glm::quat* q);
	glm::quat Eagle_Quat_FromEulerAngles(const glm::vec3* rads);
}
