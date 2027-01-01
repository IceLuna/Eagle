#ifndef EG_COMMON_STRUCTURES
#define EG_COMMON_STRUCTURES

#include "defines.h"

#ifdef __cplusplus

using uint = uint32_t;
using mat3 = glm::mat3;
using mat4 = glm::mat4;
using vec2 = glm::vec2;
using vec3 = glm::vec3;
using vec4 = glm::vec4;

#endif

const uint BlendMode_Opaque = 0;
const uint BlendMode_Translucent = 1;
const uint BlendMode_Masked = 2;

const uint IsRawValueMask          = 0x2000;
const uint MaterialIndexMask       = 0x3FFF; // 14 bits per index
const uint TextureChannelIndexMask = 0x3; // 0b11 (two bits)

// Pack 1
const uint AlbedoIndexOffset               = 0;
const uint MetalnessIndexOffset            = 14;
const uint MetalnessTextureChannelOffset   = 28;
const uint RoughnessTextureChannelOffset   = 30;

const uint AlbedoIndexMask                 = MaterialIndexMask       << AlbedoIndexOffset;
const uint MetalnessIndexMask              = MaterialIndexMask       << MetalnessIndexOffset;
const uint MetalnessTextureChannelMask     = TextureChannelIndexMask << MetalnessTextureChannelOffset;
const uint RoughnessTextureChannelMask     = TextureChannelIndexMask << RoughnessTextureChannelOffset;

// Pack 2
const uint NormalIndexOffset               = 0;
const uint RoughnessIndexOffset            = 14;
const uint AOTextureChannelOffset          = 28;
const uint OpacityTextureChannelOffset     = 30;

const uint NormalIndexMask                 = MaterialIndexMask       << NormalIndexOffset;
const uint RoughnessIndexMask              = MaterialIndexMask       << RoughnessIndexOffset;
const uint AOTextureChannelMask            = TextureChannelIndexMask << AOTextureChannelOffset;
const uint OpacityTextureChannelMask       = TextureChannelIndexMask << OpacityTextureChannelOffset;

// Pack 3
const uint AOIndexOffset                   = 0;
const uint EmissiveIndexOffset             = 14;
const uint OpacityMaskTextureChannelOffset = 28;

const uint AOIndexMask                     = MaterialIndexMask       << AOIndexOffset;
const uint EmissiveIndexMask               = MaterialIndexMask       << EmissiveIndexOffset;
const uint OpacityMaskTextureChannelMask   = TextureChannelIndexMask << OpacityMaskTextureChannelOffset;

// Pack 4
const uint OpacityIndexOffset     = 0;
const uint OpacityMaskIndexOffset = 14;
const uint OpacityIndexMask       = MaterialIndexMask << OpacityIndexOffset;
const uint OpacityMaskIndexMask   = MaterialIndexMask << OpacityMaskIndexOffset;

struct CPUMaterial
{
	vec4 TintColor;

	vec3 EmissiveIntensity;
	uint BlendMode; // If space is required, can be packed into free bits since it just needs a couple of them

	vec2 TilingFactor;

	// Packed indices. 16bits for each index.
	// Highest bit of the index is used to indicate that the index points into the buffer of raw values (not textures)
	//
	// [0-13]  bits Albedo Index
	// [14-27] bits Metalness Index
	// [28-29] bits Metalness Texture Channel
	// [30-31] bits Roughness Texture Channel
	uint PackedIndices;

	// [0-13]  bits Normal Index
	// [14-27] bits Roughness Index
	// [28-29] bits AO Texture Channel
	// [30-31] bits Opacity Texture Channel
	uint PackedIndices2;

	// [0-13]  bits AO Index
	// [14-27] bits Emissive Index
	// [28-29] bits Opacity Mask Texture Channel
	// [30-31] bits Unused
	uint PackedIndices3;
	
	// [0-13]  bits Opacity Index
	// [14-27] bits Opacity Mask Index
	// [28-31] bits Unused
	uint PackedIndices4;

	uint Unused1;
	uint Unused2;

#ifdef __cplusplus
	CPUMaterial()
		: TintColor(1.f), EmissiveIntensity(0.f), BlendMode(0), TilingFactor(1.f)
		, PackedIndices(0), PackedIndices2(0), PackedIndices3(0), PackedIndices4(0)
	{
	}
	
