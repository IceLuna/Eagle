#ifndef EG_LIGHT_UTILS
#define EG_LIGHT_UTILS

#include "common_structures.h"
#include "utils.h"
#include "shadow_maps/shadows_utils.h"
#ifdef EG_PCSS
#include "pcss/pcss.h"
#endif

vec3 CalculatePointLightRadiance(PointLight pointLight, vec3 worldPos, vec3 geometryNormal, vec3 shadingNormal, vec3 albedo, vec3 V, vec3 F0,
    float metalness, float roughness)
{
    const vec3 incoming = pointLight.Position - worldPos;
    const float distance2 = dot(incoming, incoming);
    const bool bCastsShadows = pointLight.Radius2 < 0;
    const float radius2 = abs(pointLight.Radius2);
    if (distance2 > radius2)
    {
        return vec3(0);
    }

    const float attenuation = GetRangeAttenuation(distance2, radius2) / max(distance2, EG_FLT_SMALL);

    if (IS_ZERO(attenuation))
        return vec3(0);

    const vec3 normIncoming = normalize(incoming);
    float visibility = 1.f;
#ifdef EG_TRANSLUCENT_SHADOWS
    vec3 coloredVisibility = vec3(1.f);
#endif
    if (bCastsShadows)
    {
        const uint shadowMapIndex = pointLight.ShadowMapIndex;
        if (shadowMapIndex < EG_MAX_LIGHT_SHADOW_MAPS)
        {
            const float NdotL = clamp(dot(normIncoming, geometryNormal), 0.0, 1.0);

            const vec3 samplePos = GetPointLightSamplePosition(g_CubeShadowMaps[nonuniformEXT(shadowMapIndex)], pointLight, worldPos, geometryNormal, NdotL);
            visibility = PointLight_ShadowCalculation(g_CubeShadowMaps[nonuniformEXT(shadowMapIndex)], pointLight, samplePos, geometryNormal);
#ifdef EG_TRANSLUCENT_SHADOWS
            coloredVisibility = PointLight_ColoredShadowCalculation(g_CubeShadowMapsColored[nonuniformEXT(shadowMapIndex)], pointLight, -incoming, geometryNormal);
#endif
        }
    }

    const vec3 pointLightLo = EvaluatePBR(albedo, normIncoming, V, shadingNormal, F0, metalness, roughness, pointLight.LightColor, attenuation);
#ifdef EG_TRANSLUCENT_SHADOWS
    return pointLightLo * coloredVisibility * visibility;
#else
    return pointLightLo * visibility;
#endif
}

vec3 CalculateSpotLightRadiance(SpotLight spotLight, vec3 worldPos, vec3 geometryNormal, vec3 shadingNormal, vec3 albedo, vec3 V, vec3 F0,
    float metalness, float roughness)
{
    const vec3 incoming = spotLight.Position - worldPos;
    // Check whether the point is within the cone range
    const float projectedDistance = dot(spotLight.Direction, -incoming);
    if (projectedDistance > spotLight.Distance)
        return vec3(0);

    const float distance2 = dot(incoming, incoming);
    const vec3 normIncoming = normalize(incoming);

    //Cutoff
    const float innerCutOffCos = spotLight.InnerCutOffCos;
    const float outerCutOffCos = cos(spotLight.OuterCutOffRadians);
    const float epsilon = max(innerCutOffCos - outerCutOffCos, 1e-4);
    const float theta = clamp(dot(normIncoming, normalize(-spotLight.Direction)), 0.0, 1.0);
    const float cutoffIntensity = clamp((theta - outerCutOffCos) / epsilon, 0.0, 1.0);
    const float attenuation = cutoffIntensity / max(distance2, EG_FLT_SMALL);

    if (IS_ZERO(attenuation))
        return vec3(0);

#ifdef EG_TRANSLUCENT_SHADOWS
    vec3 coloredVisibility = vec3(1.f);
#endif
    float visibility = 1.f;
    if (spotLight.bCastsShadows != 0)
    {
        const uint shadowMapIndex = spotLight.ShadowMapIndex;
        if (shadowMapIndex < EG_MAX_LIGHT_SHADOW_MAPS)
        {
            mat4 lightVP = g_LightMatrices[spotLight.ViewProjOffset];
            const vec3 lightSpacePos = GetSpotLightSpacePosition(g_SpotShadowMaps[nonuniformEXT(shadowMapIndex)], spotLight, lightVP, worldPos, geometryNormal, normIncoming);

            visibility = SpotLight_ShadowCalculation(g_SpotShadowMaps[nonuniformEXT(shadowMapIndex)], spotLight, lightVP, lightSpacePos, geometryNormal);
#ifdef EG_TRANSLUCENT_SHADOWS
            coloredVisibility = SpotLight_ColoredShadowCalculation(g_SpotShadowMapsColored[nonuniformEXT(shadowMapIndex)], spotLight, lightVP, lightSpacePos, geometryNormal);
#endif
        }
    }
    const vec3 spotLightLo = EvaluatePBR(albedo, normIncoming, V, shadingNormal, F0, metalness, roughness, spotLight.LightColor, attenuation);
#ifdef EG_TRANSLUCENT_SHADOWS
    return spotLightLo * coloredVisibility * visibility;
#else
    return spotLightLo * visibility;
#endif
}

