#include "demo.hpp"
#include "nvg_input.hpp"
#include "demo_layout.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <array>
#include <filesystem>
#include <vector>
#include <algorithm>

#ifdef _MSC_VER
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#endif
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef NANOVG_VULKAN
#ifdef NANOVG_GLEW
#include <GL/glew.h>
#endif
#if defined(NANOVG_USE_SDL3) && !defined(NANOVG_GLEW)
#include <SDL3/SDL_opengl.h>
#elif !defined(NANOVG_USE_SDL3)
#include <GLFW/glfw3.h>
#endif
#endif

// Do not define the STB_IMAGE_IMPLEMENTATION twice
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "nanovg.hpp"
#ifdef _MSC_VER
#define snprintf _snprintf
#elif !defined(__MINGW32__)
#include <iconv.h>
#endif

#define ICON_SEARCH 0x1F50D
#define ICON_CIRCLED_CROSS 0x2716
#define ICON_CHEVRON_RIGHT 0xE75E
#define ICON_CHECK 0x2713
#define ICON_LOGIN 0xE740
#define ICON_TRASH 0xE729

// static float minf(float a, float b) { return a < b ? a : b; }
// static float maxf(float a, float b) { return a > b ? a : b; }
// static float absf(float a) { return a >= 0.0f ? a : -a; }
static float clampf(float a, float mn, float mx)
{
    return a < mn ? mn : (a > mx ? mx : a);
}

// Returns 1 if col.rgba is 0.0f,0.0f,0.0f,0.0f, 0 otherwise
int isBlack(nvg::Color col)
{
    if (col.r == 0.0f && col.g == 0.0f && col.b == 0.0f && col.a == 0.0f) {
        return 1;
    }
    return 0;
}

static char* cpToUTF8(int cp, char* str)
{
    int n = 0;
    if (cp < 0x80)
        n = 1;
    else if (cp < 0x800)
        n = 2;
    else if (cp < 0x10000)
        n = 3;
    else if (cp < 0x200000)
        n = 4;
    else if (cp < 0x4000000)
        n = 5;
    else if (cp <= 0x7fffffff)
        n = 6;
    str[n] = '\0';
    switch (n) {
        case 6:
            str[5] = 0x80 | (cp & 0x3f);
            cp = cp >> 6;
            cp |= 0x4000000;
        case 5:
            str[4] = 0x80 | (cp & 0x3f);
            cp = cp >> 6;
            cp |= 0x200000;
        case 4:
            str[3] = 0x80 | (cp & 0x3f);
            cp = cp >> 6;
            cp |= 0x10000;
        case 3:
            str[2] = 0x80 | (cp & 0x3f);
            cp = cp >> 6;
            cp |= 0x800;
        case 2:
            str[1] = 0x80 | (cp & 0x3f);
            cp = cp >> 6;
            cp |= 0xc0;
        case 1:
            str[0] = static_cast<char>(cp);
    }
    return str;
}

void drawWindow(nvg::Context& vg, const std::string& title, float x, float y, float w, float h)
{
    float cornerRadius = 3.0f;
    nvg::Paint shadowPaint;
    nvg::Paint headerPaint;

    vg.save();
    //	clearState(vg);

    // Window
    vg.beginPath();
    vg.roundedRect(x, y, w, h, cornerRadius);
    vg.fillColor(nvg::rgba(28, 30, 34, 192));
    //	vg.fillColor( nvg::rgba(0,0,0,128));
    vg.fill();

    // Drop shadow
    shadowPaint = vg.boxGradient(x, y + 2, w, h, cornerRadius * 2, 10, nvg::rgba(0, 0, 0, 128), nvg::rgba(0, 0, 0, 0));
    vg.beginPath();
    vg.rect(x - 10, y - 10, w + 20, h + 30);
    vg.roundedRect(x, y, w, h, cornerRadius);
    vg.pathWinding(static_cast<int>(nvg::Solidity::Hole));
    vg.fillPaint(shadowPaint);
    vg.fill();

    // Header
    headerPaint = vg.linearGradient(x, y, x, y + 15, nvg::rgba(255, 255, 255, 8), nvg::rgba(0, 0, 0, 16));
    vg.beginPath();
    vg.roundedRect(x + 1, y + 1, w - 2, 30, cornerRadius - 1);
    vg.fillPaint(headerPaint);
    vg.fill();
    vg.beginPath();
    vg.moveTo(x + 0.5f, y + 0.5f + 30);
    vg.lineTo(x + 0.5f + w - 1, y + 0.5f + 30);
    vg.strokeColor(nvg::rgba(0, 0, 0, 32));
    vg.stroke();

    vg.fontSize(15.0f);
    vg.fontFace("sans-bold");
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));

    vg.fontBlur(2);
    vg.fillColor(nvg::rgba(0, 0, 0, 128));
    vg.text(x + w / 2, y + 16 + 1, title.c_str(), NULL);

    vg.fontBlur(0);
    vg.fillColor(nvg::rgba(220, 220, 220, 160));
    vg.text(x + w / 2, y + 16, title.c_str(), NULL);

    vg.restore();
}

void drawSearchBox(nvg::Context& vg, const std::string& text, float x, float y, float w, float h)
{
    nvg::Paint bg;
    std::array<char, 8> icon{};
    float cornerRadius = h / 2 - 1;

    // Edit
    bg = vg.boxGradient(x, y + 1.5f, w, h, h / 2, 5, nvg::rgba(0, 0, 0, 16), nvg::rgba(0, 0, 0, 92));
    vg.beginPath();
    vg.roundedRect(x, y, w, h, cornerRadius);
    vg.fillPaint(bg);
    vg.fill();

    /*	vg.beginPath();
            vg.roundedRect( x+0.5f,y+0.5f, w-1,h-1, cornerRadius-0.5f);
            vg.strokeColor( nvg::rgba(0,0,0,48));
            vg.stroke();*/

    vg.fontSize(h * 1.3f);
    vg.fontFace("icons");
    vg.fillColor(nvg::rgba(255, 255, 255, 64));
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
    vg.text(x + h * 0.55f, y + h * 0.55f, cpToUTF8(ICON_SEARCH, icon.data()), NULL);

    vg.fontSize(17.0f);
    vg.fontFace("sans");
    vg.fillColor(nvg::rgba(255, 255, 255, 32));

    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
    vg.text(x + h * 1.05f, y + h * 0.5f, text.c_str(), NULL);

    vg.fontSize(h * 1.3f);
    vg.fontFace("icons");
    vg.fillColor(nvg::rgba(255, 255, 255, 32));
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
    vg.text(x + w - h * 0.55f, y + h * 0.55f, cpToUTF8(ICON_CIRCLED_CROSS, icon.data()), NULL);
}

void drawDropDown(nvg::Context& vg, const std::string& text, float x, float y, float w, float h)
{
    nvg::Paint bg;
    std::array<char, 8> icon{};
    float cornerRadius = 4.0f;

    bg = vg.linearGradient(x, y, x, y + h, nvg::rgba(255, 255, 255, 16), nvg::rgba(0, 0, 0, 16));
    vg.beginPath();
    vg.roundedRect(x + 1, y + 1, w - 2, h - 2, cornerRadius - 1);
    vg.fillPaint(bg);
    vg.fill();

    vg.beginPath();
    vg.roundedRect(x + 0.5f, y + 0.5f, w - 1, h - 1, cornerRadius - 0.5f);
    vg.strokeColor(nvg::rgba(0, 0, 0, 48));
    vg.stroke();

    vg.fontSize(17.0f);
    vg.fontFace("sans");
    vg.fillColor(nvg::rgba(255, 255, 255, 160));
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
    vg.text(x + h * 0.3f, y + h * 0.5f, text.c_str(), NULL);

    vg.fontSize(h * 1.3f);
    vg.fontFace("icons");
    vg.fillColor(nvg::rgba(255, 255, 255, 64));
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
    vg.text(x + w - h * 0.5f, y + h * 0.5f, cpToUTF8(ICON_CHEVRON_RIGHT, icon.data()), NULL);
}

void drawLabel(nvg::Context& vg, const std::string& text, float x, float y, float w, float h)
{
    UNUSED(w);

    vg.fontSize(15.0f);
    vg.fontFace("sans");
    vg.fillColor(nvg::rgba(255, 255, 255, 128));

    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
    vg.text(x, y + h * 0.5f, text.c_str(), NULL);
}

void drawEditBoxBase(nvg::Context& vg, float x, float y, float w, float h)
{
    nvg::Paint bg;
    // Edit
    bg = vg.boxGradient(x + 1, y + 1 + 1.5f, w - 2, h - 2, 3, 4, nvg::rgba(255, 255, 255, 32), nvg::rgba(32, 32, 32, 32));
    vg.beginPath();
    vg.roundedRect(x + 1, y + 1, w - 2, h - 2, 4 - 1);
    vg.fillPaint(bg);
    vg.fill();

    vg.beginPath();
    vg.roundedRect(x + 0.5f, y + 0.5f, w - 1, h - 1, 4 - 0.5f);
    vg.strokeColor(nvg::rgba(0, 0, 0, 48));
    vg.stroke();
}

void drawEditBox(nvg::Context& vg, const std::string& text, float x, float y, float w, float h)
{
    drawEditBoxBase(vg, x, y, w, h);

    vg.fontSize(17.0f);
    vg.fontFace("sans");
    vg.fillColor(nvg::rgba(255, 255, 255, 64));
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
    vg.text(x + h * 0.3f, y + h * 0.5f, text.c_str(), NULL);
}

void drawEditBoxNum(nvg::Context& vg, const std::string& text, const std::string& units, float x, float y, float w, float h)
{
    float uw;

    drawEditBoxBase(vg, x, y, w, h);

    uw = vg.textBounds(0, 0, units.c_str(), NULL, NULL);

    vg.fontSize(15.0f);
    vg.fontFace("sans");
    vg.fillColor(nvg::rgba(255, 255, 255, 64));
    vg.textAlign(static_cast<int>(nvg::Align::Right | nvg::Align::Middle));
    vg.text(x + w - h * 0.3f, y + h * 0.5f, units.c_str(), NULL);

    vg.fontSize(17.0f);
    vg.fontFace("sans");
    vg.fillColor(nvg::rgba(255, 255, 255, 128));
    vg.textAlign(static_cast<int>(nvg::Align::Right | nvg::Align::Middle));
    vg.text(x + w - uw - h * 0.5f, y + h * 0.5f, text.c_str(), NULL);
}

void drawCheckBox(nvg::Context& vg, const std::string& text, float x, float y, float w, float h)
{
    nvg::Paint bg;
    std::array<char, 8> icon{};
    UNUSED(w);

    vg.fontSize(15.0f);
    vg.fontFace("sans");
    vg.fillColor(nvg::rgba(255, 255, 255, 160));

    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
    vg.text(x + 28, y + h * 0.5f, text.c_str(), NULL);

    bg = vg.boxGradient(x + 1, y + (int)(h * 0.5f) - 9 + 1, 18, 18, 3, 3, nvg::rgba(0, 0, 0, 32), nvg::rgba(0, 0, 0, 92));
    vg.beginPath();
    vg.roundedRect(x + 1, y + (int)(h * 0.5f) - 9, 18, 18, 3);
    vg.fillPaint(bg);
    vg.fill();

    vg.fontSize(33);
    vg.fontFace("icons");
    vg.fillColor(nvg::rgba(255, 255, 255, 128));
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
    vg.text(x + 9 + 2, y + h * 0.5f, cpToUTF8(ICON_CHECK, icon.data()), NULL);
}

void drawButton(nvg::Context& vg, int preicon, const std::string& text, float x, float y, float w, float h, nvg::Color col)
{
    nvg::Paint bg;
    std::array<char, 8> icon{};
    float cornerRadius = 4.0f;
    float tw = 0, iw = 0;

    bg = vg.linearGradient(x, y, x, y + h, nvg::rgba(255, 255, 255, isBlack(col) ? 16 : 32), nvg::rgba(0, 0, 0, isBlack(col) ? 16 : 32));
    vg.beginPath();
    vg.roundedRect(x + 1, y + 1, w - 2, h - 2, cornerRadius - 1);
    if (!isBlack(col)) {
        vg.fillColor(col);
        vg.fill();
    }
    vg.fillPaint(bg);
    vg.fill();

    vg.beginPath();
    vg.roundedRect(x + 0.5f, y + 0.5f, w - 1, h - 1, cornerRadius - 0.5f);
    vg.strokeColor(nvg::rgba(0, 0, 0, 48));
    vg.stroke();

    vg.fontSize(17.0f);
    vg.fontFace("sans-bold");
    tw = vg.textBounds(0, 0, text.c_str(), NULL, NULL);
    if (preicon != 0) {
        vg.fontSize(h * 1.3f);
        vg.fontFace("icons");
        iw = vg.textBounds(0, 0, cpToUTF8(preicon, icon.data()), NULL, NULL);
        iw += h * 0.15f;
    }

    if (preicon != 0) {
        vg.fontSize(h * 1.3f);
        vg.fontFace("icons");
        vg.fillColor(nvg::rgba(255, 255, 255, 96));
        vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
        vg.text(x + w * 0.5f - tw * 0.5f - iw * 0.75f, y + h * 0.5f, cpToUTF8(preicon, icon.data()), NULL);
    }

    vg.fontSize(17.0f);
    vg.fontFace("sans-bold");
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
    vg.fillColor(nvg::rgba(0, 0, 0, 160));
    vg.text(x + w * 0.5f - tw * 0.5f + iw * 0.25f, y + h * 0.5f - 1, text.c_str(), NULL);
    vg.fillColor(nvg::rgba(255, 255, 255, 160));
    vg.text(x + w * 0.5f - tw * 0.5f + iw * 0.25f, y + h * 0.5f, text.c_str(), NULL);
}

void drawSlider(nvg::Context& vg, float pos, float x, float y, float w, float h)
{
    nvg::Paint bg, knob;
    float cy = y + h * 0.5f;
    float kr = h * 0.25f;

    vg.save();
    //	clearState(vg);

    // Slot
    bg = vg.boxGradient(x, cy - 2 + 1, w, 4, 2, 2, nvg::rgba(0, 0, 0, 32), nvg::rgba(0, 0, 0, 128));
    vg.beginPath();
    vg.roundedRect(x, cy - 2, w, 4, 2);
    vg.fillPaint(bg);
    vg.fill();

    // Knob Shadow
    bg = vg.radialGradient(x + (int)(pos * w), cy + 1, kr - 3, kr + 3, nvg::rgba(0, 0, 0, 64), nvg::rgba(0, 0, 0, 0));
    vg.beginPath();
    vg.rect(x + (int)(pos * w) - kr - 5, cy - kr - 5, kr * 2 + 5 + 5, kr * 2 + 5 + 5 + 3);
    vg.circle(x + (int)(pos * w), cy, kr);
    vg.pathWinding(static_cast<int>(nvg::Solidity::Hole));
    vg.fillPaint(bg);
    vg.fill();

    // Knob
    knob = vg.linearGradient(x, cy - kr, x, cy + kr, nvg::rgba(255, 255, 255, 16), nvg::rgba(0, 0, 0, 16));
    vg.beginPath();
    vg.circle(x + (int)(pos * w), cy, kr - 1);
    vg.fillColor(nvg::rgba(40, 43, 48, 255));
    vg.fill();
    vg.fillPaint(knob);
    vg.fill();

    vg.beginPath();
    vg.circle(x + (int)(pos * w), cy, kr - 0.5f);
    vg.strokeColor(nvg::rgba(0, 0, 0, 92));
    vg.stroke();

    vg.restore();
}

