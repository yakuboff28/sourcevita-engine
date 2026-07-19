#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

// Pull in engine type definitions (uint64, etc.)
#include "tier0/basetypes.h"

// ============================================================
// Minimal GL type definitions (no GL headers available on Vita)
// ============================================================
typedef unsigned int   GLenum;
typedef unsigned char  GLboolean;
typedef unsigned int   GLbitfield;
typedef signed char    GLbyte;
typedef short          GLshort;
typedef int            GLint;
typedef int            GLsizei;
typedef unsigned char  GLubyte;
typedef unsigned short GLushort;
typedef unsigned int   GLuint;
typedef float          GLfloat;
typedef float          GLclampf;
typedef double         GLdouble;
typedef double         GLclampd;
typedef char           GLchar;
typedef void           GLvoid;
typedef float          GLclampf;
typedef ptrdiff_t      GLintptr;
typedef ptrdiff_t      GLsizeiptr;
typedef uint64_t       GLuint64;
typedef void *         GLsync;

// GL constants needed by the constructor body
#define GL_NO_ERROR                0
#define GL_VERSION                 0x1F02
#define GL_VENDOR                  0x1F00
#define GL_RENDERER                0x1F01
#define GL_EXTENSIONS              0x1F03
#define GL_FRAMEBUFFER_COMPLETE    0x8CD5

// APIENTRY is empty on non-Windows platforms
#define APIENTRY
#define _APIENTRY

// ============================================================
// Forward declaration
// ============================================================
void *VoidFnPtrLookup_GlMgr(const char *fn, bool &okay, const bool bRequired, void *fallback);

// ============================================================
// CDynamicFunctionOpenGL templates (from glentrypoints.h)
// ============================================================
template < class FunctionType, typename Result >
class CDynamicFunctionOpenGLBase
{
public:
    CDynamicFunctionOpenGLBase() : m_pFn(NULL) {}
    CDynamicFunctionOpenGLBase(const char *fn, FunctionType fallback=NULL) : m_pFn(NULL)
    {
        Lookup(fn, fallback);
    }
    CDynamicFunctionOpenGLBase(const char *fn, bool &okay, FunctionType fallback=NULL) : m_pFn(NULL)
    {
        Lookup(fn, okay, fallback);
    }

    bool Lookup(const char *fn, bool &okay, FunctionType fallback=NULL)
    {
        if (!okay)
            return false;
        else if (this->m_pFn == NULL)
        {
            this->m_pFn = (FunctionType) VoidFnPtrLookup_GlMgr(fn, okay, false, (void *) fallback);
            this->SetFuncName( fn );
        }
        okay = m_pFn != NULL;
        return okay;
    }

    bool Lookup(const char *fn, FunctionType fallback=NULL)
    {
        bool okay = true;
        return Lookup(fn, okay, fallback);
    }

    void Reset() { m_pFn = NULL; }
    void Force(FunctionType ptr) { m_pFn = ptr; }
    FunctionType Pointer() const { return m_pFn; }

    // When GL_USE_EXECUTE_HELPER_FOR_ALL_API_CALLS is not defined:
    operator FunctionType() const { return m_pFn; }

    operator bool () const { return m_pFn != NULL; }
    bool operator !() const { return m_pFn == NULL; }

protected:
    FunctionType m_pFn;
    inline void SetFuncName(const char *pFn) { (void)pFn; }
};

template < const bool bRequired, class FunctionType, typename Result >
class CDynamicFunctionOpenGL : public CDynamicFunctionOpenGLBase< FunctionType, Result >
{
private:
    CDynamicFunctionOpenGL() {}

public:
    CDynamicFunctionOpenGL(const char *fn, FunctionType fallback=NULL)
    {
        bool okay = true;
        Lookup(fn, okay, fallback);
        this->SetFuncName( fn );
    }

    CDynamicFunctionOpenGL(const char *fn, bool &okay, FunctionType fallback=NULL)
    {
        Lookup(fn, okay, fallback);
        this->SetFuncName( fn );
    }

    bool Lookup(const char *fn, bool &okay, FunctionType fallback=NULL)
    {
        if (this->m_pFn == NULL)
        {
            this->m_pFn = (FunctionType) VoidFnPtrLookup_GlMgr(fn, okay, bRequired, (void *) fallback);
            this->SetFuncName( fn );
        }
        return okay;
    }
};

// ============================================================
// Enums from glentrypoints.h
// ============================================================
enum GLDriverStrings_t
{
    cGLVendorString,
    cGLRendererString,
    cGLVersionString,
    cGLExtensionsString,
    cGLTotalDriverStrings
};

