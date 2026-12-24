#ifndef EG_PBR_UTILS
#define EG_PBR_UTILS

#include "defines.h"

#define BRDF_DIFFUSE_MODEL_LAMBERT 0
#define BRDF_DIFFUSE_MODEL_BURLEY 1

#define BRDF_DIFFUSE_MODEL BRDF_DIFFUSE_MODEL_BURLEY

float pow5(float x)
{
	const float x2 = x * x;
	return x2 * x2 * x;
}

float RoughnessToAlpha(float roughness)
{
	return roughness * roughness;
}

// Trowbridge-Reitz GGX normal distribution function
// moving_frostbite_to_pbr_v32: page 12
float DistributionGGX(vec3 N, vec3 H, float roughness)
{
	const float a = RoughnessToAlpha(roughness);
	const float a2 = a * a;
	
	const float NdotH = clamp(dot(N, H), 0.0, 1.0);

	const float f = (NdotH * a2 - NdotH) * NdotH + 1;
	return a2 / max(f * f * EG_PI, FLT_EPSILON);
}

float GeometrySchlickGGX(float cosTheta, float k)
{
	float denom = cosTheta * (1.f - k) + k;
	return cosTheta / max(denom, EG_FLT_SMALL);
}

float GeometryFunction(float NdotV, float NdotL, float roughness)
{
#if 1 // Height corrected
	const float a = RoughnessToAlpha(roughness);
	const float a2 = a * a;

	const float ggx1 = NdotL * sqrt(a2 + ((1.0f - a2) * NdotV * NdotV));
	const float ggx2 = NdotV * sqrt(a2 + ((1.0f - a2) * NdotL * NdotL));
	return 0.5 / max(ggx1 + ggx2, FLT_EPSILON);
#else
	float k = (roughness + 1.f);
	k = (k * k) / 8.f;
	
	const float ggx1 = GeometrySchlickGGX(NdotV, k);
	const float ggx2 = GeometrySchlickGGX(NdotL, k);
	const float denominator = 4.f * NdotV * NdotL;

	return (ggx1 * ggx2) / max(denominator, FLT_EPSILON);
#endif
}

float FresnelSchlick(float F0, float F90, float cosTheta)
{
	return F0 + (F90 - F0) * pow5(clamp(1.f - cosTheta, 0.f, 1.f));
}

vec3 FresnelSchlick(vec3 F0, float cosTheta)
{
	return F0 + (1.f - F0) * pow5(clamp(1.f - cosTheta, 0.f, 1.f));
}

vec3 FresnelSchlickRoughness(vec3 F0, float cosTheta, float roughness)
{
	return F0 + (max(vec3(1.f - roughness), F0) - F0) * pow5(clamp(1.f - cosTheta, 0.f, 1.f));
}

vec3 ImportanceSampleGGX(vec2 Xi, vec3 N, float roughness)
{
	const float a = roughness * roughness;
	
	const float phi = 2.0 * EG_PI * Xi.x;
	const float cosTheta = sqrt((1.0 - Xi.y) / (1.0 + (a * a - 1.0) * Xi.y));
	const float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
	
	// from spherical coordinates to cartesian coordinates
	vec3 H;
	H.x = cos(phi) * sinTheta;
	H.y = sin(phi) * sinTheta;
	H.z = cosTheta;
	
	// from tangent-space vector to world-space sample vector
	const vec3 up = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
	const vec3 tangent = normalize(cross(up, N));
	const vec3 bitangent = normalize(cross(N, tangent));
	
	const vec3 sampleVec = tangent * H.x + bitangent * H.y + N * H.z;
	return normalize(sampleVec);
}

float RadicalInverse_VdC(uint bits)
{
	bits = (bits << 16u) | (bits >> 16u);
	bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
	bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
	bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
	bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
	return float(bits) * 2.3283064365386963e-10; // / 0x100000000
}

vec2 Hammersley(uint i, uint N)
{
	return vec2(float(i) / float(N), RadicalInverse_VdC(i));
}

vec3 BRDF_Diffuse_Lambert(vec3 albedo)
{
	return albedo * EG_INV_PI;
}

vec3 BRDF_Diffuse_Burley(vec3 albedo, float roughness, float VdotH, float NdotL, float NdotV)
{
	float F90 = 0.5f + 2.0f * roughness * VdotH * VdotH;
	float lightScatter = FresnelSchlick(1.0, F90, NdotL);
	float viewScatter = FresnelSchlick(1.0, F90, NdotV);
	return albedo * (lightScatter * viewScatter * EG_INV_PI);
}

vec3 BRDF_Diffuse(vec3 albedo, float roughness, float VdotH, float NdotL, float NdotV)
{
#if BRDF_DIFFUSE_MODEL == BRDF_DIFFUSE_MODEL_LAMBERT
	return BRDF_Diffuse_Lambert(albedo);
#else
	return BRDF_Diffuse_Burley(albedo, roughness, VdotH, NdotL, NdotV);
#endif
}

