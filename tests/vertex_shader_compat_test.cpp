#include "VertexShaderCompat.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

static std::string read(const std::string& path) {
    std::ifstream input(path);
    assert(input.good());
    std::ostringstream text;
    text << input.rdbuf();
    return text.str();
}
static void write(const std::string& path, const std::string& source) {
    std::ofstream output(path);
    assert(output.good());
    output << source;
}

int main(int argc, char** argv) {
    const std::string shaders = "app/src/main/assets/shaders/";
    auto pbr = read(shaders + "pbr_scene.vert");
    assert(vertexcompat::deformWithTextures(pbr, false));
    assert(pbr.find("readonly buffer") == std::string::npos);
    assert(pbr.find("readMorph(target * uVertexCount + gl_VertexID)") != std::string::npos);
    assert(pbr.find("readJoint(influence.joints[joint])") != std::string::npos);
    auto cpp = read("app/src/main/cpp/GltfSceneRenderer.cpp");
    auto start = cpp.find("kShadowVertSrc = R\"GLSL(");
    assert(start != std::string::npos);
    start = cpp.find("#version", start);
    const auto end = cpp.find(")GLSL\";", start);
    assert(end != std::string::npos);
    auto shadow = cpp.substr(start, end - start);
    assert(vertexcompat::deformWithTextures(shadow, true));
    assert(shadow.find("readonly buffer") == std::string::npos);
    auto particle = read(shaders + "fluid_depth.vert");
    assert(vertexcompat::waterWithAttributes(particle, false));
    assert(particle.find("Particle(aPositionLife, aVelocitySpeed, aPredictedDensity, aLambdaMeta)") != std::string::npos);
    auto splash = read(shaders + "splash.vert");
    assert(vertexcompat::waterWithAttributes(splash, true));
    assert(splash.find("SplashParticle(aPositionLife, aVelocitySize)") != std::string::npos);
    std::string custom = "#version 310 es\nvoid main() {}";
    assert(!vertexcompat::deformWithTextures(custom, false));
    if (argc > 1) {
        const std::string dir(argv[1]);
        write(dir + "/pbr.vert", pbr);
        write(dir + "/shadow.vert", shadow);
        write(dir + "/particle.vert", particle);
        write(dir + "/splash.vert", splash);
    }
    std::cout << "Compatibility vertex shader tests passed.\n";
}
