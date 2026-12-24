#pragma once

// Linearly Transformed Cosines (LTC) look-up tables for GGX.
// Both are 64x64 RGBA16F textures, indexed by `uv = (roughness, sqrt(1 - NdotV))`:
//   LTC1: the inverse LTC matrix. RGBA = (m00, m02, m20, m22). The other components are 0, except for m11 = 1
//   LTC2: RG = GGX norm & Fresnel term, B = unused, A = the horizon-clipping factor of a sphere
namespace Eagle::Utils
{
	constexpr uint32_t LTCSize = 64u;

	extern const uint16_t LTC1[LTCSize * LTCSize * 4];
	extern const uint16_t LTC2[LTCSize * LTCSize * 4];
}
