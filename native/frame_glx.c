#define GL_GLEXT_PROTOTYPES
#include <GL/glx.h>
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#define XR_USE_PLATFORM_XLIB
#define XR_USE_GRAPHICS_API_OPENGL
#include "openxr/openxr.h"
#include "openxr/openxr_platform.h"

static SDL_Window *window;
static SDL_GLContext context;
static XrGraphicsBindingOpenGLXlibKHR binding;

void Frame_CreateContext(void) {
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) goto fail;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    window = SDL_CreateWindow("Lambda1VR", 0, 0, 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!window || !(context = SDL_GL_CreateContext(window))) goto fail;
    binding.type = XR_TYPE_GRAPHICS_BINDING_OPENGL_XLIB_KHR;
    binding.xDisplay = glXGetCurrentDisplay();
    binding.glxContext = glXGetCurrentContext();
    binding.glxDrawable = glXGetCurrentDrawable();
    if (!binding.xDisplay || !binding.glxContext || !binding.glxDrawable) goto fail;
    unsigned int id = 0;
    glXQueryDrawable(binding.xDisplay, binding.glxDrawable, GLX_FBCONFIG_ID, &id);
    int attributes[] = { GLX_FBCONFIG_ID, (int)id, None };
    int count = 0;
    GLXFBConfig *configs = glXChooseFBConfig(binding.xDisplay, DefaultScreen(binding.xDisplay), attributes, &count);
    if (!configs || count != 1) goto fail;
    binding.glxFBConfig = configs[0];
    XFree(configs);
    XVisualInfo *visual = glXGetVisualFromFBConfig(binding.xDisplay, binding.glxFBConfig);
    if (!visual) goto fail;
    binding.visualid = visual->visualid;
    XFree(visual);
    return;
fail:
    fprintf(stderr, "Lambda1VR could not create the GLX graphics binding: %s\n", SDL_GetError());
    exit(1);
}
const void *Frame_GraphicsBinding(void) { return &binding; }
void Frame_DestroyContext(void) {
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

// OpenXR binds the eye for drawing only. Reading the default GLX window
// produces a black save preview. Scale the eye before crossing back to the CPU.
int Frame_ReadPreview(int width, int height, int w, int h, void *pixels)
{
    GLint eye, read, renderbuffer;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &eye);
    if (!eye) return 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);

    GLuint fbo, color;
    glGenRenderbuffers(1, &color);
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    int ready = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (ready) {
        GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, eye);
        glBlitFramebuffer(0, 0, width, height, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        if (scissor) glEnable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, eye);
    glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
    glDeleteFramebuffers(1, &fbo);
    glDeleteRenderbuffers(1, &color);
    return ready;
}
