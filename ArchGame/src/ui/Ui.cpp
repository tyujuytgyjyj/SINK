#include "ui/Ui.h"
#include "ui/OobeFont.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Settings.h"
#include "ui/UiFont.h"

namespace ag {

void buildFontAtlas(std::vector<uint8_t>& out) {
    static_assert(kUiFontAtlasW == kFontAtlasW && kUiFontAtlasH == kFontAtlasH, "font atlas size");
    out.assign(kUiFontAtlas, kUiFontAtlas + (size_t)kFontAtlasW * kFontAtlasH);
}

// middle of the white strip (linear filtering never reaches a glyph from there)
static const float kWhiteU = 0.5f, kWhiteV = (kFontAtlasH - 4.0f) / kFontAtlasH;

void Ui::begin(int sw, int sh, const Input& in, float dt) {
    verts_.clear();
    logos_.clear();
    w_ = std::max(1, sw);
    h_ = std::max(1, sh);
    scale_ = std::max(1, (int)std::lround(h_ / 360.0f));
    in_ = &in;
    mx_ = in.mouseX;
    my_ = in.mouseY;
    mouseDown_ = in.down[1];
    mousePressed_ = in.pressed[1];
    mouseReleased_ = in.released[1];
    if (hot_ && hot_ == lastHot_) hoverTime_ += dt;
    else hoverTime_ = 0;
    hoverEvent_ = hot_ != 0 && hot_ != lastHot_;
    lastHot_ = hot_;
    hot_ = 0;
    tip_.clear();
    overUi_ = false;
    clickEvent_ = false;
    if (!mouseDown_ && !mousePressed_ && !mouseReleased_) active_ = 0;
}

void Ui::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t c) {
    verts_.push_back({x0, y0, u0, v0, c});
    verts_.push_back({x1, y0, u1, v0, c});
    verts_.push_back({x1, y1, u1, v1, c});
    verts_.push_back({x0, y0, u0, v0, c});
    verts_.push_back({x1, y1, u1, v1, c});
    verts_.push_back({x0, y1, u0, v1, c});
}

void Ui::rect(float x, float y, float w, float h, uint32_t c) { quad(x, y, x + w, y + h, kWhiteU, kWhiteV, kWhiteU, kWhiteV, c); }

void Ui::frame(float x, float y, float w, float h, float t, uint32_t c) {
    rect(x, y, w, t, c);
    rect(x, y + h - t, w, t, c);
    rect(x, y + t, t, h - 2 * t, c);
    rect(x + w - t, y + t, t, h - 2 * t, c);
}

float Ui::textWidth(const std::string& s, int sc) const { return (float)s.size() * 8.0f * (sc ? sc : scale_); }

// Glyph quads are 8 units wide and 12 tall, starting 2 units above y: capitals cover the
// 8-unit box the layouts were made for, descenders hang below it.
void Ui::text(float x, float y, const std::string& s, uint32_t color, int sc, bool shadow) {
    float k = (float)(sc ? sc : scale_);
    x = std::floor(x);
    y = std::floor(y);
    const float cu = (float)kUiFontCellW / kFontAtlasW, cv = (float)kUiFontCellH / kFontAtlasH;
    // half a texel in from every cell edge: the linear sampler must never reach the neighbouring
    // glyph (otherwise large text shows a faint dashed line of the next atlas row under it)
    const float iu = 0.5f / kFontAtlasW, iv = 0.5f / kFontAtlasH;
    auto glyphs = [&](float ox, float oy, uint32_t c) {
        float cx = ox;
        for (unsigned char ch : s) {
            if (ch < 32 || ch >= 128) ch = '?';
            int i = ch - 32;
            float u = (i % 16) * cu, v = (i / 16) * cv;
            if (ch != ' ') quad(cx, oy - 2 * k, cx + 8 * k, oy + 10 * k, u + iu, v + iv, u + cu - iu, v + cv - iv, c);
            cx += 8 * k;
        }
    };
    if (shadow) glyphs(x + std::max(1.0f, k * 0.5f), y + std::max(1.0f, k * 0.5f), col::rgba(0, 0, 0, (int)(((color >> 24) & 255) * 0.55f)));
    glyphs(x, y, color);
}

