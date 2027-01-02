#pragma once
#include <GL/glcorearb.h>

#include <string>

// OpenGL 3.3 core functions, loaded at runtime through SDL: glClear is gl::Clear, etc.
#define GL_FUNCTIONS(X)                                                                       \
    X(PFNGLACTIVETEXTUREPROC, ActiveTexture)                                                  \
    X(PFNGLATTACHSHADERPROC, AttachShader)                                                    \
    X(PFNGLBINDBUFFERPROC, BindBuffer)                                                        \
    X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer)                                              \
    X(PFNGLBINDRENDERBUFFERPROC, BindRenderbuffer)                                            \
    X(PFNGLBINDTEXTUREPROC, BindTexture)                                                      \
    X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray)                                              \
    X(PFNGLBLENDFUNCPROC, BlendFunc)                                                          \
    X(PFNGLBLITFRAMEBUFFERPROC, BlitFramebuffer)                                              \
    X(PFNGLBUFFERDATAPROC, BufferData)                                                        \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus)                                \
    X(PFNGLCLEARPROC, Clear)                                                                  \
    X(PFNGLCOMPILESHADERPROC, CompileShader)                                                  \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram)                                                  \
    X(PFNGLCREATESHADERPROC, CreateShader)                                                    \
    X(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers)                                        \
    X(PFNGLDELETERENDERBUFFERSPROC, DeleteRenderbuffers)                                      \
    X(PFNGLDELETESHADERPROC, DeleteShader)                                                    \
    X(PFNGLDELETETEXTURESPROC, DeleteTextures)                                                \
    X(PFNGLDEPTHFUNCPROC, DepthFunc)                                                          \
    X(PFNGLDEPTHMASKPROC, DepthMask)                                                          \
    X(PFNGLDISABLEPROC, Disable)                                                              \
    X(PFNGLDRAWARRAYSPROC, DrawArrays)                                                        \
    X(PFNGLDRAWARRAYSINSTANCEDPROC, DrawArraysInstanced)                                      \
    X(PFNGLDRAWBUFFERPROC, DrawBuffer)                                                        \
    X(PFNGLDRAWELEMENTSPROC, DrawElements)                                                    \
    X(PFNGLDRAWELEMENTSBASEVERTEXPROC, DrawElementsBaseVertex)                                \
    X(PFNGLDRAWELEMENTSINSTANCEDPROC, DrawElementsInstanced)                                  \
    X(PFNGLENABLEPROC, Enable)                                                                \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray)                              \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, FramebufferRenderbuffer)                              \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D)                                    \
    X(PFNGLGENBUFFERSPROC, GenBuffers)                                                        \
    X(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers)                                              \
    X(PFNGLGENRENDERBUFFERSPROC, GenRenderbuffers)                                            \
    X(PFNGLGENTEXTURESPROC, GenTextures)                                                      \
    X(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays)                                              \
    X(PFNGLGENERATEMIPMAPPROC, GenerateMipmap)                                                \
    X(PFNGLGETERRORPROC, GetError)                                                            \
    X(PFNGLGETINTEGERVPROC, GetIntegerv)                                                      \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog)                                          \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv)                                                    \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog)                                            \
    X(PFNGLGETSHADERIVPROC, GetShaderiv)                                                      \
    X(PFNGLGETSTRINGPROC, GetString)                                                          \
    X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation)                                        \
    X(PFNGLLINKPROGRAMPROC, LinkProgram)                                                      \
    X(PFNGLPIXELSTOREIPROC, PixelStorei)                                                      \
    X(PFNGLREADBUFFERPROC, ReadBuffer)                                                        \
    X(PFNGLREADPIXELSPROC, ReadPixels)                                                        \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, RenderbufferStorageMultisample)                \
    X(PFNGLSCISSORPROC, Scissor)                                                              \
    X(PFNGLSHADERSOURCEPROC, ShaderSource)                                                    \
    X(PFNGLTEXIMAGE2DPROC, TexImage2D)                                                        \
    X(PFNGLTEXPARAMETERIPROC, TexParameteri)                                                  \
    X(PFNGLUNIFORM1FPROC, Uniform1f)                                                          \
    X(PFNGLUNIFORM1IPROC, Uniform1i)                                                          \
    X(PFNGLUNIFORM3FPROC, Uniform3f)                                                          \
    X(PFNGLUNIFORM4FVPROC, Uniform4fv)                                                        \
    X(PFNGLUNIFORMMATRIX4FVPROC, UniformMatrix4fv)                                            \
    X(PFNGLUSEPROGRAMPROC, UseProgram)                                                        \
    X(PFNGLVERTEXATTRIBDIVISORPROC, VertexAttribDivisor)                                      \
    X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer)                                      \
    X(PFNGLVIEWPORTPROC, Viewport)

namespace gl {
#define X(type, name) extern type name;
GL_FUNCTIONS(X)
#undef X

// Needs a current context. Throws if a function is missing.
void load();

// Compiles and links a program. Throws with the driver's log on error.
GLuint buildProgram(const std::string& vertexSource, const std::string& fragmentSource);
}  // namespace gl
