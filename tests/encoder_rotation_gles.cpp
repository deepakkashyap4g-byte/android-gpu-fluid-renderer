#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include "EncoderRotation.h"
#include <iostream>
#include <array>
#include <cstdlib>
int main() {
    constexpr int width = 1920, height = 1080;
    auto platformDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay display = platformDisplay ? platformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr)
                                         : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major, minor;
    if (!eglInitialize(display, &major, &minor)) { std::cerr << "EGL init failed\n"; return 3; }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint configAttrs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig config;
    EGLint count;
    if (!eglChooseConfig(display, configAttrs, &config, 1, &count) || count == 0) return 4;
    const EGLint contextAttrs[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE};
    const EGLint surfaceAttrs[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttrs);
    EGLSurface surface = eglCreatePbufferSurface(display, config, surfaceAttrs);
    if (!eglMakeCurrent(display, surface, surface, context)) { std::cerr << "Requested GLES context unavailable\n"; return 5; }

    EncoderRotation rotation;
    std::string error;
    if (!rotation.init(1080, 1920, error)) { std::cerr << error; return 6; }
    glBindFramebuffer(GL_FRAMEBUFFER, rotation.target());
    glViewport(0,0,1080,1920);
    const float colors[4][3] = {{1,0,0},{0,1,0},{0,0,1},{1,1,0}};
    glEnable(GL_SCISSOR_TEST);
    for(int y=0;y<2;++y) for(int x=0;x<2;++x) {
        glScissor(x*540,y*960,540,960);
        const auto& c=colors[y*2+x];glClearColor(c[0],c[1],c[2],1);glClear(GL_COLOR_BUFFER_BIT);
    }
    if(!rotation.present()) return 7;
    // Encoded CCW + MP4 clockwise-90 display hint must recover original corners.
    const int expected[] = {2,0,3,1};
    for(int y=0;y<2;++y) for(int x=0;x<2;++x) {
        unsigned char pixel[4];glReadPixels(x*960+480,y*540+270,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
        for(int c=0;c<3;++c) if(std::abs(int(pixel[c])-int(colors[expected[y*2+x]][c]*255))>2) {
            std::cerr << "Rotation corner mismatch";return 8;
        }
    }
    rotation.release(); rotation.release();
    if(glGetError()!=GL_NO_ERROR) return 9;
    eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroySurface(display,surface);eglDestroyContext(display,context);eglTerminate(display);
    std::cout << "1080x1920 full-resolution encoder rotation passed\n";
}
