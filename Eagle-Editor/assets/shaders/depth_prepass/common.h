// Options:
// - EG_OUTPUT_NORMALS. Writes packed geometry normals to .xy of the first color attachment
// - EG_ALPHA_TO_COVERAGE. Alpha tested fragments output their opacity in alpha (for alpha-to-coverage) instead of being discarded. Requires EG_OUTPUT_NORMALS
//
// Defined by the shader of the geometry type, before including this:
// - EG_BACKFACE_FLIP_NORMAL. Back faces output flipped normals
// - EG_INHERIT_GBUFFER_NORMALS. For the geometry that doesn't write the GBuffer normals (for example, unlit texts, billboards, and particles).
//   The normals of its pixels are whatever is behind it. The MSAA resolve compares these normals with the GBuffer ones, so they're inherited from the GBuffer.
//   As a result, only their depth defines their edges

#ifndef EG_DEPTH_PREPASS_COMMON
#define EG_DEPTH_PREPASS_COMMON

#extension GL_EXT_nonuniform_qualifier : enable

#include "defines.h"
#include "utils.h"

#ifdef EG_OUTPUT_NORMALS
layout(location = 0) out vec4 outGeometryNormals;

#ifdef EG_INHERIT_GBUFFER_NORMALS
layout(set = 10, binding = 0) uniform sampler2D g_GBufferNormals;
#endif

#elif defined(EG_ALPHA_TO_COVERAGE)
#error "Alpha-to-coverage requires EG_OUTPUT_NORMALS because the opacity is output to the alpha of the first color attachment"
#endif

float g_Opacity = 1.f;

void AlphaTest(float opacity, float threshold)
{
#ifdef EG_ALPHA_TO_COVERAGE
	g_Opacity = min(g_Opacity, opacity < threshold ? opacity : 1.f);
#else
	if (opacity < threshold)
		discard;
#endif
}

// Must be called after the alpha tests
#ifdef EG_INHERIT_GBUFFER_NORMALS
void OutputNormals()
{
#ifdef EG_OUTPUT_NORMALS
	const vec2 packedGeometryNormal = texelFetch(g_GBufferNormals, ivec2(gl_FragCoord.xy), 0).xy;
	outGeometryNormals = vec4(packedGeometryNormal, 0.f, g_Opacity);
#endif
}
#else
void OutputNormals(vec3 geometryNormal)
{
#ifdef EG_OUTPUT_NORMALS
#ifdef EG_BACKFACE_FLIP_NORMAL
	const vec3 geomNormal = gl_FrontFacing ? geometryNormal : -geometryNormal;
#else
	const vec3 geomNormal = geometryNormal;
#endif
	outGeometryNormals = vec4(EncodeNormal(normalize(geomNormal)), 0.f, g_Opacity);
#endif
}
#endif

#endif
