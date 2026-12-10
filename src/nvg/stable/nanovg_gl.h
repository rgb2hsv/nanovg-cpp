//
// Copyright (c) 2009-2013 Mikko Mononen memon@inside.org
//
// This software is provided 'as-is', without any express or implied
// warranty.  In no event will the authors be held liable for any damages
// arising from the use of this software.
// Permission is granted to anyone to use this software for any purpose,
// including commercial applications, and to alter it and redistribute it
// freely, subject to the following restrictions:
// 1. The origin of this software must not be misrepresented; you must not
//    claim that you wrote the original software. If you use this software
//    in a product, an acknowledgment in the product documentation would be
//    appreciated but is not required.
// 2. Altered source versions must be plainly marked as such, and must not be
//    misrepresented as being the original software.
// 3. This notice may not be removed or altered from any source distribution.
//
#ifndef NANOVG_GL_H
#define NANOVG_GL_H

#ifdef __cplusplus
extern "C" {
#endif

// Create flags (NVG_ANTIALIAS, NVG_STENCIL_STROKES, NVG_DEBUG) are declared in nanovg.h and shared with nanovg_vk.h.

#if defined NANOVG_GL2_IMPLEMENTATION
#define NANOVG_GL2 1
#define NANOVG_GL_IMPLEMENTATION 1
#elif defined NANOVG_GL3_IMPLEMENTATION
#define NANOVG_GL3 1
#define NANOVG_GL_IMPLEMENTATION 1
#define NANOVG_GL_USE_UNIFORMBUFFER 1
#elif defined NANOVG_GLES2_IMPLEMENTATION
#define NANOVG_GLES2 1
#define NANOVG_GL_IMPLEMENTATION 1
#elif defined NANOVG_GLES3_IMPLEMENTATION
#define NANOVG_GLES3 1
#define NANOVG_GL_IMPLEMENTATION 1
#endif

#define NANOVG_GL_USE_STATE_FILTER (1)

// Creates NanoVG contexts for different OpenGL (ES) versions.
// Flags should be combination of the create flags above.

#if defined NANOVG_GL2

NVGcontext* nvgCreateGL2(int flags);
void nvgDeleteGL2(NVGcontext* ctx);

int nvglCreateImageFromHandleGL2(NVGcontext* ctx, GLuint textureId, int w, int h, int flags);
GLuint nvglImageHandleGL2(NVGcontext* ctx, int image);

#endif

#if defined NANOVG_GL3

NVGcontext* nvgCreateGL3(int flags);
void nvgDeleteGL3(NVGcontext* ctx);

int nvglCreateImageFromHandleGL3(NVGcontext* ctx, GLuint textureId, int w, int h, int flags);
GLuint nvglImageHandleGL3(NVGcontext* ctx, int image);

#endif

#if defined NANOVG_GLES2

NVGcontext* nvgCreateGLES2(int flags);
void nvgDeleteGLES2(NVGcontext* ctx);

int nvglCreateImageFromHandleGLES2(NVGcontext* ctx, GLuint textureId, int w, int h, int flags);
GLuint nvglImageHandleGLES2(NVGcontext* ctx, int image);

#endif

#if defined NANOVG_GLES3

NVGcontext* nvgCreateGLES3(int flags);
void nvgDeleteGLES3(NVGcontext* ctx);

int nvglCreateImageFromHandleGLES3(NVGcontext* ctx, GLuint textureId, int w, int h, int flags);
GLuint nvglImageHandleGLES3(NVGcontext* ctx, int image);

#endif

// These are additional flags on top of NVGimageFlags.
enum NVGimageFlagsGL {
    NVG_IMAGE_NODELETE = 1 << 16,  // Do not delete GL texture handle.
};

#ifdef __cplusplus
}
#endif

#endif /* NANOVG_GL_H */

#ifdef NANOVG_GL_IMPLEMENTATION

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "nanovg.h"
#include "nanovg_blur.h"

// Image blur (renderBlurImage) renders into textures, so it needs framebuffer objects: core in GL3 and GLES, and
// on GL2 only where nanovg_gl_utils.h also assumes them (Apple). Kept in step with nanovg_gl.hpp.
#if defined(NANOVG_GL3) || defined(NANOVG_GLES2) || defined(NANOVG_GLES3)
#define NANOVG_GL_BLUR 1
#elif defined(NANOVG_GL2) && defined(__APPLE__)
#include <OpenGL/glext.h>
#define NANOVG_GL_BLUR 1
#else
#define NANOVG_GL_BLUR 0
#endif

#if NANOVG_GL_BLUR
enum GLNVGblurLoc { GLNVG_BLUR_TEX, GLNVG_BLUR_TEXEL, GLNVG_BLUR_MODE, GLNVG_BLUR_NTAPS, GLNVG_BLUR_CENTER, GLNVG_BLUR_TAPS, GLNVG_BLUR_KAWASE, GLNVG_BLUR_PREMULIN, GLNVG_BLUR_UNPREMULOUT, GLNVG_BLUR_MAX_LOCS };
enum GLNVGcombLoc { GLNVG_COMB_TEX, GLNVG_COMB_XROW, GLNVG_COMB_YROW, GLNVG_COMB_SHAPE, GLNVG_COMB_ALPHAS, GLNVG_COMB_SRCSIZE, GLNVG_COMB_FLIPY, GLNVG_COMB_LEVEL, GLNVG_COMB_LEVELS, GLNVG_COMB_MAX_LOCS };
struct GLNVGblurScratch {
    GLuint tex;
    int slot, w, h;
    unsigned int lastUse;
    unsigned int call;  // the blur call that last used it
};
typedef struct GLNVGblurScratch GLNVGblurScratch;
// A variable blur keeps its levels and accumulator (slots >= 2) for the whole call: at most NVG_BLUR_SLOTS - 2
// of them, so the ping-pong targets always have entries to cycle through.
#define GLNVG_BLUR_SCRATCH (NVG_BLUR_SLOTS + 4)
// Scratch endpoints resolved so far in one blur call (levels stay resolved for the combine steps).
typedef struct GLNVGblurSlots {
    GLuint tex[NVG_BLUR_SLOTS];
    int w[NVG_BLUR_SLOTS], h[NVG_BLUR_SLOTS];
} GLNVGblurSlots;
#endif

enum GLNVGuniformLoc { GLNVG_LOC_VIEWSIZE, GLNVG_LOC_TEX, GLNVG_LOC_FRAG, GLNVG_MAX_LOCS };

enum GLNVGshaderType { NSVG_SHADER_FILLGRAD, NSVG_SHADER_FILLIMG, NSVG_SHADER_SIMPLE, NSVG_SHADER_IMG, NSVG_SHADER_GRADMASK };

#if NANOVG_GL_USE_UNIFORMBUFFER
enum GLNVGuniformBindings {
    GLNVG_FRAG_BINDING = 0,
};
#endif

struct GLNVGshader {
    GLuint prog;
    GLuint frag;
    GLuint vert;
    GLint loc[GLNVG_MAX_LOCS];
};
typedef struct GLNVGshader GLNVGshader;

struct GLNVGtexture {
    int id;
    GLuint tex;
    int width, height;
    int type;
    int flags;
};
typedef struct GLNVGtexture GLNVGtexture;

struct GLNVGblend {
    GLenum srcRGB;
    GLenum dstRGB;
    GLenum srcAlpha;
    GLenum dstAlpha;
};
typedef struct GLNVGblend GLNVGblend;

enum GLNVGcallType {
    GLNVG_NONE = 0,
    GLNVG_FILL,
    GLNVG_CONVEXFILL,
    GLNVG_STROKE,
    GLNVG_TRIANGLES,
};

struct GLNVGcall {
    int type;
    int image;
    int pathOffset;
    int pathCount;
    int triangleOffset;
    int triangleCount;
    int uniformOffset;
    GLNVGblend blendFunc;
};
typedef struct GLNVGcall GLNVGcall;

struct GLNVGpath {
    int fillOffset;
    int fillCount;
    int strokeOffset;
    int strokeCount;
};
typedef struct GLNVGpath GLNVGpath;

struct GLNVGfragUniforms {
#if NANOVG_GL_USE_UNIFORMBUFFER
    float scissorMat[12];  // matrices are actually 3 vec4s
    float paintMat[12];
    struct NVGcolor innerCol;
    struct NVGcolor outerCol;
    float scissorExt[2];
    float scissorScale[2];
    float extent[2];
    float radius;
    float feather;
    float strokeMult;
    float strokeThr;
    int lineStyle;
    int texType;
    int type;
    int shapeType;  // NVGshapeType; 0 = none
    float shapeAA;
    float shapeStrokeHalf;
    float shapeMat[12];  // device -> shape space
    float shapeRect[4];  // NVGshape.params[0..3]
    float shapeGrid[4];  // NVGshape.params[4..7]
    float strokeEffect[4];  // stroke effect (Params::renderStrokeEffect): w > 0 inner shadow, w < 0 Gaussian blur, 0 off
#else
// note: after modifying layout or size of uniform array,
// don't forget to also update the fragment shader source!
#define NANOVG_GL_UNIFORMARRAY_SIZE 18
    union {
        struct {
            float scissorMat[12];  // matrices are actually 3 vec4s
            float paintMat[12];
            struct NVGcolor innerCol;
            struct NVGcolor outerCol;
            float scissorExt[2];
            float scissorScale[2];
            float extent[2];
            float radius;
            float feather;
            float strokeMult;
            float strokeThr;
            float lineStyle;
            float texType;
            float type;
            float shapeType;  // NVGshapeType; 0 = none
            float shapeAA;
            float shapeStrokeHalf;
            float shapeMat[12];  // device -> shape space
            float shapeRect[4];  // NVGshape.params[0..3]
            float shapeGrid[4];  // NVGshape.params[4..7]
            float strokeEffect[4];  // stroke effect (Params::renderStrokeEffect): w > 0 inner shadow, w < 0 Gaussian blur, 0 off
        };
        float uniformArray[NANOVG_GL_UNIFORMARRAY_SIZE][4];
    };
#endif
};
typedef struct GLNVGfragUniforms GLNVGfragUniforms;

struct GLNVGcontext {
    GLNVGshader shader;
    GLNVGtexture* textures;
    float view[2];
    int ntextures;
    int ctextures;
    int textureId;
    GLuint vertBuf;
#if defined NANOVG_GL3
    GLuint vertArr;
#endif
#if NANOVG_GL_USE_UNIFORMBUFFER
    GLuint fragBuf;
#endif
    int fragSize;
    int flags;

    // Per frame buffers
    GLNVGcall* calls;
    int ccalls;
    int ncalls;
    GLNVGpath* paths;
    int cpaths;
    int npaths;
    struct NVGvertex* verts;
    int cverts;
    int nverts;
    unsigned char* uniforms;
    int cuniforms;
    int nuniforms;

// cached state
#if NANOVG_GL_USE_STATE_FILTER
    GLuint boundTexture;
    GLuint stencilMask;
    GLenum stencilFunc;
    GLint stencilFuncRef;
    GLuint stencilFuncMask;
    GLNVGblend blendFunc;
#endif

    int dummyTex;

#if NANOVG_GL_BLUR
    // Image blur: one program for every step kind, one adding a weighted level of a variable blur, an FBO, a
    // full-screen triangle and cached scratch targets.
    GLuint blurProg, blurVert, blurFrag, blurFbo, blurVbo;
    GLuint combProg, combFrag;
    GLint combLoc[GLNVG_COMB_MAX_LOCS];
#if defined NANOVG_GL3
    GLuint blurVao;
#endif
    GLint blurLoc[GLNVG_BLUR_MAX_LOCS];
    GLNVGblurScratch blurScratch[GLNVG_BLUR_SCRATCH];
    unsigned int blurUse, blurCall;
    int blurFailed;  // the blur program did not compile; stop trying
#endif
};
typedef struct GLNVGcontext GLNVGcontext;

static int glnvg__maxi(int a, int b)
{
    return a > b ? a : b;
}

#ifdef NANOVG_GLES2
static unsigned int glnvg__nearestPow2(unsigned int num)
{
    unsigned n = num > 0 ? num - 1 : 0;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    n++;
    return n;
}
#endif

static void glnvg__bindTexture(GLNVGcontext* gl, GLuint tex)
{
#if NANOVG_GL_USE_STATE_FILTER
    if (gl->boundTexture != tex) {
        gl->boundTexture = tex;
        glBindTexture(GL_TEXTURE_2D, tex);
    }
#else
    glBindTexture(GL_TEXTURE_2D, tex);
#endif
}

static void glnvg__stencilMask(GLNVGcontext* gl, GLuint mask)
{
#if NANOVG_GL_USE_STATE_FILTER
    if (gl->stencilMask != mask) {
        gl->stencilMask = mask;
        glStencilMask(mask);
    }
#else
    glStencilMask(mask);
#endif
}