void drawFancyText(nvg::Context& vg, float x, float y)
{
    vg.fontSize(30.0f);
    vg.fontFace("sans-bold");
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));

    vg.fontBlur(10);
    vg.fillColor(nvg::rgb(255, 0, 102));
    vg.text(x, y, "Blur", NULL);
    vg.fontBlur(0);
    vg.fillColor(nvg::rgb(255, 255, 255));
    vg.text(x, y, "Blur", NULL);

    vg.fontDilate(2);
    vg.fillColor(nvg::rgb(255, 0, 102));
    vg.text(x, y + 40, "Outline", NULL);
    vg.fontDilate(0);
    vg.fillColor(nvg::rgb(255, 255, 255));
    vg.text(x, y + 40, "Outline", NULL);

    vg.fontDilate(3);  // Dilate will always be applied before blur
    vg.fontBlur(2);
    vg.fillColor(nvg::rgb(255, 0, 102));
    vg.text(x, y + 80, "Blur Outline", NULL);
    vg.fontDilate(0);
    vg.fontBlur(0);
    vg.fillColor(nvg::rgb(255, 255, 255));
    vg.text(x, y + 80, "Blur Outline", NULL);
}

void drawEyes(nvg::Context& vg, float x, float y, float w, float h, float mx, float my, float t)
{
    nvg::Paint gloss, bg;
    float ex = w * 0.23f;
    float ey = h * 0.5f;
    float lx = x + ex;
    float ly = y + ey;
    float rx = x + w - ex;
    float ry = y + ey;
    float dx, dy, d;
    float br = (ex < ey ? ex : ey) * 0.5f;
    float blink = 1.0f - powf(sinf(t * 0.5f), 200.0f) * 0.8f;

    bg = vg.linearGradient(x, y + h * 0.5f, x + w * 0.1f, y + h, nvg::rgba(0, 0, 0, 32), nvg::rgba(0, 0, 0, 16));
    vg.beginPath();
    vg.ellipse(lx + 3.0f, ly + 16.0f, ex, ey);
    vg.ellipse(rx + 3.0f, ry + 16.0f, ex, ey);
    vg.fillPaint(bg);
    vg.fill();

    bg = vg.linearGradient(x, y + h * 0.25f, x + w * 0.1f, y + h, nvg::rgba(220, 220, 220, 255), nvg::rgba(128, 128, 128, 255));
    vg.beginPath();
    vg.ellipse(lx, ly, ex, ey);
    vg.ellipse(rx, ry, ex, ey);
    vg.fillPaint(bg);
    vg.fill();

    dx = (mx - rx) / (ex * 10);
    dy = (my - ry) / (ey * 10);
    d = sqrtf(dx * dx + dy * dy);
    if (d > 1.0f) {
        dx /= d;
        dy /= d;
    }
    dx *= ex * 0.4f;
    dy *= ey * 0.5f;
    vg.beginPath();
    vg.ellipse(lx + dx, ly + dy + ey * 0.25f * (1 - blink), br, br * blink);
    vg.fillColor(nvg::rgba(32, 32, 32, 255));
    vg.fill();

    dx = (mx - rx) / (ex * 10);
    dy = (my - ry) / (ey * 10);
    d = sqrtf(dx * dx + dy * dy);
    if (d > 1.0f) {
        dx /= d;
        dy /= d;
    }
    dx *= ex * 0.4f;
    dy *= ey * 0.5f;
    vg.beginPath();
    vg.ellipse(rx + dx, ry + dy + ey * 0.25f * (1 - blink), br, br * blink);
    vg.fillColor(nvg::rgba(32, 32, 32, 255));
    vg.fill();

    gloss = vg.radialGradient(lx - ex * 0.25f, ly - ey * 0.5f, ex * 0.1f, ex * 0.75f, nvg::rgba(255, 255, 255, 128), nvg::rgba(255, 255, 255, 0));
    vg.beginPath();
    vg.ellipse(lx, ly, ex, ey);
    vg.fillPaint(gloss);
    vg.fill();

    gloss = vg.radialGradient(rx - ex * 0.25f, ry - ey * 0.5f, ex * 0.1f, ex * 0.75f, nvg::rgba(255, 255, 255, 128), nvg::rgba(255, 255, 255, 0));
    vg.beginPath();
    vg.ellipse(rx, ry, ex, ey);
    vg.fillPaint(gloss);
    vg.fill();
}

void drawGraph(nvg::Context& vg, float x, float y, float w, float h, float t)
{
    nvg::Paint bg;
    std::array<float, 6> samples{};
    std::array<float, 6> sx{}, sy{};
    float dx = w / 5.0f;
    int i;

    samples[0] = (1 + sinf(t * 1.2345f + cosf(t * 0.33457f) * 0.44f)) * 0.5f;
    samples[1] = (1 + sinf(t * 0.68363f + cosf(t * 1.3f) * 1.55f)) * 0.5f;
    samples[2] = (1 + sinf(t * 1.1642f + cosf(t * 0.33457f) * 1.24f)) * 0.5f;
    samples[3] = (1 + sinf(t * 0.56345f + cosf(t * 1.63f) * 0.14f)) * 0.5f;
    samples[4] = (1 + sinf(t * 1.6245f + cosf(t * 0.254f) * 0.3f)) * 0.5f;
    samples[5] = (1 + sinf(t * 0.345f + cosf(t * 0.03f) * 0.6f)) * 0.5f;

    for (i = 0; i < 6; i++) {
        sx[i] = x + i * dx;
        sy[i] = y + h * samples[i] * 0.8f;
    }

    // Graph background
    bg = vg.linearGradient(x, y, x, y + h, nvg::rgba(0, 160, 192, 0), nvg::rgba(0, 160, 192, 64));
    vg.beginPath();
    vg.moveTo(sx[0], sy[0]);
    for (i = 1; i < 6; i++) vg.bezierTo(sx[i - 1] + dx * 0.5f, sy[i - 1], sx[i] - dx * 0.5f, sy[i], sx[i], sy[i]);
    vg.lineTo(x + w, y + h);
    vg.lineTo(x, y + h);
    vg.fillPaint(bg);
    vg.fill();

    // Graph line
    vg.beginPath();
    vg.moveTo(sx[0], sy[0] + 2);
    for (i = 1; i < 6; i++) vg.bezierTo(sx[i - 1] + dx * 0.5f, sy[i - 1] + 2, sx[i] - dx * 0.5f, sy[i] + 2, sx[i], sy[i] + 2);
    vg.strokeColor(nvg::rgba(0, 0, 0, 32));
    vg.strokeWidth(3.0f);
    vg.stroke();

    vg.beginPath();
    vg.moveTo(sx[0], sy[0]);
    for (i = 1; i < 6; i++) vg.bezierTo(sx[i - 1] + dx * 0.5f, sy[i - 1], sx[i] - dx * 0.5f, sy[i], sx[i], sy[i]);
    vg.strokeColor(nvg::rgba(0, 160, 192, 255));
    vg.strokeWidth(3.0f);
    vg.stroke();

    // Graph sample pos
    for (i = 0; i < 6; i++) {
        bg = vg.radialGradient(sx[i], sy[i] + 2, 3.0f, 8.0f, nvg::rgba(0, 0, 0, 32), nvg::rgba(0, 0, 0, 0));
        vg.beginPath();
        vg.rect(sx[i] - 10, sy[i] - 10 + 2, 20, 20);
        vg.fillPaint(bg);
        vg.fill();
    }

    vg.beginPath();
    for (i = 0; i < 6; i++) vg.circle(sx[i], sy[i], 4.0f);
    vg.fillColor(nvg::rgba(0, 160, 192, 255));
    vg.fill();
    vg.beginPath();
    for (i = 0; i < 6; i++) vg.circle(sx[i], sy[i], 2.0f);
    vg.fillColor(nvg::rgba(220, 220, 220, 255));
    vg.fill();

    vg.strokeWidth(1.0f);
}

void drawSpinner(nvg::Context& vg, float cx, float cy, float r, float t)
{
    float a0 = 0.0f + t * 6;
    float a1 = (float)M_PI + t * 6;
    float r0 = r;
    float r1 = r * 0.75f;
    float ax, ay, bx, by;
    nvg::Paint paint;

    vg.save();

    vg.beginPath();
    vg.arc(cx, cy, r0, a0, a1, static_cast<int>(nvg::Winding::CW));
    vg.arc(cx, cy, r1, a1, a0, static_cast<int>(nvg::Winding::CCW));
    vg.closePath();
    ax = cx + cosf(a0) * (r0 + r1) * 0.5f;
    ay = cy + sinf(a0) * (r0 + r1) * 0.5f;
    bx = cx + cosf(a1) * (r0 + r1) * 0.5f;
    by = cy + sinf(a1) * (r0 + r1) * 0.5f;
    paint = vg.linearGradient(ax, ay, bx, by, nvg::rgba(0, 0, 0, 0), nvg::rgba(0, 0, 0, 128));
    vg.fillPaint(paint);
    vg.fill();

    vg.restore();
}

void drawThumbnails(nvg::Context& vg, float x, float y, float w, float h, const int* images, int nimages, float t)
{
    float cornerRadius = 3.0f;
    nvg::Paint shadowPaint, imgPaint, fadePaint;
    float ix, iy, iw, ih;
    float thumb = 60.0f;
    float arry = 30.5f;
    int imgw, imgh;
    float stackh = (nimages / 2) * (thumb + 10) + 10;
    int i;
    float u = (1 + cosf(t * 0.5f)) * 0.5f;
    float u2 = (1 - cosf(t * 0.2f)) * 0.5f;
    float scrollh, dv;

    vg.save();
    //	clearState(vg);

    // Drop shadow
    shadowPaint = vg.boxGradient(x, y + 4, w, h, cornerRadius * 2, 20, nvg::rgba(0, 0, 0, 128), nvg::rgba(0, 0, 0, 0));
    vg.beginPath();
    vg.rect(x - 10, y - 10, w + 20, h + 30);
    vg.roundedRect(x, y, w, h, cornerRadius);
    vg.pathWinding(static_cast<int>(nvg::Solidity::Hole));
    vg.fillPaint(shadowPaint);
    vg.fill();

    // Window
    vg.beginPath();
    vg.roundedRect(x, y, w, h, cornerRadius);
    vg.moveTo(x - 10, y + arry);
    vg.lineTo(x + 1, y + arry - 11);
    vg.lineTo(x + 1, y + arry + 11);
    vg.fillColor(nvg::rgba(200, 200, 200, 255));
    vg.fill();

    vg.save();
    vg.scissor(x, y, w, h);
    vg.translate(0, -(stackh - h) * u);

    dv = 1.0f / (float)(nimages - 1);

    for (i = 0; i < nimages; i++) {
        float tx, ty, v, a;
        tx = x + 10;
        ty = y + 10;
        tx += (i % 2) * (thumb + 10);
        ty += (i / 2) * (thumb + 10);
        vg.imageSize(images[i], imgw, imgh);
        if (imgw < imgh) {
            iw = thumb;
            ih = iw * (float)imgh / (float)imgw;
            ix = 0;
            iy = -(ih - thumb) * 0.5f;
        } else {
            ih = thumb;
            iw = ih * (float)imgw / (float)imgh;
            ix = -(iw - thumb) * 0.5f;
            iy = 0;
        }

        v = i * dv;
        a = clampf((u2 - v) / dv, 0, 1);

        if (a < 1.0f) drawSpinner(vg, tx + thumb / 2, ty + thumb / 2, thumb * 0.25f, t);

        imgPaint = vg.imagePattern(tx + ix, ty + iy, iw, ih, 0.0f / 180.0f * M_PI, images[i], a);
        vg.beginPath();
        vg.roundedRect(tx, ty, thumb, thumb, 5);
        vg.fillPaint(imgPaint);
        vg.fill();

        shadowPaint = vg.boxGradient(tx - 1, ty, thumb + 2, thumb + 2, 5, 3, nvg::rgba(0, 0, 0, 128), nvg::rgba(0, 0, 0, 0));
        vg.beginPath();
        vg.rect(tx - 5, ty - 5, thumb + 10, thumb + 10);
        vg.roundedRect(tx, ty, thumb, thumb, 6);
        vg.pathWinding(static_cast<int>(nvg::Solidity::Hole));
        vg.fillPaint(shadowPaint);
        vg.fill();

        vg.beginPath();
        vg.roundedRect(tx + 0.5f, ty + 0.5f, thumb - 1, thumb - 1, 4 - 0.5f);
        vg.strokeWidth(1.0f);
        vg.strokeColor(nvg::rgba(255, 255, 255, 192));
        vg.stroke();
    }
    vg.restore();

    // Hide fades
    fadePaint = vg.linearGradient(x, y, x, y + 6, nvg::rgba(200, 200, 200, 255), nvg::rgba(200, 200, 200, 0));
    vg.beginPath();
    vg.rect(x + 4, y, w - 8, 6);
    vg.fillPaint(fadePaint);
    vg.fill();

    fadePaint = vg.linearGradient(x, y + h, x, y + h - 6, nvg::rgba(200, 200, 200, 255), nvg::rgba(200, 200, 200, 0));
    vg.beginPath();
    vg.rect(x + 4, y + h - 6, w - 8, 6);
    vg.fillPaint(fadePaint);
    vg.fill();

    // Scroll bar
    shadowPaint = vg.boxGradient(x + w - 12 + 1, y + 4 + 1, 8, h - 8, 3, 4, nvg::rgba(0, 0, 0, 32), nvg::rgba(0, 0, 0, 92));
    vg.beginPath();
    vg.roundedRect(x + w - 12, y + 4, 8, h - 8, 3);
    vg.fillPaint(shadowPaint);
    //	vg.fillColor( nvg::rgba(255,0,0,128));
    vg.fill();

    scrollh = (h / stackh) * (h - 8);
    shadowPaint = vg.boxGradient(x + w - 12 - 1, y + 4 + (h - 8 - scrollh) * u - 1, 8, scrollh, 3, 4, nvg::rgba(220, 220, 220, 255), nvg::rgba(128, 128, 128, 255));
    vg.beginPath();
    vg.roundedRect(x + w - 12 + 1, y + 4 + 1 + (h - 8 - scrollh) * u, 8 - 2, scrollh - 2, 2);
    vg.fillPaint(shadowPaint);
    //	vg.fillColor( nvg::rgba(0,0,0,128));
    vg.fill();

    vg.restore();
}