enum GLDriverProvider_t
{
    cGLDriverProviderUnknown,
    cGLDriverProviderNVIDIA,
    cGLDriverProviderAMD,
    cGLDriverProviderIntel,
    cGLDriverProviderIntelOpenSource,
    cGLDriverProviderApple,
    cGLDriverProviderARM,
    cGLDriverProviderQualcomm,
    cGLDriverProviderImagination,
    cGLTotalDriverProviders
};

// ============================================================
// COpenGLEntryPoints class (identical layout to glentrypoints.h)
// ============================================================
class COpenGLEntryPoints
{
    COpenGLEntryPoints( const COpenGLEntryPoints & );
    COpenGLEntryPoints &operator= ( const COpenGLEntryPoints & );

public:
    COpenGLEntryPoints();
    ~COpenGLEntryPoints();

    void ClearEntryPoints();
    uint64 m_nTotalGLCycles, m_nTotalGLCalls;

    int m_nOpenGLVersionMajor;
    int m_nOpenGLVersionMinor;
    int m_nOpenGLVersionPatch;
    bool m_bHave_OpenGL;

    char *m_pGLDriverStrings[cGLTotalDriverStrings];
    GLDriverProvider_t m_nDriverProvider;

#define GL_EXT(x,glmajor,glminor) bool m_bHave_##x;
#define GL_FUNC(ext,req,ret,fn,arg,call) CDynamicFunctionOpenGL< req, ret (_APIENTRY *) arg, ret > fn;
#define GL_FUNC_VOID(ext,req,fn,arg,call) CDynamicFunctionOpenGL< req, void (_APIENTRY *) arg, void > fn;

#include "togles/glfuncs.inl"
#undef GL_FUNC_VOID
#undef GL_FUNC
#undef GL_EXT

    bool HasSwapTearExtension() const
    {
        return m_bHave_GLX_EXT_swap_control_tear;
    }
};

// ============================================================
// Global GL entry points pointer
// ============================================================
COpenGLEntryPoints *gGL = NULL;

// Callback pointer (unused in this implementation, but may be set by GetOpenGLEntryPoints)
typedef void * (*GL_GetProcAddressCallbackFunc_t)(const char *, bool &, const bool, void *);
GL_GetProcAddressCallbackFunc_t gGL_GetProcAddressCallback = NULL;

// ============================================================
// GL stub: default no-op stub for all GL functions
// Returns 0 so callers that check return values get a safe value
// ============================================================
extern "C" int VitaGL_Stub(void)
{
    return 0;
}

// Specialized stub for glGetString — returns valid version/vendor/renderer strings
extern "C" const GLubyte *VitaGL_glGetString(GLenum name)
{
    switch (name)
    {
        case GL_VENDOR:     return (const GLubyte *)"Vita3K";
        case GL_RENDERER:   return (const GLubyte *)"Vita3K OpenGL Renderer";
        case GL_VERSION:    return (const GLubyte *)"3.2.0";
        case GL_EXTENSIONS: return (const GLubyte *)"";
        default:            return (const GLubyte *)"";
    }
}