static void glnvg__stencilFunc(GLNVGcontext* gl, GLenum func, GLint ref, GLuint mask)
{
#if NANOVG_GL_USE_STATE_FILTER
    if ((gl->stencilFunc != func) || (gl->stencilFuncRef != ref) || (gl->stencilFuncMask != mask)) {
        gl->stencilFunc = func;
        gl->stencilFuncRef = ref;
        gl->stencilFuncMask = mask;
        glStencilFunc(func, ref, mask);
    }
#else
    glStencilFunc(func, ref, mask);
#endif
}
static void glnvg__blendFuncSeparate(GLNVGcontext* gl, const GLNVGblend* blend)
{
#if NANOVG_GL_USE_STATE_FILTER
    if ((gl->blendFunc.srcRGB != blend->srcRGB) || (gl->blendFunc.dstRGB != blend->dstRGB) || (gl->blendFunc.srcAlpha != blend->srcAlpha) || (gl->blendFunc.dstAlpha != blend->dstAlpha)) {
        gl->blendFunc = *blend;
        glBlendFuncSeparate(blend->srcRGB, blend->dstRGB, blend->srcAlpha, blend->dstAlpha);
    }
#else
    glBlendFuncSeparate(blend->srcRGB, blend->dstRGB, blend->srcAlpha, blend->dstAlpha);
#endif
}

static GLNVGtexture* glnvg__allocTexture(GLNVGcontext* gl)
{
    GLNVGtexture* tex = NULL;
    int i;

    for (i = 0; i < gl->ntextures; i++) {
        if (gl->textures[i].id == 0) {
            tex = &gl->textures[i];
            break;
        }
    }
    if (tex == NULL) {
        if (gl->ntextures + 1 > gl->ctextures) {
            GLNVGtexture* textures;
            int ctextures = glnvg__maxi(gl->ntextures + 1, 4) + gl->ctextures / 2;  // 1.5x Overallocate
            textures = (GLNVGtexture*)realloc(gl->textures, sizeof(GLNVGtexture) * ctextures);
            if (textures == NULL) return NULL;
            gl->textures = textures;
            gl->ctextures = ctextures;
        }
        tex = &gl->textures[gl->ntextures++];
    }

    memset(tex, 0, sizeof(*tex));
    tex->id = ++gl->textureId;

    return tex;
}

static GLNVGtexture* glnvg__findTexture(GLNVGcontext* gl, int id)
{
    int i;
    for (i = 0; i < gl->ntextures; i++)
        if (gl->textures[i].id == id) return &gl->textures[i];
    return NULL;
}

static int glnvg__deleteTexture(GLNVGcontext* gl, int id)
{
    int i;
    for (i = 0; i < gl->ntextures; i++) {
        if (gl->textures[i].id == id) {
            if (gl->textures[i].tex != 0 && (gl->textures[i].flags & NVG_IMAGE_NODELETE) == 0) glDeleteTextures(1, &gl->textures[i].tex);
            memset(&gl->textures[i], 0, sizeof(gl->textures[i]));
            return 1;
        }
    }
    return 0;
}

static void glnvg__dumpShaderError(GLuint shader, const char* name, const char* type)
{
    GLchar str[512 + 1];
    GLsizei len = 0;
    glGetShaderInfoLog(shader, 512, &len, str);
    if (len > 512) len = 512;
    str[len] = '\0';
    printf("Shader %s/%s error:\n%s\n", name, type, str);
}

static void glnvg__dumpProgramError(GLuint prog, const char* name)
{
    GLchar str[512 + 1];
    GLsizei len = 0;
    glGetProgramInfoLog(prog, 512, &len, str);
    if (len > 512) len = 512;
    str[len] = '\0';
    printf("Program %s error:\n%s\n", name, str);
}

static void glnvg__checkError(GLNVGcontext* gl, const char* str)
{
    GLenum err;
    if ((gl->flags & NVG_DEBUG) == 0) return;
    err = glGetError();
    if (err != GL_NO_ERROR) {
        printf("Error %08x after %s\n", err, str);
        return;
    }
}

static int glnvg__createShader(GLNVGshader* shader, const char* name, const char* header, const char* opts, const char* vshader, const char* fshader)
{
    GLint status;
    GLuint prog, vert, frag;
    const char* str[3];
    str[0] = header;
    str[1] = opts != NULL ? opts : "";

    memset(shader, 0, sizeof(*shader));

    prog = glCreateProgram();
    vert = glCreateShader(GL_VERTEX_SHADER);
    frag = glCreateShader(GL_FRAGMENT_SHADER);
    str[2] = vshader;
    glShaderSource(vert, 3, str, 0);
    str[2] = fshader;
    glShaderSource(frag, 3, str, 0);

    glCompileShader(vert);
    glGetShaderiv(vert, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        glnvg__dumpShaderError(vert, name, "vert");
        return 0;
    }

    glCompileShader(frag);
    glGetShaderiv(frag, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        glnvg__dumpShaderError(frag, name, "frag");
        return 0;
    }

    glAttachShader(prog, vert);
    glAttachShader(prog, frag);

    glBindAttribLocation(prog, 0, "vertex");
    glBindAttribLocation(prog, 1, "tcoord");

    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &status);
    if (status != GL_TRUE) {
        glnvg__dumpProgramError(prog, name);
        return 0;
    }

    shader->prog = prog;
    shader->vert = vert;
    shader->frag = frag;

    return 1;
}

static void glnvg__deleteShader(GLNVGshader* shader)
{
    if (shader->prog != 0) glDeleteProgram(shader->prog);
    if (shader->vert != 0) glDeleteShader(shader->vert);
    if (shader->frag != 0) glDeleteShader(shader->frag);
}

static void glnvg__getUniforms(GLNVGshader* shader)
{
    shader->loc[GLNVG_LOC_VIEWSIZE] = glGetUniformLocation(shader->prog, "viewSize");
    shader->loc[GLNVG_LOC_TEX] = glGetUniformLocation(shader->prog, "tex");

#if NANOVG_GL_USE_UNIFORMBUFFER
    shader->loc[GLNVG_LOC_FRAG] = glGetUniformBlockIndex(shader->prog, "frag");
#else
    shader->loc[GLNVG_LOC_FRAG] = glGetUniformLocation(shader->prog, "frag");
#endif
}

static int glnvg__renderCreateTexture(void* uptr, int type, int w, int h, int imageFlags, const unsigned char* data);

static int glnvg__renderCreate(void* uptr)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    int align = 4;

    // TODO: mediump float may not be enough for GLES2 in iOS.
    // see the following discussion: https://github.com/memononen/nanovg/issues/46
    static const char* shaderHeader =
#if defined NANOVG_GL2
        "#define NANOVG_GL2 1\n"
#elif defined NANOVG_GL3
        "#version 150 core\n"
        "#define NANOVG_GL3 1\n"
#elif defined NANOVG_GLES2
        "#version 100\n"
        "#define NANOVG_GL2 1\n"
#elif defined NANOVG_GLES3
        "#version 300 es\n"
        "#define NANOVG_GL3 1\n"
#endif

#if NANOVG_GL_USE_UNIFORMBUFFER
        "#define USE_UNIFORMBUFFER 1\n"
#else
        "#define UNIFORMARRAY_SIZE 18\n"