void Ui::textCentered(float cx, float y, const std::string& s, uint32_t color, int sc) {
    text(cx - textWidth(s, sc) * 0.5f, y, s, color, sc);
}

void Ui::panel(float x, float y, float w, float h) {
    rect(x, y, w, h, col::alpha(ident::Bg0, 0.9f));
    frame(x, y, w, h, 1.0f, ident::Line);
}

// Flat engineering widget: dark concrete, 1 px steel hairline; hover lights the hairline orange,
// pressing darkens the fill.
void Ui::bevel(float x, float y, float w, float h, bool hot, bool pressed, bool disabled) {
    uint32_t base = disabled ? col::alpha(ident::Bg1, 0.7f) : (pressed ? ident::Bg0 : (hot ? 0xFF3A322C : ident::Bg2));
    rect(x, y, w, h, base);
    frame(x, y, w, h, 1.0f, hot && !disabled ? ident::Accent : ident::Line);
    if (hot && !disabled) rect(x, y + h - std::max(1.0f, scale_ * 0.5f), w, std::max(1.0f, scale_ * 0.5f), ident::Accent);
}

void Ui::identPanel(float x, float y, float w, float h, float fillAlpha) {
    rect(x, y, w, h, col::alpha(ident::Bg1, fillAlpha));
    frame(x, y, w, h, 1.0f, col::alpha(ident::Line, std::min(1.0f, fillAlpha + 0.1f)));
}

bool Ui::hit(float x, float y, float w, float h) const { return mx_ >= x && my_ >= y && mx_ < x + w && my_ < y + h; }

uint32_t Ui::hash(const char* id) const {
    uint32_t h = 2166136261u;
    for (const char* p = id; *p; ++p) { h ^= (uint8_t)*p; h *= 16777619u; }
    return h ? h : 1;
}

void Ui::setTooltip(const char* tip) {
    if (tip) tip_ = tip;
}

bool Ui::button(const char* id, float x, float y, float w, float h, const std::string& label, const char* tip, bool disabled) {
    uint32_t hid = hash(id);
    bool over = hit(x, y, w, h);
    if (over) { hot_ = hid; overUi_ = true; if (tip) tip_ = tip; }
    bool clicked = false;
    if (over && mousePressed_ && !disabled) active_ = hid;
    if (active_ == hid && mouseReleased_ && over && !disabled) { clicked = true; clickEvent_ = true; }
    bevel(x, y, w, h, over, active_ == hid && mouseDown_, disabled);
    uint32_t tc = disabled ? ident::TextMute : (over ? ident::AccentHi : ident::Text);
    int sc = scale_;
    while (sc > 1 && textWidth(label, sc) + 2.0f * scale_ > w) --sc;   // a long label steps down a size (never overflows)
    textCentered(x + w * 0.5f, y + (h - 8.0f * sc) * 0.5f, label, tc, sc);
    return clicked;
}

bool Ui::menuButton(const char* id, float x, float y, float w, float h, const std::string& label, bool primary, const char* tip) {
    uint32_t hid = hash(id);
    bool over = hit(x, y, w, h);
    if (over) { hot_ = hid; overUi_ = true; if (tip) tip_ = tip; }
    bool clicked = false;
    if (over && mousePressed_) active_ = hid;
    if (active_ == hid && mouseReleased_ && over) { clicked = true; clickEvent_ = true; }
    bool pressed = active_ == hid && mouseDown_;
    float t = std::max(1.0f, scale_ * 0.5f);
    if (primary) {
        rect(x, y, w, h, pressed ? 0xFF034CC0 : (over ? ident::AccentHi : ident::Accent));
    } else {
        rect(x, y, w, h, col::alpha(over ? ident::Bg2 : ident::Bg1, over ? 0.92f : 0.62f));
        frame(x, y, w, h, 1.0f, over ? col::alpha(ident::Accent, 0.9f) : col::alpha(ident::Line, 0.8f));
        if (over) rect(x, y, 2 * t + 1, h, ident::Accent);
    }
    uint32_t tc = primary ? 0xFF100C0A : (over ? ident::Text : ident::TextDim);
    text(x + 10.0f * scale_ * 0.5f + (over && !primary ? 3 * t : 0), y + (h - 8.0f * scale_) * 0.5f, label, tc, 0, false);
    if (over) text(x + w - 12.0f * scale_ * 0.5f - textWidth(">", 0), y + (h - 8.0f * scale_) * 0.5f, ">", primary ? 0xFF100C0A : ident::Accent, 0, false);
    return clicked;
}

