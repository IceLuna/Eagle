#include "defines.h"

// Angle between samples in radians
#ifndef EG_IRRADIANCE_SAMPLE_DELTA
#define EG_IRRADIANCE_SAMPLE_DELTA 0.025f
#endif

layout(location = 0) in vec3 i_Pos;

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform samplerCube u_Cubemap;

void main()
{
    const vec3 normal = normalize(i_Pos);

    vec3 up = vec3(0.f, 1.f, 0.f);
    vec3 right = normalize(cross(up, normal));
    up = normalize(cross(normal, right));

    const float sampleDelta = EG_IRRADIANCE_SAMPLE_DELTA;

    // A mip whose texels are about as big as the distance between samples, so that nothing is missed between them.
    // It can't be selected automatically: `right` & `up` change a lot between pixels near the poles, so a mip that's too blurry would be used there
    const float lod = log2(max(sampleDelta * float(textureSize(u_Cubemap, 0).x) / EG_HALF_PI, 1.f));

    uint samplesCount = 0;
    vec3 irradiance = vec3(0.f);
    for (float phi = 0.f; phi < EG_2PI; phi += sampleDelta)
    {
        const float cosPhi = cos(phi);
        const float sinPhi = sin(phi);

        for (float theta = 0.f; theta < EG_HALF_PI; theta += sampleDelta)
        {
            const float cosTheta = cos(theta);
            const float sinTheta = sin(theta);

            // spherical to cartesian (in tangent space)
            const vec3 tangentSample = vec3(sinTheta * cosPhi, sinTheta * sinPhi, cosTheta);
            // tangent space to world
            const vec3 sampleVec = tangentSample.x * right + tangentSample.y * up + tangentSample.z * normal;

            irradiance += textureLod(u_Cubemap, sampleVec, lod).rgb * sinTheta * cosTheta;
            samplesCount++;
        }
    }
    irradiance = irradiance / float(samplesCount) * EG_PI;

    outColor = vec4(irradiance, 1.f);
}
