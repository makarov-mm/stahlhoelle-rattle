layout(set = 0, binding = kBindingVertices, std430) readonly buffer Vertices { float vertexData[]; };
layout(set = 0, binding = kBindingIndices, std430) readonly buffer Indices { uint indexData[]; };
layout(set = 0, binding = kBindingInstances, std430) readonly buffer Instances { InstanceData instances[]; };
layout(set = 0, binding = kBindingSkins, std430) readonly buffer Skins { uint texels[]; };

// Three consecutive floats of a vertex: offset 0 = position, 3 = normal. The skin coordinates follow at 6.
vec3 vertexVector(uint vertex, uint offset) {
    uint i = vertex * kVertexStride + offset;
    return vec3(vertexData[i], vertexData[i + 1u], vertexData[i + 2u]);
}

// ---- Skins of characters: squares with mip levels, one picture of colour and one of the surface ----
struct SkinSample {
    vec3 colour;
    vec2 tilt; // tangent-space normal
    float roughness, metalness, openness, glow;
};
void addSkinLevel(inout SkinSample s, uint first, uint surface, uint side, uint level, vec2 uv, float share) {
    uint offset = (side * side - (side >> level) * (side >> level)) / 3u * 4u;
    int size = int(max(1u, side >> level));
    vec2 at = clamp(uv, 0.0, 1.0) * float(size) - 0.5;
    ivec2 base = ivec2(floor(at));
    vec2 f = at - vec2(base);
    for (int k = 0; k < 4; k++) {
        ivec2 texel = clamp(base + ivec2(k & 1, k >> 1), ivec2(0), ivec2(size - 1));
        float w = share * ((k & 1) != 0 ? f.x : 1.0 - f.x) * ((k >> 1) != 0 ? f.y : 1.0 - f.y);
        uint index = offset + uint(texel.y * size + texel.x);
        uint c = texels[first + index];
        vec4 m = unpackUnorm4x8(texels[surface + index]);
        s.colour += w * pow(vec3(c & 255u, (c >> 8) & 255u, (c >> 16) & 255u) * (1.0 / 255.0), vec3(2.2));
        s.openness += w * float((c >> 24) & 31u) * (1.0 / 31.0);
        s.glow += w * float(c >> 29) * (1.0 / 7.0);
        s.tilt += w * (m.xy * 2.0 - 1.0);
        s.roughness += w * m.z;
        s.metalness += w * m.w;
    }
}