	static CPUMaterial Convert(const std::shared_ptr<Eagle::Material>& material, std::vector<float>& rawValues);
#endif
};

struct ShaderMaterial
{
	vec3 Albedo;
	float Metalness;

	vec3 Emissive;
	float Roughness;
	
	vec2 TilingFactor;
	float AO;
	float Opacity;
	float OpacityMask;

	// Normal can only be a texture, so we keep it as an index so that the code can verify if the texture was set. If not, geometry normals will be used
	uint NormalTextureIndex;
	uint BlendMode;
};

struct PointLight
{
	vec3 Position;
	float Radius2; // Sign bit is used as a flag for `bCastsShadows`

	vec3 LightColor;
	float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`

	uint ShadowMapIndex;
	uint ViewProjOffset; // Note: it's invalid to use it on shader side because point light transforms aren't uploaded. Currently, used to fetch it on the CPU side
	float Radius;
	float ShadowNearPlane;

	float SourceRadius;
	float IndirectIntensity;
	uint Padding0;
	uint Padding1;
};

struct DirectionalLight
{
	float CascadePlaneDistances[EG_CASCADES_COUNT];

	vec3 Direction;
	uint ViewProjOffset; // Offset into the transforms buffer

	vec3 LightColor;
	uint Flags;

	vec3 Ambient;
	float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`

	float TanHalfSourceAngle;
	uint Padding0;
	uint Padding1;
	uint Padding2;
};

struct SpotLight
{
	vec3 Position;
	float InnerCutOffCos;

	vec3 Direction;
	float OuterCutOffRadians;

	vec3 LightColor;
	uint ViewProjOffset; // Offset into the transforms buffer

	float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`
	float Distance;
	uint bCastsShadows;
	uint ShadowMapIndex;

	float SourceRadius;
	float ShadowNearPlane;
	uint Padding0;
	uint Padding1;
};

struct RectLight
{
	vec3 Position;
	float BoundingRadius; // Radius of the sphere around `Position`. Used for culling & as the far plane of the shadow map

	vec3 HalfWidth; // `Right vector` * `half of the width`
	float VolumetricFogIntensity; // Sign bit is used as a flag for `bVolumetricLight`

	vec3 HalfHeight; // `Up vector` * `half of the height`
	float Range; // Distance from the closest point

	vec3 LightColor; // `Color` * `Intensity` / `Area`
	uint bTwoSided;

	uint bCastsShadows;
	uint ShadowMapIndex;
	uint ViewProjOffset; // Note: it's invalid to use it on shader side, same as `PointLight::ViewProjOffset`
	float ShadowNearPlane;

	float IndirectIntensity;
	uint Padding0;
	uint Padding1;
	uint Padding2;
};

struct ShadowCullingView
{
	vec4 Planes[6]; // World space. xyz - normal, w - distance
	vec4 Sphere;    // World space. xyz - center, w - radius
	uint Type;      // EG_SHADOW_CULLING_VIEW_*
	uint Padding0;
	uint Padding1;
	uint Padding2;

#ifdef __cplusplus
	static ShadowCullingView FromViewProjection(const glm::mat4& viewProj);
	static ShadowCullingView FromPointLight(const glm::vec3& position, float radius);
#endif
};

#ifndef __cplusplus

uint Material_GetIndex(uint packed, uint mask, uint offset, out bool bRawValue)
{
	uint unpacked = (packed & mask) >> offset;
	bRawValue = (unpacked & IsRawValueMask) != 0;

	return unpacked & (~IsRawValueMask);
}

ShaderMaterial ShaderMaterial_Default()
{
	ShaderMaterial result;
	result.TilingFactor = vec2(1.f);
	result.Albedo = vec3(1, 0, 1);
	result.Metalness = 0.f;
	result.Emissive = vec3(0.f);
	result.Roughness = EG_MIN_ROUGHNESS;
	result.AO = 1.f;
	result.Opacity = 1.f;
	result.OpacityMask = 1.f;
	result.NormalTextureIndex = EG_INVALID_INDEX;
	result.BlendMode = BlendMode_Opaque;
	return result;
}

#endif

#endif
