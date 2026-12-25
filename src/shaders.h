#pragma once

static const char *vertexShaderSource = R"glsl(
#version 330 core
layout(location = 0) in vec2 aPos;
out vec2 uv;
void main() {
    uv = aPos;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)glsl";

static const char *fragmentShaderSource = R"glsl(
#version 330 core
out vec4 FragColor;

uniform sampler2DArray equirect;
uniform float yaw;
uniform float pitch;
uniform float fov;
uniform vec2 resolution;
uniform vec2 imageSize;
uniform vec2 tileSize;
uniform vec2 gridSize;
uniform vec2 layerSize;
uniform float pad;
in vec2 uv;

const float PI = 3.14159265358979323846;

vec3 eulerToDirection(float yaw, float pitch) {
    float cy = cos(yaw);
    float sy = sin(yaw);
    float cp = cos(pitch);
    float sp = sin(pitch);
    return vec3(sy * cp, sp, cy * cp);
}

// Correct a screen-space derivative across the 360 degree seam so the
// mipmap selection stays continuous there.
float wrapDelta(float d, float period) {
    if (d > period * 0.5) d -= period;
    else if (d < -period * 0.5) d += period;
    return d;
}

void main() {
    float fovRad = radians(fov);
    float tanHalfFov = tan(fovRad * 0.5);

    vec2 screenPos = uv * vec2(tanHalfFov * resolution.x / resolution.y, tanHalfFov);

    vec3 forward = eulerToDirection(yaw, pitch);
    vec3 right = normalize(vec3(cos(yaw), 0.0, -sin(yaw)));
    vec3 up = cross(forward, right);

    vec3 dir = normalize(forward + screenPos.x * right + screenPos.y * up);

    float theta = acos(clamp(dir.y, -1.0, 1.0));
    float phi = atan(dir.z, dir.x);
    float uRaw = 0.5 - phi / (2.0 * PI);
    float v = clamp(theta / PI, 0.0, 1.0);
    float u = fract(uRaw);

    vec2 pxUnwrapped = vec2(uRaw, v) * imageSize;
    vec2 px = vec2(u, v) * imageSize;

    vec2 tile = floor(px / tileSize);
    tile = clamp(tile, vec2(0.0), gridSize - 1.0);
    vec2 localPx = px - tile * tileSize;
    vec2 st = (localPx + pad) / layerSize;
    float layer = tile.y * gridSize.x + tile.x;

    vec2 dPxX = dFdx(pxUnwrapped);
    vec2 dPxY = dFdy(pxUnwrapped);
    dPxX.x = wrapDelta(dPxX.x, imageSize.x);
    dPxY.x = wrapDelta(dPxY.x, imageSize.x);

    vec2 dUVx = dPxX / layerSize;
    vec2 dUVy = dPxY / layerSize;

    vec4 color = textureGrad(equirect, vec3(st, layer), dUVx, dUVy);
    FragColor = vec4(color.rgb, 1.0);
}
)glsl";