void drawColorwheel(nvg::Context& vg, float x, float y, float w, float h, float t)
{
    int i;
    float r0, r1, ax, ay, bx, by, cx, cy, aeps, r;
    float hue = sinf(t * 0.12f);
    nvg::Paint paint;

    vg.save();

    /*	vg.beginPath();
            vg.rect( x,y,w,h);
            vg.fillColor( nvg::rgba(255,0,0,128));
            vg.fill();*/

    cx = x + w * 0.5f;
    cy = y + h * 0.5f;
    r1 = (w < h ? w : h) * 0.5f - 5.0f;
    r0 = r1 - 20.0f;
    aeps = 0.5f / r1;  // half a pixel arc length in radians (2pi cancels out).
    const float pi = (float)M_PI;
    const float twoPi = pi * 2.0f;

    for (i = 0; i < 6; i++) {
        float a0 = (float)i / 6.0f * twoPi - aeps;
        float a1 = (float)(i + 1.0f) / 6.0f * twoPi + aeps;
        vg.beginPath();
        vg.arc(cx, cy, r0, a0, a1, static_cast<int>(nvg::Winding::CW));
        vg.arc(cx, cy, r1, a1, a0, static_cast<int>(nvg::Winding::CCW));
        vg.closePath();
        ax = cx + cosf(a0) * (r0 + r1) * 0.5f;
        ay = cy + sinf(a0) * (r0 + r1) * 0.5f;
        bx = cx + cosf(a1) * (r0 + r1) * 0.5f;
        by = cy + sinf(a1) * (r0 + r1) * 0.5f;
        paint = vg.linearGradient(ax, ay, bx, by, nvg::hsla(a0 / twoPi, 1.0f, 0.55f, 255), nvg::hsla(a1 / twoPi, 1.0f, 0.55f, 255));
        vg.fillPaint(paint);
        vg.fill();
    }

    vg.beginPath();
    vg.circle(cx, cy, r0 - 0.5f);
    vg.circle(cx, cy, r1 + 0.5f);
    vg.strokeColor(nvg::rgba(0, 0, 0, 64));
    vg.strokeWidth(1.0f);
    vg.stroke();

    // Selector
    vg.save();
    vg.translate(cx, cy);
    vg.rotate(hue * twoPi);

    // Marker on
    vg.strokeWidth(2.0f);
    vg.beginPath();
    vg.rect(r0 - 1, -3, r1 - r0 + 2, 6);
    vg.strokeColor(nvg::rgba(255, 255, 255, 192));
    vg.stroke();

    paint = vg.boxGradient(r0 - 3, -5, r1 - r0 + 6, 10, 2, 4, nvg::rgba(0, 0, 0, 128), nvg::rgba(0, 0, 0, 0));
    vg.beginPath();
    vg.rect(r0 - 2 - 10, -4 - 10, r1 - r0 + 4 + 20, 8 + 20);
    vg.rect(r0 - 2, -4, r1 - r0 + 4, 8);
    vg.pathWinding(static_cast<int>(nvg::Solidity::Hole));
    vg.fillPaint(paint);
    vg.fill();

    // Center triangle
    r = r0 - 6;
    ax = cosf(120.0f / 180.0f * pi) * r;
    ay = sinf(120.0f / 180.0f * pi) * r;
    bx = cosf(-120.0f / 180.0f * pi) * r;
    by = sinf(-120.0f / 180.0f * pi) * r;
    vg.beginPath();
    vg.moveTo(r, 0);
    vg.lineTo(ax, ay);
    vg.lineTo(bx, by);
    vg.closePath();
    paint = vg.linearGradient(r, 0, ax, ay, nvg::hsla(hue, 1.0f, 0.5f, 255), nvg::rgba(255, 255, 255, 255));
    vg.fillPaint(paint);
    vg.fill();
    paint = vg.linearGradient((r + ax) * 0.5f, (0 + ay) * 0.5f, bx, by, nvg::rgba(0, 0, 0, 0), nvg::rgba(0, 0, 0, 255));
    vg.fillPaint(paint);
    vg.fill();
    vg.strokeColor(nvg::rgba(0, 0, 0, 64));
    vg.stroke();

    // Select circle on triangle
    ax = cosf(120.0f / 180.0f * pi) * r * 0.3f;
    ay = sinf(120.0f / 180.0f * pi) * r * 0.4f;
    vg.strokeWidth(2.0f);
    vg.beginPath();
    vg.circle(ax, ay, 5);
    vg.strokeColor(nvg::rgba(255, 255, 255, 192));
    vg.stroke();

    paint = vg.radialGradient(ax, ay, 7, 9, nvg::rgba(0, 0, 0, 64), nvg::rgba(0, 0, 0, 0));
    vg.beginPath();
    vg.rect(ax - 20, ay - 20, 40, 40);
    vg.circle(ax, ay, 7);
    vg.pathWinding(static_cast<int>(nvg::Solidity::Hole));
    vg.fillPaint(paint);
    vg.fill();

    vg.restore();

    // Render hue label
    const float tw = 50;
    const float th = 25;
    r1 += 0.5f * sqrt(tw * tw + th * th);
    vg.beginPath();
    vg.fillColor(nvg::rgb(32, 32, 32));
    ax = cx + r1 * cosf(hue * twoPi);
    ay = cy + r1 * sinf(hue * twoPi);
    vg.roundedRect(ax - tw * 0.5f, ay - th * 0.5f, tw, th, 5.0f);
    vg.fill();

    vg.save();
    vg.translate(ax, ay);
    vg.scale(2.0f, 2.0f);  // Check that local transforms work with text
    vg.fontSize(0.5f * th);
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Top));
    vg.fontFace("sans");
    vg.fillColor(nvg::rgb(255, 255, 255));
    std::array<char, 128> str{};
    sprintf(str.data(), "%d%%", (int)(100.0f * (hue + 1.0f)) % 100);
    vg.beginPath();
    vg.text(0.0f, -0.2f * th, str.data(), 0);
    vg.fill();

    vg.restore();
    vg.restore();
}

void drawStylizedLines(nvg::Context& vg, float x, float y, float w, float h)
{
    vg.lineJoin(static_cast<int>(nvg::LineCap::Round));
    vg.lineStyle(static_cast<int>(nvg::LineStyle::Dashed));
    vg.strokeColor(nvg::rgbaf(0.6f, 0.6f, 1.0f, 1.0f));
    vg.strokeWidth(5.0f);
    vg.beginPath();
    vg.rect(x, y, w, h);
    vg.stroke();
    vg.lineStyle(static_cast<int>(nvg::LineStyle::Solid));
}

void drawLines(nvg::Context& vg, float x, float y, float w, float h, float lineWidth, nvg::Color color, float t)
{
    int i, j;
    float pad = 5.0f, s = w / 9.0f - pad * 2;
    std::array<float, 8> pts{};
    float fx, fy;
    const std::array<int, 3> joins = {static_cast<int>(nvg::LineCap::Miter), static_cast<int>(nvg::LineCap::Round), static_cast<int>(nvg::LineCap::Bevel)};
    const std::array<int, 3> caps = {static_cast<int>(nvg::LineCap::Butt), static_cast<int>(nvg::LineCap::Round), static_cast<int>(nvg::LineCap::Square)};
    UNUSED(h);

    vg.save();
    pts[0] = -s * 0.25f + cosf(t * 0.3f) * s * 0.5f;
    pts[1] = sinf(t * 0.3f) * s * 0.5f;
    pts[2] = -s * 0.25f;
    pts[3] = 0;
    pts[4] = s * 0.25f;
    pts[5] = 0;
    pts[6] = s * 0.25f + cosf(-t * 0.3f) * s * 0.5f;
    pts[7] = sinf(-t * 0.3f) * s * 0.5f;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            fx = x + s * 0.5f + (i * 3 + j) / 9.0f * w + pad;
            fy = y - s * 0.5f + pad;

            vg.lineCap(caps[i]);
            vg.lineJoin(joins[j]);

            vg.strokeWidth(lineWidth);
            vg.strokeColor(color);
            vg.beginPath();
            vg.moveTo(fx + pts[0], fy + pts[1]);
            vg.lineTo(fx + pts[2], fy + pts[3]);
            vg.lineTo(fx + pts[4], fy + pts[5]);
            vg.lineTo(fx + pts[6], fy + pts[7]);
            vg.stroke();

            vg.lineCap(static_cast<int>(nvg::LineCap::Butt));
            vg.lineJoin(static_cast<int>(nvg::LineCap::Bevel));

            vg.strokeWidth(1.0f);
            vg.strokeColor(nvg::rgba(0, 192, 255, 255));
            vg.beginPath();
            vg.moveTo(fx + pts[0], fy + pts[1]);
            vg.lineTo(fx + pts[2], fy + pts[3]);
            vg.lineTo(fx + pts[4], fy + pts[5]);
            vg.lineTo(fx + pts[6], fy + pts[7]);
            vg.stroke();
        }
    }

    vg.restore();
}

// Builds a 48x48 "panel" texture for the nine-patch demo: rounded 16px corners, a 2px light border,
// a darker inner fill and a diagonal stripe pattern so stretching of edges/center is easy to see.
static int createNinePatchImage(nvg::Context& vg)
{
    constexpr int size = 48;
    constexpr float corner = 16.0f;
    std::vector<unsigned char> px(size * size * 4);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            // Signed distance to a rounded rect covering the whole image.
            const float cx = x + 0.5f, cy = y + 0.5f;
            const float qx = std::fabs(cx - size * 0.5f) - (size * 0.5f - corner);
            const float qy = std::fabs(cy - size * 0.5f) - (size * 0.5f - corner);
            const float outside = std::sqrt(std::max(qx, 0.0f) * std::max(qx, 0.0f) + std::max(qy, 0.0f) * std::max(qy, 0.0f));
            const float dist = outside + std::min(std::max(qx, qy), 0.0f) - corner;
            const float coverage = clampf(0.5f - dist, 0.0f, 1.0f);
            const bool border = dist > -2.5f;
            const bool stripe = ((x + y) / 4) % 2 == 0;
            unsigned char* p = &px[(y * size + x) * 4];
            p[0] = border ? 230 : (stripe ? 60 : 48);
            p[1] = border ? 200 : (stripe ? 110 : 90);
            p[2] = border ? 120 : (stripe ? 170 : 140);
            p[3] = static_cast<unsigned char>(coverage * 255.0f);
        }
    }
    return vg.createImageRGBA(size, size, 0, px.data());
}

int loadDemoData(nvg::Context& vg, DemoData& data)
{
    int i;
    namespace fs = std::filesystem;
    auto findFile = [](const fs::path& name) {
        fs::path current_dir = fs::current_path();
        for (int i = 0; i < 4; i++) {
            fs::path path = current_dir / "example" / name;
            if (fs::exists(path)) {
                return path.string();
            }
            current_dir = current_dir.parent_path();
        }
        throw std::runtime_error("Could not find file: " + name.string());
    };

    for (i = 0; i < 12; i++) {
        const std::string file = findFile(fs::path("images") / ("image" + std::to_string(i + 1) + ".jpg"));
        data.images[i] = vg.createImage(file.c_str(), 0);
        if (data.images[i] == 0) {
            printf("Could not load %s.\n", file.c_str());
            return -1;
        }
    }
    const std::string fontIcons = findFile("entypo.ttf");
    data.fontIcons = vg.createFont("icons", fontIcons.c_str());
    if (data.fontIcons == -1) {
        printf("Could not add font icons.\n");
        return -1;
    }
    const std::string fontNormal = findFile("Roboto-Regular.ttf");
    data.fontNormal = vg.createFont("sans", fontNormal.c_str());
    if (data.fontNormal == -1) {
        printf("Could not add font normal %s\n", fontNormal.c_str());
        return -1;
    }
    const std::string fontBold = findFile("Roboto-Bold.ttf");
    data.fontBold = vg.createFont("sans-bold", fontBold.c_str());
    if (data.fontBold == -1) {
        printf("Could not add font bold %s\n", fontBold.c_str());
        return -1;
    }
    const std::string fontEmoji = findFile("NotoEmoji-Regular.ttf");
    data.fontEmoji = vg.createFont("emoji", fontEmoji.c_str());
    if (data.fontEmoji == -1) {
        printf("Could not add font emoji %s\n", fontEmoji.c_str());
        return -1;
    }
    vg.addFallbackFontId(data.fontNormal, data.fontEmoji);
    vg.addFallbackFont(fontNormal.c_str(), fontEmoji.c_str());

    data.ninePatch = createNinePatchImage(vg);
    if (data.ninePatch == 0) {
        printf("Could not create nine-patch image.\n");
        return -1;
    }

    // Blur the photo once with each filter; the results are kept and drawn every frame.
    data.blurSource = data.images[1];
    int bw = 0, bh = 0;
    vg.imageSize(data.blurSource, bw, bh);
    data.blurOk = true;
    for (i = 0; i < 3; i++) {
        data.blurred[i] = vg.createImageRGBA(std::max(1, bw / 2), std::max(1, bh / 2), static_cast<int>(nvg::ImageFlags::Premultiplied), nullptr);
        nvg::BlurParams params;
        params.type = static_cast<nvg::BlurType>(i);  // Gaussian, Kawase, Box
        params.radius = 6.0f;
        if (data.blurred[i] == 0 || !vg.blurImage(data.blurSource, data.blurred[i], params)) data.blurOk = false;
    }
    if (!data.blurOk) {
        for (i = 0; i < 3; i++) {
            if (data.blurred[i] != 0) vg.deleteImage(data.blurred[i]);
            data.blurred[i] = data.blurSource;
        }
    }

    // And once with an amount: sharp around a focus spot, blurrier with distance from it (depth of field).
    data.focusBlurred = vg.createImageRGBA(bw, bh, static_cast<int>(nvg::ImageFlags::Premultiplied), nullptr);
    const nvg::Paint focus = vg.radialGradient(bw * 0.5f, bh * 0.45f, bw * 0.1f, bw * 0.45f, nvg::rgba(0, 0, 0, 0), nvg::rgba(0, 0, 0, 255));
    nvg::BlurParams focusParams;
    focusParams.radius = 5.0f;
    data.focusOk = data.focusBlurred != 0 && vg.blurImage(data.blurSource, data.focusBlurred, focusParams, focus);
    if (!data.focusOk) {
        if (data.focusBlurred != 0) vg.deleteImage(data.focusBlurred);
        data.focusBlurred = data.blurSource;
    }

    return 0;
}