// ============================================================
// Direct extern linkage to real vitaGL implementations
// (compile-time resolution from libvitaGL.a, NOT runtime
//  vglGetProcAddress — avoids 0x24 NULL dereference crashes)
// ============================================================
extern "C" {
void glClear(GLbitfield mask);
void glClearColor(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha);
void glClearDepth(GLdouble depth);
void glViewport(GLint x, GLint y, GLsizei width, GLsizei height);
void glScissor(GLint x, GLint y, GLsizei width, GLsizei height);
void glGenFramebuffers(GLsizei n, GLuint *ids);
void glBindFramebuffer(GLenum target, GLuint framebuffer);
void glDeleteFramebuffers(GLsizei n, const GLuint *framebuffers);
void glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
void glFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer);
GLenum glCheckFramebufferStatus(GLenum target);
void glGenTextures(GLsizei n, GLuint *textures);
void glBindTexture(GLenum target, GLuint texture);
void glTexImage2D(GLenum target, GLint level, GLint internalFormat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void *data);
void glTexParameteri(GLenum target, GLenum pname, GLint param);
void glDeleteTextures(GLsizei n, const GLuint *textures);
void glGenRenderbuffers(GLsizei n, GLuint *renderbuffers);
void glBindRenderbuffer(GLenum target, GLuint renderbuffer);
void glRenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height);
void glDeleteRenderbuffers(GLsizei n, const GLuint *renderbuffers);
void glGenBuffers(GLsizei n, GLuint *buffers);
void glBindBuffer(GLenum target, GLuint buffer);
void glBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage);
void glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void *data);
void *glMapBuffer(GLenum target, GLenum access);
void *glMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access);
GLboolean glUnmapBuffer(GLenum target);
void glDeleteBuffers(GLsizei n, const GLuint *buffers);
void glBlitFramebuffer(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter);
void glReadBuffer(GLenum mode);
void glEnable(GLenum cap);
void glDisable(GLenum cap);
void glColorMask(GLboolean red, GLboolean green, GLboolean blue, GLboolean alpha);
void glDepthMask(GLboolean flag);
void glDepthFunc(GLenum func);
void glDepthRange(GLdouble nearVal, GLdouble farVal);
void glBlendFunc(GLenum sfactor, GLenum dfactor);
void glBlendEquation(GLenum mode);
void glCullFace(GLenum mode);
void glFrontFace(GLenum mode);
void glStencilFunc(GLenum func, GLint ref, GLuint mask);
void glStencilMask(GLuint mask);
void glStencilOp(GLenum fail, GLenum zfail, GLenum zpass);
void glUseProgram(GLuint program);
void glDeleteProgram(GLuint program);
void glGenQueries(GLsizei n, GLuint *ids);
void glDeleteQueries(GLsizei n, const GLuint *ids);
void glBeginQuery(GLenum target, GLuint id);
void glEndQuery(GLenum target);
void glGetQueryObjectiv(GLuint id, GLenum pname, GLint *params);
void glFlush(void);
void glFinish(void);
void glPixelStorei(GLenum pname, GLint param);
void glHint(GLenum target, GLenum mode);
void glGetIntegerv(GLenum pname, GLint *data);
void glGetBooleanv(GLenum pname, GLboolean *data);
void glGetFloatv(GLenum pname, GLfloat *data);
void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void *pixels);
void glGenerateMipmap(GLenum target);
void glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels);
// Rendering-critical functions (previously stubs):
void glActiveTexture(GLenum texture);
void glBindBufferBase(GLenum target, GLuint index, GLuint buffer);
void glBindBufferRange(GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size);
void glBindVertexArray(GLuint array);
void glGenVertexArrays(GLsizei n, GLuint *arrays);
void glDeleteVertexArrays(GLsizei n, const GLuint *arrays);
void glBlendEquationSeparate(GLenum modeRGB, GLenum modeAlpha);
void glBlendFuncSeparate(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha);
void glEnableVertexAttribArray(GLuint index);
void glDisableVertexAttribArray(GLuint index);
void glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized, GLsizei stride, const void *pointer);
void glVertexAttrib1f(GLuint index, GLfloat x);
void glVertexAttrib1fv(GLuint index, const GLfloat *v);
void glVertexAttrib2f(GLuint index, GLfloat x, GLfloat y);
void glVertexAttrib2fv(GLuint index, const GLfloat *v);
void glVertexAttrib3f(GLuint index, GLfloat x, GLfloat y, GLfloat z);
void glVertexAttrib3fv(GLuint index, const GLfloat *v);
void glVertexAttrib4f(GLuint index, GLfloat x, GLfloat y, GLfloat z, GLfloat w);
void glVertexAttrib4fv(GLuint index, const GLfloat *v);
void glDrawArrays(GLenum mode, GLint first, GLsizei count);
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices);
void glDrawRangeElements(GLenum mode, GLuint start, GLuint end, GLsizei count, GLenum type, const void *indices);
void glUniform1i(GLint location, GLint v0);
void glUniform1f(GLint location, GLfloat v0);
void glUniform2f(GLint location, GLfloat v0, GLfloat v1);
void glUniform3f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2);
void glUniform4f(GLint location, GLfloat v0, GLfloat v1, GLfloat v2, GLfloat v3);
void glUniform1iv(GLint location, GLsizei count, const GLint *value);
void glUniform1fv(GLint location, GLsizei count, const GLfloat *value);
void glUniform2fv(GLint location, GLsizei count, const GLfloat *value);
void glUniform3fv(GLint location, GLsizei count, const GLfloat *value);
void glUniform4fv(GLint location, GLsizei count, const GLfloat *value);
void glUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat *value);
void glUniformMatrix3fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat *value);
void glUniformMatrix2fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat *value);
void glGetUniformLocation(GLint *ret, ...);
void glGetAttribLocation(GLint *ret, ...);
    GLenum glGetError();
