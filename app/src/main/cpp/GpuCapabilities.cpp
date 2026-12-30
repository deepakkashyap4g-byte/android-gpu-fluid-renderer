#include "GpuCapabilities.h"
#include <android/log.h>
#include <cstring>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FluidGPU", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "FluidGPU", __VA_ARGS__)

static bool hasExt(const char* extName) {
    GLint n = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &n);
    for (GLint i = 0; i < n; ++i) {
        const char* e = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, i));
        if (e && std::strcmp(e, extName) == 0) return true;
    }
    return false;
}

// Extensions are useful hints, but some mobile drivers expose incomplete
// float framebuffer combinations. Test the exact formats before allocating
// a full-resolution render target.
static bool verifyColorTarget(GLenum internal, GLenum format, GLenum type) {
    GLint oldDrawFbo = 0, oldReadFbo = 0, oldTexture = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldDrawFbo);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &oldReadFbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    GLuint fbo = 0, texture = 0;
    glGenFramebuffers(1, &fbo);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, 4, 4, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    bool ok = complete;
    for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) ok = false;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(oldDrawFbo));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(oldReadFbo));
    glBindTexture(GL_TEXTURE_2D, GLuint(oldTexture));
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    return ok;
}

void GpuCapabilities::probe() {
    const char* r = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* v = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    renderer = r ? r : "Unknown";
    vendor = v ? v : "Unknown";
    glVersion = ver ? ver : "Unknown";

    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);
    supportsCompute = (major > 3) || (major == 3 && minor >= 1);

    supportsFloatLinear = hasExt("GL_OES_texture_float_linear");
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
    if (supportsCompute) {
        glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &maxComputeWorkGroupInvocations);
        glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS, &maxSSBOBindings);
        glGetIntegerv(GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS, &maxVertexSSBOBlocks);
    } else {
        maxComputeWorkGroupInvocations = maxSSBOBindings = maxVertexSSBOBlocks = 0;
    }

    supportsColorBufferHalfFloat = verifyColorTarget(GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);
    supportsColorBufferFloat = supportsColorBufferHalfFloat && verifyColorTarget(GL_RG32F, GL_RG, GL_FLOAT);
    const bool rgHalf = supportsColorBufferHalfFloat && verifyColorTarget(GL_RG16F, GL_RG, GL_HALF_FLOAT);
    // RGBA16F is a fully compatible representation for RG depth/thickness:
    // the shaders only sample .r or .rg. Keep real floating-point depths.
    if (supportsColorBufferHalfFloat) {
        fluidDepthInternalFormat = supportsColorBufferFloat ? GL_RG32F : rgHalf ? GL_RG16F : GL_RGBA16F;
        fluidThicknessInternalFormat = rgHalf ? GL_RG16F : GL_RGBA16F;
        sceneColorInternalFormat = wetnessInternalFormat = GL_RGBA16F;
    } else {
        LOGW("Float FBO unavailable; scene-only rendering uses RGBA8, GPU fluid is unsupported");
        sceneColorInternalFormat = GL_RGBA8;
    }

    LOGI("GPU: %s (%s) | %s | Compute=%d FloatFBO=%d MaxWG=%d MaxSSBO=%d VertexSSBO=%d",
         renderer.c_str(), vendor.c_str(), glVersion.c_str(),
         supportsCompute, supportsColorBufferFloat, maxComputeWorkGroupInvocations, maxSSBOBindings, maxVertexSSBOBlocks);
}