void freeDemoData(nvg::Context& vg, DemoData& data)
{
    int i;

    for (i = 0; i < 12; i++) vg.deleteImage(data.images[i]);
    if (data.ninePatch != 0) vg.deleteImage(data.ninePatch);
    if (data.blurOk)
        for (int b : data.blurred) vg.deleteImage(b);
    if (data.focusOk) vg.deleteImage(data.focusBlurred);
}

bool frostedRefreshDue(const FrostedState& f, double t)
{
    return f.force || t - f.lastRefresh >= f.interval;
}

void frostedRefreshed(FrostedState& f, double t)
{
    f.lastRefresh = t;
    f.force = false;
    f.blursThisWindow++;
}

void frostedTick(FrostedState& f, double t)
{
    if (t - f.windowStart < 1.0) return;
    f.blursPerSecond = static_cast<float>(f.blursThisWindow / (t - f.windowStart));
    f.blursThisWindow = 0;
    f.windowStart = t;
}

bool frostedKey(FrostedState& f, int key)
{
    if (key == NVG_KEY_F) {
        f.on = !f.on;
        f.force = true;
    } else if (key == NVG_KEY_B) {
        f.type = (f.type + 1) % 3;
        f.force = true;
    } else if (key == NVG_KEY_H) {
        f.direction = (f.direction + 1) % 3;
        f.force = true;
    } else if (key == NVG_KEY_LEFT_BRACKET) {
        f.interval = f.interval > 1.0 / 60.0 ? f.interval * 0.5 : 0.0;
    } else if (key == NVG_KEY_RIGHT_BRACKET) {
        f.interval = f.interval > 0.0 ? std::min(f.interval * 2.0, 8.0) : 1.0 / 60.0;
    } else if (key == NVG_KEY_E) {
        f.softEdges = !f.softEdges;
        f.force = true;
    } else if (key == NVG_KEY_D) {
        f.depthOfField = !f.depthOfField;
        f.force = true;
    } else {
        return false;
    }
    return true;
}

bool frostedClick(FrostedState& f, float mx, float my, float width, float height)
{
    const int tile = demoTileAt(mx, my, width, height);
    if (tile == DEMO_TILE_BLUR) {
        f.on = !f.on;
    } else if (tile == DEMO_TILE_FOCUS_BLUR) {
        f.depthOfField = !f.depthOfField;
    } else {
        return false;
    }
    f.force = true;
    return true;
}

bool frostedActive(const FrostedState& f)
{
    return f.on || f.depthOfField;
}

// Panel i of the frosted examples, in window units.
static nvg::Rect frostedPanel(int i, float width, float height)
{
    const float pw = width * 0.26f, ph = height * 0.22f, gap = (width - 3 * pw) / 4;
    return nvg::Rect{gap + i * (pw + gap), height * 0.30f + (i - 1) * height * 0.06f, pw, ph};
}

static constexpr float kFrostedCorner = 14.0f;

bool frostedCreateImages(nvg::Context& vg, FrostedImages& img, int srcW, int srcH, int imageFlags)
{
    const int hw = std::max(1, srcW / 2), hh = std::max(1, srcH / 2);
    img.blurred = vg.createImageRGBA(hw, hh, imageFlags, nullptr);
    for (int& e : img.edges) e = vg.createImageRGBA(hw, hh, imageFlags, nullptr);
    img.dof = vg.createImageRGBA(srcW, srcH, imageFlags, nullptr);
    if (img.blurred != 0 && img.edges[0] != 0 && img.edges[1] != 0 && img.edges[2] != 0 && img.dof != 0) return true;
    frostedDeleteImages(vg, img);
    return false;
}

void frostedDeleteImages(nvg::Context& vg, FrostedImages& img)
{
    if (img.blurred != 0) vg.deleteImage(img.blurred);
    for (int e : img.edges)
        if (e != 0) vg.deleteImage(e);
    if (img.dof != 0) vg.deleteImage(img.dof);
    img = FrostedImages{};
}

bool frostedBlur(nvg::Context& vg, const FrostedState& f, const FrostedImages& img, int src, float width, float height, float scale, float mx, float my)
{
    nvg::BlurParams params;
    params.type = static_cast<nvg::BlurType>(f.type);
    params.radius = 12.0f * scale;  // 12 window units, in src pixels
    params.direction = static_cast<nvg::BlurDirection>(f.direction);
    bool ok = true;
    if (!f.on) {
        // No panels: only the depth-of-field blur below is shown.
    } else if (f.softEdges) {
        // Full blur from `fade` inside each panel's edge, none at the edge itself. The amounts are in src pixels.
        const float fade = 48.0f;
        for (int i = 0; i < 3 && ok; i++) {
            const nvg::Rect r = frostedPanel(i, width, height);
            const nvg::Paint amount = vg.boxGradient((r.x + fade * 0.5f) * scale, (r.y + fade * 0.5f) * scale, (r.w - fade) * scale, (r.h - fade) * scale, kFrostedCorner * scale,
                                                     fade * scale, nvg::rgba(0, 0, 0, 255), nvg::rgba(0, 0, 0, 0));
            ok = vg.blurImage(src, img.edges[i], params, amount);
        }
    } else {
        ok = vg.blurImage(src, img.blurred, params);
    }
    if (ok && f.depthOfField) {
        // Sharp within 80 units of the mouse, the full radius from 400 on.
        const nvg::Paint amount = vg.radialGradient(mx * scale, my * scale, 80.0f * scale, 400.0f * scale, nvg::rgba(0, 0, 0, 0), nvg::rgba(0, 0, 0, 255));
        ok = vg.blurImage(src, img.dof, params, amount);
    }
    return ok;
}

void renderFrostedBackdrop(nvg::Context& vg, float width, float height, const FrostedImages& img, const FrostedState& f)
{
    if (!f.depthOfField || img.dof == 0) return;
    vg.beginPath();
    vg.rect(0, 0, width, height);
    vg.fillPaint(vg.backdropPattern(img.dof, 1.0f));
    vg.fill();
}

void renderFrostedPanels(nvg::Context& vg, float width, float height, const FrostedImages* img, const FrostedState& f)
{
    // Kawase is 2D only, so a one-axis Kawase blur is computed as a Gaussian.
    static const char* const names[3] = {"Gaussian", "Kawase", "Box"};
    static const char* const oneAxis[3] = {"Gaussian", "Kawase as Gaussian", "Box"};
    static const char* const axes[3] = {"", ", horizontal", ", vertical"};
    char filter[64], interval[32], rate[48];
    snprintf(filter, sizeof(filter), "%s%s", (f.direction % 3 ? oneAxis : names)[f.type % 3], axes[f.direction % 3]);
    if (f.interval > 0)
        snprintf(interval, sizeof(interval), "refresh every %.3g s", f.interval);
    else
        snprintf(interval, sizeof(interval), "refresh every frame");
    snprintf(rate, sizeof(rate), "%.1f blurs in the last second", f.blursPerSecond);
    const char* lines[3] = {img != nullptr ? filter : "blur not supported", interval, rate};
    for (int i = 0; i < 3; i++) {
        const nvg::Rect r = frostedPanel(i, width, height);
        const float x = r.x, y = r.y;
        vg.beginPath();
        vg.roundedRect(x, y, r.w, r.h, kFrostedCorner);
        if (img != nullptr) {
            vg.fillPaint(vg.backdropPattern(f.softEdges ? img->edges[i] : img->blurred, 1.0f));
            vg.fill();
        }
        vg.fillColor(nvg::rgba(255, 255, 255, 64));
        vg.fill();
        vg.strokeColor(nvg::rgba(255, 255, 255, 140));
        vg.strokeWidth(1.0f);
        vg.stroke();
        vg.fontFace("sans-bold");
        vg.fontSize(20.0f);
        vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Top));
        vg.fillColor(nvg::rgba(20, 20, 30, 230));
        vg.text(x + 16, y + 14, lines[i], nullptr);
        if (i == 0) {
            vg.fontFace("sans");
            vg.fontSize(15.0f);
            vg.text(x + 16, y + 44, "B: filter   H: direction   [ / ]: refresh", nullptr);
        } else if (i == 1) {
            vg.fontFace("sans");
            vg.fontSize(15.0f);
            vg.text(x + 16, y + 44, f.softEdges ? "E: soft edges (on)" : "E: soft edges (off)", nullptr);
            vg.text(x + 16, y + 64, f.depthOfField ? "D: depth of field at the mouse (on)" : "D: depth of field at the mouse (off)", nullptr);
        }
    }
}

void drawParagraph(nvg::Context& vg, float x, float y, float width, float height, float mx, float my)
{
    static const std::string kParagraphText =
        "This is longer chunk of text.\n  \n  Would have used lorem ipsum but she    was busy jumping over the lazy dog with the fox and all the men who came to the aid of the party.🎉";
    static const std::string kHoverTooltip = "Hover your mouse over the text to see calculated caret position.";
    std::array<nvg::TextRow, 3> rows{};
    std::array<nvg::GlyphPosition, 100> glyphs{};
    const char* start;
    const char* end;
    int nrows, i, nglyphs, j, lnum = 0;
    float lineh;
    float caretx, px;
    std::array<float, 4> bounds{};
    float a;
    float gx = 0.0f;
    float gy = 0.0f;
    int gutter = 0;
    UNUSED(height);

    vg.save();

    vg.fontSize(15.0f);
    vg.fontFace("sans");
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Top));
    vg.textMetrics(NULL, NULL, &lineh);

    // The text break API can be used to fill a large buffer of rows,
    // or to iterate over the text just few lines (or just one) at a time.
    // The "next" variable of the last returned item tells where to continue.
    {
        const char* text = kParagraphText.c_str();
        start = text;
        end = text + kParagraphText.size();
    }
    while ((nrows = vg.textBreakLines(start, end, width, rows.data(), (int)rows.size(), 0))) {
        for (i = 0; i < nrows; i++) {
            nvg::TextRow* row = &rows[(size_t)i];
            int hit = mx > x && mx < (x + width) && my >= y && my < (y + lineh);

            vg.beginPath();
            vg.fillColor(nvg::rgba(255, 255, 255, hit ? 64 : 16));
            vg.rect(x + row->minx, y, row->maxx - row->minx, lineh);
            vg.fill();

            vg.fillColor(nvg::rgba(255, 255, 255, 255));
            vg.text(x, y, row->start, row->end);

            if (hit) {
                caretx = (mx < x + row->width / 2) ? x : x + row->width;
                px = x;
                nglyphs = vg.textGlyphPositions(x, y, row->start, row->end, glyphs.data(), (int)glyphs.size());
                for (j = 0; j < nglyphs; j++) {
                    float x0 = glyphs[(size_t)j].x;
                    float x1 = (j + 1 < nglyphs) ? glyphs[(size_t)j + 1].x : x + row->width;
                    float splitX = x0 * 0.3f + x1 * 0.7f;
                    if (mx >= px && mx < splitX) caretx = glyphs[(size_t)j].x;
                    px = splitX;
                }
                vg.beginPath();
                vg.fillColor(nvg::rgba(255, 192, 0, 255));
                vg.rect(caretx, y, 1, lineh);
                vg.fill();

                gutter = lnum + 1;
                gx = x - 10;
                gy = y + lineh / 2;
            }
            lnum++;
            y += lineh;
        }
        // Keep going...
        start = rows[(size_t)nrows - 1].next;
    }

    if (gutter) {
        std::array<char, 16> txt{};
        snprintf(txt.data(), (int)txt.size(), "%d", gutter);
        vg.fontSize(12.0f);
        vg.textAlign(static_cast<int>(nvg::Align::Right | nvg::Align::Middle));

        vg.textBounds(gx, gy, txt.data(), NULL, bounds.data());

        vg.beginPath();
        vg.fillColor(nvg::rgba(255, 192, 0, 255));
        vg.roundedRect((float)((int)bounds[0] - 4), (float)((int)bounds[1] - 2), (float)((int)(bounds[2] - bounds[0]) + 8), (float)((int)(bounds[3] - bounds[1]) + 4),
                       (float)(((int)(bounds[3] - bounds[1]) + 4) / 2 - 1));
        vg.fill();

        vg.fillColor(nvg::rgba(32, 32, 32, 255));
        vg.text(gx, gy, txt.data(), NULL);
    }

    y += 20.0f;

    vg.fontSize(11.0f);
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Top));
    vg.textLineHeight(1.2f);

    vg.textBoxBounds(x, y, 150, kHoverTooltip.c_str(), NULL, bounds.data());

    // Fade the tooltip out when close to it.
    gx = clampf(mx, bounds[0], bounds[2]) - mx;
    gy = clampf(my, bounds[1], bounds[3]) - my;
    a = sqrtf(gx * gx + gy * gy) / 30.0f;
    a = clampf(a, 0, 1);
    vg.globalAlpha(a);

    vg.beginPath();
    vg.fillColor(nvg::rgba(220, 220, 220, 255));
    vg.roundedRect(bounds[0] - 2.0f, bounds[1] - 2.0f, (float)((int)(bounds[2] - bounds[0]) + 4), (float)((int)(bounds[3] - bounds[1]) + 4), 3.0f);
    px = (bounds[2] + bounds[0]) * 0.5f;
    vg.moveTo(px, bounds[1] - 10.0f);
    vg.lineTo(px + 7.0f, bounds[1] + 1.0f);
    vg.lineTo(px - 7.0f, bounds[1] + 1.0f);
    vg.fill();

    vg.fillColor(nvg::rgba(0, 0, 0, 220));
    vg.textBox(x, y, 150, kHoverTooltip.c_str(), NULL);

    vg.restore();
}

void drawWidths(nvg::Context& vg, float x, float y, float width)
{
    int i;

    vg.save();

    vg.strokeColor(nvg::rgba(230, 230, 240, 255));

    for (i = 0; i < 20; i++) {
        float w = (i + 0.5f) * 0.1f;
        vg.strokeWidth(w);
        vg.beginPath();
        vg.moveTo(x, y);
        vg.lineTo(x + width, y + width * 0.3f);
        vg.stroke();
        y += 10;
    }

    vg.restore();
}

void drawCaps(nvg::Context& vg, float x, float y, float width)
{
    int i;
    const std::array<int, 3> caps = {static_cast<int>(nvg::LineCap::Butt), static_cast<int>(nvg::LineCap::Round), static_cast<int>(nvg::LineCap::Square)};
    float lineWidth = 8.0f;

    vg.save();

    vg.beginPath();
    vg.rect(x - lineWidth / 2, y, width + lineWidth, 40);
    vg.fillColor(nvg::rgba(255, 255, 255, 32));
    vg.fill();

    vg.beginPath();
    vg.rect(x, y, width, 40);
    vg.fillColor(nvg::rgba(255, 255, 255, 32));
    vg.fill();

    vg.strokeWidth(lineWidth);
    for (i = 0; i < 3; i++) {
        vg.lineCap(caps[i]);
        vg.strokeColor(nvg::rgba(230, 230, 240, 255));
        vg.beginPath();
        vg.moveTo(x, y + i * 10 + 5);
        vg.lineTo(x + width, y + i * 10 + 5);
        vg.stroke();
    }

    vg.restore();
}