#endif
        "\n";

    static const char* fillVertShader =
        "#ifdef NANOVG_GL3\n"
        "	uniform vec2 viewSize;\n"
        "	in vec2 vertex;\n"
        "	in vec4 tcoord;\n"
        "	out vec2 ftcoord;\n"
        "	out vec2 fpos;\n"
        "	smooth out vec2 uv;\n"
        "#else\n"
        "	uniform vec2 viewSize;\n"
        "	attribute vec2 vertex;\n"
        "	attribute vec4 tcoord;\n"
        "	varying vec2 ftcoord;\n"
        "	varying vec2 fpos;\n"
        "	varying vec2 uv;\n"
        "#endif\n"
        "void main(void) {\n"
        "	ftcoord = tcoord.xy;\n"
        "	uv = 0.5 * tcoord.zw;\n"
        "	fpos = vertex;\n"
        "	gl_Position = vec4(2.0*vertex.x/viewSize.x - 1.0, 1.0 - 2.0*vertex.y/viewSize.y, 0, 1);\n"
        "}\n";

    static const char* fillFragShader =
        "#if defined(GL_ES) && !defined(NANOVG_GL3)\n"
        "#extension GL_OES_standard_derivatives : enable\n"
        "#endif\n"
        "#if !defined(GL_ES) || defined(NANOVG_GL3) || defined(GL_OES_standard_derivatives)\n"
        "#define HAVE_DERIVATIVES 1\n"
        "#endif\n"
        "#ifdef GL_ES\n"
        "#if defined(GL_FRAGMENT_PRECISION_HIGH) || defined(NANOVG_GL3)\n"
        " precision highp float;\n"
        "#else\n"
        " precision mediump float;\n"
        "#endif\n"
        "#endif\n"
        "#ifdef NANOVG_GL3\n"
        "#ifdef USE_UNIFORMBUFFER\n"
        "	layout(std140) uniform frag {\n"
        "		mat3 scissorMat;\n"
        "		mat3 paintMat;\n"
        "		vec4 innerCol;\n"
        "		vec4 outerCol;\n"
        "		vec2 scissorExt;\n"
        "		vec2 scissorScale;\n"
        "		vec2 extent;\n"
        "		float radius;\n"
        "		float feather;\n"
        "		float strokeMult;\n"
        "		float strokeThr;\n"
        "   int lineStyle;\n"
        "		int texType;\n"
        "		int type;\n"
        "		int shapeType;\n"
        "		float shapeAA;\n"
        "		float shapeStrokeHalf;\n"
        "		mat3 shapeMat;\n"
        "		vec4 shapeRect;\n"
        "		vec4 shapeGrid;\n"
        "		vec4 strokeEffect;\n"
        "	};\n"
        "#else\n"  // NANOVG_GL3 && !USE_UNIFORMBUFFER
        "	uniform vec4 frag[UNIFORMARRAY_SIZE];\n"
        "#endif\n"
        "	uniform sampler2D tex;\n"
        "	in vec2 ftcoord;\n"
        "	in vec2 fpos;\n"
        "	smooth in vec2 uv;\n"
        "	out vec4 outColor;\n"
        "#else\n"  // !NANOVG_GL3
        "	uniform vec4 frag[UNIFORMARRAY_SIZE];\n"
        "	uniform sampler2D tex;\n"
        "	varying vec2 ftcoord;\n"
        "	varying vec2 fpos;\n"
        "	varying vec2 uv;\n"
        "#endif\n"
        "#ifndef USE_UNIFORMBUFFER\n"
        "	#define scissorMat mat3(frag[0].xyz, frag[1].xyz, frag[2].xyz)\n"
        "	#define paintMat mat3(frag[3].xyz, frag[4].xyz, frag[5].xyz)\n"
        "	#define innerCol frag[6]\n"
        "	#define outerCol frag[7]\n"
        "	#define scissorExt frag[8].xy\n"
        "	#define scissorScale frag[8].zw\n"
        "	#define extent frag[9].xy\n"
        "	#define radius frag[9].z\n"
        "	#define feather frag[9].w\n"
        "	#define strokeMult frag[10].x\n"
        "	#define strokeThr frag[10].y\n"
        "	#define lineStyle int(frag[10].z)\n"
        "	#define texType int(frag[10].w)\n"
        "	#define type int(frag[11].x)\n"
        "	#define shapeType int(frag[11].y)\n"
        "	#define shapeAA frag[11].z\n"
        "	#define shapeStrokeHalf frag[11].w\n"
        "	#define shapeMat mat3(frag[12].xyz, frag[13].xyz, frag[14].xyz)\n"
        "	#define shapeRect frag[15]\n"
        "	#define shapeGrid frag[16]\n"
        "	#define strokeEffect frag[17]\n"
        "#endif\n"
        "// Analytic shapes (drawGrid / drawArrow): coverage of the shape at p (shape space).\n"
        "float shapeSegDist(vec2 p, vec2 a, vec2 b) {\n"
        "	vec2 pa = p - a, ba = b - a;\n"
        "	float l = dot(ba, ba);\n"
        "	float h = l > 0.0 ? clamp(dot(pa, ba) / l, 0.0, 1.0) : 0.0;\n"
        "	return length(pa - ba * h);\n"
        "}\n"
        "// Coverage of an axis-aligned box with sharp corners (center c, half extents e).\n"
        "float shapeBox(vec2 p, vec2 c, vec2 e) {\n"
        "	vec2 q = clamp((e - abs(p - c)) / shapeAA + 0.5, 0.0, 1.0);\n"
        "	return q.x * q.y;\n"
        "}\n"
        "// Coverage from a signed distance (negative inside).\n"
        "float shapeFromDist(float d) {\n"
        "	if (shapeStrokeHalf > 0.0) d = abs(d) - shapeStrokeHalf;\n"
        "	return clamp(0.5 - d / shapeAA, 0.0, 1.0);\n"
        "}\n"
        "// Union of the nearest vertical and horizontal grid bars, each grown by g on every side.\n"
        "float shapeGridLines(vec2 p, vec2 nearest, float g) {\n"
        "	vec2 o = shapeRect.xy, sz = shapeRect.zw, c = o + sz * 0.5;\n"
        "	float t = shapeGrid.z * 0.5 + g;\n"
        "	float v = shapeBox(p, vec2(nearest.x, c.y), vec2(t, sz.y * 0.5 + t));\n"
        "	float h = shapeBox(p, vec2(c.x, nearest.y), vec2(sz.x * 0.5 + t, t));\n"
        "	return max(v, h);\n"
        "}\n"
        "float shapeCoverage(vec2 p) {\n"
        "	float hs = shapeStrokeHalf;\n"
        "	if (shapeType == 4) {  // Arrow along +x from the origin, symmetric about the x axis.\n"
        "		vec2 q = vec2(p.x, abs(p.y));\n"
        "		float len = shapeRect.x, s = shapeRect.y, hw = shapeRect.z, hl = shapeRect.w, b = len - hl;\n"
        "		float d = min(shapeSegDist(q, vec2(0.0, 0.0), vec2(0.0, s)), shapeSegDist(q, vec2(0.0, s), vec2(b, s)));\n"
        "		d = min(d, shapeSegDist(q, vec2(b, s), vec2(b, hw)));\n"
        "		d = min(d, shapeSegDist(q, vec2(b, hw), vec2(len, 0.0)));\n"
        "		bool inside = (q.x >= 0.0 && q.x <= b && q.y <= s) || (hl > 0.0 && q.x >= b && q.x <= len && q.y * hl <= hw * (len - q.x));\n"
        "		return shapeFromDist(inside ? -d : d);\n"
        "	}\n"
        "	vec2 o = shapeRect.xy, n = shapeGrid.xy, cell = shapeRect.zw / n;\n"
        "	float size = shapeGrid.z;\n"
        "	if (shapeType == 1) {  // Grid lines: nearest boundary in each axis.\n"
        "		vec2 nearest = o + clamp(floor((p - o) / cell + 0.5), vec2(0.0), n) * cell;\n"
        "		if (hs <= 0.0) return shapeGridLines(p, nearest, 0.0);\n"
        "		return clamp(shapeGridLines(p, nearest, hs) - shapeGridLines(p, nearest, -hs), 0.0, 1.0);\n"
        "	}\n"
        "	// Circles / squares: the element of the cell containing p.\n"
        "	vec2 c = o + (clamp(floor((p - o) / cell), vec2(0.0), n - 1.0) + 0.5) * cell;\n"
        "	if (shapeType == 2) return shapeFromDist(length(p - c) - size);\n"
        "	if (hs <= 0.0) return shapeBox(p, c, vec2(size));\n"
        "	return clamp(shapeBox(p, c, vec2(size + hs)) - shapeBox(p, c, vec2(size - hs)), 0.0, 1.0);\n"
        "}\n"
        "\n"
        "float sdroundrect(vec2 pt, vec2 ext, float rad) {\n"
        "	vec2 ext2 = ext - vec2(rad,rad);\n"
        "	vec2 d = abs(pt) - ext2;\n"
        "	return min(max(d.x,d.y),0.0) + length(max(d,0.0)) - rad;\n"
        "}\n"
        "\n"
        "// Scissoring\n"
        "float scissorMask(vec2 p) {\n"
        "	vec2 sc = (abs((scissorMat * vec3(p,1.0)).xy) - scissorExt);\n"
        "	sc = vec2(0.5,0.5) - sc * scissorScale;\n"
        "	return clamp(sc.x,0.0,1.0) * clamp(sc.y,0.0,1.0);\n"
        "}\n"
        "#ifdef EDGE_AA\n"
        "// Stroke inner shadow: one minus the coverage of the stroke band moved by strokeEffect.xy and blurred\n"
        "// by strokeEffect.z, band half width strokeEffect.w (framebuffer px); see nanovg_gl.hpp.\n"
        "// Gaussian-blurred stroke (strokeEffect.w < 0): the vertices carry distance coordinates, ftcoord.x =\n"
        "// signed distance across the center line, ftcoord.y = distance from the path's start, uv.x * 2 = distance\n"
        "// to its end. phi is the normal CDF (logistic approximation); the band profile is phi(hw - d) - phi(-hw - d).\n"
        "float phi(float x) {\n"
        "	return 1.0 / (1.0 + exp(-1.702 * x));\n"
        "}\n"
        "float strokeBlurCoverage() {\n"
        "	float hw = strokeEffect.x, sig = strokeEffect.y;\n"
        "	float a0 = ftcoord.y, a1 = uv.x * 2.0;\n"
        "	if (strokeEffect.w < -1.5) {  // round ends: distance to the capsule's core segment\n"
        "		float r = length(vec2(ftcoord.x, max(max(-a0, -a1), 0.0)));\n"
        "		return phi((hw - r) / sig) - phi((-hw - r) / sig);\n"
        "	}\n"
        "	// butt / square ends: a box, blurred across times blurred along\n"
        "	float d = abs(ftcoord.x);\n"
        "	float across = phi((hw - d) / sig) - phi((-hw - d) / sig);\n"
        "	return across * clamp(phi(a0 / sig) + phi(a1 / sig) - 1.0, 0.0, 1.0);\n"
        "}\n"
        "// g: gradient of ftcoord.x, taken in main() before any discard (derivatives after one are undefined).\n"
        "float strokeInnerShadow(vec2 g) {\n"
        "#ifdef HAVE_DERIVATIVES\n"
        "	float a = ftcoord.x;\n"
        "	float gl = length(g);\n"
        "	if (gl < 1e-6) return 0.0;\n"
        "	float halfW = strokeEffect.w;\n"
        "	float edge = halfW * (1.0 - 0.5 / strokeMult);\n"
        "	float p = (a - 0.5) * 2.0 * halfW;\n"
        "	float s = dot(strokeEffect.xy, g / gl);\n"
        "	float b = max(strokeEffect.z * 2.0, 1.0);\n"
        "	return 1.0 - clamp((edge - abs(p - s)) / b + 0.5, 0.0, 1.0);\n"
        "#else\n"
        "	return 0.0;\n"
        "#endif\n"
        "}\n"
        "#endif\n"
        "float glow(vec2 uv){\n"
        "  return smoothstep(0.0, 1.0, 1.0 - 2.0 * abs(uv.x));\n"
        "}\n"
        "float dashed(vec2 uv){\n"
        "	float fy = fract(uv.y / 4.0);\n"
        "	float w = step(fy, 0.5);\n"
        "	fy *= 4.0;\n"
        "	if(fy >= 1.5){\n"
        "		fy -= 1.5;\n"
        "	} else if(fy <= 0.5) {\n"
        "	fy = 0.5 - fy;\n"
        "} else {\n"
        "	fy = 0.0;\n"
        "}\n"
        "w *= smoothstep(0.0, 1.0, 6.0 * (0.25 - (uv.x * uv.x  + fy * fy)));\n"
        "	return w;\n"
        "}\n"
        "float dotted(vec2 uv){\n"
        "	float fy = 4.0 * fract(uv.y / (4.0)) - 0.5;\n"
        "	return smoothstep(0.0, 1.0, 6.0 * (0.25 - (uv.x * uv.x  + fy * fy)));\n"
        "}\n"
        "#ifdef EDGE_AA\n"
        "// Stroke - from [0..1] to clipped pyramid, where the slope is 1px.\n"
        "float strokeMask() {\n"
        "	return min(1.0, (1.0-abs(ftcoord.x*2.0-1.0))*strokeMult) * min(1.0, ftcoord.y);\n"
        "}\n"
        "#endif\n"
        "\n"
        "void main(void) {\n"
        "   vec4 result;\n"
        "	float scissor = scissorMask(fpos);\n"
        "#if defined(EDGE_AA) && defined(HAVE_DERIVATIVES)\n"
        "	vec2 strokeGrad = vec2(dFdx(ftcoord.x), -dFdy(ftcoord.x));\n"  // GL window y runs up; NanoVG's y runs down
        "#else\n"
        "	vec2 strokeGrad = vec2(0.0);\n"
        "#endif\n"
        "#ifdef EDGE_AA\n"
        "	float strokeAlpha = strokeEffect.w < 0.0 ? strokeBlurCoverage() : strokeMask();\n"
        "if(lineStyle == 2) strokeAlpha*=dashed(uv);\n"
        "if(lineStyle == 3) strokeAlpha*=dotted(uv);\n"
        "if(lineStyle == 4) strokeAlpha*=glow(uv);\n"
        "	if (strokeAlpha < strokeThr) discard;\n"
        "#else\n"
        "	float strokeAlpha = 1.0;\n"
        "if(lineStyle == 2) strokeAlpha*=dashed(uv);\n"
        "if(lineStyle == 3) strokeAlpha*=dotted(uv);\n"
        "if(lineStyle == 4) strokeAlpha*=glow(uv);\n"
        "if (lineStyle > 1 && strokeAlpha < strokeThr) discard;\n"
        "#endif\n"
        "	if (type == 0) {			// Gradient\n"
        "		// Calculate gradient color using box gradient\n"
        "		vec2 pt = (paintMat * vec3(fpos,1.0)).xy;\n"
        "		float d = clamp((sdroundrect(pt, extent, radius) + feather*0.5) / feather, 0.0, 1.0);\n"
        "		vec4 color = mix(innerCol,outerCol,d);\n"
        "		// Combine alpha\n"
        "		color *= strokeAlpha * scissor;\n"
        "		result = color;\n"
        "	} else if (type == 1) {		// Image\n"
        "		// Calculate color fron texture\n"
        "		vec2 pt = (paintMat * vec3(fpos,1.0)).xy / extent;\n"
        "#ifdef NANOVG_GL3\n"
        "		vec4 color = texture(tex, pt);\n"
        "#else\n"
        "		vec4 color = texture2D(tex, pt);\n"
        "#endif\n"
        "		if (texType == 1) color = vec4(color.xyz*color.w,color.w);"
        "		if (texType == 2) color = vec4(color.x);"
        "		// Apply color tint and alpha.\n"
        "		color *= innerCol;\n"
        "		// Combine alpha\n"
        "		color *= strokeAlpha * scissor;\n"
        "		result = color;\n"
        "	} else if (type == 2) {		// Stencil fill\n"
        "		result = vec4(1,1,1,1);\n"
        "	} else if (type == 3) {		// Textured tris\n"
        "#ifdef NANOVG_GL3\n"
        "		vec4 color = texture(tex, ftcoord);\n"
        "#else\n"
        "		vec4 color = texture2D(tex, ftcoord);\n"
        "#endif\n"
        "		if (texType == 1) color = vec4(color.xyz*color.w,color.w);"
        "		if (texType == 2) color = vec4(color.x);"
        "		color *= scissor;\n"
        "		result = color * innerCol;\n"
        "	} else if (type == 4) {		// Gradient through an alpha mask (gradient-filled text)\n"
        "		vec2 pt = (paintMat * vec3(fpos,1.0)).xy;\n"
        "		float d = clamp((sdroundrect(pt, extent, radius) + feather*0.5) / feather, 0.0, 1.0);\n"
        "#ifdef NANOVG_GL3\n"
        "		float mask = texture(tex, ftcoord).x;\n"
        "#else\n"
        "		float mask = texture2D(tex, ftcoord).x;\n"
        "#endif\n"
        "		result = mix(innerCol,outerCol,d) * (mask * scissor);\n"
        "	}\n"
        "	if (shapeType != 0) result *= shapeCoverage((shapeMat * vec3(fpos, 1.0)).xy);\n"
        "#ifdef EDGE_AA\n"
        "	if (strokeEffect.w > 0.0) result *= strokeInnerShadow(strokeGrad);\n"
        "#endif\n"
        "#ifdef NANOVG_GL3\n"
        "	outColor = result;\n"
        "#else\n"
        "	gl_FragColor = result;\n"
        "#endif\n"
        "}\n";

    glnvg__checkError(gl, "init");

    if (gl->flags & NVG_ANTIALIAS) {
        if (glnvg__createShader(&gl->shader, "shader", shaderHeader, "#define EDGE_AA 1\n", fillVertShader, fillFragShader) == 0) return 0;
    } else {
        if (glnvg__createShader(&gl->shader, "shader", shaderHeader, NULL, fillVertShader, fillFragShader) == 0) return 0;
    }

    glnvg__checkError(gl, "uniform locations");
    glnvg__getUniforms(&gl->shader);

    // Create dynamic vertex array