vec3 EvaluatePBR(vec3 albedo, vec3 incoming, vec3 V, vec3 N, vec3 F0, float metallness, float roughness, vec3 lightColor, float lightIntensity)
{
	const vec3 L = incoming;
	const vec3 H = normalize(L + V);
	
	const vec3 radiance = lightIntensity * lightColor;
	
	const float VdotH = clamp(dot(V, H), 0.0, 1.0);
	const float NdotV = clamp(dot(N, V), 0.0, 1.0);
	const float NdotL = clamp(dot(N, L), 0.0, 1.0);
	
	const vec3 F = FresnelSchlick(F0, VdotH);
	const float NDF = DistributionGGX(N, H, roughness);
	const float G = GeometryFunction(NdotV, NdotL, roughness);

	const vec3 specularBRDF = NDF * G * F;
	const vec3 diffuseBRDF = BRDF_Diffuse(albedo, roughness, VdotH, NdotL, NdotV);

	const vec3 kS = F;
	vec3 kD = vec3(1.f) - kS;
	kD *= (1.f - metallness);

	return (kD * diffuseBRDF + specularBRDF) * radiance * NdotL;
}

// https://github.com/selfshadow/ltc_code/blob/master/webgl/shaders/ltc/ltc_quad.fs
vec3 LTC_IntegrateEdgeVec(vec3 v1, vec3 v2)
{
	const float x = dot(v1, v2);
	const float y = abs(x);

	// Fitted approximation of `theta / sin(theta) / (2 * PI)`, where `theta = acos(y)`
	const float a = 0.8543985f + (0.4965155f + 0.0145206f * y) * y;
	const float b = 3.4175940f + (4.1616724f + y) * y;
	const float v = a / b;

	const float theta_sintheta = (x > 0.f) ? v : 0.5f * inversesqrt(max(1.f - x * x, 1e-7f)) - v;

	return cross(v1, v2) * theta_sintheta;
}

// Integrates the cosine distribution transformed by `Minv` over the rectangle
// https://github.com/selfshadow/ltc_code/blob/master/webgl/shaders/ltc/ltc_quad.fs
// @outDirection. The average direction of the incoming light (in the space transformed by `Minv`)
float LTC_Evaluate(mat3 Minv, vec3 L[4], bool bBehind, sampler2D ltc2, out vec3 outDirection)
{
	const vec3 L0 = normalize(Minv * L[0]);
	const vec3 L1 = normalize(Minv * L[1]);
	const vec3 L2 = normalize(Minv * L[2]);
	const vec3 L3 = normalize(Minv * L[3]);

	const vec3 vsum = LTC_IntegrateEdgeVec(L0, L1) + LTC_IntegrateEdgeVec(L1, L2) + LTC_IntegrateEdgeVec(L2, L3) + LTC_IntegrateEdgeVec(L3, L0);
	const float len = length(vsum);
	float z = vsum.z / max(len, EG_FLT_SMALL);
	if (bBehind)
		z = -z;

	outDirection = (bBehind ? -vsum : vsum) / max(len, EG_FLT_SMALL);

	const vec2 uv = vec2(z * 0.5f + 0.5f, len) * EG_LTC_LUT_SCALE + EG_LTC_LUT_BIAS;
	return len * texture(ltc2, uv).w;
}

float LTC_Evaluate(mat3 Minv, vec3 L[4], bool bBehind, sampler2D ltc2)
{
	vec3 unused;
	return LTC_Evaluate(Minv, L, bBehind, ltc2, unused);
}