void drawScissor(nvg::Context& vg, float x, float y, float t)
{
    vg.save();

    // Draw first rect and set scissor to it's area.
    vg.translate(x, y);
    vg.rotate(nvg::degToRad(5));
    vg.beginPath();
    vg.rect(-20, -20, 60, 40);
    vg.fillColor(nvg::rgba(255, 0, 0, 255));
    vg.fill();
    vg.scissor(-20, -20, 60, 40);

    // Draw second rectangle with offset and rotation.
    vg.translate(40, 0);
    vg.rotate(t);

    // Draw the intended second rectangle without any scissoring.
    vg.save();
    vg.resetScissor();
    vg.beginPath();
    vg.rect(-20, -10, 60, 30);
    vg.fillColor(nvg::rgba(255, 128, 0, 64));
    vg.fill();
    vg.restore();

    // Draw second rectangle with combined scissoring.
    vg.intersectScissor(-20, -10, 60, 30);
    vg.beginPath();
    vg.rect(-20, -10, 60, 30);
    vg.fillColor(nvg::rgba(255, 128, 0, 255));
    vg.fill();

    vg.restore();
}

void drawBezierCurve(nvg::Context& vg, float x0, float y0, float radius, float t)
{
    const float pi = (float)M_PI;
    float x1 = x0 + radius * cosf(2.0f * pi * t / 5.0f);
    float y1 = y0 + radius * sinf(2.0f * pi * t / 5.0f);

    float cx0 = x0;
    float cy0 = y0 + ((y1 - y0) * 0.75f);
    float cx1 = x1;
    float cy1 = y0 + ((y1 - y0) * 0.75f);

    vg.beginPath();
    vg.moveTo(x0, y0);
    vg.lineTo(cx0, cy0);
    vg.lineTo(cx1, cy1);
    vg.lineTo(x1, y1);
    vg.strokeColor(nvg::rgba(200, 200, 200, 255));
    vg.strokeWidth(2.0f);
    vg.stroke();

    vg.lineCap(static_cast<int>(nvg::LineCap::Round));
    vg.strokeWidth(5);
    vg.lineJoin(static_cast<int>(nvg::LineCap::Round));

    vg.beginPath();
    vg.moveTo(x0, y0);
    vg.bezierTo(cx0, cy0, cx1, cy1, x1, y1);
    vg.lineStyle(static_cast<int>(nvg::LineStyle::Solid));
    vg.strokeColor(nvg::rgba(40, 53, 147, 255));
    vg.stroke();

    vg.lineStyle(static_cast<int>(nvg::LineStyle::Dashed));
    vg.strokeColor(nvg::rgba(255, 195, 0, 255));
    vg.stroke();

    vg.beginPath();
    vg.circle(x0, y0, 5.0f);
    vg.circle(cx0, cy0, 5.0f);
    vg.circle(cx1, cy1, 5.0f);
    vg.circle(x1, y1, 5.0f);
    vg.lineStyle(static_cast<int>(nvg::LineStyle::Solid));
    vg.fillColor(nvg::rgba(64, 192, 64, 255));
    vg.fill();
}

void drawScaledText(nvg::Context& vg, float x0, float y0, float t)
{
    vg.save();
    const float textScale = (cosf(2.0f * (float)M_PI * t * 0.25f) + 1.0f) + 0.1f;
    vg.translate(x0, y0);
    vg.scale(textScale, textScale);
    vg.fontSize(24.0f);
    vg.fontFace("sans-bold");
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
    vg.fillColor(nvg::rgba(255, 255, 255, 255));
    vg.beginPath();
    vg.text(0.0f, 0.0f, "NanoVG", NULL);
    vg.fill();
    vg.restore();
}

// Draws a demo tile: background, title and, when given, a line or two naming the calls it exercises.
// Returns the height of that header (the tile's content goes below it).
static float drawCallsCell(nvg::Context& vg, const nvg::Rect& cell, const char* title, const char* calls = nullptr);

// One tile of the classic demo: its place in the panel grid, the size of the design space its
// content is drawn in (scaled down to fit the tile), and the drawing.
struct ClassicTile {
    const char* title;
    const char* calls;
    int col, row, colSpan, rowSpan;
    float designW, designH;
    // mx, my: the mouse in the tile's design space.
    void (*draw)(nvg::Context& vg, float mx, float my, float t, int blowup, DemoData& data);
};

static void classicWidgets(nvg::Context& vg, float mx, float my, float t, int blowup, DemoData& data)
{
    UNUSED(mx);
    UNUSED(my);
    if (blowup) {
        vg.rotate(sinf(t * 0.3f) * 5.0f / 180.0f * (float)M_PI);
        vg.scale(2.0f, 2.0f);
    }
    drawWindow(vg, "Widgets `n Stuff", 0, 0, 300, 400);
    float x = 10, y = 45;
    drawSearchBox(vg, "Search", x, y, 280, 25);
    y += 40;
    drawDropDown(vg, "Effects", x, y, 280, 28);
    const float popy = y + 14;
    y += 45;

    // Form
    drawLabel(vg, "Login", x, y, 280, 20);
    y += 25;
    drawEditBox(vg, "Email", x, y, 280, 28);
    y += 35;
    drawEditBox(vg, "Password", x, y, 280, 28);
    y += 38;
    drawCheckBox(vg, "Remember me", x, y, 140, 28);
    drawButton(vg, ICON_LOGIN, "Sign in", x + 138, y, 140, 28, nvg::rgba(0, 96, 128, 255));
    y += 45;

    // Slider
    drawLabel(vg, "Diameter", x, y, 280, 20);
    y += 25;
    drawEditBoxNum(vg, "123.00", "px", x + 180, y, 100, 28);
    drawSlider(vg, 0.4f, x, y, 170, 28);
    y += 55;

    drawButton(vg, ICON_TRASH, "Delete", x, y, 160, 28, nvg::rgba(128, 16, 8, 255));
    drawButton(vg, 0, "Cancel", x + 170, y, 110, 28, nvg::rgba(0, 0, 0, 0));

    // Thumbnails popup, pointing at the drop-down.
    drawThumbnails(vg, 315, popy - 30, 160, 300, data.images.data(), (int)data.images.size(), t);
}

static void classicLines(nvg::Context& vg, float mx, float my, float t, int blowup, DemoData& data)
{
    UNUSED(mx);
    UNUSED(my);
    UNUSED(blowup);
    UNUSED(data);
    // The line style cycles every 5 seconds.
    static const nvg::LineStyle styles[] = {nvg::LineStyle::Dashed, nvg::LineStyle::Dotted, nvg::LineStyle::Glow};
    vg.lineStyle(static_cast<int>(styles[(int)(t / 5.0f) % 3]));
    drawLines(vg, 10, 60, 600, 60, 10.0f, nvg::rgba(255, 153, 0, 255), t * 3);
    vg.lineStyle(static_cast<int>(nvg::LineStyle::Solid));
    drawLines(vg, 10, 140, 600, 50, 17.0f, nvg::rgba(220, 220, 235, 160), t);
}

void renderClassicDemo(nvg::Context& vg, float x, float y, float width, float height, float mx, float my, float t, int blowup, DemoData& data)
{
    // Same panel background as the draw-calls panel below.
    vg.fillColor(nvg::rgba(36, 38, 46, 255));
    vg.drawRect(nvg::Rect{x, y, width, height});

    using V = nvg::Context&;
    using D = DemoData&;
    static const ClassicTile tiles[] = {
        {"Widgets & thumbnail popup", "roundedRect, boxGradient drop shadows, linear / radial gradients, icon-font text, imagePattern thumbnails clipped by scissor, arc spinners",
         0, 0, 2, 3, 480, 410, classicWidgets},
        {"Eyes", "ellipse with radial and linear gradients; LineStyle::Dashed frame", 2, 0, 1, 1, 190, 140,
         [](V v, float lx, float ly, float tt, int, D) {
             drawEyes(v, 20, 20, 150, 100, lx, ly, tt);
             drawStylizedLines(v, 5, 5, 180, 130);
         }},
        {"Color wheel", "arc segments with linear gradients, rotate, boxGradient marker", 3, 0, 1, 1, 290, 250,
         [](V v, float, float, float tt, int, D) { drawColorwheel(v, 0, 0, 250.0f, 250.0f, tt); }},
        {"Graph", "bezierTo curve, linearGradient area fill, shadowed stroke, radialGradient points", 4, 0, 2, 1, 420, 150,
         [](V v, float, float, float tt, int, D) { drawGraph(v, 10, 5, 400, 140, tt); }},
        {"Text paragraph", "textBreakLines, textGlyphPositions caret hit-testing (hover), textBoxBounds, emoji fallback font, textBox tooltip", 2, 1, 1, 2, 170, 225,
         [](V v, float lx, float ly, float, int, D) { drawParagraph(v, 10, 10, 150, 100, lx, ly); }},
        {"Bezier curve", "bezierTo, stroked Solid then LineStyle::Dashed", 3, 1, 1, 1, 140, 140,
         [](V v, float, float, float tt, int, D) { drawBezierCurve(v, 70, 70, 60, tt); }},
        {"Line joins & caps", "Miter / Round / Bevel joins x Butt / Round / Square caps; LineStyle Dashed / Dotted / Glow, cycling", 4, 1, 2, 1, 620, 155,
         classicLines},
        {"Scissor", "scissor + intersectScissor under rotate", 3, 2, 1, 1, 130, 115,
         [](V v, float, float, float tt, int, D) { drawScissor(v, 25, 60, tt); }},
        {"Widths & caps", "strokeWidth 0.05 - 1.95 (hairlines), lineCap", 4, 2, 1, 1, 160, 225,
         [](V v, float, float, float, int, D) {
             drawWidths(v, 10, 10, 60);
             drawCaps(v, 90, 10, 60);
         }},
        {"Scaled text", "text() under an animated scale", 5, 2, 1, 1, 220, 90,
         [](V v, float, float, float tt, int, D) { drawScaledText(v, 110, 45, tt); }},
    };

    constexpr int cols = 6, rows = 3;
    const float pad = 10.0f, top = 10.0f;
    const float cw = (width - pad * (cols + 1)) / cols;
    const float ch = (height - top - pad * rows) / rows;
    if (cw <= 0.0f || ch <= 0.0f) return;
    for (const ClassicTile& tile : tiles) {
        const nvg::Rect c{x + pad + tile.col * (cw + pad), y + top + tile.row * (ch + pad), cw * tile.colSpan + pad * (tile.colSpan - 1), ch * tile.rowSpan + pad * (tile.rowSpan - 1)};
        vg.save();
        const float header = drawCallsCell(vg, c, tile.title, tile.calls);
        // Scale the design space down (never up) to fit under the header, centered.
        const float areaH = c.h - header - 4.0f;
        const float s = std::min({1.0f, (c.w - 8.0f) / tile.designW, areaH / tile.designH});
        if (s > 0.0f) {
            const float ox = c.x + (c.w - tile.designW * s) * 0.5f, oy = c.y + header + (areaH - tile.designH * s) * 0.5f;
            vg.translate(ox, oy);
            vg.scale(s, s);
            tile.draw(vg, (mx - ox) / s, (my - oy) / s, t, blowup, data);
        }
        vg.restore();
    }
}

void renderDemo(nvg::Context& vg, float mx, float my, float width, float height, float t, int blowup, DemoData& data)
{
    // The classic demo uses the top 53% of the window; the Skia-style draw-call showcase fills the rest.
    const float drawCallsHeight = demoGridHeight(height);
    renderClassicDemo(vg, 0, 0, width, height - drawCallsHeight, mx, my, t, blowup, data);
    renderDrawCallsDemo(vg, 0, height - drawCallsHeight, width, drawCallsHeight, t, data);
}

// ---------------------------------------------------------------------------------------------
// Draw-calls demo page: one cell per Skia-style immediate draw call.

static float drawCallsCell(nvg::Context& vg, const nvg::Rect& cell, const char* title, const char* calls)
{
    vg.fillColor(nvg::rgba(255, 255, 255, 12));
    vg.strokeColor(nvg::rgba(255, 255, 255, 40));
    vg.strokeWidth(1.0f);
    vg.drawRoundRect(cell, 6.0f, nvg::PaintStyle::FillAndStroke);

    vg.fontSize(13.0f);
    vg.fontFace("sans-bold");
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Top));
    // Shrink long titles so they stay inside narrow cells.
    const float maxW = cell.w - 16.0f, titleW = vg.textBounds(0, 0, title, nullptr, nullptr);
    if (titleW > maxW && maxW > 0.0f) vg.fontSize(13.0f * maxW / titleW);
    vg.fillColor(nvg::rgba(255, 255, 255, 180));
    vg.text(cell.x + 8, cell.y + 4, title, nullptr);
    if (calls == nullptr || maxW <= 0.0f) return 0.0f;

    vg.fontSize(11.0f);
    vg.fontFace("sans");
    vg.textLineHeight(1.0f);
    vg.fillColor(nvg::rgba(160, 200, 255, 170));
    std::array<float, 4> b{};
    vg.textBoxBounds(cell.x + 8, cell.y + 19, maxW, calls, nullptr, b.data());
    vg.textBox(cell.x + 8, cell.y + 19, maxW, calls, nullptr);
    vg.textLineHeight(1.0f);
    return b[3] - cell.y + 2.0f;
}

static void demoRects(nvg::Context& vg, const nvg::Rect& c, float t)
{
    const float y = c.y + 40;
    const float w = (c.w - 40) / 3.0f;
    vg.fillColor(nvg::rgba(255, 160, 0, 255));
    vg.strokeColor(nvg::rgba(80, 200, 255, 255));
    vg.strokeWidth(3.0f);
    vg.drawRect(nvg::Rect{c.x + 10, y, w, 50});
    vg.drawRect(nvg::Rect{c.x + 20 + w, y, w, 50}, nvg::PaintStyle::Stroke);
    vg.drawRoundRect(nvg::Rect{c.x + 30 + w * 2, y, w, 50}, 6.0f + 6.0f * sinf(t * 2.0f), nvg::PaintStyle::FillAndStroke);
    const float r = 20.0f + 15.0f * sinf(t);
    vg.drawRoundRectVarying(nvg::Rect{c.x + 10, y + 64, c.w - 20, 50}, r, 4, r, 4, nvg::PaintStyle::FillAndStroke);
}