#if defined NANOVG_GL3
    glGenVertexArrays(1, &gl->vertArr);
#endif
    glGenBuffers(1, &gl->vertBuf);

#if NANOVG_GL_USE_UNIFORMBUFFER
    // Create UBOs
    glUniformBlockBinding(gl->shader.prog, gl->shader.loc[GLNVG_LOC_FRAG], GLNVG_FRAG_BINDING);
    glGenBuffers(1, &gl->fragBuf);
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &align);
#endif
    gl->fragSize = sizeof(GLNVGfragUniforms) + align - sizeof(GLNVGfragUniforms) % align;

    // Some platforms does not allow to have samples to unset textures.
    // Create empty one which is bound when there's no texture specified.
    gl->dummyTex = glnvg__renderCreateTexture(gl, NVG_TEXTURE_ALPHA, 1, 1, 0, NULL);

    glnvg__checkError(gl, "create done");

    glFinish();

    return 1;
}

static int glnvg__renderCreateTexture(void* uptr, int type, int w, int h, int imageFlags, const unsigned char* data)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGtexture* tex = glnvg__allocTexture(gl);

    if (tex == NULL) return 0;

#ifdef NANOVG_GLES2
    // Check for non-power of 2.
    if (glnvg__nearestPow2(w) != (unsigned int)w || glnvg__nearestPow2(h) != (unsigned int)h) {
        // No repeat
        if ((imageFlags & NVG_IMAGE_REPEATX) != 0 || (imageFlags & NVG_IMAGE_REPEATY) != 0) {
            printf("Repeat X/Y is not supported for non power-of-two textures (%d x %d)\n", w, h);
            imageFlags &= ~(NVG_IMAGE_REPEATX | NVG_IMAGE_REPEATY);
        }
        // No mips.
        if (imageFlags & NVG_IMAGE_GENERATE_MIPMAPS) {
            printf("Mip-maps is not support for non power-of-two textures (%d x %d)\n", w, h);
            imageFlags &= ~NVG_IMAGE_GENERATE_MIPMAPS;
        }
    }
#endif

    glGenTextures(1, &tex->tex);
    tex->width = w;
    tex->height = h;
    tex->type = type;
    tex->flags = imageFlags;
    glnvg__bindTexture(gl, tex->tex);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
#ifndef NANOVG_GLES2
    glPixelStorei(GL_UNPACK_ROW_LENGTH, tex->width);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
#endif

#if defined(NANOVG_GL2)
    // GL 1.4 and later has support for generating mipmaps using a tex parameter.
    if (imageFlags & NVG_IMAGE_GENERATE_MIPMAPS) {
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    }
#endif

    if (type == NVG_TEXTURE_RGBA)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    else
#if defined(NANOVG_GLES2) || defined(NANOVG_GL2)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, w, h, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, data);
#elif defined(NANOVG_GLES3)
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, data);
#else
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, data);
#endif

    if (imageFlags & NVG_IMAGE_GENERATE_MIPMAPS) {
        if (imageFlags & NVG_IMAGE_NEAREST) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
        } else {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        }
    } else {
        if (imageFlags & NVG_IMAGE_NEAREST) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        } else {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        }
    }

    if (imageFlags & NVG_IMAGE_NEAREST) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }

    if (imageFlags & NVG_IMAGE_REPEATX)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    else
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);

    if (imageFlags & NVG_IMAGE_REPEATY)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    else
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
#ifndef NANOVG_GLES2
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
#endif

    // The new way to build mipmaps on GLES and GL3
#if !defined(NANOVG_GL2)
    if (imageFlags & NVG_IMAGE_GENERATE_MIPMAPS) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }
#endif

    glnvg__checkError(gl, "create tex");
    glnvg__bindTexture(gl, 0);

    return tex->id;
}

static int glnvg__renderDeleteTexture(void* uptr, int image)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    return glnvg__deleteTexture(gl, image);
}

static int glnvg__renderUpdateTexture(void* uptr, int image, int x, int y, int w, int h, const unsigned char* data)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGtexture* tex = glnvg__findTexture(gl, image);

    if (tex == NULL) return 0;
    glnvg__bindTexture(gl, tex->tex);

    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

#ifndef NANOVG_GLES2
    glPixelStorei(GL_UNPACK_ROW_LENGTH, tex->width);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, x);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, y);
#else
    // No support for all of skip, need to update a whole row at a time.
    if (tex->type == NVG_TEXTURE_RGBA)
        data += y * tex->width * 4;
    else
        data += y * tex->width;
    x = 0;
    w = tex->width;
#endif

    if (tex->type == NVG_TEXTURE_RGBA)
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, data);
    else
#if defined(NANOVG_GLES2) || defined(NANOVG_GL2)
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_LUMINANCE, GL_UNSIGNED_BYTE, data);
#else
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RED, GL_UNSIGNED_BYTE, data);
#endif

    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
#ifndef NANOVG_GLES2
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
#endif

    glnvg__bindTexture(gl, 0);

    return 1;
}

static int glnvg__renderGetTextureSize(void* uptr, int image, int* w, int* h)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGtexture* tex = glnvg__findTexture(gl, image);
    if (tex == NULL) return 0;
    *w = tex->width;
    *h = tex->height;
    return 1;
}

static int glnvg__renderGetImageTextureId(void* uptr, int handle)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGtexture* tex = glnvg__findTexture(gl, handle);
    if (tex) {
        return tex->tex;
    } else {
        return -1;
    }
}

static void glnvg__xformToMat3x4(float* m3, float* t)
{
    m3[0] = t[0];
    m3[1] = t[1];
    m3[2] = 0.0f;
    m3[3] = 0.0f;
    m3[4] = t[2];
    m3[5] = t[3];
    m3[6] = 0.0f;
    m3[7] = 0.0f;
    m3[8] = t[4];
    m3[9] = t[5];
    m3[10] = 1.0f;
    m3[11] = 0.0f;
}

static NVGcolor glnvg__premulColor(NVGcolor c)
{
    c.r *= c.a;
    c.g *= c.a;
    c.b *= c.a;
    return c;
}

static int glnvg__convertPaint(GLNVGcontext* gl, GLNVGfragUniforms* frag, NVGpaint* paint, NVGscissor* scissor, float width, float fringe, float strokeThr, int lineStyle)
{
    GLNVGtexture* tex = NULL;
    float invxform[6];

    memset(frag, 0, sizeof(*frag));

    frag->innerCol = glnvg__premulColor(paint->innerColor);
    frag->outerCol = glnvg__premulColor(paint->outerColor);
#if NANOVG_GL_USE_UNIFORMBUFFER
    frag->lineStyle = lineStyle;
#else
    frag->lineStyle = (float)lineStyle;
#endif
    if (scissor->extent[0] < -0.5f || scissor->extent[1] < -0.5f) {
        memset(frag->scissorMat, 0, sizeof(frag->scissorMat));
        frag->scissorExt[0] = 1.0f;
        frag->scissorExt[1] = 1.0f;
        frag->scissorScale[0] = 1.0f;
        frag->scissorScale[1] = 1.0f;
    } else {
        nvgTransformInverse(invxform, scissor->xform);
        glnvg__xformToMat3x4(frag->scissorMat, invxform);
        frag->scissorExt[0] = scissor->extent[0];
        frag->scissorExt[1] = scissor->extent[1];
        frag->scissorScale[0] = sqrtf(scissor->xform[0] * scissor->xform[0] + scissor->xform[2] * scissor->xform[2]) / fringe;
        frag->scissorScale[1] = sqrtf(scissor->xform[1] * scissor->xform[1] + scissor->xform[3] * scissor->xform[3]) / fringe;
    }

    memcpy(frag->extent, paint->extent, sizeof(frag->extent));
    frag->strokeMult = (width * 0.5f + fringe * 0.5f) / fringe;
    frag->strokeThr = strokeThr;

    if (paint->image != 0) {
        tex = glnvg__findTexture(gl, paint->image);
        if (tex == NULL) return 0;
        if ((tex->flags & NVG_IMAGE_FLIPY) != 0) {
            float m1[6], m2[6];
            nvgTransformTranslate(m1, 0.0f, frag->extent[1] * 0.5f);
            nvgTransformMultiply(m1, paint->xform);
            nvgTransformScale(m2, 1.0f, -1.0f);
            nvgTransformMultiply(m2, m1);
            nvgTransformTranslate(m1, 0.0f, -frag->extent[1] * 0.5f);
            nvgTransformMultiply(m1, m2);
            nvgTransformInverse(invxform, m1);
        } else {
            nvgTransformInverse(invxform, paint->xform);
        }
        frag->type = NSVG_SHADER_FILLIMG;

#if NANOVG_GL_USE_UNIFORMBUFFER
        if (tex->type == NVG_TEXTURE_RGBA)
            frag->texType = (tex->flags & NVG_IMAGE_PREMULTIPLIED) ? 0 : 1;
        else
            frag->texType = 2;
#else
        if (tex->type == NVG_TEXTURE_RGBA)
            frag->texType = (tex->flags & NVG_IMAGE_PREMULTIPLIED) ? 0.0f : 1.0f;
        else
            frag->texType = 2.0f;
#endif
        //		printf("frag->texType = %d\n", frag->texType);
    } else {
        frag->type = NSVG_SHADER_FILLGRAD;
        frag->radius = paint->radius;
        frag->feather = paint->feather;
        nvgTransformInverse(invxform, paint->xform);
    }

    glnvg__xformToMat3x4(frag->paintMat, invxform);

    return 1;
}

static GLNVGfragUniforms* nvg__fragUniformPtr(GLNVGcontext* gl, int i);

static void glnvg__setUniforms(GLNVGcontext* gl, int uniformOffset, int image)
{
    GLNVGtexture* tex = NULL;
#if NANOVG_GL_USE_UNIFORMBUFFER
    glBindBufferRange(GL_UNIFORM_BUFFER, GLNVG_FRAG_BINDING, gl->fragBuf, uniformOffset, sizeof(GLNVGfragUniforms));
#else
    GLNVGfragUniforms* frag = nvg__fragUniformPtr(gl, uniformOffset);
    glUniform4fv(gl->shader.loc[GLNVG_LOC_FRAG], NANOVG_GL_UNIFORMARRAY_SIZE, &(frag->uniformArray[0][0]));
#endif

    if (image != 0) {
        tex = glnvg__findTexture(gl, image);
    }
    // If no image is set, use empty texture
    if (tex == NULL) {
        tex = glnvg__findTexture(gl, gl->dummyTex);
    }
    glnvg__bindTexture(gl, tex != NULL ? tex->tex : 0);
    glnvg__checkError(gl, "tex paint tex");
}

static void glnvg__renderViewport(void* uptr, float width, float height, float devicePixelRatio)
{
    NVG_NOTUSED(devicePixelRatio);
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    gl->view[0] = width;
    gl->view[1] = height;
}

static void glnvg__fill(GLNVGcontext* gl, GLNVGcall* call)
{
    GLNVGpath* paths = &gl->paths[call->pathOffset];
    int i, npaths = call->pathCount;

    // Draw shapes
    glEnable(GL_STENCIL_TEST);
    glnvg__stencilMask(gl, 0xff);
    glnvg__stencilFunc(gl, GL_ALWAYS, 0, 0xff);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

    // set bindpoint for solid loc
    glnvg__setUniforms(gl, call->uniformOffset, 0);
    glnvg__checkError(gl, "fill simple");

    glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_KEEP, GL_INCR_WRAP);
    glStencilOpSeparate(GL_BACK, GL_KEEP, GL_KEEP, GL_DECR_WRAP);
    glDisable(GL_CULL_FACE);
    for (i = 0; i < npaths; i++) glDrawArrays(GL_TRIANGLE_FAN, paths[i].fillOffset, paths[i].fillCount);
    glEnable(GL_CULL_FACE);

    // Draw anti-aliased pixels
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    glnvg__setUniforms(gl, call->uniformOffset + gl->fragSize, call->image);
    glnvg__checkError(gl, "fill fill");

    if (gl->flags & NVG_ANTIALIAS) {
        glnvg__stencilFunc(gl, GL_EQUAL, 0x00, 0xff);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        // Draw fringes
        for (i = 0; i < npaths; i++) glDrawArrays(GL_TRIANGLE_STRIP, paths[i].strokeOffset, paths[i].strokeCount);
    }

    // Draw fill
    glnvg__stencilFunc(gl, GL_NOTEQUAL, 0x0, 0xff);
    glStencilOp(GL_ZERO, GL_ZERO, GL_ZERO);
    glDrawArrays(GL_TRIANGLE_STRIP, call->triangleOffset, call->triangleCount);

    glDisable(GL_STENCIL_TEST);
}

