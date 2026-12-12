/* OpenGL loader replacement. iOS (and the Linux GLES test build) link
 * OpenGL ES 3.0 directly, so gl3w is not needed. */
#pragma once

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(__APPLE__) && TARGET_OS_IPHONE
#include <OpenGLES/ES3/gl.h>
#include <OpenGLES/ES3/glext.h>
#else
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#endif

#ifndef GL3W_OK
#define GL3W_OK 0
#endif
static inline int gl3wInit(void) { return GL3W_OK; }
