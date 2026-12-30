#ifndef EG_SHADER_DEFINES
#define EG_SHADER_DEFINES

//----------------------------
#define EG_MAX_LIGHT_SHADOW_MAPS 1024 // TODO: Replace with dynamic array and move this to size to C++ so we can resize it if we exceed max number.
#define EG_INVALID_INDEX 0 // Must be 0
#define EG_INVALID_SHADOW_MAP (0xFFFFFFFF)
#define EG_MSDF_PIXEL_RANGE 12.0 // Distance range of font atlases in pixels. Text effects (outlines, glow, ...) can reach half of it outside of glyphs. If changed, increase `Font::AtlasVersion`

#define EG_LIGHT_CULLING_TILE_SIZE 16
#define EG_MAX_LIGHTS_PER_TILE 256
#define EG_LIGHT_BUCKET_SIZE 32
#define EG_LIGHTS_BUCKET_COUNT (EG_MAX_LIGHTS_PER_TILE / EG_LIGHT_BUCKET_SIZE)

#ifndef EG_CASCADES_COUNT
#define EG_CASCADES_COUNT 4 // After changing this, projections need to be adjusted. The same defined in Camera.h
#endif
//----------------------------

#define EG_PERSISTENT_SET 0
#define EG_MAX_SET        1
#define EG_TEXTURES_SET   EG_MAX_SET + 1

#define EG_BINDING_MATERIALS     0
#define EG_BINDING_RAW_MATERIALS 1
#define EG_BINDING_MAX           2

#define EG_BINDING_TEXTURES  0
//----------------------------

#define EG_SCENE_SET 1

#define EG_BINDING_LIGHT_MATRICES                   0
#define EG_BINDING_POINT_LIGHTS                     1
#define EG_BINDING_SPOT_LIGHTS                      2
#define EG_BINDING_POINT_LIGHT_TILE_BUCKETS         3
#define EG_BINDING_SPOT_LIGHT_TILE_BUCKETS          4
#define EG_BINDING_LIGHTS_COUNT                     5
#define EG_BINDING_DIRECTIONAL_LIGHT                6
#define EG_BINDING_ALBEDO_ROUGHNESS_TEXTURE         7
#define EG_BINDING_GEOMETRY_SHADING_NORMALS_TEXTURE 8
#define EG_BINDING_EMISSIVE_TEXTURE                 9
#define EG_BINDING_DEPTH_TEXTURE                    10
#define EG_BINDING_MATERIAL_DATA_TEXTURE            11
#define EG_BINDING_IRRADIANCE_MAP                   12
#define EG_BINDING_PREFILTER_MAP                    13
#define EG_BINDING_BRDF_LUT                         14
#define EG_BINDING_CAMERA_VIEW                      15
#define EG_BINDING_SM_DISTRIBUTION                  16
#define EG_BINDING_SSAO                             17
#define EG_BINDING_BENT_NORMALS                     18
#define EG_BINDING_SCREEN_SPACE_SHADOWS             19
#define EG_BINDING_RECT_LIGHTS                      20
#define EG_BINDING_RECT_LIGHT_TILE_BUCKETS          21
#define EG_BINDING_LTC1                             22
#define EG_BINDING_LTC2                             23
#define EG_BINDING_CSM_SHADOW_MAPS                  24
#define EG_BINDING_CSMC_SHADOW_MAPS                 EG_BINDING_CSM_SHADOW_MAPS + EG_CASCADES_COUNT
#define EG_BINDING_CSM_SHADOW_MAPS_DEPTH            EG_BINDING_CSMC_SHADOW_MAPS + EG_CASCADES_COUNT
#define EG_BINDING_CSMC_SHADOW_MAPS_DEPTH           EG_BINDING_CSM_SHADOW_MAPS_DEPTH + EG_CASCADES_COUNT

#define EG_SM_DISTRIBUTION_TEXTURE_SIZE 16
#define EG_SM_DISTRIBUTION_FILTER_SIZE 8

// Volumetric fog noise
#define EG_FOG_NOISE_TEXTURE_SIZE 64
#define EG_FOG_NOISE_DETAIL_SCALE 2.73f // Frequency of the detail layer relative to the base one
#define EG_FOG_NOISE_DETAIL_SPEED 1.5f  // Speed of the detail layer relative to the base one, so that the shape of the fog evolves as it moves
#define EG_FOG_NOISE_DETAIL_WEIGHT 0.4f

