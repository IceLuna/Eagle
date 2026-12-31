// Resources:
// https://github.com/shff/opengl_sky
// https://github.com/benanders/Hosek-Wilkie
// https://github.com/wwwtyro/glsl-atmosphere/

#include "defines.h"

layout(location = 0) in vec3 i_Pos;
#ifdef EG_MOTION
layout(location = 1) in vec3 i_CurPos;
layout(location = 2) in vec3 i_PrevPos;
#endif

layout(location = 0) out vec4 outColor;
#ifdef EG_MOTION
layout(location = 1) out vec2 outMotion;
#endif

layout(constant_id = 0) const bool s_Cirrus = false;
layout(constant_id = 1) const bool s_Cumulus = false;
layout(constant_id = 2) const uint s_CumulusLayers = 3u;

layout(push_constant) uniform PushData
{
    layout(offset = 64) vec3 g_SunPos;
    float g_SkyIntensity;
    vec3 g_CloudsLight;
    uint g_ScatterDirHaze; // Half floats
    vec3 g_CloudsOffset;
    uint g_CirrusCumulus; // Half floats
    uvec3 g_GroundNightColors; // Ground RGB, night RGB. Half floats
    uint g_SunDisk; // Radius in radians, brightness. Half floats
};

#define iSteps 8
#define jSteps 4

vec2 RSI(vec3 r0, vec3 rd, float sr)
{
    // ray-sphere intersection that assumes
    // the sphere is centered at the origin.
    // No intersection when result.x > result.y
    float a = dot(rd, rd);
    float b = 2.0 * dot(rd, r0);
    float c = dot(r0, r0) - (sr * sr);
    float d = (b*b) - 4.0*a*c;
    if (d < 0.0)
        return vec2(1e5,-1e5);
    return vec2(
        (-b - sqrt(d))/(2.0*a),
        (-b + sqrt(d))/(2.0*a)
    );
}

float GetOzoneDensity(float height)
{
    return max(1.0 - abs(height - EG_SKY_OZONE_HEIGHT) / EG_SKY_OZONE_HALF_WIDTH, 0.0);
}

vec3 Atmosphere(vec3 r, vec3 r0, vec3 pSun, float iSun, float rPlanet, float rAtmos, vec3 kRlh, float kMie, vec3 kOzn, float shRlh, float shMie, float g, bool bGround, vec3 groundColor, vec3 nightColor, float sunDisk)
{
    // Normalize the sun and view directions.
    pSun = normalize(pSun);
    r = normalize(r);

    // Calculate the range of the primary ray. Only the part in front of the camera matters.
    // Since the camera is inside of the atmosphere, `p.x` is negative here (behind the camera). The same applies to the planet if we look away from it
    vec2 p = RSI(r0, r, rAtmos);
    if (p.x > p.y || p.y < 0.0) return vec3(0,0,0);
    p.x = max(p.x, 0.0);
    const vec2 ground = RSI(r0, r, rPlanet);
    const bool bHitsGround = bGround && ground.x < ground.y && ground.x > 0.0;
    if (bHitsGround)
        p.y = min(p.y, ground.x);
    const float rayLength = p.y - p.x;

    // Initialize accumulators for Rayleigh and Mie scattering.
    vec3 totalRlh = vec3(0,0,0);
    vec3 totalMie = vec3(0,0,0);

    // Initialize optical depth accumulators for the primary ray.
    float iOdRlh = 0.0;
    float iOdMie = 0.0;
    float iOdOzn = 0.0;

    // Calculate the Rayleigh and Mie phases.
    float mu = dot(r, pSun);
    float mumu = mu * mu;
    float gg = g * g;
    float pRlh = 3.0 / (16.0 * EG_PI) * (1.0 + mumu);
    float pMie = 3.0 / (8.0 * EG_PI) * ((1.0 - gg) * (mumu + 1.0)) / (pow(1.0 + gg - 2.0 * mu * g, 1.5) * (2.0 + gg));

    // Sample the primary ray.
    for (int i = 0; i < iSteps; i++)
    {
        // Steps get longer with the distance. Otherwise, a step at the horizon is more than 100km long, and it misses the dense air near the camera
        const float iStart = float(i) / float(iSteps);
        const float iEnd = float(i + 1) / float(iSteps);
        const float tStart = p.x + rayLength * iStart * iStart;
        const float tEnd = p.x + rayLength * iEnd * iEnd;
        const float iStepSize = tEnd - tStart;

        // Calculate the primary ray sample position.
        vec3 iPos = r0 + r * (0.5 * (tStart + tEnd));

        // Calculate the height of the sample.
        float iHeight = length(iPos) - rPlanet;

        // Calculate the optical depth of the Rayleigh and Mie scattering, and of the ozone for this step.
        float odStepRlh = exp(-iHeight / shRlh) * iStepSize;
        float odStepMie = exp(-iHeight / shMie) * iStepSize;
        float odStepOzn = GetOzoneDensity(iHeight) * iStepSize;

        // Optical depth up to the middle of the step, since that's where the sample is
        const float iOdRlhSample = iOdRlh + 0.5 * odStepRlh;
        const float iOdMieSample = iOdMie + 0.5 * odStepMie;
        const float iOdOznSample = iOdOzn + 0.5 * odStepOzn;

        // Accumulate optical depth.
        iOdRlh += odStepRlh;
        iOdMie += odStepMie;
        iOdOzn += odStepOzn;

        // Calculate the step size of the secondary ray.
        float jStepSize = RSI(iPos, pSun, rAtmos).y / float(jSteps);

        // Initialize the secondary ray time.
        float jTime = 0.0;

        // Initialize optical depth accumulators for the secondary ray.
        float jOdRlh = 0.0;
        float jOdMie = 0.0;
        float jOdOzn = 0.0;

        // Sample the secondary ray.
        for (int j = 0; j < jSteps; j++)
        {
            // Calculate the secondary ray sample position.
            vec3 jPos = iPos + pSun * (jTime + jStepSize * 0.5);

            // Calculate the height of the sample.
            float jHeight = length(jPos) - rPlanet;

            // Accumulate the optical depth.
            jOdRlh += exp(-jHeight / shRlh) * jStepSize;
            jOdMie += exp(-jHeight / shMie) * jStepSize;
            jOdOzn += GetOzoneDensity(jHeight) * jStepSize;

            // Increment the secondary ray time.
            jTime += jStepSize;
        }

        // Calculate attenuation.
        vec3 attn = exp(-(kMie * (iOdMieSample + jOdMie) + kRlh * (iOdRlhSample + jOdRlh) + kOzn * (iOdOznSample + jOdOzn)));

        // Accumulate scattering.
        totalRlh += odStepRlh * attn;
        totalMie += odStepMie * attn;
    }

    // What's behind the air. The ground fades into the night sky with the distance
    const vec3 transmittance = exp(-(kMie * iOdMie + kRlh * iOdRlh + kOzn * iOdOzn));
    const vec3 background = bHitsGround ? mix(nightColor, groundColor, transmittance) : nightColor + sunDisk * transmittance;

    // Calculate and return the final color.
    return iSun * (pRlh * kRlh * totalRlh + pMie * kMie * totalMie) + background;
}