void glIsEnabled(GLenum cap);
void glGetDoublev(GLenum pname, GLdouble *data);
void glGetBufferParameteriv(GLenum target, GLenum pname, GLint *params);
void glGetFramebufferAttachmentParameteriv(GLenum target, GLenum attachment, GLenum pname, GLint *params);
void glPolygonMode(GLenum face, GLenum mode);
void glPolygonOffset(GLfloat factor, GLfloat units);
void glLineWidth(GLfloat width);
void glPointSize(GLfloat size);
void glShadeModel(GLenum mode);
void glTexParameterf(GLenum target, GLenum pname, GLfloat param);
void glTexParameteriv(GLenum target, GLenum pname, const GLint *params);
void glMatrixMode(GLenum mode);
void glLoadIdentity(void);
void glLoadMatrixf(const GLfloat *m);
void glLoadMatrixd(const GLdouble *m);
void glMultMatrixf(const GLfloat *m);
void glMultMatrixd(const GLdouble *m);
void glPushMatrix(void);
void glPopMatrix(void);
void glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z);
void glScalef(GLfloat x, GLfloat y, GLfloat z);
void glOrtho(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble nearVal, GLdouble farVal);
void glFrustum(GLdouble left, GLdouble right, GLdouble bottom, GLdouble top, GLdouble nearVal, GLdouble farVal);
void glDepthRangef(GLfloat nearVal, GLfloat farVal);
void glClearDepthf(GLfloat depth);
void glStencilFuncSeparate(GLenum face, GLenum func, GLint ref, GLuint mask);
void glStencilMaskSeparate(GLenum face, GLuint mask);
void glStencilOpSeparate(GLenum face, GLenum fail, GLenum zfail, GLenum zpass);
void glFlushMappedBufferRange(GLenum target, GLintptr offset, GLsizeiptr length);
void glBindSampler(GLuint unit, GLuint sampler);
void glGenSamplers(GLsizei n, GLuint *samplers);
void glDeleteSamplers(GLsizei n, const GLuint *samplers);
void glSamplerParameteri(GLuint sampler, GLenum pname, GLint param);
void glSamplerParameterf(GLuint sampler, GLenum pname, GLfloat param);
void glClearStencil(GLint s);
// Shader translator functions (previously excluded — suspected thread creation)
GLuint glCreateShader(GLenum shaderType);
void glShaderSource(GLuint shader, GLsizei count, const GLchar *const*string, const GLint *length);
void glCompileShader(GLuint shader);
void glLinkProgram(GLuint program);
GLuint glCreateProgram(void);
void glAttachShader(GLuint program, GLuint shader);
void glDeleteShader(GLuint shader);
void glGetShaderiv(GLuint shader, GLenum pname, GLint *params);
void glGetProgramiv(GLuint program, GLenum pname, GLint *params);
void glGetShaderInfoLog(GLuint shader, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
void glGetProgramInfoLog(GLuint program, GLsizei bufSize, GLsizei *length, GLchar *infoLog);
void glBindAttribLocation(GLuint program, GLuint index, const GLchar *name);
void glGetActiveUniform(GLuint program, GLuint index, GLsizei bufSize, GLsizei *length, GLint *size, GLenum *type, GLchar *name);
void glGetActiveAttrib(GLuint program, GLuint index, GLsizei bufSize, GLsizei *length, GLint *size, GLenum *type, GLchar *name);
    void glReleaseShaderCompiler(void);
// Added 2026-07-12: functions that exist in vitaGL but were missing from stubs
void glDrawRangeElementsBaseVertex(GLenum mode, GLuint start, GLuint end, GLsizei count, GLenum type, const void *indices, GLint baseVertex);
void glClientActiveTexture(GLenum texture);
void glCompressedTexImage2D(GLenum target, GLint level, GLenum internalformat, GLsizei width, GLsizei height, GLint border, GLsizei imageSize, const void *data);
}