static void glnvg__convexFill(GLNVGcontext* gl, GLNVGcall* call)
{
    GLNVGpath* paths = &gl->paths[call->pathOffset];
    int i, npaths = call->pathCount;

    glnvg__setUniforms(gl, call->uniformOffset, call->image);
    glnvg__checkError(gl, "convex fill");

    for (i = 0; i < npaths; i++) {
        glDrawArrays(GL_TRIANGLE_FAN, paths[i].fillOffset, paths[i].fillCount);
        // Draw fringes
        if (paths[i].strokeCount > 0) {
            glDrawArrays(GL_TRIANGLE_STRIP, paths[i].strokeOffset, paths[i].strokeCount);
        }
    }
}

static void glnvg__stroke(GLNVGcontext* gl, GLNVGcall* call)
{
    GLNVGpath* paths = &gl->paths[call->pathOffset];
    int npaths = call->pathCount, i;

    if (gl->flags & NVG_STENCIL_STROKES) {
        glEnable(GL_STENCIL_TEST);
        glnvg__stencilMask(gl, 0xff);

        // Fill the stroke base without overlap
        glnvg__stencilFunc(gl, GL_EQUAL, 0x0, 0xff);
        glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
        glnvg__setUniforms(gl, call->uniformOffset + gl->fragSize, call->image);
        glnvg__checkError(gl, "stroke fill 0");
        for (i = 0; i < npaths; i++) glDrawArrays(GL_TRIANGLE_STRIP, paths[i].strokeOffset, paths[i].strokeCount);

        // Draw anti-aliased pixels.
        glnvg__setUniforms(gl, call->uniformOffset, call->image);
        glnvg__stencilFunc(gl, GL_EQUAL, 0x00, 0xff);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        for (i = 0; i < npaths; i++) glDrawArrays(GL_TRIANGLE_STRIP, paths[i].strokeOffset, paths[i].strokeCount);

        // Clear stencil buffer.
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glnvg__stencilFunc(gl, GL_ALWAYS, 0x0, 0xff);
        glStencilOp(GL_ZERO, GL_ZERO, GL_ZERO);
        glnvg__checkError(gl, "stroke fill 1");
        for (i = 0; i < npaths; i++) glDrawArrays(GL_TRIANGLE_STRIP, paths[i].strokeOffset, paths[i].strokeCount);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

        glDisable(GL_STENCIL_TEST);

        //		glnvg__convertPaint(gl, nvg__fragUniformPtr(gl, call->uniformOffset + gl->fragSize), paint, scissor, strokeWidth, fringe, 1.0f - 0.5f/255.0f);

    } else {
        glnvg__setUniforms(gl, call->uniformOffset, call->image);
        glnvg__checkError(gl, "stroke fill");
        // Draw Strokes
        for (i = 0; i < npaths; i++) glDrawArrays(GL_TRIANGLE_STRIP, paths[i].strokeOffset, paths[i].strokeCount);
    }
}

static void glnvg__triangles(GLNVGcontext* gl, GLNVGcall* call)
{
    glnvg__setUniforms(gl, call->uniformOffset, call->image);
    glnvg__checkError(gl, "triangles fill");

    glDrawArrays(GL_TRIANGLES, call->triangleOffset, call->triangleCount);
}

static void glnvg__renderCancel(void* uptr)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    gl->nverts = 0;
    gl->npaths = 0;
    gl->ncalls = 0;
    gl->nuniforms = 0;
}

static GLenum glnvg_convertBlendFuncFactor(int factor)
{
    if (factor == NVG_ZERO) return GL_ZERO;
    if (factor == NVG_ONE) return GL_ONE;
    if (factor == NVG_SRC_COLOR) return GL_SRC_COLOR;
    if (factor == NVG_ONE_MINUS_SRC_COLOR) return GL_ONE_MINUS_SRC_COLOR;
    if (factor == NVG_DST_COLOR) return GL_DST_COLOR;
    if (factor == NVG_ONE_MINUS_DST_COLOR) return GL_ONE_MINUS_DST_COLOR;
    if (factor == NVG_SRC_ALPHA) return GL_SRC_ALPHA;
    if (factor == NVG_ONE_MINUS_SRC_ALPHA) return GL_ONE_MINUS_SRC_ALPHA;
    if (factor == NVG_DST_ALPHA) return GL_DST_ALPHA;
    if (factor == NVG_ONE_MINUS_DST_ALPHA) return GL_ONE_MINUS_DST_ALPHA;
    if (factor == NVG_SRC_ALPHA_SATURATE) return GL_SRC_ALPHA_SATURATE;
    return GL_INVALID_ENUM;
}

static GLNVGblend glnvg__blendCompositeOperation(NVGcompositeOperationState op)
{
    GLNVGblend blend;
    blend.srcRGB = glnvg_convertBlendFuncFactor(op.srcRGB);
    blend.dstRGB = glnvg_convertBlendFuncFactor(op.dstRGB);
    blend.srcAlpha = glnvg_convertBlendFuncFactor(op.srcAlpha);
    blend.dstAlpha = glnvg_convertBlendFuncFactor(op.dstAlpha);
    if (blend.srcRGB == GL_INVALID_ENUM || blend.dstRGB == GL_INVALID_ENUM || blend.srcAlpha == GL_INVALID_ENUM || blend.dstAlpha == GL_INVALID_ENUM) {
        blend.srcRGB = GL_ONE;
        blend.dstRGB = GL_ONE_MINUS_SRC_ALPHA;
        blend.srcAlpha = GL_ONE;
        blend.dstAlpha = GL_ONE_MINUS_SRC_ALPHA;
    }
    return blend;
}

static void glnvg__renderFlush(void* uptr)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    int i;

    if (gl->ncalls > 0) {
        // Setup require GL state.
        glUseProgram(gl->shader.prog);

        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
        glEnable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glStencilMask(0xffffffff);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        glStencilFunc(GL_ALWAYS, 0, 0xffffffff);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
#if NANOVG_GL_USE_STATE_FILTER
        gl->boundTexture = 0;
        gl->stencilMask = 0xffffffff;
        gl->stencilFunc = GL_ALWAYS;
        gl->stencilFuncRef = 0;
        gl->stencilFuncMask = 0xffffffff;
        gl->blendFunc.srcRGB = GL_INVALID_ENUM;
        gl->blendFunc.srcAlpha = GL_INVALID_ENUM;
        gl->blendFunc.dstRGB = GL_INVALID_ENUM;
        gl->blendFunc.dstAlpha = GL_INVALID_ENUM;
#endif

#if NANOVG_GL_USE_UNIFORMBUFFER
        // Upload ubo for frag shaders
        glBindBuffer(GL_UNIFORM_BUFFER, gl->fragBuf);
        glBufferData(GL_UNIFORM_BUFFER, gl->nuniforms * gl->fragSize, gl->uniforms, GL_STREAM_DRAW);
#endif

        // Upload vertex data
#if defined NANOVG_GL3
        glBindVertexArray(gl->vertArr);
#endif
        glBindBuffer(GL_ARRAY_BUFFER, gl->vertBuf);
        glBufferData(GL_ARRAY_BUFFER, gl->nverts * sizeof(NVGvertex), gl->verts, GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(NVGvertex), (const GLvoid*)(size_t)0);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(NVGvertex), (const GLvoid*)(0 + 2 * sizeof(float)));

        // Set view and texture just once per frame.
        glUniform1i(gl->shader.loc[GLNVG_LOC_TEX], 0);
        glUniform2fv(gl->shader.loc[GLNVG_LOC_VIEWSIZE], 1, gl->view);

#if NANOVG_GL_USE_UNIFORMBUFFER
        glBindBuffer(GL_UNIFORM_BUFFER, gl->fragBuf);
#endif

        for (i = 0; i < gl->ncalls; i++) {
            GLNVGcall* call = &gl->calls[i];
            glnvg__blendFuncSeparate(gl, &call->blendFunc);
            if (call->type == GLNVG_FILL)
                glnvg__fill(gl, call);
            else if (call->type == GLNVG_CONVEXFILL)
                glnvg__convexFill(gl, call);
            else if (call->type == GLNVG_STROKE)
                glnvg__stroke(gl, call);
            else if (call->type == GLNVG_TRIANGLES)
                glnvg__triangles(gl, call);
        }

        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
#if defined NANOVG_GL3
        glBindVertexArray(0);
#endif
        glDisable(GL_CULL_FACE);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glUseProgram(0);
        glnvg__bindTexture(gl, 0);
    }

    // Reset calls
    gl->nverts = 0;
    gl->npaths = 0;
    gl->ncalls = 0;
    gl->nuniforms = 0;
}

static int glnvg__maxVertCount(const NVGpath* paths, int npaths)
{
    int i, count = 0;
    for (i = 0; i < npaths; i++) {
        count += paths[i].nfill;
        count += paths[i].nstroke;
    }
    return count;
}

static GLNVGcall* glnvg__allocCall(GLNVGcontext* gl)
{
    GLNVGcall* ret = NULL;
    if (gl->ncalls + 1 > gl->ccalls) {
        GLNVGcall* calls;
        int ccalls = glnvg__maxi(gl->ncalls + 1, 128) + gl->ccalls / 2;  // 1.5x Overallocate
        calls = (GLNVGcall*)realloc(gl->calls, sizeof(GLNVGcall) * ccalls);
        if (calls == NULL) return NULL;
        gl->calls = calls;
        gl->ccalls = ccalls;
    }
    ret = &gl->calls[gl->ncalls++];
    memset(ret, 0, sizeof(GLNVGcall));
    return ret;
}

static int glnvg__allocPaths(GLNVGcontext* gl, int n)
{
    int ret = 0;
    if (gl->npaths + n > gl->cpaths) {
        GLNVGpath* paths;
        int cpaths = glnvg__maxi(gl->npaths + n, 128) + gl->cpaths / 2;  // 1.5x Overallocate
        paths = (GLNVGpath*)realloc(gl->paths, sizeof(GLNVGpath) * cpaths);
        if (paths == NULL) return -1;
        gl->paths = paths;
        gl->cpaths = cpaths;
    }
    ret = gl->npaths;
    gl->npaths += n;
    return ret;
}

static int glnvg__allocVerts(GLNVGcontext* gl, int n)
{
    int ret = 0;
    if (gl->nverts + n > gl->cverts) {
        NVGvertex* verts;
        int cverts = glnvg__maxi(gl->nverts + n, 4096) + gl->cverts / 2;  // 1.5x Overallocate
        verts = (NVGvertex*)realloc(gl->verts, sizeof(NVGvertex) * cverts);
        if (verts == NULL) return -1;
        gl->verts = verts;
        gl->cverts = cverts;
    }
    ret = gl->nverts;
    gl->nverts += n;
    return ret;
}

static int glnvg__allocFragUniforms(GLNVGcontext* gl, int n)
{
    int ret = 0, structSize = gl->fragSize;
    if (gl->nuniforms + n > gl->cuniforms) {
        unsigned char* uniforms;
        int cuniforms = glnvg__maxi(gl->nuniforms + n, 128) + gl->cuniforms / 2;  // 1.5x Overallocate
        uniforms = (unsigned char*)realloc(gl->uniforms, structSize * cuniforms);
        if (uniforms == NULL) return -1;
        gl->uniforms = uniforms;
        gl->cuniforms = cuniforms;
    }
    ret = gl->nuniforms * structSize;
    gl->nuniforms += n;
    return ret;
}

static GLNVGfragUniforms* nvg__fragUniformPtr(GLNVGcontext* gl, int i)
{
    return (GLNVGfragUniforms*)&gl->uniforms[i];
}

static void glnvg__vset(NVGvertex* vtx, float x, float y, float u, float v)
{
    vtx->x = x;
    vtx->y = y;
    vtx->u = u;
    vtx->v = v;
}

