#pragma once
#include <GLES3/gl3.h>
#include <string>

// Render at the authored portrait size, then turn the completed frame CCW.
// MediaMuxer's clockwise 90-degree display hint restores the original image.
class EncoderRotation {
    GLuint framebuffer_ = 0, texture_ = 0, program_ = 0, vao_ = 0;
    int width_ = 0, height_ = 0;
    static GLuint shader(GLenum kind, const char* source) {
        GLuint s = glCreateShader(kind);
        glShaderSource(s, 1, &source, nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { glDeleteShader(s); return 0; }
        return s;
    }
public:
    GLuint target() const { return framebuffer_; }
    bool init(int width, int height, std::string& error) {
        width_ = width; height_ = height;
        const char* vs = R"(#version 300 es
        precision highp float;
        out vec2 uv;
        void main() {
            vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
            uv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
        })";
        const char* fs = R"(#version 300 es
        precision highp float;
        in vec2 uv;
        uniform sampler2D image;
        out vec4 color;
        void main() { color = texture(image, vec2(uv.y, 1.0 - uv.x)); }
        )";
        GLuint v = shader(GL_VERTEX_SHADER, vs), f = shader(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) { if(v) glDeleteShader(v); if(f) glDeleteShader(f); error = "Encoder rotation shader compile failed"; return false; }
        program_ = glCreateProgram(); glAttachShader(program_, v); glAttachShader(program_, f);
        glLinkProgram(program_); glDeleteShader(v); glDeleteShader(f);
        GLint linked = 0; glGetProgramiv(program_, GL_LINK_STATUS, &linked);
        if (!linked) { error = "Encoder rotation shader link failed"; return false; }
        glGenVertexArrays(1, &vao_);
        glGenTextures(1, &texture_); glBindTexture(GL_TEXTURE_2D, texture_);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width, height);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &framebuffer_); glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_, 0);
        const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (!ok) error = "Cannot allocate full-resolution encoder rotation target";
        return ok;
    }
    bool present() {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, height_, width_);
        glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glUseProgram(program_); glBindVertexArray(vao_);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texture_);
        glUniform1i(glGetUniformLocation(program_, "image"), 0);
        glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0);
        return glGetError() == GL_NO_ERROR;
    }
    void release() {
        if (framebuffer_) glDeleteFramebuffers(1, &framebuffer_);
        if (texture_) glDeleteTextures(1, &texture_);
        if (program_) glDeleteProgram(program_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
        framebuffer_ = texture_ = program_ = vao_ = 0;
    }
};