// ============================================================
// VoidFnPtrLookup_GlMgr — called by CDynamicFunctionOpenGL
// constructor for each GL function. Returns real vitaGL
// implementations for critical functions, no-op stubs for rest.
// ============================================================
void *VoidFnPtrLookup_GlMgr(const char *fn, bool &okay, const bool bRequired, void *fallback)
{
    okay = true;

    // Specialized stub for glGetString — returns version strings
    if (strcmp(fn, "glGetString") == 0)
        return (void *)&VitaGL_glGetString;

    // Real vitaGL for all framebuffer operations
    if (strcmp(fn, "glClear") == 0)               return (void*)glClear;
    if (strcmp(fn, "glClearColor") == 0)           return (void*)glClearColor;
    if (strcmp(fn, "glClearDepth") == 0)           return (void*)glClearDepth;
    if (strcmp(fn, "glViewport") == 0)             return (void*)glViewport;
    if (strcmp(fn, "glScissor") == 0)              return (void*)glScissor;
    if (strcmp(fn, "glGenFramebuffers") == 0)      return (void*)glGenFramebuffers;
    if (strcmp(fn, "glBindFramebuffer") == 0)      return (void*)glBindFramebuffer;
    if (strcmp(fn, "glDeleteFramebuffers") == 0)   return (void*)glDeleteFramebuffers;
    if (strcmp(fn, "glFramebufferTexture2D") == 0) return (void*)glFramebufferTexture2D;
    if (strcmp(fn, "glFramebufferRenderbuffer") == 0) return (void*)glFramebufferRenderbuffer;
    if (strcmp(fn, "glCheckFramebufferStatus") == 0) return (void*)glCheckFramebufferStatus;
    if (strcmp(fn, "glGenTextures") == 0)          return (void*)glGenTextures;
    if (strcmp(fn, "glBindTexture") == 0)          return (void*)glBindTexture;
    if (strcmp(fn, "glTexImage2D") == 0)           return (void*)glTexImage2D;
    if (strcmp(fn, "glTexParameteri") == 0)        return (void*)glTexParameteri;
    if (strcmp(fn, "glDeleteTextures") == 0)       return (void*)glDeleteTextures;
    if (strcmp(fn, "glGenRenderbuffers") == 0)     return (void*)glGenRenderbuffers;
    if (strcmp(fn, "glBindRenderbuffer") == 0)     return (void*)glBindRenderbuffer;
    if (strcmp(fn, "glRenderbufferStorage") == 0)  return (void*)glRenderbufferStorage;
    if (strcmp(fn, "glDeleteRenderbuffers") == 0)  return (void*)glDeleteRenderbuffers;
    if (strcmp(fn, "glGenBuffers") == 0)           return (void*)glGenBuffers;
    if (strcmp(fn, "glBindBuffer") == 0)           return (void*)glBindBuffer;
    if (strcmp(fn, "glBufferData") == 0)           return (void*)glBufferData;
    if (strcmp(fn, "glBufferSubData") == 0)        return (void*)glBufferSubData;
    if (strcmp(fn, "glMapBuffer") == 0)            return (void*)glMapBuffer;
    if (strcmp(fn, "glMapBufferRange") == 0)       return (void*)glMapBufferRange;
    if (strcmp(fn, "glUnmapBuffer") == 0)          return (void*)glUnmapBuffer;
    if (strcmp(fn, "glDeleteBuffers") == 0)        return (void*)glDeleteBuffers;
    if (strcmp(fn, "glBlitFramebuffer") == 0)      return (void*)glBlitFramebuffer;
    if (strcmp(fn, "glReadBuffer") == 0)           return (void*)glReadBuffer;
    if (strcmp(fn, "glEnable") == 0)               return (void*)glEnable;
    if (strcmp(fn, "glDisable") == 0)              return (void*)glDisable;
    if (strcmp(fn, "glColorMask") == 0)            return (void*)glColorMask;
    if (strcmp(fn, "glDepthMask") == 0)            return (void*)glDepthMask;
    if (strcmp(fn, "glDepthFunc") == 0)            return (void*)glDepthFunc;
    if (strcmp(fn, "glDepthRange") == 0)           return (void*)glDepthRange;
    if (strcmp(fn, "glBlendFunc") == 0)            return (void*)glBlendFunc;
    if (strcmp(fn, "glBlendEquation") == 0)        return (void*)glBlendEquation;
    if (strcmp(fn, "glCullFace") == 0)             return (void*)glCullFace;
    if (strcmp(fn, "glFrontFace") == 0)            return (void*)glFrontFace;
    if (strcmp(fn, "glStencilFunc") == 0)          return (void*)glStencilFunc;
    if (strcmp(fn, "glStencilMask") == 0)          return (void*)glStencilMask;
    if (strcmp(fn, "glStencilOp") == 0)            return (void*)glStencilOp;
    if (strcmp(fn, "glUseProgram") == 0)           return (void*)glUseProgram;
    if (strcmp(fn, "glDeleteProgram") == 0)        return (void*)glDeleteProgram;
    if (strcmp(fn, "glGenQueries") == 0)           return (void*)glGenQueries;
    if (strcmp(fn, "glDeleteQueries") == 0)        return (void*)glDeleteQueries;
    if (strcmp(fn, "glBeginQuery") == 0)           return (void*)glBeginQuery;
    if (strcmp(fn, "glEndQuery") == 0)             return (void*)glEndQuery;
    if (strcmp(fn, "glGetQueryObjectiv") == 0)     return (void*)glGetQueryObjectiv;
    if (strcmp(fn, "glFlush") == 0)                return (void*)glFlush;
    if (strcmp(fn, "glFinish") == 0)               return (void*)glFinish;
    if (strcmp(fn, "glPixelStorei") == 0)           return (void*)glPixelStorei;
    if (strcmp(fn, "glHint") == 0)                 return (void*)glHint;
    if (strcmp(fn, "glGetIntegerv") == 0)          return (void*)glGetIntegerv;
    if (strcmp(fn, "glGetBooleanv") == 0)          return (void*)glGetBooleanv;
    if (strcmp(fn, "glGetFloatv") == 0)            return (void*)glGetFloatv;
    if (strcmp(fn, "glReadPixels") == 0)           return (void*)glReadPixels;
    if (strcmp(fn, "glGenerateMipmap") == 0)       return (void*)glGenerateMipmap;
    if (strcmp(fn, "glTexSubImage2D") == 0)        return (void*)glTexSubImage2D;
    if (strcmp(fn, "glCompressedTexImage2D") == 0) return (void*)glCompressedTexImage2D;
    // Rendering-critical functions
    if (strcmp(fn, "glActiveTexture") == 0)        return (void*)glActiveTexture;
    if (strcmp(fn, "glClientActiveTexture") == 0)  return (void*)glClientActiveTexture;
    if (strcmp(fn, "glBindBufferBase") == 0)       return (void*)glBindBufferBase;
    if (strcmp(fn, "glBindBufferRange") == 0)      return (void*)glBindBufferRange;
    if (strcmp(fn, "glBindVertexArray") == 0)      return (void*)glBindVertexArray;
    if (strcmp(fn, "glGenVertexArrays") == 0)      return (void*)glGenVertexArrays;
    if (strcmp(fn, "glDeleteVertexArrays") == 0)   return (void*)glDeleteVertexArrays;
    if (strcmp(fn, "glBlendEquationSeparate") == 0) return (void*)glBlendEquationSeparate;
    if (strcmp(fn, "glBlendFuncSeparate") == 0)    return (void*)glBlendFuncSeparate;
    if (strcmp(fn, "glEnableVertexAttribArray") == 0) return (void*)glEnableVertexAttribArray;
    if (strcmp(fn, "glDisableVertexAttribArray") == 0) return (void*)glDisableVertexAttribArray;
    if (strcmp(fn, "glVertexAttribPointer") == 0)  return (void*)glVertexAttribPointer;
    if (strcmp(fn, "glVertexAttrib1f") == 0)       return (void*)glVertexAttrib1f;
    if (strcmp(fn, "glVertexAttrib1fv") == 0)      return (void*)glVertexAttrib1fv;
    if (strcmp(fn, "glVertexAttrib2f") == 0)       return (void*)glVertexAttrib2f;
    if (strcmp(fn, "glVertexAttrib2fv") == 0)      return (void*)glVertexAttrib2fv;
    if (strcmp(fn, "glVertexAttrib3f") == 0)       return (void*)glVertexAttrib3f;
    if (strcmp(fn, "glVertexAttrib3fv") == 0)      return (void*)glVertexAttrib3fv;
    if (strcmp(fn, "glVertexAttrib4f") == 0)       return (void*)glVertexAttrib4f;
    if (strcmp(fn, "glVertexAttrib4fv") == 0)      return (void*)glVertexAttrib4fv;
    if (strcmp(fn, "glDrawArrays") == 0)           return (void*)glDrawArrays;
    if (strcmp(fn, "glDrawElements") == 0)         return (void*)glDrawElements;
    if (strcmp(fn, "glDrawRangeElements") == 0)    return (void*)glDrawRangeElements;
    if (strcmp(fn, "glDrawRangeElementsBaseVertex") == 0) return (void*)glDrawRangeElementsBaseVertex;
    if (strcmp(fn, "glUniform1i") == 0)            return (void*)glUniform1i;
    if (strcmp(fn, "glUniform1f") == 0)            return (void*)glUniform1f;
    if (strcmp(fn, "glUniform2f") == 0)            return (void*)glUniform2f;
    if (strcmp(fn, "glUniform3f") == 0)            return (void*)glUniform3f;
    if (strcmp(fn, "glUniform4f") == 0)            return (void*)glUniform4f;
    if (strcmp(fn, "glUniform1iv") == 0)           return (void*)glUniform1iv;
    if (strcmp(fn, "glUniform1fv") == 0)           return (void*)glUniform1fv;
    if (strcmp(fn, "glUniform2fv") == 0)           return (void*)glUniform2fv;
    if (strcmp(fn, "glUniform3fv") == 0)           return (void*)glUniform3fv;
    if (strcmp(fn, "glUniform4fv") == 0)           return (void*)glUniform4fv;
    if (strcmp(fn, "glUniformMatrix4fv") == 0)     return (void*)glUniformMatrix4fv;
    if (strcmp(fn, "glUniformMatrix2fv") == 0)     return (void*)glUniformMatrix2fv;
    if (strcmp(fn, "glUniformMatrix3fv") == 0)     return (void*)glUniformMatrix3fv;
    if (strcmp(fn, "glGetUniformLocation") == 0)   return (void*)glGetUniformLocation;
    if (strcmp(fn, "glGetAttribLocation") == 0)    return (void*)glGetAttribLocation;
    if (strcmp(fn, "glGetError") == 0)             return (void*)glGetError;
    if (strcmp(fn, "glIsEnabled") == 0)            return (void*)glIsEnabled;
    if (strcmp(fn, "glGetDoublev") == 0)           return (void*)glGetDoublev;
    if (strcmp(fn, "glGetBufferParameteriv") == 0) return (void*)glGetBufferParameteriv;
    if (strcmp(fn, "glGetFramebufferAttachmentParameteriv") == 0) return (void*)glGetFramebufferAttachmentParameteriv;
    if (strcmp(fn, "glPolygonMode") == 0)          return (void*)glPolygonMode;
    if (strcmp(fn, "glPolygonOffset") == 0)        return (void*)glPolygonOffset;
    if (strcmp(fn, "glLineWidth") == 0)            return (void*)glLineWidth;
    if (strcmp(fn, "glPointSize") == 0)            return (void*)glPointSize;
    if (strcmp(fn, "glShadeModel") == 0)           return (void*)glShadeModel;
    if (strcmp(fn, "glTexParameterf") == 0)        return (void*)glTexParameterf;
    if (strcmp(fn, "glTexParameteriv") == 0)       return (void*)glTexParameteriv;
    if (strcmp(fn, "glMatrixMode") == 0)           return (void*)glMatrixMode;
    if (strcmp(fn, "glLoadIdentity") == 0)         return (void*)glLoadIdentity;
    if (strcmp(fn, "glLoadMatrixf") == 0)          return (void*)glLoadMatrixf;
    if (strcmp(fn, "glLoadMatrixd") == 0)          return (void*)glLoadMatrixd;
    if (strcmp(fn, "glMultMatrixf") == 0)          return (void*)glMultMatrixf;
    if (strcmp(fn, "glMultMatrixd") == 0)          return (void*)glMultMatrixd;
    if (strcmp(fn, "glPushMatrix") == 0)           return (void*)glPushMatrix;
    if (strcmp(fn, "glPopMatrix") == 0)            return (void*)glPopMatrix;
    if (strcmp(fn, "glTranslatef") == 0)           return (void*)glTranslatef;
    if (strcmp(fn, "glRotatef") == 0)              return (void*)glRotatef;
    if (strcmp(fn, "glScalef") == 0)               return (void*)glScalef;
    if (strcmp(fn, "glOrtho") == 0)                return (void*)glOrtho;
    if (strcmp(fn, "glFrustum") == 0)              return (void*)glFrustum;
    if (strcmp(fn, "glDepthRangef") == 0)          return (void*)glDepthRangef;
    if (strcmp(fn, "glClearDepthf") == 0)          return (void*)glClearDepthf;
    if (strcmp(fn, "glStencilFuncSeparate") == 0)  return (void*)glStencilFuncSeparate;
    if (strcmp(fn, "glStencilMaskSeparate") == 0)  return (void*)glStencilMaskSeparate;
    if (strcmp(fn, "glStencilOpSeparate") == 0)    return (void*)glStencilOpSeparate;
    if (strcmp(fn, "glFlushMappedBufferRange") == 0) return (void*)glFlushMappedBufferRange;
    if (strcmp(fn, "glBindSampler") == 0)          return (void*)glBindSampler;
    if (strcmp(fn, "glGenSamplers") == 0)          return (void*)glGenSamplers;
    if (strcmp(fn, "glDeleteSamplers") == 0)       return (void*)glDeleteSamplers;
    if (strcmp(fn, "glSamplerParameteri") == 0)    return (void*)glSamplerParameteri;
    if (strcmp(fn, "glSamplerParameterf") == 0)    return (void*)glSamplerParameterf;
    if (strcmp(fn, "glClearStencil") == 0)         return (void*)glClearStencil;
    // Shader translator functions
    if (strcmp(fn, "glCreateShader") == 0)         return (void*)glCreateShader;
    if (strcmp(fn, "glShaderSource") == 0)         return (void*)glShaderSource;
    if (strcmp(fn, "glCompileShader") == 0)        return (void*)glCompileShader;
    if (strcmp(fn, "glLinkProgram") == 0)          return (void*)glLinkProgram;
    if (strcmp(fn, "glCreateProgram") == 0)        return (void*)glCreateProgram;
    if (strcmp(fn, "glAttachShader") == 0)         return (void*)glAttachShader;
    if (strcmp(fn, "glDeleteShader") == 0)         return (void*)glDeleteShader;
    if (strcmp(fn, "glGetShaderiv") == 0)          return (void*)glGetShaderiv;
    if (strcmp(fn, "glGetProgramiv") == 0)         return (void*)glGetProgramiv;
    if (strcmp(fn, "glGetShaderInfoLog") == 0)     return (void*)glGetShaderInfoLog;
    if (strcmp(fn, "glGetProgramInfoLog") == 0)    return (void*)glGetProgramInfoLog;
    if (strcmp(fn, "glBindAttribLocation") == 0)   return (void*)glBindAttribLocation;
    if (strcmp(fn, "glGetActiveUniform") == 0)     return (void*)glGetActiveUniform;
    if (strcmp(fn, "glGetActiveAttrib") == 0)      return (void*)glGetActiveAttrib;
    if (strcmp(fn, "glReleaseShaderCompiler") == 0) return (void*)glReleaseShaderCompiler;

    // If a fallback was provided (from GL_FUNC initializer), use it
    if (fallback)
        return fallback;

    // Generic no-op stub for anything else
    return (void *)&VitaGL_Stub;
}