vec3 GetAtmosphereColor(vec3 dir, bool bGround, float sunDisk)
{
    const vec2 groundRG = unpackHalf2x16(g_GroundNightColors.x);
    const vec2 groundBNightR = unpackHalf2x16(g_GroundNightColors.y);
    const vec2 nightGB = unpackHalf2x16(g_GroundNightColors.z);
    const vec2 scatterDirHaze = unpackHalf2x16(g_ScatterDirHaze);
    const float scatterDir = scatterDirHaze.x;
    const float haze = scatterDirHaze.y;

    return Atmosphere(
        dir,                              // normalized ray direction
        vec3(0, EG_SKY_CAMERA_RADIUS, 0), // ray origin
        g_SunPos,                         // position of the sun
        g_SkyIntensity,                   // intensity of the sun
        EG_SKY_PLANET_RADIUS,             // radius of the planet in meters
        EG_SKY_ATMOSPHERE_RADIUS,         // radius of the atmosphere in meters
        vec3(EG_SKY_RAYLEIGH_SCATTERING), // Rayleigh scattering coefficient
        EG_SKY_MIE_SCATTERING * haze,     // Mie scattering coefficient
        vec3(EG_SKY_OZONE_ABSORPTION),    // Ozone absorption coefficient
        EG_SKY_RAYLEIGH_HEIGHT,           // Rayleigh scale height
        EG_SKY_MIE_HEIGHT,                // Mie scale height
        scatterDir,                       // Mie preferred scattering direction
        bGround,                          // whether the planet blocks the ray
        vec3(groundRG, groundBNightR.x),  // color of the planet
        vec3(groundBNightR.y, nightGB),   // added to the sky
        sunDisk                           // brightness of the sun's disk
    );
}

float GetSunDisk(vec3 dir)
{
    const vec2 radiusBrightness = unpackHalf2x16(g_SunDisk);
    const float dist = length(dir - g_SunPos);
    const float pixelSize = max(fwidth(dist), 1e-6);
    const float coverage = clamp((radiusBrightness.x - dist) / pixelSize + 0.5, 0.0, min(2.0 * radiusBrightness.x / pixelSize, 1.0));
    return g_SkyIntensity * radiusBrightness.y * coverage;
}

