// Immediate-mode UI. Produces a textured triangle list (antialiased font atlas + a white strip)
// that the renderer draws in screen space with linear filtering.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ui/Input.h"

namespace ag {

struct UiVertex {
    float x, y, u, v;
    uint32_t color;   // RGBA8
};

struct UiImageQuad {
    float x, y, w, h;
    float alpha = 1.0f;
    int texId = 0;  // 0=SINK logo, 1=OOBE 3D Controller, 2=OOBE 3D Kb+Mouse, 3=InterReg, 4=InterBold, 5=SolidWhite
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
    uint32_t color = 0xFFFFFFFFu;
};

constexpr int kFontAtlasW = 384, kFontAtlasH = 224;
// R8 atlas (Anonymous Pro Bold, antialiased): ASCII 32..127 as a 16x6 grid of 24x36 px cells
// + an 8 px white strip at the bottom. Glyphs keep the 8-units-per-character advance.
void buildFontAtlas(std::vector<uint8_t>& out);

namespace col {
constexpr uint32_t White = 0xFFFFFFFF, Black = 0xFF000000, Gray = 0xFFA0A0A0, Dark = 0xFF303030;
constexpr uint32_t Yellow = 0xFF55FFFF, Red = 0xFF5555FF, Green = 0xFF55FF55, Blue = 0xFFFFAA55, Orange = 0xFF3399FF;
inline uint32_t rgba(int r, int g, int b, int a = 255) { return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24); }
inline uint32_t alpha(uint32_t c, float a) { return (c & 0x00FFFFFF) | ((uint32_t)(((c >> 24) & 255) * a) << 24); }
}  // namespace col

// The ArchGame identity: dark concrete greys, one disciplined safety orange.
namespace ident {
constexpr uint32_t Bg0 = 0xFF191614, Bg1 = 0xFF241F1C, Bg2 = 0xFF302A25, Line = 0xFF423A34;
constexpr uint32_t Accent = 0xFF045DE8, AccentHi = 0xFF068CF4;
constexpr uint32_t Text = 0xFFF5F3F1, TextDim = 0xFFB0A8A0, TextMute = 0xFF7D756E;
constexpr uint32_t Good = 0xFF6FB36A, Warn = 0xFF2FB4E8, Bad = 0xFF4646D8;
}  // namespace ident

class Ui {
public:
    void begin(int screenW, int screenH, const Input& in, float dt);
    void end();   // draws the tooltip of the hovered widget
    const std::vector<UiVertex>& vertices() const { return verts_; }
    const std::vector<UiImageQuad>& logos() const { return logos_; }
    void logo(float x, float y, float w, float h, float alpha = 1.0f) { logos_.push_back({x, y, w, h, alpha, 0, 0, 0, 1, 1, col::White}); }
    // AAA OOBE vector-smooth Inter typography & studio visual primitives (painter's order in logos_ pass)
    void oobeImage(int texId, float x, float y, float w, float h, float alpha = 1.0f, uint32_t color = col::White) {
        logos_.push_back({x, y, w, h, alpha, texId, 0.0f, 0.0f, 1.0f, 1.0f, color});
    }
    void oobeRect(float x, float y, float w, float h, uint32_t color);
    void oobeFrame(float x, float y, float w, float h, float t, uint32_t color);
    float oobeTextWidth(const std::string& s, float pxHeight, bool bold = false) const;
    void oobeText(float x, float y, const std::string& s, uint32_t color, float pxHeight, bool bold = false);
    void oobeTextCentered(float cx, float y, const std::string& s, uint32_t color, float pxHeight, bool bold = false);
    void oobeTextRight(float rx, float y, const std::string& s, uint32_t color, float pxHeight, bool bold = false);
    bool oobeButton(const char* id, float x, float y, float w, float h, const std::string& label, bool primary, float pxHeight = 14.0f);
    bool oobeKeyRow(const char* id, float x, float y, float w, float h, const std::string& label, int& key, bool accent = false);
    bool oobeSlider(const char* id, float x, float y, float w, float h, const std::string& label, int& value, int lo, int hi, int step, const char* suffix = "");

    int scale() const { return scale_; }
    int width() const { return w_; }
    int height() const { return h_; }
    bool mouseOverUi() const { return overUi_; }
    // events for sound feedback
    float mouseX() const { return mx_; }
    float mouseY() const { return my_; }
    bool clickInRect(float x, float y, float w, float h) const {
        return mousePressed_ && mx_ >= x && mx_ <= x + w && my_ >= y && my_ <= y + h;
    }
    bool clickedThisFrame() const { return clickEvent_; }
    bool hoverChangedThisFrame() const { return hoverEvent_; }

    // primitives (pixel coordinates, top-left origin)
    void rect(float x, float y, float w, float h, uint32_t color);
    void frame(float x, float y, float w, float h, float t, uint32_t color);
    void text(float x, float y, const std::string& s, uint32_t color, int scale = 0, bool shadow = true);
    float textWidth(const std::string& s, int scale = 0) const;
    void textCentered(float cx, float y, const std::string& s, uint32_t color, int scale = 0);
    void panel(float x, float y, float w, float h);   // dark translucent panel with a border
    void bevel(float x, float y, float w, float h, bool hot, bool pressed, bool disabled = false);
    // Identity panel: dark concrete fill with a 1 px steel border (alpha 0..1 scales the fill).
    void identPanel(float x, float y, float w, float h, float fillAlpha = 0.86f);

    // widgets (id must be unique per frame)
    bool button(const char* id, float x, float y, float w, float h, const std::string& label, const char* tip = nullptr,
                bool disabled = false);
    // Main-menu button: flat, left-aligned label, orange marker bar and hairline on hover;
    // primary = the orange call to action.
    bool menuButton(const char* id, float x, float y, float w, float h, const std::string& label, bool primary,
                    const char* tip = nullptr);
    bool sliderInt(const char* id, float x, float y, float w, float h, const std::string& label, int& value, int lo, int hi,
                   int step, const char* tip = nullptr, const char* suffix = "");
    bool toggle(const char* id, float x, float y, float w, float h, const std::string& label, int& value, const char* tip = nullptr);
    bool cycle(const char* id, float x, float y, float w, float h, const std::string& label, int& value,
               const std::vector<std::string>& options, const char* tip = nullptr);
    bool tab(const char* id, float x, float y, float w, float h, const std::string& label, bool selected);
    // Click, then press any key / mouse button to bind. Esc cancels, Delete clears.
    bool keyBind(const char* id, float x, float y, float w, float h, const std::string& label, int& key, const char* tip = nullptr);
    bool waitingForKey() const { return bindingId_ != 0; }
    void setTooltip(const char* tip);

private:
    bool hit(float x, float y, float w, float h) const;
    uint32_t hash(const char* id) const;
    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t c);
    std::vector<UiVertex> verts_;
    std::vector<UiImageQuad> logos_;
    int w_ = 1280, h_ = 720, scale_ = 2;
    float mx_ = 0, my_ = 0;
    bool mouseDown_ = false, mousePressed_ = false, mouseReleased_ = false;
    const Input* in_ = nullptr;
    uint32_t hot_ = 0, lastHot_ = 0, active_ = 0, bindingId_ = 0;
    float hoverTime_ = 0;
    std::string tip_;
    bool overUi_ = false, clickEvent_ = false, hoverEvent_ = false;
};

}  // namespace ag