// ============================================================
// GetOpenGLEntryPoints — creates COpenGLEntryPoints with
// no-op stubs for all GL functions, avoiding NULL derefs.
// Must match DLL_IMPORT in glentrypoints.h (extern "C").
// ============================================================
extern "C" COpenGLEntryPoints *GetOpenGLEntryPoints(GL_GetProcAddressCallbackFunc_t callback)
{
    if (gGL == NULL)
    {
        gGL_GetProcAddressCallback = callback;
        gGL = new COpenGLEntryPoints();
    }
    return gGL;
}

extern "C" void ClearOpenGLEntryPoints()
{
    if (gGL)
    {
        gGL->ClearEntryPoints();
    }
}

// ============================================================
// COpenGLEntryPoints constructor
// All function pointers set to VitaGL_Stub (no-op),
// extension bools set to false (key ones overridden in body),
// version reported as 3.2.0
// ============================================================
COpenGLEntryPoints::COpenGLEntryPoints()
    : m_nTotalGLCycles(0)
    , m_nTotalGLCalls(0)
    , m_nOpenGLVersionMajor(3)
    , m_nOpenGLVersionMinor(2)
    , m_nOpenGLVersionPatch(0)
    , m_bHave_OpenGL(true)
    // All extension bools start false
    #define GL_EXT(x,glmajor,glminor) , m_bHave_##x(false)
    // All function pointers: try vitaGL first, fall back to VitaGL_Stub
    // Pass extension flag so it's updated when vitaGL has the function
    #define GL_FUNC(ext,req,ret,fn,arg,call) , fn(#fn, m_bHave_##ext, (ret (*) arg)&VitaGL_Stub)
    #define GL_FUNC_VOID(ext,req,fn,arg,call) , fn(#fn, m_bHave_##ext, (void (*) arg)&VitaGL_Stub)
    #include "togles/glfuncs.inl"
    #undef GL_FUNC_VOID
    #undef GL_FUNC
    #undef GL_EXT
{
    // Override key extensions that the engine expects
    m_bHave_GL_ARB_framebuffer_object = true;
    m_bHave_GL_EXT_framebuffer_object = true;
    m_bHave_GL_EXT_framebuffer_blit = true;
    m_bHave_GL_ARB_map_buffer_range = true;
    m_bHave_GL_ARB_occlusion_query = true;
    m_bHave_GL_ARB_vertex_buffer_object = true;
    m_bHave_GL_ARB_debug_output = true;
    m_bHave_GL_ARB_sync = true;
    m_bHave_GL_EXT_texture_sRGB_decode = true;

    // Extensions we explicitly disable (not available on Vita3K)
    m_bHave_GL_EXT_direct_state_access = false;
    m_bHave_GL_EXT_buffer_storage = false;
    m_bHave_GL_NV_bindless_texture = false;
    m_bHave_GL_AMD_pinned_memory = false;

    // Populate driver strings
    m_pGLDriverStrings[cGLVendorString] = strdup("Vita3K");
    m_pGLDriverStrings[cGLRendererString] = strdup("Vita3K OpenGL Renderer");
    m_pGLDriverStrings[cGLVersionString] = strdup("3.2.0");
    m_pGLDriverStrings[cGLExtensionsString] = strdup("");

    m_nDriverProvider = cGLDriverProviderUnknown;

    fprintf(stderr, "VitaGL_Stubs: COpenGLEntryPoints initialized with no-op stubs (v3.2.0)\n");
}

COpenGLEntryPoints::~COpenGLEntryPoints()
{
    for (int i = 0; i < cGLTotalDriverStrings; i++)
    {
        free(m_pGLDriverStrings[i]);
        m_pGLDriverStrings[i] = NULL;
    }
}

void COpenGLEntryPoints::ClearEntryPoints()
{
    #define GL_EXT(x,glmajor,glminor)
    #define GL_FUNC(ext,req,ret,fn,arg,call) fn.Force( NULL );
    #define GL_FUNC_VOID(ext,req,fn,arg,call) fn.Force( NULL );
    #include "togles/glfuncs.inl"
    #undef GL_FUNC_VOID
    #undef GL_FUNC
    #undef GL_EXT
}
