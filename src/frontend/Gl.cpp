#include "frontend/Gl.hpp"

#include <SDL3/SDL.h>

#include <stdexcept>

namespace gl {

#define X(type, name) type name = nullptr;
GL_FUNCTIONS(X)
#undef X

void load() {
#define X(type, name)                                             \
    name = reinterpret_cast<type>(SDL_GL_GetProcAddress("gl" #name)); \
    if (!name) throw std::runtime_error("OpenGL function missing: gl" #name);
    GL_FUNCTIONS(X)
#undef X
}

static GLuint compile(GLenum type, const std::string& source) {
    const GLuint shader = CreateShader(type);
    const char* text = source.c_str();
    ShaderSource(shader, 1, &text, nullptr);
    CompileShader(shader);
    GLint ok = 0;
    GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096] = "";
        GetShaderInfoLog(shader, sizeof log, nullptr, log);
        throw std::runtime_error(std::string("shader compilation failed:\n") + log);
    }
    return shader;
}

GLuint buildProgram(const std::string& vertexSource, const std::string& fragmentSource) {
    const GLuint program = CreateProgram();
    for (const GLuint shader : {compile(GL_VERTEX_SHADER, vertexSource), compile(GL_FRAGMENT_SHADER, fragmentSource)}) {
        AttachShader(program, shader);
        DeleteShader(shader);  // freed with the program
    }
    LinkProgram(program);
    GLint ok = 0;
    GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096] = "";
        GetProgramInfoLog(program, sizeof log, nullptr, log);
        throw std::runtime_error(std::string("shader linking failed:\n") + log);
    }
    return program;
}

}  // namespace gl