static void glnvg__renderFill(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe, const float* bounds, const NVGpath* paths, int npaths)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGcall* call = glnvg__allocCall(gl);
    NVGvertex* quad;
    GLNVGfragUniforms* frag;
    int i, maxverts, offset;

    if (call == NULL) return;

    call->type = GLNVG_FILL;
    call->triangleCount = 4;
    call->pathOffset = glnvg__allocPaths(gl, npaths);
    if (call->pathOffset == -1) goto error;
    call->pathCount = npaths;
    call->image = paint->image;
    call->blendFunc = glnvg__blendCompositeOperation(compositeOperation);

    if (npaths == 1 && paths[0].convex) {
        call->type = GLNVG_CONVEXFILL;
        call->triangleCount = 0;  // Bounding box fill quad not needed for convex fill
    }

    // Allocate vertices for all the paths.
    maxverts = glnvg__maxVertCount(paths, npaths) + call->triangleCount;
    offset = glnvg__allocVerts(gl, maxverts);
    if (offset == -1) goto error;

    for (i = 0; i < npaths; i++) {
        GLNVGpath* copy = &gl->paths[call->pathOffset + i];
        const NVGpath* path = &paths[i];
        memset(copy, 0, sizeof(GLNVGpath));
        if (path->nfill > 0) {
            copy->fillOffset = offset;
            copy->fillCount = path->nfill;
            memcpy(&gl->verts[offset], path->fill, sizeof(NVGvertex) * path->nfill);
            offset += path->nfill;
        }
        if (path->nstroke > 0) {
            copy->strokeOffset = offset;
            copy->strokeCount = path->nstroke;
            memcpy(&gl->verts[offset], path->stroke, sizeof(NVGvertex) * path->nstroke);
            offset += path->nstroke;
        }
    }

    // Setup uniforms for draw calls
    if (call->type == GLNVG_FILL) {
        // Quad
        call->triangleOffset = offset;
        quad = &gl->verts[call->triangleOffset];
        glnvg__vset(&quad[0], bounds[2], bounds[3], 0.5f, 1.0f);
        glnvg__vset(&quad[1], bounds[2], bounds[1], 0.5f, 1.0f);
        glnvg__vset(&quad[2], bounds[0], bounds[3], 0.5f, 1.0f);
        glnvg__vset(&quad[3], bounds[0], bounds[1], 0.5f, 1.0f);

        call->uniformOffset = glnvg__allocFragUniforms(gl, 2);
        if (call->uniformOffset == -1) goto error;
        // Simple shader for stencil
        frag = nvg__fragUniformPtr(gl, call->uniformOffset);
        memset(frag, 0, sizeof(*frag));
        frag->strokeThr = -1.0f;
        frag->type = NSVG_SHADER_SIMPLE;
        // Fill shader
        glnvg__convertPaint(gl, nvg__fragUniformPtr(gl, call->uniformOffset + gl->fragSize), paint, scissor, fringe, fringe, -1.0f, 0);
    } else {
        call->uniformOffset = glnvg__allocFragUniforms(gl, 1);
        if (call->uniformOffset == -1) goto error;
        // Fill shader
        glnvg__convertPaint(gl, nvg__fragUniformPtr(gl, call->uniformOffset), paint, scissor, fringe, fringe, -1.0f, 0);
    }

    return;

error:
    // We get here if call alloc was ok, but something else is not.
    // Roll back the last call to prevent drawing it.
    if (gl->ncalls > 0) gl->ncalls--;
}

static void glnvg__strokeCall(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe, float strokeWidth, int lineStyle, const NVGpath* paths,
                              int npaths, const float* effect)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGcall* call = glnvg__allocCall(gl);
    int i, maxverts, offset;

    if (call == NULL) return;

    call->type = GLNVG_STROKE;
    call->pathOffset = glnvg__allocPaths(gl, npaths);
    if (call->pathOffset == -1) goto error;
    call->pathCount = npaths;
    call->image = paint->image;
    call->blendFunc = glnvg__blendCompositeOperation(compositeOperation);

    // Allocate vertices for all the paths.
    maxverts = glnvg__maxVertCount(paths, npaths);
    offset = glnvg__allocVerts(gl, maxverts);
    if (offset == -1) goto error;

    for (i = 0; i < npaths; i++) {
        GLNVGpath* copy = &gl->paths[call->pathOffset + i];
        const NVGpath* path = &paths[i];
        memset(copy, 0, sizeof(GLNVGpath));
        if (path->nstroke) {
            copy->strokeOffset = offset;
            copy->strokeCount = path->nstroke;
            memcpy(&gl->verts[offset], path->stroke, sizeof(NVGvertex) * path->nstroke);
            offset += path->nstroke;
        }
    }

    if (gl->flags & NVG_STENCIL_STROKES) {
        // Fill shader
        call->uniformOffset = glnvg__allocFragUniforms(gl, 2);
        if (call->uniformOffset == -1) goto error;

        glnvg__convertPaint(gl, nvg__fragUniformPtr(gl, call->uniformOffset), paint, scissor, strokeWidth, fringe, -1.0f, lineStyle);
        glnvg__convertPaint(gl, nvg__fragUniformPtr(gl, call->uniformOffset + gl->fragSize), paint, scissor, strokeWidth, fringe, 1.0f - 0.5f / 255.0f, lineStyle);

    } else {
        // Fill shader
        call->uniformOffset = glnvg__allocFragUniforms(gl, 1);
        if (call->uniformOffset == -1) goto error;
        glnvg__convertPaint(gl, nvg__fragUniformPtr(gl, call->uniformOffset), paint, scissor, strokeWidth, fringe, -1.0f, lineStyle);
    }
    if (effect) {
        int nfrags = (gl->flags & NVG_STENCIL_STROKES) ? 2 : 1;
        for (i = 0; i < nfrags; i++) {
            GLNVGfragUniforms* frag = nvg__fragUniformPtr(gl, call->uniformOffset + i * gl->fragSize);
            frag->strokeEffect[0] = effect[0];
            frag->strokeEffect[1] = effect[1];
            frag->strokeEffect[2] = effect[2];
            frag->strokeEffect[3] = effect[3];
        }
    }

    return;

error:
    // We get here if call alloc was ok, but something else is not.
    // Roll back the last call to prevent drawing it.
    if (gl->ncalls > 0) gl->ncalls--;
}

static void glnvg__renderStroke(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe, float strokeWidth, int lineStyle, const NVGpath* paths,
                                int npaths)
{
    glnvg__strokeCall(uptr, paint, compositeOperation, scissor, fringe, strokeWidth, lineStyle, paths, npaths, NULL);
}

static void glnvg__renderStrokeEffect(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe, float strokeWidth, const float* effect,
                                           const NVGpath* paths, int npaths)
{
    glnvg__strokeCall(uptr, paint, compositeOperation, scissor, fringe, strokeWidth, NVG_LINE_SOLID, paths, npaths, effect);
}

static void glnvg__renderTriangles(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, const NVGvertex* verts, int nverts, float fringe)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGcall* call = glnvg__allocCall(gl);
    GLNVGfragUniforms* frag;

    if (call == NULL) return;

    call->type = GLNVG_TRIANGLES;
    call->image = paint->image;
    call->blendFunc = glnvg__blendCompositeOperation(compositeOperation);

    // Allocate vertices for all the paths.
    call->triangleOffset = glnvg__allocVerts(gl, nverts);
    if (call->triangleOffset == -1) goto error;
    call->triangleCount = nverts;

    memcpy(&gl->verts[call->triangleOffset], verts, sizeof(NVGvertex) * nverts);

    // Fill shader
    call->uniformOffset = glnvg__allocFragUniforms(gl, 1);
    if (call->uniformOffset == -1) goto error;
    frag = nvg__fragUniformPtr(gl, call->uniformOffset);
    glnvg__convertPaint(gl, frag, paint, scissor, 1.0f, fringe, -1.0f, 0);
    frag->type = NSVG_SHADER_IMG;

    // Fold into the previous call when it draws exactly the same way (e.g. consecutive runs of same-styled text):
    // same image, blend and uniforms, with its vertices directly before ours. This call's uniforms are the last ones.
    if (gl->ncalls >= 2) {
        GLNVGcall* prev = &gl->calls[gl->ncalls - 2];
        if (prev->type == GLNVG_TRIANGLES && prev->image == call->image && memcmp(&prev->blendFunc, &call->blendFunc, sizeof(GLNVGblend)) == 0 &&
            prev->triangleOffset + prev->triangleCount == call->triangleOffset &&
            memcmp(nvg__fragUniformPtr(gl, prev->uniformOffset), frag, sizeof(GLNVGfragUniforms)) == 0) {
            prev->triangleCount += call->triangleCount;
            gl->ncalls--;
            gl->nuniforms--;
        }
    }
    return;

error:
    // We get here if call alloc was ok, but something else is not.
    // Roll back the last call to prevent drawing it.
    if (gl->ncalls > 0) gl->ncalls--;
}

static void glnvg__renderMaskedPaint(void* uptr, NVGpaint* paint, int mask, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, const NVGvertex* verts, int nverts,
                                     float fringe)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGcall* call = glnvg__allocCall(gl);
    GLNVGfragUniforms* frag;
    NVGpaint gradient = *paint;

    if (call == NULL) return;

    call->type = GLNVG_TRIANGLES;
    call->image = mask;
    call->blendFunc = glnvg__blendCompositeOperation(compositeOperation);

    call->triangleOffset = glnvg__allocVerts(gl, nverts);
    if (call->triangleOffset == -1) goto error;
    call->triangleCount = nverts;
    memcpy(&gl->verts[call->triangleOffset], verts, sizeof(NVGvertex) * nverts);

    // The paint's gradient uniforms, sampled through the mask bound as the call's texture.
    call->uniformOffset = glnvg__allocFragUniforms(gl, 1);
    if (call->uniformOffset == -1) goto error;
    frag = nvg__fragUniformPtr(gl, call->uniformOffset);
    gradient.image = 0;
    glnvg__convertPaint(gl, frag, &gradient, scissor, 1.0f, fringe, -1.0f, 0);
    frag->type = NSVG_SHADER_GRADMASK;

    // Fold consecutive runs drawn the same way, as glnvg__renderTriangles does.
    if (gl->ncalls >= 2) {
        GLNVGcall* prev = &gl->calls[gl->ncalls - 2];
        if (prev->type == GLNVG_TRIANGLES && prev->image == call->image && memcmp(&prev->blendFunc, &call->blendFunc, sizeof(GLNVGblend)) == 0 &&
            prev->triangleOffset + prev->triangleCount == call->triangleOffset &&
            memcmp(nvg__fragUniformPtr(gl, prev->uniformOffset), frag, sizeof(GLNVGfragUniforms)) == 0) {
            prev->triangleCount += call->triangleCount;
            gl->ncalls--;
            gl->nuniforms--;
        }
    }
    return;

error:
    if (gl->ncalls > 0) gl->ncalls--;
}

static void glnvg__renderShape(void* uptr, NVGpaint* paint, NVGcompositeOperationState compositeOperation, NVGscissor* scissor, float fringe, const NVGshape* shape, const NVGvertex* verts, int nverts)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGcall* call = glnvg__allocCall(gl);
    GLNVGfragUniforms* frag;
    float inv[6];

    if (call == NULL) return;

    call->type = GLNVG_TRIANGLES;
    call->image = paint->image;
    call->blendFunc = glnvg__blendCompositeOperation(compositeOperation);

    call->triangleOffset = glnvg__allocVerts(gl, nverts);
    if (call->triangleOffset == -1) goto error;
    call->triangleCount = nverts;
    memcpy(&gl->verts[call->triangleOffset], verts, sizeof(NVGvertex) * nverts);

    // A regular paint (gradient or image) whose result the shader scales by the shape's coverage.
    call->uniformOffset = glnvg__allocFragUniforms(gl, 1);
    if (call->uniformOffset == -1) goto error;
    frag = nvg__fragUniformPtr(gl, call->uniformOffset);
    if (glnvg__convertPaint(gl, frag, paint, scissor, fringe, fringe, -1.0f, 0) == 0) goto error;
    if (nvgTransformInverse(inv, shape->xform) == 0) goto error;
    glnvg__xformToMat3x4(frag->shapeMat, inv);
#if NANOVG_GL_USE_UNIFORMBUFFER
    frag->shapeType = shape->type;
#else
    frag->shapeType = (float)shape->type;
#endif
    frag->shapeAA = shape->aaWidth;
    frag->shapeStrokeHalf = shape->strokeHalfWidth;
    memcpy(frag->shapeRect, shape->params, sizeof(frag->shapeRect));
    memcpy(frag->shapeGrid, shape->params + 4, sizeof(frag->shapeGrid));
    return;

error:
    // We get here if call alloc was ok, but something else is not.
    // Roll back the last call to prevent drawing it.
    if (gl->ncalls > 0) gl->ncalls--;
}

