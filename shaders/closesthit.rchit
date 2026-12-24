#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_GOOGLE_include_directive : require

#include "common.glsl"

layout(location = 0) rayPayloadInEXT HitPayload hit;
hitAttributeEXT vec2 barycentrics;

#include "hit.glsl"

void main() {
    float spread = hit.t;
    hit = surfaceHit(gl_InstanceCustomIndexEXT, gl_PrimitiveID, barycentrics, gl_WorldToObjectEXT,
                     gl_ObjectToWorldEXT, gl_WorldRayDirectionEXT, gl_HitTEXT, spread);
}
