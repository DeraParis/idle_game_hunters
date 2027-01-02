#include "frontend/PostProcess.hpp"

#include <stdexcept>

#include "frontend/Drawing.hpp"
#include "frontend/ShadersHigh.hpp"

PostProcess::PostProcess(const GraphicsParameters& parameters, int samples) : p_(parameters) {
    GLint most = 0;
    gl::GetIntegerv(GL_MAX_SAMPLES, &most);
    samples_ = std::clamp(samples, 0, int(most));
    const auto build = [](const char* fragment) { return gl::buildProgram(shaders::kScreenVertex, fragment); };
    cornerProgram_ = build(shaders::kCornerFragment);
    blurProgram_ = build(shaders::kCornerBlurFragment);
    smallerProgram_ = build(shaders::kSmallerFragment);
    largerProgram_ = build(shaders::kLargerFragment);
    finalProgram_ = build(shaders::kFinalFragment);
    emptyVertexArray_ = createVertexArray();
}

PostProcess::Target PostProcess::createTarget(int width, int height, GLenum format) {
    Target target{0, 0, std::max(1, width), std::max(1, height)};
    gl::GenTextures(1, &target.texture);
    gl::BindTexture(GL_TEXTURE_2D, target.texture);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GLint(format), target.width, target.height, 0, GL_RGBA, GL_FLOAT, nullptr);
    for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) gl::TexParameteri(GL_TEXTURE_2D, filter, GL_LINEAR);
    for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) gl::TexParameteri(GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
    gl::GenFramebuffers(1, &target.framebuffer);
    gl::BindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
    return target;
}

void PostProcess::remove(Target& target) {
    if (target.framebuffer) gl::DeleteFramebuffers(1, &target.framebuffer);
    if (target.texture) gl::DeleteTextures(1, &target.texture);
    target = {};
}

void PostProcess::resize(int width, int height) {
    if (width == width_ && height == height_) return;
    width_ = width, height_ = height;
    for (Target* target : {&scene_, &corners_, &softCorners_}) remove(*target);
    for (Target& glow : glows_) remove(glow);
    if (sceneFramebuffer_) {
        gl::DeleteFramebuffers(1, &sceneFramebuffer_);
        gl::DeleteRenderbuffers(1, &sceneColor_);
        gl::DeleteRenderbuffers(1, &sceneDepth_);
        gl::DeleteTextures(1, &depth_);
    }
    const auto check = [] {
        if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("cannot create the image of the high quality: set graphics.quality to simple");
    };
    gl::GenFramebuffers(1, &sceneFramebuffer_);
    gl::BindFramebuffer(GL_FRAMEBUFFER, sceneFramebuffer_);
    const auto renderbuffer = [&](GLuint& buffer, GLenum format, GLenum attachment) {
        gl::GenRenderbuffers(1, &buffer);
        gl::BindRenderbuffer(GL_RENDERBUFFER, buffer);
        gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, samples_, format, width, height);
        gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, attachment, GL_RENDERBUFFER, buffer);
    };
    renderbuffer(sceneColor_, GL_RGBA16F, GL_COLOR_ATTACHMENT0);
    renderbuffer(sceneDepth_, GL_DEPTH_COMPONENT32F, GL_DEPTH_ATTACHMENT);
    check();

    scene_ = createTarget(width, height, GL_RGBA16F);
    gl::GenTextures(1, &depth_);
    gl::BindTexture(GL_TEXTURE_2D, depth_);
    gl::TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    for (const GLenum filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) gl::TexParameteri(GL_TEXTURE_2D, filter, GL_NEAREST);
    for (const GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) gl::TexParameteri(GL_TEXTURE_2D, wrap, GL_CLAMP_TO_EDGE);
    gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth_, 0);
    check();
    corners_ = createTarget((width + 1) / 2, (height + 1) / 2, GL_RGBA16F);
    softCorners_ = createTarget((width + 1) / 2, (height + 1) / 2, GL_RGBA16F);
    for (int i = 0; i < kGlows; ++i) glows_[size_t(i)] = createTarget(width >> (i + 1), height >> (i + 1), GL_RGBA16F);
}

void PostProcess::begin(int width, int height) {
    resize(width, height);
    gl::BindFramebuffer(GL_FRAMEBUFFER, sceneFramebuffer_);
    gl::Viewport(0, 0, width, height);
}

void PostProcess::drawTo(const Target& target) {
    gl::BindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    gl::Viewport(0, 0, target.width, target.height);
}

void PostProcess::bind(int unit, GLuint texture) {
    gl::ActiveTexture(GL_TEXTURE0 + GLenum(unit));
    gl::BindTexture(GL_TEXTURE_2D, texture);
}

void PostProcess::end(int bottom, float nearPlane, float farPlane, float tangent, float aspect) {
    gl::BindFramebuffer(GL_READ_FRAMEBUFFER, sceneFramebuffer_);
    gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, scene_.framebuffer);
    gl::BlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    gl::Disable(GL_DEPTH_TEST);
    gl::BindVertexArray(emptyVertexArray_);
    const auto fill = [] { gl::DrawArrays(GL_TRIANGLES, 0, 3); };
    const Vec3 lens{nearPlane, farPlane, 0}, view{tangent * aspect, tangent, 0};

    gl::UseProgram(cornerProgram_);
    bind(0, depth_);
    set(cornerProgram_, "uDepth", 0);
    set(cornerProgram_, "uLens", lens);
    set(cornerProgram_, "uView", view);
    drawTo(corners_);
    fill();
    gl::UseProgram(blurProgram_);
    bind(0, corners_.texture);
    set(blurProgram_, "uImage", 0);
    drawTo(softCorners_);
    fill();

    gl::UseProgram(smallerProgram_);
    set(smallerProgram_, "uImage", 0);
    for (int i = 0; i < kGlows; ++i) {
        bind(0, i ? glows_[size_t(i - 1)].texture : scene_.texture);
        set(smallerProgram_, "uFirst", i == 0);
        drawTo(glows_[size_t(i)]);
        fill();
    }
    gl::UseProgram(largerProgram_);
    set(largerProgram_, "uImage", 0);
    gl::Enable(GL_BLEND);
    gl::BlendFunc(GL_ONE, GL_ONE);
    for (int i = kGlows - 1; i > 0; --i) {
        bind(0, glows_[size_t(i)].texture);
        drawTo(glows_[size_t(i - 1)]);
        fill();
    }
    gl::BlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl::Disable(GL_BLEND);

    gl::BindFramebuffer(GL_FRAMEBUFFER, 0);
    gl::Viewport(0, bottom, width_, height_);
    gl::UseProgram(finalProgram_);
    bind(0, scene_.texture);
    bind(1, glows_[0].texture);
    bind(2, softCorners_.texture);
    set(finalProgram_, "uScene", 0);
    set(finalProgram_, "uGlow", 1);
    set(finalProgram_, "uCorners", 2);
    set(finalProgram_, "uExposure", p_.exposure);
    set(finalProgram_, "uBloom", p_.bloom / float(kGlows));
    set(finalProgram_, "uCornerStrength", p_.ambient_occlusion);
    fill();
    gl::ActiveTexture(GL_TEXTURE0);
    gl::Enable(GL_DEPTH_TEST);
}