vec3 EvaluateRectLightPBR(vec3 albedo, vec3 worldPos, vec3 V, vec3 N, vec3 F0, float metallness, float roughness, vec3 radiance,
	vec3 center, vec3 halfWidth, vec3 halfHeight, bool bTwoSided, sampler2D ltc1, sampler2D ltc2)
{
	const bool bBehind = dot(worldPos - center, cross(halfHeight, halfWidth)) < 0.f;
	if (bBehind && !bTwoSided)
		return vec3(0.f);

	vec3 T1 = V - N * dot(V, N);
	const float T1Length2 = dot(T1, T1);
	if (T1Length2 > EG_FLT_SMALL)
	{
		T1 *= inversesqrt(T1Length2);
	}
	else
	{
		const vec3 up = abs(N.z) < 0.999f ? vec3(0.f, 0.f, 1.f) : vec3(1.f, 0.f, 0.f);
		T1 = normalize(cross(up, N));
	}
	const vec3 T2 = cross(N, T1);
	const mat3 toShadingBasis = transpose(mat3(T1, T2, N));

	const vec3 toCenter = center - worldPos;
	vec3 L[4];
	L[0] = toShadingBasis * (toCenter - halfWidth - halfHeight);
	L[1] = toShadingBasis * (toCenter + halfWidth - halfHeight);
	L[2] = toShadingBasis * (toCenter + halfWidth + halfHeight);
	L[3] = toShadingBasis * (toCenter - halfWidth + halfHeight);

	const float NdotV = clamp(dot(N, V), 0.f, 1.f);
	const vec2 uv = vec2(roughness, sqrt(1.f - NdotV)) * EG_LTC_LUT_SCALE + EG_LTC_LUT_BIAS;
	const vec4 t1 = texture(ltc1, uv);
	const vec4 t2 = texture(ltc2, uv);
	const mat3 Minv = mat3(
		vec3(t1.x, 0.f, t1.y),
		vec3(0.f,  1.f, 0.f),
		vec3(t1.z, 0.f, t1.w)
	);

	// GGX norm & Fresnel are applied separately (Schlick)
	const vec3 specularAlbedo = F0 * t2.x + (1.f - F0) * t2.y;
	const vec3 specular = LTC_Evaluate(Minv, L, bBehind, ltc2) * specularAlbedo;

	// Diffuse
	vec3 lightDir;
	const float formFactor = LTC_Evaluate(mat3(1.f), L, bBehind, ltc2, lightDir);
	const vec3 viewDir = toShadingBasis * V;
	const vec3 H = lightDir + viewDir;
	const float VdotH = clamp(dot(viewDir, H) * inversesqrt(max(dot(H, H), EG_FLT_SMALL)), 0.f, 1.f);
	const float NdotL = clamp(lightDir.z, 0.f, 1.f);
	const vec3 diffuse = formFactor * EG_PI * BRDF_Diffuse(albedo, roughness, VdotH, NdotL, NdotV);

	const vec3 kD = (1.f - specularAlbedo) * (1.f - metallness);

	return (kD * diffuse + specular) * radiance;
}

vec3 EvaluateIBLSpecular(vec3 radiance, vec3 F, vec3 F0, vec2 brdf)
{
	const float E_o = brdf.x + brdf.y;
	const vec3 envSpecBRDFss = F * brdf.x + brdf.y;
	const vec3 multiScatterScale = F0 * (1.0 - E_o) / E_o + vec3(1.0); // Multiple Scattering (for ambient light)
	return radiance * multiScatterScale * envSpecBRDFss;
}

bool IsTracedBySSR(float roughness, float threshold)
{
	return (roughness * roughness) < threshold;
}

vec3 GTAOMultiBounce(vec3 albedo, float ao)
{
	const vec3 a =  2.0404f * albedo - 0.3324f;
	const vec3 b = -4.7951f * albedo + 0.6417f;
	const vec3 c =  2.7552f * albedo + 0.6903f;

	return max(vec3(ao), ((a * ao + b) * ao + c) * ao);
}

#ifdef PBR_EVALUATE_IBL
// @viewDir. fragment to camera
vec3 EvaluateIBL(vec3 albedo, vec3 F0, vec3 normal, vec3 bentNormal, vec3 viewDir, float roughness, float metalness, float maxReflectionLOD, bool bApplySpecular)
{
	const vec3 R = reflect(-viewDir, normal);
	const float NdotV = clamp(dot(normal, viewDir), 0.0, 1.0);

	const vec3 Fr = max(vec3(1.f - roughness), F0) - F0;
	const vec3 F = F0 + Fr * pow5(1.f - NdotV);
	const vec3 kS = F;
	const vec3 kD = (1.0 - kS) * (1.0 - metalness);

	const vec3 ambientDiffuse = kD * albedo * texture(g_IrradianceMap, bentNormal).rgb;

	vec3 ambientSpecular = vec3(0.f);
	if (bApplySpecular)
	{
		const vec3 prefilteredColor = textureLod(g_PrefilterMap, R, roughness * maxReflectionLOD).rgb;
		const vec2 brdf = texture(g_BRDFLUT, vec2(NdotV, roughness)).rg;
		ambientSpecular = EvaluateIBLSpecular(prefilteredColor, F, F0, brdf);
	}

	return ambientDiffuse + ambientSpecular;
}

// @viewDir. fragment to camera
vec3 EvaluateIBL(vec3 albedo, vec3 F0, vec3 normal, vec3 viewDir, float roughness, float metalness, float maxReflectionLOD, bool bApplySpecular)
{
	return EvaluateIBL(albedo, F0, normal, normal, viewDir, roughness, metalness, maxReflectionLOD, bApplySpecular);
}

// @viewDir. fragment to camera
vec3 EvaluateIBL(vec3 albedo, vec3 F0, vec3 normal, vec3 viewDir, float roughness, float metalness, float maxReflectionLOD)
{
	return EvaluateIBL(albedo, F0, normal, viewDir, roughness, metalness, maxReflectionLOD, true);
}
#endif

#endif