vec3 CalculateRectLightRadiance(RectLight rectLight, vec3 worldPos, vec3 geometryNormal, vec3 shadingNormal, vec3 albedo, vec3 V, vec3 F0,
    float metalness, float roughness)
{
    vec3 closestPoint;
    const float attenuation = RectLight_GetRangeAttenuation(rectLight, worldPos, closestPoint);
    if (IS_ZERO(attenuation))
        return vec3(0);

    float visibility = 1.f;
#ifdef EG_TRANSLUCENT_SHADOWS
    vec3 coloredVisibility = vec3(1.f);
#endif
    if (rectLight.bCastsShadows != 0)
    {
        const uint shadowMapIndex = rectLight.ShadowMapIndex;
        if (shadowMapIndex < EG_MAX_LIGHT_SHADOW_MAPS)
        {
            // The shadow map is rendered from the center of the light
            const vec3 incoming = rectLight.Position - worldPos;
            const float NdotL = dot(normalize(incoming), geometryNormal);

            const vec3 samplePos = GetRectLightSamplePosition(g_CubeShadowMaps[nonuniformEXT(shadowMapIndex)], rectLight, worldPos, geometryNormal, NdotL);
            visibility = RectLight_ShadowCalculation(g_CubeShadowMaps[nonuniformEXT(shadowMapIndex)], rectLight, samplePos, geometryNormal);
#ifdef EG_TRANSLUCENT_SHADOWS
            coloredVisibility = RectLight_ColoredShadowCalculation(g_CubeShadowMapsColored[nonuniformEXT(shadowMapIndex)], rectLight, -incoming, geometryNormal);
#endif
        }
    }

    const vec3 rectLightLo = EvaluateRectLightPBR(albedo, worldPos, V, shadingNormal, F0, metalness, roughness, rectLight.LightColor * attenuation,
        rectLight.Position, rectLight.HalfWidth, rectLight.HalfHeight, rectLight.bTwoSided != 0, g_LTC1, g_LTC2);
#ifdef EG_TRANSLUCENT_SHADOWS
    return rectLightLo * coloredVisibility * visibility;
#else
    return rectLightLo * visibility;
#endif
}

// Fake bounced light. It's unshadowed and comes from everywhere, so it only fades out with the distance.
vec3 CalculatePointLightIndirect(PointLight pointLight, vec3 worldPos)
{
    const vec3 incoming = pointLight.Position - worldPos;
    return pointLight.LightColor * pointLight.IndirectIntensity * GetRangeAttenuation(dot(incoming, incoming), abs(pointLight.Radius2));
}

vec3 CalculateRectLightIndirect(RectLight rectLight, vec3 worldPos)
{
    vec3 closestPoint;
    return rectLight.LightColor * rectLight.IndirectIntensity * RectLight_GetRangeAttenuation(rectLight, worldPos, closestPoint);
}