// `spread` is how much wider the ray gets on every metre: it chooses the mip level.
HitPayload surfaceHit(uint instanceId, uint primitiveId, vec2 barycentrics, mat4x3 worldToObject,
                      mat4x3 objectToWorld, vec3 rayDirection, float distance, float spread) {
    HitPayload hit;
    InstanceData instance = instances[instanceId];
    uint first = instance.geometry.y + 3u * uint(primitiveId);
    uvec3 triangle = uvec3(indexData[first], indexData[first + 1u], indexData[first + 2u]) + instance.geometry.z;
    vec3 w = vec3(1.0 - barycentrics.x - barycentrics.y, barycentrics);

    vec3 p0 = vertexVector(triangle.x, 0u);
    vec3 p1 = vertexVector(triangle.y, 0u);
    vec3 p2 = vertexVector(triangle.z, 0u);
    vec3 vn0 = vertexVector(triangle.x, 3u);
    vec3 vn1 = vertexVector(triangle.y, 3u);
    vec3 vn2 = vertexVector(triangle.z, 3u);
    vec3 shading = vn0 * w.x + vn1 * w.y + vn2 * w.z;

    // Fans and the turbine are rotated instances; the inverse transpose also covers a scaled one.
    mat3 toWorld = transpose(mat3(worldToObject));
    shading = normalize(toWorld * shading);
    vec3 geometric = normalize(toWorld * cross(p1 - p0, p2 - p0));
    if (dot(geometric, shading) < 0.0) geometric = -geometric;  // outward, like the shading normal

    // Inside/outside comes from the flat triangle: near silhouettes the
    // interpolated normal can point the wrong way.
    vec3 dir = rayDirection;
    bool front = dot(geometric, dir) < 0.0;
    vec3 n = front ? shading : -shading;
    if (dot(n, dir) > 0.0) n = front ? geometric : -geometric;

    hit.normal = n;
    hit.t = distance;
    hit.albedo = instance.albedo.rgb;
    hit.reflectivity = instance.albedo.a;
    hit.glow = 0.0;
    hit.lift = vec3(0.0);
    hit.finish = 0u;
    hit.materialOffset = instance.geometry.w != 0u && instance.skin.y == 0u ? objectToWorld[3] : vec3(0.0);

    // Lift shadow origins onto the curved Phong surface for both skinned models and smooth tubes/spheres;
    // on flat architecture (`vn0 == vn1 == vn2`) this branch is skipped at zero cost.
    if (instance.skin.y != 0u || dot(vn0, vn1) < 0.9995 || dot(vn1, vn2) < 0.9995) {
        vec3 onFace = p0 * w.x + p1 * w.y + p2 * w.z;
        vec3 lift = vec3(0.0);
        for (int k = 0; k < 3; k++) {
            vec3 vNorm = normalize(k == 0 ? vn0 : k == 1 ? vn1 : vn2);
            vec3 from = onFace - (k == 0 ? p0 : k == 1 ? p1 : p2);
            lift += w[k] * (from - min(0.0, dot(from, vNorm)) * vNorm);
        }
        hit.lift = mat3(objectToWorld) * lift;
    }

    if (instance.skin.y != 0u) {
        // The rim catches a little light of its own, so that a dark figure stands out from a dark wall.
        float rim = 1.0 - abs(dot(n, dir));
        hit.glow = kRimGlow * rim * rim * rim;
        vec2 corner[3];
        vec2 uv = vec2(0.0);
        for (int k = 0; k < 3; k++) {
            uint i = triangle[k] * kVertexStride + 6u;
            corner[k] = vec2(vertexData[i], vertexData[i + 1u]);
            uv += w[k] * corner[k];
        }

        if (instance.geometry.w != 0u) {
            uint side = instance.skin.y;
            vec2 d1 = corner[1] - corner[0], d2 = corner[2] - corner[0];
            float det = d1.x * d2.y - d1.y * d2.x;
            mat3 world = mat3(objectToWorld);
            vec3 e1 = world * (p1 - p0), e2 = world * (p2 - p0);
            float density = sqrt(abs(det) / max(length(cross(e1, e2)), 1e-12)) * float(side); // texels per metre
            float footprint = distance * spread / max(0.25, abs(dot(geometric, dir))) * density;
            float level = clamp(log2(max(footprint, 1e-4)) + 0.15, 0.0, log2(float(side)) - 3.0);
            uint whole = uint(level);
            SkinSample s = SkinSample(vec3(0.0), vec2(0.0), 0.0, 0.0, 0.0, 0.0);
            addSkinLevel(s, instance.skin.x, instance.geometry.w, side, whole, uv, 1.0 - fract(level));
            if (fract(level) > 0.01) addSkinLevel(s, instance.skin.x, instance.geometry.w, side, whole + 1u, uv, fract(level));

            // The frame of the baked normals: along the skin's axes on this triangle, square to the smooth normal.
            float turned = det < 0.0 ? -1.0 : 1.0;
            vec3 outside = front ? n : -n;
            vec3 along = (e1 * d2.y - e2 * d1.y) * turned, across = (e2 * d1.x - e1 * d2.x) * turned;
            vec3 tangent = along - outside * dot(outside, along);
            if (dot(tangent, tangent) > 1e-16) {
                tangent = normalize(tangent);
                vec3 other = cross(outside, tangent);
                if (dot(other, across) < 0.0) other = -other;
                vec3 bent = normalize(tangent * s.tilt.x + other * s.tilt.y +
                                      outside * sqrt(max(0.02, 1.0 - dot(s.tilt, s.tilt))));
                bent = front ? bent : -bent;
                float facing = dot(bent, dir); // relief that faces away from the eye is laid back into view
                hit.normal = facing < -0.02 ? bent : normalize(bent - dir * (facing + 0.02));
            }
            hit.glow = hit.glow * 0.55 * s.openness + s.glow;
            hit.albedo *= s.colour;
            hit.reflectivity = 0.0;
            hit.finish = packUnorm4x8(vec4(max(s.roughness, 0.05), s.metalness, s.openness, 1.0));
            hit.material = instance.geometry.x;
            hit.frontFace = front ? 1u : 0u;
            hit.motionTag = instance.skin.w;
            return hit;
        }

        // Sample a 4x4 neighbourhood around `at`:
        //  - quintic C2 sub-texel blend on the inner 2x2 keeps pixel-art edges and glowing accents crisp without
        //    bilinear Mach bands or negative-lobe ringing;
        //  - uniform cubic B-spline weights and analytic B-spline derivatives across the 4x4 height taps produce a
        //    C1-smooth normal field with zero square texel-grid faceting even in close-up Photo Mode shots.
        ivec2 maxCoord = ivec2(instance.skin.yz) - 1;
        vec2 size = vec2(instance.skin.yz);
        vec2 at = clamp(uv, 0.0, 1.0) * size - 0.5;
        ivec2 base = ivec2(floor(at));
        vec2 f = at - vec2(base);
        vec2 sf = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);

        vec2 f2 = f * f, f3 = f2 * f, omf = 1.0 - f;
        vec4 bx = vec4(omf.x * omf.x * omf.x, 3.0 * f3.x - 6.0 * f2.x + 4.0, -3.0 * f3.x + 3.0 * f2.x + 3.0 * f.x + 1.0, f3.x) * (1.0 / 6.0);
        vec4 by = vec4(omf.y * omf.y * omf.y, 3.0 * f3.y - 6.0 * f2.y + 4.0, -3.0 * f3.y + 3.0 * f2.y + 3.0 * f.y + 1.0, f3.y) * (1.0 / 6.0);
        vec4 dbx = vec4(-omf.x * omf.x, 3.0 * f2.x - 4.0 * f.x, -3.0 * f2.x + 2.0 * f.x + 1.0, f2.x) * 0.5;
        vec4 dby = vec4(-omf.y * omf.y, 3.0 * f2.y - 4.0 * f.y, -3.0 * f2.y + 2.0 * f.y + 1.0, f2.y) * 0.5;

        vec3 colour = vec3(0.0);
        float glowShare = 0.0;
        float hSmooth = 0.0, hInner = 0.0;
        vec2 hGrad = vec2(0.0);
        for (int jy = 0; jy < 4; jy++) {
            uint rowBase = instance.skin.x + uint(clamp(base.y + jy - 1, 0, maxCoord.y)) * instance.skin.y;
            for (int ix = 0; ix < 4; ix++) {
                uint texel = texels[rowBase + uint(clamp(base.x + ix - 1, 0, maxCoord.x))];
                float hTap = float((texel >> 24) & 127u) * (1.0 / 127.0);
                hSmooth += bx[ix] * by[jy] * hTap;
                hGrad.x += dbx[ix] * by[jy] * hTap;
                hGrad.y += bx[ix] * dby[jy] * hTap;
                if (ix >= 1 && ix <= 2 && jy >= 1 && jy <= 2) {
                    float share = (ix == 2 ? sf.x : 1.0 - sf.x) * (jy == 2 ? sf.y : 1.0 - sf.y);
                    colour += share * pow(vec3(texel & 255u, (texel >> 8) & 255u, (texel >> 16) & 255u) * (1.0 / 255.0), vec3(2.2));
                    hInner += share * hTap;
                    glowShare += share * float(texel >> 31);
                }
            }
        }
        hit.glow += glowShare;

        // Micro-cavity self-occlusion in recessed seams and sockets (suppressed on self-luminous accents).
        float cavity = clamp((hSmooth - hInner) * 1.65 + max(0.0, 0.36 - hSmooth) * 0.25, 0.0, 0.38) * (1.0 - glowShare);
        colour *= 1.0 - 0.55 * cavity;
        hit.albedo *= colour;

        // Chroma-aware specular finish: low-saturation bright metals catch crisper highlights than cloth or flesh.
        float luma = dot(colour, vec3(0.2126, 0.7152, 0.0722));
        float maxC = max(colour.r, max(colour.g, colour.b));
        float minC = min(colour.r, min(colour.g, colour.b));
        float sat = (maxC - minC) / max(maxC, 1e-4);
        float metallic = (1.0 - smoothstep(0.18, 0.58, sat)) * smoothstep(0.04, 0.36, luma);
        hit.reflectivity = (0.018 + 0.048 * smoothstep(0.02, 0.5, luma) + 0.072 * metallic) * (1.0 - 0.65 * cavity);

        // Relief: tilt the normal against the smooth B-spline height gradient, attenuated gently with ray distance.
        vec2 d1 = corner[1] - corner[0], d2 = corner[2] - corner[0];
        float det = d1.x * d2.y - d1.y * d2.x;
        if (abs(det) > 1e-10) {
            mat3 world = mat3(objectToWorld);
            vec3 along = world * ((p1 - p0) * d2.y - (p2 - p0) * d1.y) / det;  // metres per unit of u
            vec3 across = world * ((p2 - p0) * d1.x - (p1 - p0) * d2.x) / det; // metres per unit of v
            vec2 slope = hGrad * size;
            float relief = 0.0135 / (1.0 + 0.025 * distance * distance);
            vec3 gradient = relief * (along * slope.x / max(dot(along, along), 1e-8) +
                                      across * slope.y / max(dot(across, across), 1e-8));
            gradient *= min(1.0, 1.35 / max(length(gradient), 1e-6));
            vec3 tilted = normalize(hit.normal - gradient);
            if (dot(tilted, dir) < 0.0) hit.normal = tilted;
        }
    }
    hit.material = instance.geometry.x;
    hit.frontFace = front ? 1u : 0u;
    hit.motionTag = instance.skin.w;
    return hit;
}