#if NANOVG_GL_BLUR
static int glnvg__blurCreateProgram(GLNVGcontext* gl)
{
    static const char* header =
#if defined NANOVG_GL2
        "#define NANOVG_GL2 1\n";
#elif defined NANOVG_GL3
        "#version 150 core\n#define NANOVG_GL3 1\n";
#elif defined NANOVG_GLES2
        "#version 100\n#define NANOVG_GL2 1\n";
#elif defined NANOVG_GLES3
        "#version 300 es\n#define NANOVG_GL3 1\n";
#endif
    static const char* vert = 
        "#ifdef NANOVG_GL3\n"
        "in vec2 vertex;\n"
        "out vec2 uv;\n"
        "#else\n"
        "attribute vec2 vertex;\n"
        "varying vec2 uv;\n"
        "#endif\n"
        "void main(void) {\n"
        "	uv = vertex * 0.5 + 0.5;\n"
        "	gl_Position = vec4(vertex, 0.0, 1.0);\n"
        "}\n";
    // Must match the Vulkan blur shader (shaders/nanovg_vk_blur.frag) and the step semantics in nanovg_blur.h.
    static const char* frag = 
        "#ifdef GL_ES\n"
        "#if defined(GL_FRAGMENT_PRECISION_HIGH) || defined(NANOVG_GL3)\n"
        "precision highp float;\n"
        "#else\n"
        "precision mediump float;\n"
        "#endif\n"
        "#endif\n"
        "#ifdef NANOVG_GL3\n"
        "in vec2 uv;\n"
        "out vec4 outColor;\n"
        "#define texture2D texture\n"
        "#else\n"
        "varying vec2 uv;\n"
        "#endif\n"
        "uniform sampler2D tex;\n"
        "uniform vec2 texel;     // 1 / size of the texture read\n"
        "uniform int mode;       // 0 copy, 1 linear horizontal, 2 linear vertical, 3 Kawase\n"
        "uniform int ntaps;\n"
        "uniform float center;\n"
        "uniform vec4 taps[16];  // x: offset in texels, y: weight of each of +offset and -offset\n"
        "uniform float kawase;\n"
        "uniform int premulIn;\n"
        "uniform int unpremulOut;\n"
        "\n"
        "vec4 fetch(vec2 p) {\n"
        "	vec4 c = texture2D(tex, p);\n"
        "	if (premulIn == 1) c.rgb *= c.a;\n"
        "	return c;\n"
        "}\n"
        "\n"
        "void main(void) {\n"
        "	vec4 c;\n"
        "	if (mode == 0) {\n"
        "		c = fetch(uv);\n"
        "	} else if (mode == 3) {\n"
        "		vec2 o = kawase * texel;\n"
        "		c = 0.25 * (fetch(uv + vec2(o.x, o.y)) + fetch(uv + vec2(-o.x, o.y)) + fetch(uv + vec2(o.x, -o.y)) + fetch(uv + vec2(-o.x, -o.y)));\n"
        "	} else {\n"
        "		vec2 d = mode == 1 ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);\n"
        "		c = center * fetch(uv);\n"
        "		for (int i = 0; i < 16; i++) {\n"
        "			if (i >= ntaps) break;\n"
        "			c += taps[i].y * (fetch(uv + d * taps[i].x) + fetch(uv - d * taps[i].x));\n"
        "		}\n"
        "	}\n"
        "	if (unpremulOut == 1) c.rgb = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);\n"
        "#ifdef NANOVG_GL3\n"
        "	outColor = c;\n"
        "#else\n"
        "	gl_FragColor = c;\n"
        "#endif\n"
        "}\n";
    // Adds level `level` of a variable blur weighted by the amount at this pixel (see nanovg_blur.h). Must match
    // nvg__blurVarPosition / nvg__blurVarWeight and the Vulkan shader (shaders/nanovg_vk_blur_combine.frag).
    static const char* combFrag =
        "#ifdef GL_ES\n"
        "#if defined(GL_FRAGMENT_PRECISION_HIGH) || defined(NANOVG_GL3)\n"
        "precision highp float;\n"
        "#else\n"
        "precision mediump float;\n"
        "#endif\n"
        "#endif\n"
        "#ifdef NANOVG_GL3\n"
        "in vec2 uv;\n"
        "out vec4 outColor;\n"
        "#define texture2D texture\n"
        "#else\n"
        "varying vec2 uv;\n"
        "#endif\n"
        "uniform sampler2D tex;\n"
        "uniform vec3 xrow;     // gradient space x = dot(xrow, (p, 1)), p in src pixels from the top as drawn\n"
        "uniform vec3 yrow;\n"
        "uniform vec4 shape;    // extent.xy, radius, feather of the gradient's rounded box\n"
        "uniform vec2 alphas;   // amount inside, outside\n"
        "uniform vec2 srcSize;\n"
        "uniform int flipY;     // src is stored bottom-up\n"
        "uniform float level;\n"
        "uniform float levels;\n"
        "\n"
        "float sdroundrect(vec2 pt, vec2 ext, float rad) {\n"
        "	vec2 ext2 = ext - vec2(rad, rad);\n"
        "	vec2 d = abs(pt) - ext2;\n"
        "	return min(max(d.x, d.y), 0.0) + length(max(d, 0.0)) - rad;\n"
        "}\n"
        "\n"
        "void main(void) {\n"
        "	vec2 p = vec2(uv.x, flipY == 1 ? 1.0 - uv.y : uv.y) * srcSize;\n"
        "	vec2 pt = vec2(dot(xrow, vec3(p, 1.0)), dot(yrow, vec3(p, 1.0)));\n"
        "	float d = clamp((sdroundrect(pt, shape.xy, shape.z) + shape.w * 0.5) / max(shape.w, 1e-4), 0.0, 1.0);\n"
        "	float t = clamp(mix(alphas.x, alphas.y, d), 0.0, 1.0) * exp2(levels - 1.0);\n"
        "	float f = t < 1.0 ? t : min(1.0 + log2(t), levels);\n"
        "	vec4 c = texture2D(tex, uv) * max(0.0, 1.0 - abs(f - level));\n"
        "#ifdef NANOVG_GL3\n"
        "	outColor = c;\n"
        "#else\n"
        "	gl_FragColor = c;\n"
        "#endif\n"
        "}\n";
    GLNVGshader sh, comb;
    if (!glnvg__createShader(&sh, "blur", header, NULL, vert, frag)) return 0;
    gl->blurProg = sh.prog;
    gl->blurVert = sh.vert;
    gl->blurFrag = sh.frag;
    {
        static const char* names[GLNVG_BLUR_MAX_LOCS] = {"tex", "texel", "mode", "ntaps", "center", "taps", "kawase", "premulIn", "unpremulOut"};
        int i;
        for (i = 0; i < GLNVG_BLUR_MAX_LOCS; i++) gl->blurLoc[i] = glGetUniformLocation(gl->blurProg, names[i]);
    }
    if (!glnvg__createShader(&comb, "blur combine", header, NULL, vert, combFrag)) return 0;
    glDeleteShader(comb.vert);  // the same source as blurVert
    gl->combProg = comb.prog;
    gl->combFrag = comb.frag;
    {
        static const char* names[GLNVG_COMB_MAX_LOCS] = {"tex", "xrow", "yrow", "shape", "alphas", "srcSize", "flipY", "level", "levels"};
        int i;
        for (i = 0; i < GLNVG_COMB_MAX_LOCS; i++) gl->combLoc[i] = glGetUniformLocation(gl->combProg, names[i]);
    }

    static const float tri[6] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
    glGenBuffers(1, &gl->blurVbo);
    glBindBuffer(GL_ARRAY_BUFFER, gl->blurVbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(tri), tri, GL_STATIC_DRAW);
#if defined NANOVG_GL3
    glGenVertexArrays(1, &gl->blurVao);
    glBindVertexArray(gl->blurVao);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const GLvoid*)0);
#endif
    glGenFramebuffers(1, &gl->blurFbo);
    return 1;
}

// A scratch render target for step endpoint `slot` at w x h, reused across calls. When none matches, the least
// recently used entry is replaced, except levels and accumulators (slot >= 2) of the current call. The
// ping-pong slots need no pinning: only the step's source must survive, and it is the most recently used.
static GLuint glnvg__blurScratch(GLNVGcontext* gl, int slot, int w, int h)
{
    GLNVGblurScratch* best = NULL;
    int i;
    for (i = 0; i < GLNVG_BLUR_SCRATCH; i++) {
        GLNVGblurScratch* sp = &gl->blurScratch[i];
        if (sp->tex != 0 && sp->slot == slot && sp->w == w && sp->h == h) {
            sp->lastUse = ++gl->blurUse;
            sp->call = gl->blurCall;
            return sp->tex;
        }
        if (sp->tex != 0 && sp->call == gl->blurCall && sp->slot >= 2) continue;
        if (best == NULL || sp->tex == 0 || (best->tex != 0 && sp->lastUse < best->lastUse)) best = sp;
    }
    if (best->tex == 0) glGenTextures(1, &best->tex);
    glBindTexture(GL_TEXTURE_2D, best->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    best->slot = slot;
    best->w = w;
    best->h = h;
    best->lastUse = ++gl->blurUse;
    best->call = gl->blurCall;
    return best->tex;
}

// Runs steps (the state is set up by glnvg__renderBlurImage). plan is the plan of the blur steps; amount and
// levels are used by the combine steps.
static int glnvg__blurRunSteps(GLNVGcontext* gl, GLNVGtexture* srcTex, GLNVGtexture* dstTex, const NVGblurPlan* plan, const NVGblurStep* steps, int nsteps, GLNVGblurSlots* slots,
                               const NVGblurAmount* amount, int levels)
{
    for (int i = 0; i < nsteps; i++) {
        const NVGblurStep* st = &steps[i];
        GLuint fromTex;
        int fromW, fromH;
        if (st->from == NVG_BLUR_IMG_SRC) {
            fromTex = srcTex->tex;
            fromW = srcTex->width;
            fromH = srcTex->height;
        } else {
            fromTex = slots->tex[st->from];
            fromW = slots->w[st->from];
            fromH = slots->h[st->from];
        }
        GLuint toTex;
        if (st->to == NVG_BLUR_IMG_DST) {
            toTex = dstTex->tex;
        } else {
            toTex = glnvg__blurScratch(gl, st->to, st->w, st->h);
            slots->tex[st->to] = toTex;
            slots->w[st->to] = st->w;
            slots->h[st->to] = st->h;
        }
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, toTex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return 0;
        glViewport(0, 0, st->w, st->h);
        glBindTexture(GL_TEXTURE_2D, fromTex);
        if (st->pass == NVG_BLUR_PASS_COMBINE) {
            // Additive: the weights of the levels sum to 1 at every pixel.
            glUseProgram(gl->combProg);
            glEnable(GL_BLEND);
            glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_ONE, GL_ONE);
            if (st->clear) {
                glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
                glClear(GL_COLOR_BUFFER_BIT);
            }
            glUniform1i(gl->combLoc[GLNVG_COMB_TEX], 0);
            glUniform3f(gl->combLoc[GLNVG_COMB_XROW], amount->invxform[0], amount->invxform[2], amount->invxform[4]);
            glUniform3f(gl->combLoc[GLNVG_COMB_YROW], amount->invxform[1], amount->invxform[3], amount->invxform[5]);
            glUniform4f(gl->combLoc[GLNVG_COMB_SHAPE], amount->extent[0], amount->extent[1], amount->radius, amount->feather);
            glUniform2f(gl->combLoc[GLNVG_COMB_ALPHAS], amount->innerAlpha, amount->outerAlpha);
            glUniform2f(gl->combLoc[GLNVG_COMB_SRCSIZE], (float)srcTex->width, (float)srcTex->height);
            glUniform1i(gl->combLoc[GLNVG_COMB_FLIPY], (srcTex->flags & NVG_IMAGE_FLIPY) != 0);
            glUniform1f(gl->combLoc[GLNVG_COMB_LEVEL], (float)st->level);
            glUniform1f(gl->combLoc[GLNVG_COMB_LEVELS], (float)levels);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            continue;
        }
        glDisable(GL_BLEND);
        glUseProgram(gl->blurProg);
        glUniform1i(gl->blurLoc[GLNVG_BLUR_TEX], 0);
        glUniform2f(gl->blurLoc[GLNVG_BLUR_TEXEL], 1.0f / (float)fromW, 1.0f / (float)fromH);
        glUniform1i(gl->blurLoc[GLNVG_BLUR_PREMULIN], st->premulIn);
        glUniform1i(gl->blurLoc[GLNVG_BLUR_UNPREMULOUT], st->unpremulOut);
        if (st->pass < 0) {
            glUniform1i(gl->blurLoc[GLNVG_BLUR_MODE], 0);
        } else {
            const NVGblurPass* p = &plan->passes[st->pass];
            if (p->kind == NVG_BLURPASS_KAWASE) {
                glUniform1i(gl->blurLoc[GLNVG_BLUR_MODE], 3);
                glUniform1f(gl->blurLoc[GLNVG_BLUR_KAWASE], p->kawase);
            } else {
                float taps[NVG_BLUR_MAX_TAPS * 4];
                memset(taps, 0, sizeof(taps));
                for (int t = 0; t < p->ntaps; t++) {
                    taps[t * 4 + 0] = p->offsets[t];
                    taps[t * 4 + 1] = p->weights[t];
                }
                glUniform1i(gl->blurLoc[GLNVG_BLUR_MODE], p->kind == NVG_BLURPASS_LINEAR_H ? 1 : 2);
                glUniform1i(gl->blurLoc[GLNVG_BLUR_NTAPS], p->ntaps);
                glUniform1f(gl->blurLoc[GLNVG_BLUR_CENTER], p->center);
                glUniform4fv(gl->blurLoc[GLNVG_BLUR_TAPS], NVG_BLUR_MAX_TAPS, taps);
            }
        }
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    return 1;
}

// A variable blur (see nanovg_blur.h): computes levels 0..levels from src, then adds them into dst weighted
// by the amount.
static int glnvg__blurVariable(GLNVGcontext* gl, GLNVGtexture* srcTex, GLNVGtexture* dstTex, int type, float sx, float sy, int passes, const NVGblurAmount* amount, int levels, int srcPremul,
                               GLNVGblurSlots* slots)
{
    NVGblurPlan plan;
    NVGblurStep steps[NVG_BLUR_MAX_STEPS];
    int level0IsSrc = 0;
    for (int k = 0; k <= levels; k++) {
        const float scale = k == 0 ? 0.0f : (float)ldexp(1.0, k - levels);
        if (!nvg__blurMakePlan(type, sx * scale, sy * scale, type == 1 ? 0 : passes, &plan)) return 0;
        const int n = nvg__blurMakeLevelSteps(&plan, srcTex->width, srcTex->height, dstTex->width, dstTex->height, srcPremul, k, steps);
        if (k == 0 && n == 0) level0IsSrc = 1;
        if (!glnvg__blurRunSteps(gl, srcTex, dstTex, &plan, steps, n, slots, amount, levels)) return 0;
    }
    const int n = nvg__blurMakeCombineSteps(levels, dstTex->width, dstTex->height, (dstTex->flags & NVG_IMAGE_PREMULTIPLIED) != 0, srcTex == dstTex, level0IsSrc, steps);
    return glnvg__blurRunSteps(gl, srcTex, dstTex, &plan, steps, n, slots, amount, levels);
}

static int glnvg__renderBlurImage(void* uptr, int src, int dst, int type, float radius, int passes, int direction, const NVGblurAmount* amount)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    GLNVGtexture* srcTex = glnvg__findTexture(gl, src);
    GLNVGtexture* dstTex = glnvg__findTexture(gl, dst);
    if (srcTex == NULL || dstTex == NULL || dstTex->type != NVG_TEXTURE_RGBA) return 0;
    if (gl->blurFailed) return 0;

    NVGblurPlan plan;
    float sx = radius * (float)dstTex->width / (float)srcTex->width;
    float sy = radius * (float)dstTex->height / (float)srcTex->height;
    if (!nvg__blurApplyDirection(direction, &type, &sx, &sy)) return 0;
    if (!nvg__blurMakePlan(type, sx, sy, passes, &plan)) return 0;
    // An amount over nothing to blur is a plain copy, as is radius 0 without one.
    const int levels = amount ? nvg__blurVarLevels(sx, sy) : 0;
    NVGblurStep steps[NVG_BLUR_MAX_STEPS];
    const int srcPremul = (srcTex->flags & NVG_IMAGE_PREMULTIPLIED) != 0 || srcTex->type != NVG_TEXTURE_RGBA;
    const int nsteps = nvg__blurMakeSteps(&plan, srcTex->width, srcTex->height, dstTex->width, dstTex->height, srcPremul, (dstTex->flags & NVG_IMAGE_PREMULTIPLIED) != 0, src == dst, steps);
    if (levels == 0 && nsteps == 0) return src == dst && plan.npasses == 0 ? 1 : 0;

    // Save the state the passes touch.
    GLint prevFbo, prevProgram, prevActive, prevTex, prevArray, prevViewport[4], srcMin, srcMag, srcWrapS, srcWrapT;
    GLint prevBlend[6];
    GLfloat prevClear[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevArray);
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    glGetIntegerv(GL_BLEND_SRC_RGB, &prevBlend[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &prevBlend[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevBlend[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevBlend[3]);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &prevBlend[4]);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &prevBlend[5]);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
#if defined NANOVG_GL3
    GLint prevVao;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
#else
    GLint prevAttrib0;
    glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &prevAttrib0);
#endif
    const GLenum caps[] = {GL_BLEND, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_DEPTH_TEST, GL_CULL_FACE};
    GLboolean capOn[5];
    for (int i = 0; i < 5; i++) {
        capOn[i] = glIsEnabled(caps[i]);
        glDisable(caps[i]);
    }
    GLboolean colorMask[4];
    glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    int ok = 1;
    if (gl->blurProg == 0 && !glnvg__blurCreateProgram(gl)) {
        gl->blurFailed = 1;
        ok = 0;
    }
    if (ok) {
        // Sample src with clamped, linear filtering whatever its own flags say; restored below.
        glBindTexture(GL_TEXTURE_2D, srcTex->tex);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &srcMin);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &srcMag);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &srcWrapS);
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, &srcWrapT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glBindFramebuffer(GL_FRAMEBUFFER, gl->blurFbo);
        glBindBuffer(GL_ARRAY_BUFFER, gl->blurVbo);
