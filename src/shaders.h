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
uniform sampler2D equirect;
uniform float yaw;
uniform float pitch;
uniform float fov;
uniform vec2 resolution;
in vec2 uv;

vec3 eulerToDirection(float yaw, float pitch) {
    float cy = cos(yaw);
    float sy = sin(yaw);
    float cp = cos(pitch);
    float sp = sin(pitch);
    return vec3(sy * cp, sp, cy * cp);
}

void main() {
    float fovRad = radians(fov);
    float tanHalfFov = tan(fovRad / 2.0);

    vec2 screenPos = uv * vec2(tanHalfFov * resolution.x / resolution.y, tanHalfFov);

    vec3 forward = eulerToDirection(yaw, pitch);
    vec3 right = normalize(vec3(cos(yaw), 0.0, -sin(yaw)));
    vec3 up = cross(forward, right);

    vec3 dir = normalize(forward + screenPos.x * right + screenPos.y * up);

    float theta = acos(clamp(dir.y, -1.0, 1.0));
    float phi = atan(dir.z, dir.x);
    float u = 0.5 - phi / (2.0 * 3.14159265359);
    float v = theta / 3.14159265359;

    FragColor = texture(equirect, vec2(u, v));
}
)glsl";