bool Ui::sliderInt(const char* id, float x, float y, float w, float h, const std::string& label, int& value, int lo, int hi,
                   int step, const char* tip, const char* suffix) {
    uint32_t hid = hash(id);
    bool over = hit(x, y, w, h);
    if (over) { hot_ = hid; overUi_ = true; if (tip) tip_ = tip; }
    if (over && mousePressed_) active_ = hid;
    int old = value;
    float t = (float)scale_;
    if (active_ == hid && mouseDown_) {
        float f = std::clamp((mx_ - x - 4 * t) / std::max(1.0f, w - 8 * t), 0.0f, 1.0f);
        int v = lo + (int)std::lround(f * (hi - lo) / step) * step;
        value = std::clamp(v, lo, hi);
    }
    if (over && in_ && in_->wheel != 0) value = std::clamp(value + step * (in_->wheel > 0 ? 1 : -1), lo, hi);
    float f = hi > lo ? (float)(value - lo) / (float)(hi - lo) : 0;
    rect(x, y, w, h, ident::Bg1);
    rect(x + 1, y + 1, (w - 2) * f, h - 2, col::alpha(ident::Accent, over || active_ == hid ? 0.42f : 0.28f));
    frame(x, y, w, h, 1.0f, over || active_ == hid ? ident::Accent : ident::Line);
    float kx = x + 1 + f * (w - 2 - 2 * t);
    rect(kx, y + 1, 2 * t, h - 2, over || active_ == hid ? ident::AccentHi : ident::Accent);
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s: %d%s", label.c_str(), value, suffix);
    int sc = scale_;
    while (sc > 1 && textWidth(buf, sc) + 2.0f * scale_ > w) --sc;
    textCentered(x + w * 0.5f, y + (h - 8.0f * sc) * 0.5f, buf, over ? ident::Text : ident::TextDim, sc);
    if (value != old) clickEvent_ = clickEvent_ || false;
    return value != old;
}

bool Ui::toggle(const char* id, float x, float y, float w, float h, const std::string& label, int& value, const char* tip) {
    std::string l = label + ": " + (value ? "ON" : "OFF");
    if (button(id, x, y, w, h, l, tip)) { value = value ? 0 : 1; return true; }
    return false;
}

bool Ui::cycle(const char* id, float x, float y, float w, float h, const std::string& label, int& value,
               const std::vector<std::string>& options, const char* tip) {
    if (options.empty()) return false;
    int idx = std::clamp(value, 0, (int)options.size() - 1);
    std::string l = label + ": " + options[idx];
    bool over = hit(x, y, w, h);
    bool changed = false;
    if (button(id, x, y, w, h, l, tip)) {
        value = (idx + 1) % (int)options.size();
        changed = true;
    } else if (over && in_ && in_->pressed[2]) {   // right click cycles backwards
        value = (idx + (int)options.size() - 1) % (int)options.size();
        clickEvent_ = true;
        changed = true;
    }
    return changed;
}