// Linearly Transformed Cosines
#define EG_LTC_LUT_SIZE  64.f
#define EG_LTC_LUT_SCALE ((EG_LTC_LUT_SIZE - 1.f) / EG_LTC_LUT_SIZE)
#define EG_LTC_LUT_BIAS  (0.5f / EG_LTC_LUT_SIZE)

#define EG_PI     3.1415926535
#define EG_INV_PI 0.3183098861
#define EG_2PI (EG_PI * 2.f)
#define EG_HALF_PI (EG_PI * 0.5f)

#define FLT_EPSILON 1.192092896e-07F // smallest such that 1.0+FLT_EPSILON != 1.0
#ifndef FLT_MIN
#define FLT_MIN 1.175494351e-38
#endif
#define FLT_MAX 3.402823466e+38F     // max value
#define EG_FLT_SMALL (1e-6)
#define EG_MIN_ROUGHNESS 0.04f
#define EG_BASE_REFLECTIVITY 0.04f
#define EG_OPACITY_MASK_THRESHOLD 0.5f
#define EG_TEXT_COVERAGE_THRESHOLD 0.5f // Opaque text fragments with a lower glyph coverage are discarded
#define EG_BILLBOARD_OPACITY_THRESHOLD 0.9f // Billboard fragments with a lower opacity are discarded

#define EG_DEFAULT_ROUGHNESS 0.5f
#define EG_DEFAULT_AO 1.f

#define IS_ZERO(x) (abs(x) < FLT_EPSILON)
#define NOT_ZERO(x) (!IS_ZERO(x))

#define IS_ONE(x) (abs(1.f - x) < 1e-3f)
#define NOT_ONE(x) (!IS_ONE(x))

#define IS_EQUAL(x, y) (abs(dot(x - y, x - y)) < 1e-3f)

#define EG_SQUARE(x) ((x) * (x))

#define EG_REVERSED_DEPTH
#ifdef EG_REVERSED_DEPTH
#define EG_DEPTH_NEAR 1.0f
#define EG_DEPTH_FAR 0.0f
#else
#define EG_DEPTH_NEAR 0.0f
#define EG_DEPTH_FAR 1.0f
#endif

#define EG_RECEIVES_DECALS_MASK (1 << 31)
#define EG_CASTS_SHADOWS_MASK (1 << 31)
#define EG_FLAGS_RECEIVES_DECALS_MASK (1 << 0)
#define EG_TEXT_SHADOW_MASK (1 << 31)

#define EG_DIR_LIGHT_CASTS_SHADOWS_MASK (1 << 0)
#define EG_DIR_LIGHT_CASTS_SCREEN_SPACE_SHADOWS_MASK (1 << 1)

// Atmosphere of the procedural sky
#define EG_SKY_PLANET_RADIUS 6371e3f
#define EG_SKY_ATMOSPHERE_RADIUS 6471e3f
#define EG_SKY_CAMERA_RADIUS 6372e3f // Distance from the center of the planet
#define EG_SKY_CLOUDS_RADIUS 6375e3f
#define EG_SKY_RAYLEIGH_SCATTERING 5.5e-6f, 13.0e-6f, 22.4e-6f // RGB
#define EG_SKY_MIE_SCATTERING 21e-6f
#define EG_SKY_RAYLEIGH_HEIGHT 8e3f
#define EG_SKY_MIE_HEIGHT 1.2e3f
#define EG_SKY_OZONE_ABSORPTION 0.65e-6f, 1.881e-6f, 0.085e-6f // RGB
#define EG_SKY_OZONE_HEIGHT 25e3f // Where it's the densest
#define EG_SKY_OZONE_HALF_WIDTH 15e3f // There's no ozone further than that from `EG_SKY_OZONE_HEIGHT`

#define EG_SHADOW_CULLING_VIEW_FRUSTUM 0
#define EG_SHADOW_CULLING_VIEW_POINT_LIGHT 1

#define EG_POINT_LIGHT_FACES 6

#endif