static void demoDRRect(nvg::Context& vg, const nvg::Rect& c, float t)
{
    const float inset = 14.0f + 10.0f * sinf(t * 1.5f);
    const nvg::Rect outer{c.x + 20, c.y + 36, c.w - 40, c.h - 50};
    const nvg::Rect inner{outer.x + inset, outer.y + inset, outer.w - inset * 2, outer.h - inset * 2};
    vg.fillPaint(vg.linearGradient(outer.x, outer.y, outer.x + outer.w, outer.y + outer.h, nvg::rgba(255, 90, 120, 255), nvg::rgba(120, 80, 255, 255)));
    vg.drawDRRect(outer, 24.0f, inner, 24.0f - inset * 0.8f);
}

static void demoCircles(nvg::Context& vg, const nvg::Rect& c, float t)
{
    const float cy = c.y + c.h * 0.5f + 12;
    vg.fillColor(nvg::rgba(120, 220, 120, 255));
    vg.strokeColor(nvg::rgba(255, 255, 255, 220));
    vg.strokeWidth(3.0f);
    vg.drawCircle(c.x + 45, cy, 28);
    vg.drawCircle(c.x + 110, cy, 22 + 6 * sinf(t * 3.0f), nvg::PaintStyle::Stroke);
    const float rx = 30 + 12 * sinf(t), ry = 45 - 12 * sinf(t);
    vg.drawOval(nvg::Rect{c.x + c.w - 50 - rx, cy - ry, rx * 2, ry * 2}, nvg::PaintStyle::FillAndStroke);
}

static void demoArcs(nvg::Context& vg, const nvg::Rect& c, float t)
{
    const float cy = c.y + c.h * 0.5f + 12;
    const float sweep = nvg::nvgPi * (1.0f + 0.9f * sinf(t));
    const float start = t * 0.7f;
    vg.fillColor(nvg::rgba(255, 200, 40, 255));
    vg.strokeColor(nvg::rgba(80, 200, 255, 255));
    vg.strokeWidth(3.0f);
    vg.drawArc(c.x + 42, cy, 30, start, sweep, true);                                 // wedge
    vg.drawArc(c.x + 117, cy, 30, start, sweep, false, nvg::PaintStyle::FillAndStroke);  // chord + open arc
    vg.lineCap(static_cast<int>(nvg::LineCap::Round));
    vg.strokeWidth(6.0f);
    vg.drawArc(c.x + 192, cy, 30, -nvg::nvgPi * 0.5f, -sweep, false, nvg::PaintStyle::Stroke);  // counter-clockwise
    vg.lineCap(static_cast<int>(nvg::LineCap::Butt));
}

static void demoLines(nvg::Context& vg, const nvg::Rect& c, float t)
{
    const float cx = c.x + c.w * 0.5f, cy = c.y + c.h * 0.5f + 12;
    for (int i = 0; i < 12; i++) {
        const float a = t * 0.5f + i * nvg::nvgPi / 6.0f;
        vg.strokeColor(nvg::hsla(i / 12.0f, 0.7f, 0.6f, 255));
        vg.strokeWidth(1.0f + i * 0.4f);
        vg.drawLine(cx + cosf(a) * 12, cy + sinf(a) * 12, cx + cosf(a) * 55, cy + sinf(a) * 55);
    }
}

static void demoArrows(nvg::Context& vg, const nvg::Rect& c, float t)
{
    // Left: a fan of filled arrows whose head width, head length and stalk width grow together.
    const float ox = c.x + 22, oy = c.y + c.h - 18;
    for (int i = 0; i < 4; i++) {
        const float a = -nvg::nvgPi * 0.5f + (i + 0.5f) * nvg::nvgPi * 0.125f + sinf(t + i) * 0.08f;
        const float len = 95.0f + 8.0f * sinf(t * 1.3f + i);
        vg.fillColor(nvg::hsla(0.55f + i * 0.08f, 0.7f, 0.6f, 255));
        vg.drawArrow(ox, oy, ox + cosf(a) * len, oy + sinf(a) * len, 2.0f + i * 2.0f, 10.0f + i * 5.0f, 10.0f + i * 4.0f);
    }

    // Right: a rotating outlined arrow with a breathing head, and a stalk-less head below it.
    const float cx = c.x + c.w - 62, cy = c.y + 75;
    const float a = t * 0.7f;
    const float headW = 22.0f + 10.0f * sinf(t * 2.0f);
    vg.fillColor(nvg::rgba(255, 190, 60, 255));
    vg.strokeColor(nvg::rgba(255, 255, 255, 230));
    vg.strokeWidth(2.0f);
    vg.lineJoin(static_cast<int>(nvg::LineCap::Round));
    vg.drawArrow(cx - cosf(a) * 40, cy - sinf(a) * 40, cx + cosf(a) * 40, cy + sinf(a) * 40, 8.0f, headW, 24.0f, nvg::PaintStyle::FillAndStroke);
    vg.lineJoin(static_cast<int>(nvg::LineCap::Miter));
    vg.strokeColor(nvg::rgba(120, 230, 140, 255));
    vg.strokeWidth(1.5f);
    vg.drawArrow(cx - 45, c.y + c.h - 18, cx + 45, c.y + c.h - 18, 0.0f, 14.0f, 14.0f, nvg::PaintStyle::Stroke);
}

static void demoDashes(nvg::Context& vg, const nvg::Rect& c, float t)
{
    vg.save();
    vg.strokeColor(nvg::rgba(255, 255, 255, 220));
    vg.strokeWidth(3.0f);
    vg.strokeDashArray("12 5");  // plain dashes
    vg.drawLine(c.x + 15, c.y + 42, c.x + c.w - 15, c.y + 42);

    vg.strokeColor(nvg::rgba(80, 200, 255, 255));
    vg.strokeWidth(5.0f);
    vg.lineCap(static_cast<int>(nvg::LineCap::Round));
    const float dots[] = {0.0f, 10.0f};  // zero-length dashes + round caps = dots
    vg.strokeDashArray(dots, 2);
    vg.drawLine(c.x + 17, c.y + 62, c.x + c.w - 15, c.y + 62);

    vg.strokeColor(nvg::rgba(255, 160, 0, 255));
    vg.strokeWidth(3.0f);
    vg.lineCap(static_cast<int>(nvg::LineCap::Butt));
    vg.strokeDashArray("14, 4, 3, 4");  // dash-dot
    vg.drawLine(c.x + 15, c.y + 82, c.x + c.w - 15, c.y + 82);

    // Marching ants: an odd-length array ("8 4 2" -> "8 4 2 8 4 2") with an animated offset, on a curve.
    vg.strokeColor(nvg::rgba(120, 230, 140, 255));
    vg.strokeWidth(2.5f);
    vg.strokeDashArray("8 4 2");
    vg.strokeDashOffset(-t * 20.0f);
    vg.beginPath();
    vg.moveTo(c.x + 15, c.y + 130);
    vg.bezierTo(c.x + 70, c.y + 80, c.x + 120, c.y + 180, c.x + c.w - 15, c.y + 110);
    vg.stroke();
    vg.restore();
}

static void demoGrid(nvg::Context& vg, const nvg::Rect& c, float t)
{
    // Three 4x5 grids side by side, each with its thickness / radius animating.
    const float gw = (c.w - 40) / 3.0f, gy = c.y + 42, gh = c.h - 56;
    const nvg::Rect lines{c.x + 10, gy, gw, gh};
    const nvg::Rect circles{c.x + 20 + gw, gy, gw, gh};
    const nvg::Rect squares{c.x + 30 + gw * 2, gy, gw, gh};
    vg.fillColor(nvg::rgba(80, 200, 255, 200));
    vg.drawGrid(lines, 4, 5, nvg::GridShape::Lines, 2.0f + 1.5f * sinf(t * 1.5f));
    vg.fillColor(nvg::rgba(255, 120, 160, 255));
    vg.drawGrid(circles, 4, 5, nvg::GridShape::Circles, 4.0f + 2.0f * sinf(t * 1.5f + 1.0f));
    vg.fillColor(nvg::rgba(255, 200, 60, 255));
    vg.strokeColor(nvg::rgba(255, 255, 255, 200));
    vg.strokeWidth(1.0f);
    vg.drawGrid(squares, 4, 5, nvg::GridShape::Squares, 4.0f + 2.0f * sinf(t * 1.5f + 2.0f), nvg::PaintStyle::FillAndStroke);
}

static void demoMarkers(nvg::Context& vg, const nvg::Rect& c, float t)
{
    vg.save();
    // A zigzag with a dot at the start, diamonds at the corners and an arrowhead at the end.
    vg.strokeColor(nvg::rgba(80, 200, 255, 255));
    vg.strokeWidth(2.0f);
    vg.lineJoin(static_cast<int>(nvg::LineCap::Round));
    vg.markerStart(nvg::Marker{nvg::MarkerShape::Circle, 3.0f});
    vg.markerMid(nvg::Marker{nvg::MarkerShape::Diamond, 3.5f});
    vg.markerEnd(nvg::Marker{nvg::MarkerShape::Arrow, 5.0f});
    vg.beginPath();
    for (int i = 0; i < 5; i++) {
        const float x = c.x + 20 + i * (c.w - 50) / 4.0f;
        const float y = c.y + 62 + ((i & 1) ? 18.0f : -12.0f) + 5.0f * sinf(t * 2.0f + i);
        if (i == 0)
            vg.moveTo(x, y);
        else
            vg.lineTo(x, y);
    }
    vg.stroke();

    // A double-headed curve: auto-start-reverse turns the start arrow around.
    vg.markerMid(nvg::Marker{});
    const nvg::Marker head{nvg::MarkerShape::Arrow, 4.0f, nvg::MarkerOrient::AutoStartReverse};
    vg.markerStart(head);
    vg.markerEnd(head);
    vg.strokeColor(nvg::rgba(255, 160, 0, 255));
    vg.beginPath();
    vg.moveTo(c.x + 25, c.y + 125);
    vg.bezierTo(c.x + 80, c.y + 95 + 25 * sinf(t), c.x + 160, c.y + 155 - 25 * sinf(t), c.x + c.w - 25, c.y + 118);
    vg.stroke();

    // A ruler: tick bars at the inner vertices and custom ring markers at the ends.
    vg.strokeColor(nvg::rgba(120, 230, 140, 255));
    vg.strokeWidth(1.5f);
    vg.markerMid(nvg::Marker{nvg::MarkerShape::Bar, 6.0f, nvg::MarkerOrient::Auto});
    nvg::Marker ring{nvg::MarkerShape::Custom, 1.0f};
    ring.draw = [](nvg::Context& ctx) {
        ctx.beginPath();
        ctx.circle(0.0f, 0.0f, 3.0f);
        ctx.stroke();
    };
    vg.markerStart(ring);
    vg.markerEnd(ring);
    vg.beginPath();
    vg.moveTo(c.x + 25, c.y + 160);
    for (int i = 1; i <= 8; i++) vg.lineTo(c.x + 25 + i * (c.w - 50) / 8.0f, c.y + 160);
    vg.stroke();
    vg.restore();
}

static void demoEllipticalArcs(nvg::Context& vg, const nvg::Rect& c, float t)
{
    // The four SVG arcs between the same two points (largeArc x sweep), on a rotating ellipse.
    const float x0 = c.x + 55, y0 = c.y + 110, x1 = c.x + 105, y1 = c.y + 85;
    const float rot = 0.4f * sinf(t * 0.8f);
    const nvg::Color colors[4] = {nvg::rgba(80, 200, 255, 255), nvg::rgba(255, 160, 0, 255), nvg::rgba(255, 90, 120, 255), nvg::rgba(120, 230, 140, 255)};
    vg.strokeWidth(2.5f);
    for (int i = 0; i < 4; i++) {
        vg.strokeColor(colors[i]);
        vg.beginPath();
        vg.moveTo(x0, y0);
        vg.ellipticalArcTo(42.0f, 24.0f, rot, (i & 2) != 0, (i & 1) != 0, x1, y1);
        vg.stroke();
    }
    vg.fillColor(nvg::rgba(255, 255, 255, 255));
    vg.drawCircle(x0, y0, 3.0f);
    vg.drawCircle(x1, y1, 3.0f);

    // A wedge cut from a rotated ellipse with the center form.
    const float cx = c.x + c.w - 50, cy = c.y + 100;
    vg.fillColor(nvg::rgba(255, 200, 60, 230));
    vg.beginPath();
    vg.moveTo(cx, cy);
    vg.ellipticalArc(cx, cy, 38.0f, 22.0f, t * 0.6f, 0.3f, 0.3f + nvg::nvgPi * (1.2f + 0.5f * sinf(t)), static_cast<int>(nvg::Winding::CW));
    vg.closePath();
    vg.fill();
}

static void demoEllipticalCorners(nvg::Context& vg, const nvg::Rect& c, float t)
{
    vg.fillPaint(vg.linearGradient(c.x, c.y + 40, c.x + c.w, c.y + c.h, nvg::rgba(120, 80, 255, 255), nvg::rgba(255, 90, 120, 255)));
    vg.strokeColor(nvg::rgba(255, 255, 255, 220));
    vg.strokeWidth(2.0f);
    // rx and ry trade places over time: wide, flat corners turn into tall, narrow ones.
    const float k = 0.5f + 0.5f * sinf(t * 1.3f);
    vg.drawRoundRect(nvg::Rect{c.x + 12, c.y + 42, c.w * 0.5f - 18, c.h - 56}, 8.0f + 40.0f * k, 48.0f - 40.0f * k, nvg::PaintStyle::FillAndStroke);
    // Per-corner elliptical radii.
    vg.fillColor(nvg::rgba(80, 200, 255, 255));
    vg.beginPath();
    vg.roundedRectVarying(c.x + c.w * 0.5f + 6, c.y + 42, c.w * 0.5f - 18, c.h - 56, 50, 20, 4, 4, 30, 60 * k + 5, 10, 30);
    vg.fill();
    vg.stroke();
}