bool Ui::tab(const char* id, float x, float y, float w, float h, const std::string& label, bool selected) {
    uint32_t hid = hash(id);
    bool over = hit(x, y, w, h);
    if (over) { hot_ = hid; overUi_ = true; }
    bool clicked = false;
    if (over && mousePressed_) active_ = hid;
    if (active_ == hid && mouseReleased_ && over) { clicked = true; clickEvent_ = true; }
    float t = std::max(1.0f, scale_ * 0.5f);
    rect(x, y, w, h, selected ? ident::Bg2 : (over ? 0xFF2C2622 : ident::Bg1));
    frame(x, y, w, h, 1.0f, ident::Line);
    if (selected) rect(x, y + h - 2 * t, w, 2 * t, ident::Accent);
    int sc = scale_;
    while (sc > 1 && textWidth(label, sc) + 2.0f * scale_ > w) --sc;   // long labels step down a size
    textCentered(x + w * 0.5f, y + (h - 8.0f * sc) * 0.5f, label, selected ? ident::Text : (over ? ident::Text : ident::TextDim), sc);
    return clicked;
}

bool Ui::keyBind(const char* id, float x, float y, float w, float h, const std::string& label, int& key, const char* tip) {
    uint32_t hid = hash(id);
    bool changed = false;
    if (bindingId_ == hid && in_) {
        int k = in_->lastPressedKey;
        if (k == 27) bindingId_ = 0;
        else if (k == 46) { key = 0; bindingId_ = 0; changed = true; }
        else if (k > 0 && !(k == 1 && hit(x, y, w, h) && mousePressed_ && false)) {
            key = k;
            bindingId_ = 0;
            changed = true;
        }
    }
    std::string l = label + ": " + (bindingId_ == hid ? std::string("> press a key <") : std::string(keyName(key)));
    bool wasWaiting = bindingId_ == hid;
    if (button(id, x, y, w, h, l, tip) && !wasWaiting && !changed) bindingId_ = hid;
    return changed;
}

void Ui::end() {
    if (tip_.empty() || hoverTime_ < 0.35f) return;
    // word-wrap the tooltip to ~56 characters, set one size below the button labels
    std::vector<std::string> lines;
    std::string cur, word;
    auto flushWord = [&]() {
        if (cur.size() + word.size() + 1 > 56 && !cur.empty()) { lines.push_back(cur); cur.clear(); }
        if (!cur.empty()) cur += ' ';
        cur += word;
        word.clear();
    };
    for (char c : tip_) {
        if (c == ' ') flushWord();
        else if (c == '\n') { flushWord(); lines.push_back(cur); cur.clear(); }
        else word += c;
    }
    flushWord();
    if (!cur.empty()) lines.push_back(cur);
    int sc = std::max(1, scale_ - 1);
    float lh = 12.0f * sc + 2.0f, maxw = 0;
    for (auto& l : lines) maxw = std::max(maxw, textWidth(l, sc));
    float bw = maxw + 12.0f * sc, bh = lh * lines.size() + 8.0f * sc;
    float bx = std::min(mx_ + 12.0f * sc, (float)w_ - bw - 4), by = std::min(my_ + 12.0f * sc, (float)h_ - bh - 4);
    rect(bx, by, bw, bh, col::alpha(ident::Bg0, 0.96f));
    frame(bx, by, bw, bh, 1.0f, ident::Line);
    rect(bx, by, 2.0f * std::max(1, sc / 2), bh, ident::Accent);
    for (size_t i = 0; i < lines.size(); ++i) text(bx + 6.0f * sc, by + 4.0f * sc + lh * i, lines[i], ident::Text, sc);
}


// ---- AAA OOBE Inter typography & studio visual primitives ------------------

void Ui::oobeRect(float x, float y, float w, float h, uint32_t color) {
    if (w <= 0.0f || h <= 0.0f) return;
    logos_.push_back({x, y, w, h, 1.0f, 5, 0.0f, 0.0f, 1.0f, 1.0f, color});
}

void Ui::oobeFrame(float x, float y, float w, float h, float t, uint32_t color) {
    oobeRect(x, y, w, t, color);
    oobeRect(x, y + h - t, w, t, color);
    oobeRect(x, y + t, t, h - 2.0f * t, color);
    oobeRect(x + w - t, y + t, t, h - 2.0f * t, color);
}

