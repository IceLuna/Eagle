#ifndef EG_TRANSPARENCY_COLOR_PIPELINE_LAYOUT
#define EG_TRANSPARENCY_COLOR_PIPELINE_LAYOUT

#include "defines.h"
#include "common_structures.h"

layout(set = EG_SCENE_SET, binding = EG_BINDING_LIGHT_MATRICES)
readonly buffer LightMatricesBuffer
{
	mat4 g_LightMatrices[];
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_POINT_LIGHTS)
readonly buffer PointLightsBuffer
{
	PointLight g_PointLights[];
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_SPOT_LIGHTS)
readonly buffer SpotLightsBuffer
{
	SpotLight g_SpotLights[];
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_POINT_LIGHT_TILE_BUCKETS)
readonly buffer PointLightsBucketsBuffer
{
	uint g_PointLightsBuckets[];
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_SPOT_LIGHT_TILE_BUCKETS)
readonly buffer SpotLightsBucketsBuffer
{
	uint g_SpotLightsBuckets[];
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_RECT_LIGHTS)
readonly buffer RectLightsBuffer
{
	RectLight g_RectLights[];
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_RECT_LIGHT_TILE_BUCKETS)
readonly buffer RectLightsBucketsBuffer
{
	uint g_RectLightsBuckets[];
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_LIGHTS_COUNT)
uniform LightsCounterBuffer
{
	uint g_PointLightsCount;
	uint g_SpotLightsCount;
	uint g_RectLightsCount;
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_DIRECTIONAL_LIGHT)
readonly buffer DirectionalLightBuffer
{
	DirectionalLight g_DirectionalLight;
};

layout(set = EG_SCENE_SET, binding = EG_BINDING_DIRECTIONAL_LIGHT + 1) uniform samplerCube       g_IrradianceMap;
layout(set = EG_SCENE_SET, binding = EG_BINDING_DIRECTIONAL_LIGHT + 2) uniform samplerCube       g_PrefilterMap;
layout(set = EG_SCENE_SET, binding = EG_BINDING_DIRECTIONAL_LIGHT + 3) uniform sampler2D         g_BRDFLUT;
layout(set = EG_SCENE_SET, binding = EG_BINDING_DIRECTIONAL_LIGHT + 4) uniform sampler3D         g_SmDistribution;
layout(set = EG_SCENE_SET, binding = EG_BINDING_DIRECTIONAL_LIGHT + 5) uniform sampler2DShadow   g_DirShadowMaps[EG_CASCADES_COUNT];
layout(set = EG_SCENE_SET, binding = EG_BINDING_LTC1)                  uniform sampler2D         g_LTC1;
layout(set = EG_SCENE_SET, binding = EG_BINDING_LTC2)                  uniform sampler2D         g_LTC2;
layout(set = 3, binding = 0)                                           uniform samplerCubeShadow g_PointShadowMaps[];
layout(set = 4, binding = 0)                                           uniform sampler2DShadow   g_SpotShadowMaps[];
#ifdef EG_PCSS
layout(set = EG_SCENE_SET, binding = EG_BINDING_DIRECTIONAL_LIGHT + 6) uniform sampler2D         g_DirShadowMapsDepth[EG_CASCADES_COUNT];
layout(set = 7, binding = 0)                                           uniform samplerCube       g_PointShadowMapsDepth[];
layout(set = 8, binding = 0)                                           uniform sampler2D         g_SpotShadowMapsDepth[];
#endif

#endif
