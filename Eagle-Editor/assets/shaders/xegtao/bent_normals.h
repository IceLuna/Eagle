#ifndef XE_GTAO_BENT_NORMALS
#define XE_GTAO_BENT_NORMALS

// GTAO stores the bend (`bent normal - geometry normal`) instead of the bent normal itself.
// So the denoiser and the upscaler blur only the bend, and GBuffer normals stay sharp.
// It's applied to the shading normal during shading: `normalize(shadingNormal + bend)`.
// Packed into uint (11-11-10 bits fixed point) to be able to use `textureGather`.
uint XeGTAO_PackBend(vec3 bend)
{
    const vec3 v = clamp(bend * 0.5, vec3(-1.0), vec3(1.0));
    const uvec3 q = uvec3(round(v * vec3(1023.0, 1023.0, 511.0)) + vec3(1023.0, 1023.0, 511.0));
    return q.x | (q.y << 11) | (q.z << 22);
}

vec3 XeGTAO_UnpackBend(uint packedValue)
{
    const vec3 q = vec3(packedValue & 0x7FFu, (packedValue >> 11) & 0x7FFu, packedValue >> 22);
    return (q - vec3(1023.0, 1023.0, 511.0)) / vec3(1023.0, 1023.0, 511.0) * 2.0;
}

#endif