float Ui::oobeTextWidth(const std::string& s, float pxHeight, bool bold) const {
    const float basePx = bold ? 40.0f : 22.0f;
    const float sc = pxHeight / basePx;
    const OobeGlyph* tbl = bold ? kInterBoldGlyphs : kInterRegGlyphs;
    float x = 0.0f;
    for (unsigned char ch : s) {
        if (ch < 32 || ch > 126) ch = ' ';
        x += tbl[ch - 32].adv * sc;
    }
    return x;
}

void Ui::oobeText(float x, float y, const std::string& s, uint32_t color, float pxHeight, bool bold) {
    if (s.empty()) return;
    const float basePx = bold ? 40.0f : 22.0f;
    const float sc = pxHeight / basePx;
    const OobeGlyph* tbl = bold ? kInterBoldGlyphs : kInterRegGlyphs;
    const float aw = (float)(bold ? kInterBoldW : kInterRegW);
    const float ah = (float)(bold ? kInterBoldH : kInterRegH);
    const int texId = bold ? 4 : 3;
    float cx = x;
    for (unsigned char ch : s) {
        if (ch < 32 || ch > 126) ch = ' ';
        const OobeGlyph& g = tbl[ch - 32];
        if (g.w > 0 && g.h > 0) {
            float gx = cx + g.ox * sc;
            float gy = y + g.oy * sc;
            float gw = g.w * sc;
            float gh = g.h * sc;
            logos_.push_back({gx, gy, gw, gh, 1.0f, texId,
                              g.x / aw, g.y / ah, (g.x + g.w) / aw, (g.y + g.h) / ah, color});
        }
        cx += g.adv * sc;
    }
}

void Ui::oobeTextCentered(float cx, float y, const std::string& s, uint32_t color, float pxHeight, bool bold) {
    oobeText(std::floor(cx - oobeTextWidth(s, pxHeight, bold) * 0.5f), y, s, color, pxHeight, bold);
}

void Ui::oobeTextRight(float rx, float y, const std::string& s, uint32_t color, float pxHeight, bool bold) {
    oobeText(std::floor(rx - oobeTextWidth(s, pxHeight, bold)), y, s, color, pxHeight, bold);
}

bool Ui::oobeButton(const char* id, float x, float y, float w, float h, const std::string& label, bool primary, float pxHeight) {
    uint32_t hid = hash(id);
    bool over = hit(x, y, w, h);
    if (over) { hot_ = hid; overUi_ = true; }
    bool clicked = false;
    if (over && mousePressed_) active_ = hid;
    if (active_ == hid && mouseReleased_) {
        if (over) { clicked = true; clickEvent_ = true; }
        active_ = 0;
    }
    bool press = (active_ == hid && over);
    uint32_t bg = primary
        ? (press ? 0xFF034AB8u : (over ? ident::AccentHi : ident::Accent))
        : (press ? 0xFF232730u : (over ? 0xFF1C2029u : 0xFF13161Cu));
    uint32_t brd = primary ? (over ? 0xFF4CA8FFu : ident::AccentHi) : (over ? ident::Accent : 0xFF2A2F3Bu);
    oobeRect(x, y, w, h, bg);
    oobeFrame(x, y, w, h, 1.0f, brd);
    uint32_t tc = primary ? 0xFF0A0A0Cu : (over ? col::White : ident::Text);
    oobeTextCentered(x + w * 0.5f, y + (h - pxHeight * 1.15f) * 0.5f, label, tc, pxHeight, primary);
    return clicked;
}

