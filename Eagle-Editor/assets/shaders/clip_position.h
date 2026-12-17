#ifndef EG_CLIP_POSITION
#define EG_CLIP_POSITION

// Clip space positions of the geometry that writes depth.
// The depth prepass writes depth that the base pass then tests with `Equal`, so both passes must compute bit-identical positions.
// GLSL guarantees that only if `gl_Position` is `invariant` in both shaders, and if it's computed from the same inputs by the same operations in the same order.
// So every vertex shader that renders such geometry must compute `gl_Position` using these functions.

#ifdef EG_SHADER_VERTEX
invariant gl_Position;
#endif

vec4 EG_ModelToClip(mat4 viewProj, mat4 model, vec4 position)
{
    return viewProj * model * position;
}

vec4 EG_ToClip(mat4 viewProj, vec4 position)
{
    return viewProj * position;
}

#endif