static void demoTextOuterShadow(nvg::Context& vg, const nvg::Rect& c, float t)
{
    vg.save();
    vg.fontFace("sans-bold");
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
    vg.fontSize(28.0f);
    // An outer shadow whose light source moves around.
    vg.textOuterShadow(3.0f * cosf(t), 3.0f + 1.5f * sinf(t), 3.0f, nvg::rgba(0, 0, 0, 220));
    vg.fillColor(nvg::rgba(255, 255, 255, 255));
    vg.text(c.x + c.w * 0.18f, c.y + 62, "Outer", nullptr);
    vg.textOuterShadow(0.0f, 0.0f, 0.0f, nvg::rgba(0, 0, 0, 0));
    // An inner shadow: the offset, blurred copy shades the opposite inner edges.
    vg.textInnerShadow(1.5f * cosf(t), 1.5f + 0.5f * sinf(t), 1.5f, nvg::rgba(120, 40, 0, 255));
    vg.fillColor(nvg::rgba(255, 200, 60, 255));
    vg.text(c.x + c.w * 0.5f, c.y + 62, "Inner", nullptr);
    vg.textInnerShadow(0.0f, 0.0f, 0.0f, nvg::rgba(0, 0, 0, 0));
    // No offset and a colored outer shadow make a glow.
    vg.textOuterShadow(0.0f, 0.0f, 5.0f, nvg::rgba(80, 200, 255, 255));
    vg.fillColor(nvg::rgba(230, 250, 255, 255));
    vg.text(c.x + c.w * 0.82f, c.y + 62, "Glow", nullptr);
    vg.textOuterShadow(0.0f, 0.0f, 0.0f, nvg::rgba(0, 0, 0, 0));
    // The classic fontBlur / fontDilate effects, scaled down to fit under them.
    vg.translate(c.x + c.w * 0.5f, c.y + 103);
    vg.scale(0.6f, 0.6f);
    drawFancyText(vg, 0.0f, 0.0f);
    vg.restore();
}

static void demoTextOnPath(nvg::Context& vg, const nvg::Rect& c, float t)
{
    vg.save();
    vg.fontFace("sans-bold");
    vg.strokeColor(nvg::rgba(255, 255, 255, 50));
    vg.strokeWidth(1.0f);
    // A wave whose bends change over time: the glyphs turn to follow it (method="align").
    const float a = 22.0f * sinf(t * 1.3f);
    vg.beginPath();
    vg.moveTo(c.x + 8, c.y + 72);
    vg.bezierTo(c.x + c.w * 0.3f, c.y + 72 - a * 2.0f, c.x + c.w * 0.7f, c.y + 72 + a * 2.0f, c.x + c.w - 8, c.y + 72);
    vg.stroke();
    vg.fontSize(19.0f);
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Baseline));
    vg.fillColor(nvg::rgba(255, 200, 60, 255));
    nvg::TextPathOptions wave;
    wave.startOffset = 50.0f;
    wave.startOffsetPercent = true;
    vg.textOnPath("Text that follows the curve", nullptr, wave);
    // Two circles. Left: text bent glyph by glyph (method="stretch") on the outside; the start offset
    // moves and wraps since the path is one closed subpath.
    const float cy = c.y + 130, r = 30.0f;
    vg.beginPath();
    vg.circle(c.x + c.w * 0.27f, cy, r);
    vg.stroke();
    vg.fontSize(14.0f);
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Baseline));
    vg.fillColor(nvg::rgba(80, 200, 255, 255));
    nvg::TextPathOptions ring;
    ring.startOffset = t * 30.0f;
    ring.method = nvg::TextPathMethod::Stretch;
    ring.baselineShift = -4.0f;
    vg.textOnPath("round and round we go ", nullptr, ring);
    // Right: side="right" runs the text the other way round, and Middle centers it on the stroke.
    vg.beginPath();
    vg.circle(c.x + c.w * 0.73f, cy, r);
    vg.strokeColor(nvg::rgba(255, 120, 160, 90));
    vg.strokeWidth(16.0f);
    vg.stroke();
    vg.textAlign(static_cast<int>(nvg::Align::Left | nvg::Align::Middle));
    vg.fillColor(nvg::rgba(255, 255, 255, 255));
    nvg::TextPathOptions back;
    back.startOffset = t * 30.0f;
    back.side = nvg::TextPathSide::Right;
    vg.textOnPath("side right, middle * ", nullptr, back);
    vg.restore();
}

static void demoTextFill(nvg::Context& vg, const nvg::Rect& c, float t)
{
    vg.save();
    vg.fontFace("sans-bold");
    vg.textFill(nvg::TextFill::Paint);
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
    // A linear gradient across the word's bounds, sliding sideways: the glyphs show the gradient as a
    // rect filled under them would.
    vg.fontSize(46.0f);
    float b[4];
    vg.textBounds(c.x + c.w * 0.5f, c.y + 68, "Gradient", nullptr, b);
    const float shift = (b[2] - b[0]) * 0.5f * sinf(t);
    vg.fillPaint(vg.linearGradient(b[0] + shift, 0, b[2] + shift, 0, nvg::rgba(255, 60, 120, 255), nvg::rgba(80, 200, 255, 255)));
    vg.text(c.x + c.w * 0.5f, c.y + 68, "Gradient", nullptr);
    // A radial gradient pulsing out from the middle of the second line, and a vertical one below it.
    vg.fontSize(30.0f);
    const float r = 20.0f + 30.0f * (0.5f + 0.5f * sinf(t * 1.7f));
    vg.fillPaint(vg.radialGradient(c.x + c.w * 0.5f, c.y + 115, 4, r, nvg::rgba(255, 240, 120, 255), nvg::rgba(255, 90, 0, 255)));
    vg.text(c.x + c.w * 0.5f, c.y + 115, "radial fill", nullptr);
    vg.fillPaint(vg.linearGradient(0, c.y + 145, 0, c.y + 165, nvg::rgba(255, 255, 255, 255), nvg::rgba(90, 220, 120, 255)));
    vg.fontSize(22.0f);
    vg.text(c.x + c.w * 0.5f, c.y + 155, "vertical fade", nullptr);
    vg.restore();
}

static void demoStrokeEffects(nvg::Context& vg, const nvg::Rect& c, float t)
{
    // Four strokes of the same wave, one effect each, with labels.
    auto wave = [&](float x, float y, float w) {
        vg.beginPath();
        vg.moveTo(x, y);
        vg.bezierTo(x + w * 0.33f, y - 22, x + w * 0.66f, y + 22, x + w, y);
    };
    auto label = [&](float x, float y, const char* s) {
        vg.fontSize(12.0f);
        vg.fontFace("sans");
        vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Top));
        vg.fillColor(nvg::rgba(255, 255, 255, 150));
        vg.text(x, y, s, nullptr);
    };
    const float w = c.w * 0.5f - 30;
    vg.save();
    vg.lineCap(static_cast<int>(nvg::LineCap::Round));
    vg.lineJoin(static_cast<int>(nvg::LineCap::Round));
    vg.strokeWidth(9.0f);

    // Outer shadow whose light source moves around (butt caps: the shadow's ends are a blurred box).
    vg.save();
    vg.lineCap(static_cast<int>(nvg::LineCap::Butt));
    vg.strokeOuterShadow(4.0f * cosf(t), 4.0f + 2.0f * sinf(t), 4.0f, nvg::rgba(0, 0, 0, 230));
    vg.strokeColor(nvg::rgba(255, 200, 60, 255));
    wave(c.x + 15, c.y + 62, w);
    vg.stroke();
    vg.restore();
    label(c.x + 15 + w * 0.5f, c.y + 86, "outer shadow");

    // Glow: an unshifted, colored outer shadow, pulsing.
    vg.save();
    vg.strokeOuterShadow(0.0f, 0.0f, 10.0f + 4.0f * sinf(t * 2.0f), nvg::rgba(80, 200, 255, 255));
    vg.strokeColor(nvg::rgba(230, 250, 255, 255));
    vg.strokeWidth(5.0f);
    wave(c.x + c.w * 0.5f + 15, c.y + 62, w);
    vg.stroke();
    vg.restore();
    label(c.x + c.w * 0.5f + 15 + w * 0.5f, c.y + 86, "glow");

    // Inner shadow on a thick stroke: the edges facing away from the offset are shaded.
    vg.save();
    vg.strokeWidth(16.0f);
    vg.strokeInnerShadow(2.5f * cosf(t), 2.5f * sinf(t), 2.0f, nvg::rgba(90, 20, 60, 255));
    vg.strokeColor(nvg::rgba(255, 120, 170, 255));
    wave(c.x + 15, c.y + 130, w);
    vg.stroke();
    vg.restore();
    label(c.x + 15 + w * 0.5f, c.y + 154, "inner shadow");

    // Outline under the stroke, with a soft blur on both.
    vg.save();
    vg.strokeOutline(2.5f, nvg::rgba(255, 255, 255, 255));
    vg.strokeBlur(0.6f + 0.6f * sinf(t * 1.5f));
    vg.strokeColor(nvg::rgba(90, 220, 120, 255));
    vg.strokeWidth(7.0f);
    wave(c.x + c.w * 0.5f + 15, c.y + 130, w);
    vg.stroke();
    vg.restore();
    label(c.x + c.w * 0.5f + 15 + w * 0.5f, c.y + 154, "outline + blur");
    vg.restore();
}

static void demoPoints(nvg::Context& vg, const nvg::Rect& c, float t)
{
    std::array<float, 2 * 16> wave{};
    for (int i = 0; i < 16; i++) {
        wave[i * 2] = c.x + 15 + i * (c.w - 30) / 15.0f;
        wave[i * 2 + 1] = c.y + 60 + sinf(t * 2.0f + i * 0.6f) * 18.0f;
    }
    vg.strokeColor(nvg::rgba(80, 200, 255, 255));
    vg.strokeWidth(2.0f);
    vg.drawPoints(nvg::PointMode::Polygon, wave.data(), 16);
    vg.strokeColor(nvg::rgba(255, 255, 255, 255));
    vg.strokeWidth(7.0f);
    vg.lineCap(static_cast<int>(nvg::LineCap::Round));
    vg.drawPoints(nvg::PointMode::Points, wave.data(), 16);  // round dots

    std::array<float, 2 * 10> ticks{};
    for (int i = 0; i < 5; i++) {
        const float x = c.x + 20 + i * (c.w - 40) / 4.0f;
        ticks[i * 4 + 0] = x;
        ticks[i * 4 + 1] = c.y + c.h - 40;
        ticks[i * 4 + 2] = x + 10 * sinf(t + i);
        ticks[i * 4 + 3] = c.y + c.h - 12;
    }
    vg.lineCap(static_cast<int>(nvg::LineCap::Butt));
    vg.strokeColor(nvg::rgba(255, 160, 0, 255));
    vg.strokeWidth(3.0f);
    vg.drawPoints(nvg::PointMode::Lines, ticks.data(), 10);  // independent segments
    vg.strokeWidth(8.0f);
    vg.drawPoint(c.x + c.w - 16, c.y + 22);  // square dot (butt cap)
}

static void demoPolygon(nvg::Context& vg, const nvg::Rect& c, float t)
{
    const float cx = c.x + c.w * 0.5f, cy = c.y + c.h * 0.5f + 12;
    std::array<float, 2 * 10> star{};
    for (int i = 0; i < 10; i++) {
        const float a = t * 0.6f + i * nvg::nvgPi / 5.0f - nvg::nvgPi * 0.5f;
        const float r = (i % 2 == 0) ? 55.0f : 24.0f;
        star[i * 2] = cx + cosf(a) * r;
        star[i * 2 + 1] = cy + sinf(a) * r;
    }
    vg.fillPaint(vg.radialGradient(cx, cy, 5, 55, nvg::rgba(255, 240, 120, 255), nvg::rgba(255, 120, 0, 255)));
    vg.strokeColor(nvg::rgba(255, 255, 255, 230));
    vg.strokeWidth(2.0f);
    vg.lineJoin(static_cast<int>(nvg::LineCap::Round));
    vg.drawPolygon(star.data(), 10, nvg::PaintStyle::FillAndStroke);
    vg.lineJoin(static_cast<int>(nvg::LineCap::Miter));
}

static void demoPaintAndColor(nvg::Context& vg, const nvg::Rect& c, float t)
{
    // drawPaint / drawColor cover the whole viewport; scissor them down to the cell.
    vg.save();
    vg.scissor(c.x + 10, c.y + 32, c.w - 20, (c.h - 42) * 0.5f - 4);
    const float shift = c.w * 0.5f * sinf(t);
    vg.drawPaint(vg.linearGradient(c.x + shift, 0, c.x + c.w + shift, 0, nvg::rgba(255, 60, 60, 255), nvg::rgba(60, 60, 255, 255)));
    vg.restore();

    vg.save();
    vg.scissor(c.x + 10, c.y + 32 + (c.h - 42) * 0.5f, c.w - 20, (c.h - 42) * 0.5f);
    vg.drawColor(nvg::hsla(fmodf(t * 0.1f, 1.0f), 0.6f, 0.5f, 255));
    vg.restore();
}

static void demoImages(nvg::Context& vg, const nvg::Rect& c, float t, const DemoData& data)
{
    const int image = data.images[4];
    int iw = 0, ih = 0;
    vg.imageSize(image, iw, ih);
    // Full image at its natural size, scaled down via the transform.
    vg.save();
    vg.translate(c.x + 10, c.y + 34);
    vg.scale(0.8f, 0.8f);
    vg.drawImage(image, 0, 0);
    vg.restore();
    // A 50x50 window panning across the image, magnified into the right half.
    const float sx = (iw - 50) * (0.5f + 0.5f * sinf(t));
    const float sy = (ih - 50) * (0.5f + 0.5f * cosf(t * 0.7f));
    const nvg::Rect dst{c.x + c.w - 10 - 100, c.y + 34, 100, 100};
    vg.drawImageRect(image, nvg::Rect{sx, sy, 50, 50}, dst);
    vg.strokeColor(nvg::rgba(255, 255, 255, 160));
    vg.strokeWidth(1.0f);
    vg.drawRect(nvg::Rect{c.x + 10 + sx * 0.8f, c.y + 34 + sy * 0.8f, 40, 40}, nvg::PaintStyle::Stroke);
    vg.drawRect(dst, nvg::PaintStyle::Stroke);
}

// A pattern that shows `image` over r as if the image covered r: the image is scaled to fill r keeping its aspect
// and centered, so images of different sizes (the photo and its half-size blurs) line up.
static nvg::Paint coverPattern(nvg::Context& vg, int image, const nvg::Rect& r, float alpha)
{
    int iw = 1, ih = 1;
    vg.imageSize(image, iw, ih);
    const float k = std::max(r.w / static_cast<float>(iw), r.h / static_cast<float>(ih));
    const float w = iw * k, h = ih * k;
    return vg.imagePattern(r.x + (r.w - w) * 0.5f, r.y + (r.h - h) * 0.5f, w, h, 0.0f, image, alpha);
}