vec3 GetSkyColor(vec3 dir, float sunDisk)
{
    // Height of the ray's closest point to the planet. It's negative below the horizon
    const float height = EG_SKY_CAMERA_RADIUS * sqrt(1.0 - dir.y * dir.y) - EG_SKY_PLANET_RADIUS;
    if (dir.y >= 0.0 || height >= 0.0)
        return GetAtmosphereColor(dir, false, sunDisk);

    // A ray right above the horizon goes through 10 times more air than a ray right below it, so there's a hard aliased edge between them.
    // Fade it out over a fraction of a degree
    const vec3 color = GetAtmosphereColor(dir, true, sunDisk);
    const float fade = exp(height / 500.0);
    return fade > 0.002 ? mix(color, GetAtmosphereColor(dir, false, sunDisk), fade) : color;
}

float Hash(float n)
{
    return fract(sin(n) * 43758.5453123);
}

float Noise(vec3 x)
{
    vec3 f = fract(x);
    float n = dot(floor(x), vec3(1.0, 157.0, 113.0));
    return mix(mix(mix(Hash(n +   0.0), Hash(n +   1.0), f.x),
                    mix(Hash(n + 157.0), Hash(n + 158.0), f.x), f.y),
                mix(mix(Hash(n + 113.0), Hash(n + 114.0), f.x),
                    mix(Hash(n + 270.0), Hash(n + 271.0), f.x), f.y), f.z);
}

const mat3 m = mat3(0.0, 1.60,  1.20, -1.6, 0.72, -0.96, -1.2, -0.96, 1.28);
float fbm(vec3 p) // TODO: Optimize?
{
    float f = 0.0;
    f += Noise(p) / 2; p = m * p * 1.1;
    f += Noise(p) / 4; p = m * p * 1.2;
    f += Noise(p) / 6; p = m * p * 1.3;
    f += Noise(p) / 12; p = m * p * 1.4;
    f += Noise(p) / 24;
    return f;
}

float GetCirrusDensity(vec3 pos)
{
    return smoothstep(1.0 - unpackHalf2x16(g_CirrusCumulus).x, 1.0, fbm(pos / pos.y * 2.0 + g_CloudsOffset)) * 0.3;
}

float GetCumulusDensity(vec3 pos, int layer)
{
    return smoothstep(1.0 - unpackHalf2x16(g_CirrusCumulus).y, 1.0, fbm((0.7 + float(layer) * 0.01) * pos / pos.y + g_CloudsOffset));
}

// How much of the sun's disk is visible through the clouds. Even thin clouds hide it, although they don't look opaque
float GetSunVisibility(vec3 pos)
{
    if (pos.y <= 0.0)
        return 1.0;

    float density = 0.0;
    if (s_Cirrus)
        density += GetCirrusDensity(pos);
    if (s_Cumulus)
    {
        for (int i = 0; i < s_CumulusLayers; i++)
            density += GetCumulusDensity(pos, i);
    }
    return exp(-density * pos.y * 12.0);
}

void main()
{
#ifdef EG_MOTION
    outMotion = ((i_CurPos.xy / i_CurPos.z) - (i_PrevPos.xy / i_PrevPos.z)) * 0.5f; // The + 0.5 part is unnecessary, since it cancels out in a-b anyway
#endif

    const vec3 dir = normalize(i_Pos);
#ifdef EG_SKY_CAPTURE
    const float sunDisk = 0.0; // The directional light represents it
#else
    float sunDisk = GetSunDisk(dir);
    if (sunDisk > 0.0)
        sunDisk *= GetSunVisibility(i_Pos);
#endif
    vec3 color = GetSkyColor(dir, sunDisk);

#ifdef EG_SKY_CAPTURE
    // The sky is being captured to light the scene. The peak around the sun is only a few texels wide but it's extremely bright, which causes fireflies.
    // It's safe to cut it since the sun itself is represented by a directional light
    color = min(color, vec3(g_SkyIntensity));
#endif

    outColor = vec4(color, 1.0);

    if (!s_Cirrus && !s_Cumulus)
        return;

    if (i_Pos.y <= 0) // Clouds are projected by dividing by `y`
        return;

    const vec3 pos = i_Pos;
    const vec3 cloudsColor = g_CloudsLight * exp(-pos.y * exp(-pos.y * 8.0 ) * 4.0) * exp(-pos.y * 2.0); // Darker overhead

    if (s_Cirrus) // Cirrus Clouds
    {
        float density = GetCirrusDensity(pos);
        outColor.rgb = mix(outColor.rgb, cloudsColor * 0.8, density * pos.y);
    }

    if (s_Cumulus) // Cumulus Clouds
    {
        for (int i = 0; i < s_CumulusLayers; i++)
        {
            float density = GetCumulusDensity(pos, i);
            outColor.rgb = mix(outColor.rgb, cloudsColor * density, min(density, 1.0) * pos.y);
        }
    }
}