#if defined NANOVG_GL3
        glBindVertexArray(gl->blurVao);
#else
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const GLvoid*)0);
#endif
        ++gl->blurCall;
        GLNVGblurSlots slots;
        memset(&slots, 0, sizeof(slots));
        if (levels > 0)
            ok = glnvg__blurVariable(gl, srcTex, dstTex, type, sx, sy, passes, amount, levels, srcPremul, &slots);
        else
            ok = glnvg__blurRunSteps(gl, srcTex, dstTex, &plan, steps, nsteps, &slots, NULL, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);

        glBindTexture(GL_TEXTURE_2D, srcTex->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, srcMin);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, srcMag);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, srcWrapS);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, srcWrapT);
#if !defined(NANOVG_GL2)
        if (ok && (dstTex->flags & NVG_IMAGE_GENERATE_MIPMAPS)) {
            glBindTexture(GL_TEXTURE_2D, dstTex->tex);
            glGenerateMipmap(GL_TEXTURE_2D);
        }
#endif
    }

    // Restore.
#if defined NANOVG_GL3
    glBindVertexArray(prevVao);
#else
    if (!prevAttrib0) glDisableVertexAttribArray(0);
#endif
    glBindBuffer(GL_ARRAY_BUFFER, prevArray);
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glUseProgram(prevProgram);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevActive);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
    glBlendFuncSeparate(prevBlend[0], prevBlend[1], prevBlend[2], prevBlend[3]);
    glBlendEquationSeparate(prevBlend[4], prevBlend[5]);
    glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
    for (int i = 0; i < 5; i++) {
        if (capOn[i])
            glEnable(caps[i]);
        else
            glDisable(caps[i]);
    }
#if NANOVG_GL_USE_STATE_FILTER
    gl->boundTexture = prevTex;
#endif
    glnvg__checkError(gl, "blur image");
    return ok;
}
#endif  // NANOVG_GL_BLUR

static void glnvg__renderDelete(void* uptr)
{
    GLNVGcontext* gl = (GLNVGcontext*)uptr;
    int i;
    if (gl == NULL) return;

#if NANOVG_GL_BLUR
    if (gl->blurProg != 0) {
        glDeleteProgram(gl->blurProg);
        glDeleteShader(gl->blurVert);
        glDeleteShader(gl->blurFrag);
        if (gl->combProg != 0) {
            glDeleteProgram(gl->combProg);
            glDeleteShader(gl->combFrag);
        }
        glDeleteBuffers(1, &gl->blurVbo);
        glDeleteFramebuffers(1, &gl->blurFbo);
#if defined NANOVG_GL3
        glDeleteVertexArrays(1, &gl->blurVao);
#endif
    }
    for (i = 0; i < GLNVG_BLUR_SCRATCH; i++)
        if (gl->blurScratch[i].tex != 0) glDeleteTextures(1, &gl->blurScratch[i].tex);
#endif

    glnvg__deleteShader(&gl->shader);

#if NANOVG_GL3
#if NANOVG_GL_USE_UNIFORMBUFFER
    if (gl->fragBuf != 0) glDeleteBuffers(1, &gl->fragBuf);
#endif
    if (gl->vertArr != 0) glDeleteVertexArrays(1, &gl->vertArr);
#endif
    if (gl->vertBuf != 0) glDeleteBuffers(1, &gl->vertBuf);

    for (i = 0; i < gl->ntextures; i++) {
        if (gl->textures[i].tex != 0 && (gl->textures[i].flags & NVG_IMAGE_NODELETE) == 0) glDeleteTextures(1, &gl->textures[i].tex);
    }
    free(gl->textures);

    free(gl->paths);
    free(gl->verts);
    free(gl->uniforms);
    free(gl->calls);

    free(gl);
}

#if defined NANOVG_GL2
NVGcontext* nvgCreateGL2(int flags)
#elif defined NANOVG_GL3
NVGcontext* nvgCreateGL3(int flags)
#elif defined NANOVG_GLES2
NVGcontext* nvgCreateGLES2(int flags)
#elif defined NANOVG_GLES3
NVGcontext* nvgCreateGLES3(int flags)
#endif
{
    NVGparams params;
    NVGcontext* ctx = NULL;
    GLNVGcontext* gl = (GLNVGcontext*)malloc(sizeof(GLNVGcontext));
    if (gl == NULL) goto error;
    memset(gl, 0, sizeof(GLNVGcontext));

    memset(&params, 0, sizeof(params));
    params.renderCreate = glnvg__renderCreate;
    params.renderCreateTexture = glnvg__renderCreateTexture;
    params.renderDeleteTexture = glnvg__renderDeleteTexture;
    params.renderUpdateTexture = glnvg__renderUpdateTexture;
    params.renderGetTextureSize = glnvg__renderGetTextureSize;
    params.renderGetImageTextureId = glnvg__renderGetImageTextureId;
    params.renderViewport = glnvg__renderViewport;
    params.renderCancel = glnvg__renderCancel;
    params.renderFlush = glnvg__renderFlush;
    params.renderFill = glnvg__renderFill;
    params.renderStroke = glnvg__renderStroke;
    params.renderTriangles = glnvg__renderTriangles;
    params.renderShape = glnvg__renderShape;
    params.renderMaskedPaint = glnvg__renderMaskedPaint;
    params.renderStrokeEffect = glnvg__renderStrokeEffect;
#if NANOVG_GL_BLUR
    params.renderBlurImage = glnvg__renderBlurImage;
#endif
    params.renderDelete = glnvg__renderDelete;
    params.userPtr = gl;
    params.edgeAntiAlias = flags & NVG_ANTIALIAS ? 1 : 0;

    gl->flags = flags;

    ctx = nvgCreateInternal(&params);
    if (ctx == NULL) goto error;

    return ctx;

error:
    // 'gl' is freed by nvgDeleteInternal.
    if (ctx != NULL) nvgDeleteInternal(ctx);
    return NULL;
}

#if defined NANOVG_GL2
void nvgDeleteGL2(NVGcontext* ctx)
#elif defined NANOVG_GL3
void nvgDeleteGL3(NVGcontext* ctx)
#elif defined NANOVG_GLES2
void nvgDeleteGLES2(NVGcontext* ctx)
#elif defined NANOVG_GLES3
void nvgDeleteGLES3(NVGcontext* ctx)
#endif
{
    nvgDeleteInternal(ctx);
}

#if defined NANOVG_GL2
int nvglCreateImageFromHandleGL2(NVGcontext* ctx, GLuint textureId, int w, int h, int imageFlags)
#elif defined NANOVG_GL3
int nvglCreateImageFromHandleGL3(NVGcontext* ctx, GLuint textureId, int w, int h, int imageFlags)
#elif defined NANOVG_GLES2
int nvglCreateImageFromHandleGLES2(NVGcontext* ctx, GLuint textureId, int w, int h, int imageFlags)
#elif defined NANOVG_GLES3
int nvglCreateImageFromHandleGLES3(NVGcontext* ctx, GLuint textureId, int w, int h, int imageFlags)
#endif
{
    GLNVGcontext* gl = (GLNVGcontext*)nvgInternalParams(ctx)->userPtr;
    GLNVGtexture* tex = glnvg__allocTexture(gl);

    if (tex == NULL) return 0;

    tex->type = NVG_TEXTURE_RGBA;
    tex->tex = textureId;
    tex->flags = imageFlags;
    tex->width = w;
    tex->height = h;

    return tex->id;
}

#if defined NANOVG_GL2
GLuint nvglImageHandleGL2(NVGcontext* ctx, int image)
#elif defined NANOVG_GL3
GLuint nvglImageHandleGL3(NVGcontext* ctx, int image)
#elif defined NANOVG_GLES2
GLuint nvglImageHandleGLES2(NVGcontext* ctx, int image)
#elif defined NANOVG_GLES3
GLuint nvglImageHandleGLES3(NVGcontext* ctx, int image)
#endif
{
    GLNVGcontext* gl = (GLNVGcontext*)nvgInternalParams(ctx)->userPtr;
    GLNVGtexture* tex = glnvg__findTexture(gl, image);
    return tex->tex;
}

#endif /* NANOVG_GL_IMPLEMENTATION */
