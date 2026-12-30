#pragma once
#include <string>

// Keep the engine vertex math unchanged on GLES implementations whose vertex
// stage exposes fewer SSBOs (including implementations with zero). Textures
// and vertex attributes are core GLES 3.x, and preserve all influences/targets.
namespace vertexcompat {
inline bool replace(std::string& source, const std::string& from, const std::string& to) {
    const auto pos = source.find(from);
    if (pos == std::string::npos) return false;
    source.replace(pos, from.size(), to);
    return true;
}
inline bool deformWithTextures(std::string& s, bool shadow) {
    const char* fetch = R"GLSL(
uniform highp sampler2D uMorphDataTex;
uniform highp sampler2D uMorphWeightTex;
uniform highp sampler2D uJointDataTex;
uniform highp sampler2D uInfluenceDataTex;
vec4 readData(highp sampler2D source, int index) {
    int width = textureSize(source, 0).x;
    return texelFetch(source, ivec2(index % width, index / width), 0);
}
MorphDelta readMorph(int index) {
    int base = index * 3;
    return MorphDelta(readData(uMorphDataTex, base), readData(uMorphDataTex, base+1),
                      readData(uMorphDataTex, base+2));
}
float readWeight(int index) { return readData(uMorphWeightTex, index).x; }
Influence readInfluence(int index) {
    int base = index * 2;
    return Influence(uvec4(readData(uInfluenceDataTex, base)), readData(uInfluenceDataTex, base+1));
}
mat4 readJoint(uint index) {
    int base = int(index) * 4;
    return mat4(readData(uJointDataTex, base), readData(uJointDataTex, base+1),
                readData(uJointDataTex, base+2), readData(uJointDataTex, base+3));
}
)GLSL";
    return replace(s, "layout(std430, binding = 4) readonly buffer MorphTargets { MorphDelta morphTargets[]; };", "") &&
           replace(s, "layout(std430, binding = 5) readonly buffer MorphWeights { float morphWeights[]; };", "") &&
           replace(s, "layout(std430, binding = 6) readonly buffer JointMatrices { mat4 jointMatrices[]; };", "") &&
           replace(s, "layout(std430, binding = 7) readonly buffer SkinInfluences { Influence influences[]; };", fetch) &&
           replace(s, "morphWeights[target]", "readWeight(target)") &&
           replace(s, "morphTargets[target * uVertexCount + gl_VertexID]", "readMorph(target * uVertexCount + gl_VertexID)") &&
           replace(s, "influences[gl_VertexID * uInfluenceSets + set]", "readInfluence(gl_VertexID * uInfluenceSets + set)") &&
           replace(s, "jointMatrices[influence.joints[joint]]", "readJoint(influence.joints[joint])") &&
           s.find("readonly buffer") == std::string::npos && (shadow || s.find("readMorph(") != std::string::npos);
}
inline bool waterWithAttributes(std::string& s, bool splash) {
    if (splash) {
        return replace(s, "layout(std430, binding = 5) readonly buffer SplashBuffer {\n    SplashParticle splashes[];\n};",
                       "layout(location=0) in vec4 aPositionLife;\nlayout(location=1) in vec4 aVelocitySize;") &&
               replace(s, "splashes[id]", "SplashParticle(aPositionLife, aVelocitySize)");
    }
    return replace(s, "layout(std430, binding = 1) readonly buffer ParticleBuffer {\n    Particle particles[];\n};",
                   "layout(location=0) in vec4 aPositionLife;\nlayout(location=1) in vec4 aVelocitySpeed;\n"
                   "layout(location=2) in vec4 aPredictedDensity;\nlayout(location=3) in vec4 aLambdaMeta;") &&
           replace(s, "particles[id]", "Particle(aPositionLife, aVelocitySpeed, aPredictedDensity, aLambdaMeta)");
}
}