bool Ui::oobeKeyRow(const char* id, float x, float y, float w, float h, const std::string& label, int& key, bool accent) {
    uint32_t hid = hash(id);
    bool over = hit(x, y, w, h);
    if (over) { hot_ = hid; overUi_ = true; }
    bool waiting = (bindingId_ == hid);
    if (over && mousePressed_ && bindingId_ == 0) {
        bindingId_ = hid;
        clickEvent_ = true;
    }
    bool changed = false;
    if (waiting && in_) {
        if (in_->pressed[27]) {
            bindingId_ = 0;
        } else if (in_->pressed[46]) {
            key = 0;
            bindingId_ = 0;
            changed = true;
            clickEvent_ = true;
        } else if (in_->wheel != 0) {
            key = in_->wheel > 0 ? 0x100 : 0x101;
            bindingId_ = 0;
            changed = true;
            clickEvent_ = true;
        } else {
            for (int vk = 1; vk < 256; ++vk) {
                if (vk == 27 || vk == 46) continue;
                if (vk == 1 && over) continue;
                if (in_->pressed[vk]) {
                    key = vk;
                    bindingId_ = 0;
                    changed = true;
                    clickEvent_ = true;
                    break;
                }
            }
        }
    }
    uint32_t bg = waiting ? 0xFF1F1610u : (over ? 0xFF181B22u : 0xFF101218u);
    uint32_t brd = waiting ? ident::AccentHi : (over ? ident::Accent : 0xFF232732u);
    oobeRect(x, y, w, h, bg);
    oobeFrame(x, y, w, h, 1.0f, brd);
    if (accent || waiting) oobeRect(x, y, 3.0f, h, ident::Accent);

    float lblPx = std::clamp(h * 0.42f, 11.5f, 15.0f);
    oobeText(x + 12.0f, y + (h - lblPx * 1.15f) * 0.5f, label, waiting ? col::White : ident::Text, lblPx, false);

    std::string kval = waiting ? "Press key..." : std::string(keyName(key));
    float badgePx = std::clamp(h * 0.39f, 11.0f, 14.0f);
    float bw = std::max(56.0f, oobeTextWidth(kval, badgePx, true) + 18.0f);
    float bh = h - 10.0f;
    float bx = x + w - bw - 8.0f;
    float by = y + 5.0f;
    oobeRect(bx, by, bw, bh, waiting ? ident::Accent : (accent ? 0xFF1E140Eu : 0xFF191D26u));
    oobeFrame(bx, by, bw, bh, 1.0f, waiting ? ident::AccentHi : (accent ? ident::Accent : 0xFF333948u));
    oobeTextCentered(bx + bw * 0.5f, by + (bh - badgePx * 1.15f) * 0.5f, kval,
                     waiting ? 0xFF0A0A0Cu : (accent ? ident::AccentHi : col::White), badgePx, true);
    return changed;
}

bool Ui::oobeSlider(const char* id, float x, float y, float w, float h, const std::string& label, int& value, int lo, int hi, int step, const char* suffix) {
    uint32_t hid = hash(id);
    bool over = hit(x, y, w, h);
    if (over) { hot_ = hid; overUi_ = true; }
    if (over && mousePressed_) active_ = hid;
    if (!mouseDown_ && active_ == hid) active_ = 0;
    bool changed = false;
    float trackX = x + 12.0f, trackW = w - 24.0f;
    if (active_ == hid && trackW > 1.0f) {
        float t = std::clamp((mx_ - trackX) / trackW, 0.0f, 1.0f);
        int nv = lo + (int)std::round(t * (float)(hi - lo) / (float)step) * step;
        nv = std::clamp(nv, lo, hi);
        if (nv != value) { value = nv; changed = true; }
    }
    oobeRect(x, y, w, h, over ? 0xFF151820u : 0xFF101218u);
    oobeFrame(x, y, w, h, 1.0f, over ? 0xFF353B4Bu : 0xFF232732u);
    float px = std::clamp(h * 0.34f, 11.0f, 13.5f);
    oobeText(x + 12.0f, y + 6.0f, label, ident::TextDim, px, false);
    oobeTextRight(x + w - 12.0f, y + 6.0f, std::to_string(value) + suffix, col::White, px, true);
    float ty = y + h - 10.0f;
    float t = (hi > lo) ? std::clamp((float)(value - lo) / (float)(hi - lo), 0.0f, 1.0f) : 0.0f;
    oobeRect(trackX, ty, trackW, 3.0f, 0xFF282D3Au);
    oobeRect(trackX, ty, trackW * t, 3.0f, ident::Accent);
    oobeRect(trackX + trackW * t - 4.0f, ty - 3.5f, 8.0f, 10.0f, col::White);
    return changed;
}

}  // namespace ag