vec3 CalculateDirectionalLightRadiance(DirectionalLight light, vec3 worldPos, vec3 geometryNormal, vec3 shadingNormal, vec3 albedo, vec3 V, vec3 F0,
    float metalness, float roughness, mat4 view, float csmOverlap
#ifdef EG_ENABLE_CSM_VISUALIZATION
    , inout vec3 cascadeVisualizationColor
#endif
)
{
    const float cascadeDepth = abs((view * vec4(worldPos, 1.0)).z);
    int layer = GetCascadeIndex(light, cascadeDepth);

    const vec3 incoming = normalize(-light.Direction);
    float visibility = 1.f;
#ifdef EG_TRANSLUCENT_SHADOWS
    vec3 coloredVisibility = vec3(1.f);
#endif
    if (layer != -1)
    {
#ifdef EG_ENABLE_CSM_VISUALIZATION
        const vec3 cascadeColors[EG_CASCADES_COUNT] = vec3[]
        (
            vec3(1, 0, 0),
            vec3(0, 1, 0),
            vec3(0, 0, 1),
            vec3(1, 0, 1)
            );
        cascadeVisualizationColor = cascadeColors[layer];
#endif // EG_ENABLE_CSM_VISUALIZATION
        if ((light.Flags & EG_DIR_LIGHT_CASTS_SHADOWS_MASK) != 0)
        {
            const mat4 viewProj = g_LightMatrices[light.ViewProjOffset + layer];

            const vec3 lightSpacePos = GetDirectionalLightSamplePosition(g_DirShadowMaps[nonuniformEXT(layer)], viewProj, worldPos, geometryNormal, incoming);
            visibility = DirLight_ShadowCalculation(g_DirShadowMaps[nonuniformEXT(layer)], light, viewProj, lightSpacePos, geometryNormal, layer);
#ifdef EG_TRANSLUCENT_SHADOWS
            coloredVisibility = DirLight_ColoredShadowCalculation(g_DirShadowMapsColored[nonuniformEXT(layer)], light, viewProj, lightSpacePos, geometryNormal, layer);
#endif

#ifdef EG_CSM_SMOOTH_TRANSITION
            if (layer != EG_CASCADES_COUNT - 1)
            {
                const float currentSplit = light.CascadePlaneDistances[layer];
                const float nextSplit = currentSplit - currentSplit * csmOverlap;
                const float blendFactor = (cascadeDepth - nextSplit) / (currentSplit - nextSplit);
                if (blendFactor > 0.f)
                {
                    layer = layer + 1;

                    const mat4 nextViewProj = g_LightMatrices[light.ViewProjOffset + layer];

                    const vec3 lightSpacePos = GetDirectionalLightSamplePosition(g_DirShadowMaps[nonuniformEXT(layer)], nextViewProj, worldPos, geometryNormal, incoming);
                    const float nextVisibility = DirLight_ShadowCalculation(g_DirShadowMaps[nonuniformEXT(layer)], light, nextViewProj, lightSpacePos, geometryNormal, layer);
                    visibility = mix(visibility, nextVisibility, blendFactor);

#ifdef EG_TRANSLUCENT_SHADOWS
                    const vec3 nextColoredVisibility = DirLight_ColoredShadowCalculation(g_DirShadowMapsColored[nonuniformEXT(layer)], light, nextViewProj, lightSpacePos, geometryNormal, layer);
                    coloredVisibility = mix(coloredVisibility, nextColoredVisibility, blendFactor);
#endif
                }
            }
#endif // EG_CSM_SMOOTH_TRANSITION
        }
    }
    
#ifdef EG_SCREEN_SPACE_SHADOWS
    if ((light.Flags & EG_DIR_LIGHT_CASTS_SCREEN_SPACE_SHADOWS_MASK) != 0)
    {
        visibility = min(visibility, texelFetch(g_ScreenSpaceShadows, ivec2(EG_PIXEL_COORDS), 0).x);
    }
#endif

    const vec3 directional_Lo = EvaluatePBR(albedo, incoming, V, shadingNormal, F0, metalness, roughness, light.LightColor, 1.f);
#ifdef EG_TRANSLUCENT_SHADOWS
    return directional_Lo * visibility * coloredVisibility;
#else
    return directional_Lo * visibility;
#endif
}

#endif // EG_LIGHT_UTILS