static void demoBlur(nvg::Context& vg, const nvg::Rect& c, float, const DemoData& data)
{
    // The photo across the cell, with a frosted panel over its middle third showing the Gaussian blur.
    const nvg::Rect photo{c.x + 10, c.y + 32, c.w - 20, 92};
    vg.beginPath();
    vg.rect(photo.x, photo.y, photo.w, photo.h);
    vg.fillPaint(coverPattern(vg, data.blurSource, photo, 1.0f));
    vg.fill();
    const nvg::Rect panel{photo.x + photo.w / 3, photo.y + 10, photo.w / 3, photo.h - 20};
    vg.beginPath();
    vg.roundedRect(panel.x, panel.y, panel.w, panel.h, 6.0f);
    vg.fillPaint(coverPattern(vg, data.blurred[0], photo, 1.0f));
    vg.fill();
    vg.fillColor(nvg::rgba(255, 255, 255, 77));
    vg.fill();
    vg.strokeColor(nvg::rgba(255, 255, 255, 140));
    vg.strokeWidth(1.0f);
    vg.stroke();

    // One swatch per filter, each showing the middle of its result.
    static const char* const names[3] = {"Gaussian", "Kawase", "Box"};
    const float sw = (photo.w - 2 * 6) / 3;
    vg.fontFace("sans");
    vg.fontSize(12.0f);
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Top));
    for (int i = 0; i < 3; i++) {
        const nvg::Rect r{photo.x + i * (sw + 6), photo.y + photo.h + 6, sw, 24};
        vg.beginPath();
        vg.roundedRect(r.x, r.y, r.w, r.h, 4.0f);
        vg.fillPaint(coverPattern(vg, data.blurred[i], r, 1.0f));
        vg.fill();
        vg.fillColor(nvg::rgba(255, 255, 255, 220));
        vg.text(r.x + r.w / 2, r.y + r.h + 2, names[i], nullptr);
    }
    if (!data.blurOk) {
        vg.fillColor(nvg::rgba(255, 120, 120, 255));
        vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Middle));
        vg.text(panel.x + panel.w / 2, panel.y + panel.h / 2, "blur not supported", nullptr);
    }
}

static void demoFocusBlur(nvg::Context& vg, const nvg::Rect& c, float, const DemoData& data)
{
    // The photo blurred with a radialGradient amount: sharp around the focus spot, blurrier with distance.
    const nvg::Rect photo{c.x + 10, c.y + 32, c.w - 20, c.h - 56};
    vg.beginPath();
    vg.rect(photo.x, photo.y, photo.w, photo.h);
    vg.fillPaint(coverPattern(vg, data.focusBlurred, photo, 1.0f));
    vg.fill();
    vg.fontFace("sans");
    vg.fontSize(12.0f);
    vg.textAlign(static_cast<int>(nvg::Align::Center | nvg::Align::Top));
    vg.fillColor(data.focusOk ? nvg::rgba(255, 255, 255, 220) : nvg::rgba(255, 120, 120, 255));
    vg.text(photo.x + photo.w / 2, photo.y + photo.h + 6, data.focusOk ? "amount: radialGradient around the focus" : "blur not supported", nullptr);
}

static void demoNinePatch(nvg::Context& vg, const nvg::Rect& c, float t, const DemoData& data)
{
    const float w = 60 + (c.w - 80) * (0.5f + 0.5f * sinf(t * 0.8f));
    const float h = 40 + (c.h - 82) * (0.5f + 0.5f * cosf(t * 0.6f));
    const nvg::Rect dst{c.x + (c.w - w) * 0.5f, c.y + 32 + (c.h - 42 - h) * 0.5f, w, h};
    vg.drawImageNine(data.ninePatch, nvg::Rect{16, 16, 16, 16}, dst);
}

static void demoVertices(nvg::Context& vg, const nvg::Rect& c, float t, const DemoData& data)
{
    // A waving 6x4 textured mesh: two triangles per quad.
    constexpr int nx = 6, ny = 4;
    const float x0 = c.x + 20, y0 = c.y + 40;
    const float gw = (c.w - 40) / nx, gh = (c.h - 60) / ny;
    auto vert = [&](int i, int j) {
        const float u = static_cast<float>(i) / nx, v = static_cast<float>(j) / ny;
        const float x = x0 + i * gw + sinf(t * 2.0f + j * 0.9f) * 6.0f;
        const float y = y0 + j * gh + cosf(t * 1.7f + i * 0.8f) * 5.0f;
        return nvg::Vertex{x, y, u, v, 0, 0};
    };
    std::vector<nvg::Vertex> verts;
    verts.reserve(nx * ny * 6);
    for (int j = 0; j < ny; j++) {
        for (int i = 0; i < nx; i++) {
            verts.push_back(vert(i, j));
            verts.push_back(vert(i + 1, j));
            verts.push_back(vert(i, j + 1));
            verts.push_back(vert(i + 1, j));
            verts.push_back(vert(i + 1, j + 1));
            verts.push_back(vert(i, j + 1));
        }
    }
    vg.drawVertices(verts.data(), static_cast<int>(verts.size()), data.images[2]);
}

static void demoClear(nvg::Context& vg, const nvg::Rect& c, float t)
{
    // Checkerboard background, then clear() a moving window: it replaces the pixels outright,
    // ignoring the 25% global alpha that would otherwise make a fill translucent.
    const nvg::Rect area{c.x + 10, c.y + 32, c.w - 20, c.h - 42};
    for (int j = 0; j < 6; j++)
        for (int i = 0; i < 12; i++) {
            vg.fillColor((i + j) % 2 ? nvg::rgba(200, 200, 200, 255) : nvg::rgba(90, 90, 90, 255));
            vg.drawRect(nvg::Rect{area.x + i * area.w / 12, area.y + j * area.h / 6, area.w / 12, area.h / 6});
        }
    const float x = area.x + (area.w * 0.5f - 10) * (0.5f + 0.5f * sinf(t));
    vg.save();
    vg.globalAlpha(0.25f);
    vg.fillColor(nvg::rgba(255, 80, 80, 255));
    vg.drawRect(nvg::Rect{x, area.y + 8, area.w * 0.5f, area.h * 0.35f});  // translucent fill
    vg.scissor(x, area.y + area.h * 0.55f, area.w * 0.5f, area.h * 0.35f);
    vg.clear(nvg::rgba(255, 80, 80, 255));  // opaque despite globalAlpha
    vg.restore();
}

void renderDrawCallsDemo(nvg::Context& vg, float x, float y, float width, float height, float t, DemoData& data)
{
    // Panel background and top edge.
    vg.fillColor(nvg::rgba(36, 38, 46, 255));
    vg.drawRect(nvg::Rect{x, y, width, height});
    vg.strokeColor(nvg::rgba(255, 255, 255, 30));
    vg.strokeWidth(1.0f);
    vg.drawLine(x, y + 0.5f, x + width, y + 0.5f);

    // Each cell's content is authored in a fixed design space and scaled to fit the cell.
    constexpr float designW = 240.0f, designH = 175.0f;
    float r[4];
    if (!demoGridCellRect(0, x, y, width, height, r)) return;
    const float cw = r[2], ch = r[3];
    const float s = std::min(cw / designW, ch / designH);

    struct Entry {
        const char* title;
        void (*draw)(nvg::Context&, const nvg::Rect&, float, const DemoData&);
    };
    static const Entry entries[] = {
        {"drawRect / drawRoundRect", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoRects(v, c, tt); }},
        {"drawDRRect", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoDRRect(v, c, tt); }},
        {"drawCircle / drawOval", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoCircles(v, c, tt); }},
        {"drawArc", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoArcs(v, c, tt); }},
        {"drawLine", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoLines(v, c, tt); }},
        {"drawArrow", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoArrows(v, c, tt); }},
        {"strokeDashArray", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoDashes(v, c, tt); }},
        {"markerStart / Mid / End", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoMarkers(v, c, tt); }},
        {"ellipticalArcTo / Arc", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoEllipticalArcs(v, c, tt); }},
        {"drawRoundRect(rx, ry)", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoEllipticalCorners(v, c, tt); }},
        {"drawPoints / drawPoint", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoPoints(v, c, tt); }},
        {"drawPolygon", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoPolygon(v, c, tt); }},
        {"drawPaint / drawColor", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoPaintAndColor(v, c, tt); }},
        {"drawImage / drawImageRect", demoImages},
        {"drawImageNine", demoNinePatch},
        {"drawVertices", demoVertices},
        {"clear", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoClear(v, c, tt); }},
        {"drawGrid", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoGrid(v, c, tt); }},
        {"textOuterShadow / Inner", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoTextOuterShadow(v, c, tt); }},
        {"textOnPath", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoTextOnPath(v, c, tt); }},
        {"textFill(Paint): gradient text", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoTextFill(v, c, tt); }},
        {"strokeOuterShadow / Inner / Outline", [](nvg::Context& v, const nvg::Rect& c, float tt, const DemoData&) { demoStrokeEffects(v, c, tt); }},
        {"blurImage: Gaussian / Kawase / Box", demoBlur},
        {"blurImage(amount): depth of field", demoFocusBlur},
    };

    static_assert(std::size(entries) == DEMO_TILE_COUNT);
    for (int i = 0; i < static_cast<int>(std::size(entries)); i++) {
        demoGridCellRect(i, x, y, width, height, r);
        const nvg::Rect c{r[0], r[1], cw, ch};
        vg.save();
        drawCallsCell(vg, c, entries[i].title);
        // Center the scaled design-space box in the cell.
        vg.translate(c.x + (cw - designW * s) * 0.5f, c.y + (ch - designH * s) * 0.5f);
        vg.scale(s, s);
        entries[i].draw(vg, nvg::Rect{0, 0, designW, designH}, t, data);
        vg.restore();
    }
}

static int mini(int a, int b)
{
    return a < b ? a : b;
}

static void unpremultiplyAlpha(unsigned char* image, int w, int h, int stride)
{
    int x, y;

    // Unpremultiply
    for (y = 0; y < h; y++) {
        unsigned char* row = &image[y * stride];
        for (x = 0; x < w; x++) {
            int r = row[0], g = row[1], b = row[2], a = row[3];
            if (a != 0) {
                row[0] = static_cast<unsigned char>(mini(r * 255 / a, 255));
                row[1] = static_cast<unsigned char>(mini(g * 255 / a, 255));
                row[2] = static_cast<unsigned char>(mini(b * 255 / a, 255));
            }
            row += 4;
        }
    }

    // Defringe
    for (y = 0; y < h; y++) {
        unsigned char* row = &image[y * stride];
        for (x = 0; x < w; x++) {
            int r = 0, g = 0, b = 0, a = row[3], n = 0;
            if (a == 0) {
                if (x - 1 > 0 && row[-1] != 0) {
                    r += row[-4];
                    g += row[-3];
                    b += row[-2];
                    n++;
                }
                if (x + 1 < w && row[7] != 0) {
                    r += row[4];
                    g += row[5];
                    b += row[6];
                    n++;
                }
                if (y - 1 > 0 && row[-stride + 3] != 0) {
                    r += row[-stride];
                    g += row[-stride + 1];
                    b += row[-stride + 2];
                    n++;
                }
                if (y + 1 < h && row[stride + 3] != 0) {
                    r += row[stride];
                    g += row[stride + 1];
                    b += row[stride + 2];
                    n++;
                }
                if (n > 0) {
                    row[0] = static_cast<unsigned char>(r / n);
                    row[1] = static_cast<unsigned char>(g / n);
                    row[2] = static_cast<unsigned char>(b / n);
                }
            }
            row += 4;
        }
    }
}

static void setAlpha(unsigned char* image, int w, int h, int stride, unsigned char a)
{
    int x, y;
    for (y = 0; y < h; y++) {
        unsigned char* row = &image[y * stride];
        for (x = 0; x < w; x++) row[x * 4 + 3] = a;
    }
}

static void flipHorizontal(unsigned char* image, int w, int h, int stride)
{
    int i = 0, j = h - 1, k;
    while (i < j) {
        unsigned char* ri = &image[i * stride];
        unsigned char* rj = &image[j * stride];
        for (k = 0; k < w * 4; k++) {
            unsigned char t = ri[k];
            ri[k] = rj[k];
            rj[k] = t;
        }
        i++;
        j--;
    }
}

bool comparePreviousScreenShot(int nw, int nh, int premult, unsigned char* nimg, const std::string& name)
{
    int w, h, n;
    unsigned char* img;
    stbi_set_unpremultiply_on_load(premult);
    stbi_convert_iphone_png_to_rgb(1);
    img = stbi_load(name.c_str(), &w, &h, &n, 4);
    if (img == NULL) {
        printf("Skipped screenshot comparison since there is no previous screenshot to compare to.\n");
        return true;
    }

    if (w != nw || h != nh || n != 4) {
        printf("Screenshot does not match previous screenshot size %d x %d vs %d x %d.\n", w, h, nw, nh);
        return false;
    }

    size_t size = w * h * 4;
    const int Threshold = 2;
    unsigned char* diff = (unsigned char*)malloc(size);
    bool ret = true;
    for (size_t idx = 0; idx < size; idx += 4) {
        int rd = abs(img[idx] - nimg[idx]);
        int gd = abs(img[idx + 1] - nimg[idx + 1]);
        int bd = abs(img[idx + 2] - nimg[idx + 2]);
        int ad = abs(img[idx + 3] - nimg[idx + 3]);
        diff[idx] = static_cast<unsigned char>(std::min(rd * 4, 255));
        diff[idx + 1] = static_cast<unsigned char>(std::min(gd * 4, 255));
        diff[idx + 2] = static_cast<unsigned char>(std::min(bd * 4, 255));
        diff[idx + 3] = 255;
        if (rd > Threshold || gd > Threshold || bd > Threshold || ad > Threshold) {
            ret = false;
        }
    }
    stbi_image_free(img);

    if (!ret) {
        std::string fileName = name;
        auto pos = fileName.find_last_of(".");
        fileName = fileName.substr(0, pos) + "-diff" + fileName.substr(pos);
        printf("Saving screenshot diff to '%s'\n", fileName.c_str());
        stbi_write_png(fileName.c_str(), w, h, 4, diff, w * 4);
    }
    return ret;
}

#ifndef NANOVG_VULKAN
bool saveScreenShot(int w, int h, int premult, const std::string& name, bool compare)
{
    unsigned char* image = (unsigned char*)malloc(w * h * 4);
    if (image == NULL) return false;

    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, image);
    flipHorizontal(image, w, h, w * 4);
    bool ret = saveScreenShotRGBA(w, h, premult, image, name, compare);
    free(image);
    return ret;
}
#endif

bool saveScreenShotRGBA(int w, int h, int premult, unsigned char* image, const std::string& name, bool compare)
{
    bool ret = true;
    if (premult)
        unpremultiplyAlpha(image, w, h, w * 4);
    else
        setAlpha(image, w, h, w * 4, 255);

    std::string fileName = name;
    if (compare) {
        ret = comparePreviousScreenShot(w, h, premult, image, name);
        if (!ret) {
            auto pos = fileName.find_last_of(".");
            fileName = fileName.substr(0, pos) + "-failed" + fileName.substr(pos);
        }
    }

    printf("Saving screenshot to '%s'\n", fileName.c_str());
    stbi_write_png(fileName.c_str(), w, h, 4, image, w * 4);
    return ret;
}
