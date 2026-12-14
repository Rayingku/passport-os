// Xiaozhi companion portrait. Geometry is in the 124x112 (big) and 26x20
// (mini) host boxes; the head bobs while the shoulders stay planted.
#include "apps/xiaozhi/xiaozhi_face.h"

#include <cstring>

namespace xiaozhi::face {

namespace {

constexpr uint16_t kMoodAfterglowFrames = 6000 / kFramePeriodMs;
constexpr uint8_t kBlinkOpen[] = {100, 55, 10, 10, 55};  // indexed by frames into a blink

struct Pen {
    lv_layer_t *layer;
    int32_t ox, oy;

    // Each 12-row refresh band replays the face; skip shapes outside it
    // rather than allocating draw tasks LVGL would discard.
    bool visible(const lv_area_t &a) const {
        const lv_area_t &clip = layer->_clip_area;
        return a.x2 >= clip.x1 && a.x1 <= clip.x2 && a.y2 >= clip.y1 && a.y1 <= clip.y2;
    }
    void rect(int x, int y, int w, int h, uint32_t color, int radius = 0, lv_opa_t opa = LV_OPA_COVER) {
        if (w <= 0 || h <= 0) return;
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = lv_color_hex(color);
        d.bg_opa = opa;
        d.radius = radius;
        const lv_area_t a{ox + x, oy + y, ox + x + w - 1, oy + y + h - 1};
        if (visible(a)) lv_draw_rect(layer, &d, &a);
    }
    void panel(int x, int y, int w, int h, uint32_t fill, uint32_t edge, int radius, int border) {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_color = lv_color_hex(fill);
        d.bg_opa = LV_OPA_COVER;
        d.border_color = lv_color_hex(edge);
        d.border_width = border;
        d.border_opa = LV_OPA_COVER;
        d.radius = radius;
        const lv_area_t a{ox + x, oy + y, ox + x + w - 1, oy + y + h - 1};
        if (visible(a)) lv_draw_rect(layer, &d, &a);
    }
    void ring(int x, int y, int w, int h, uint32_t color, int radius, int width) {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.bg_opa = LV_OPA_TRANSP;
        d.border_color = lv_color_hex(color);
        d.border_width = width;
        d.border_opa = LV_OPA_COVER;
        d.radius = radius;
        const lv_area_t a{ox + x, oy + y, ox + x + w - 1, oy + y + h - 1};
        if (visible(a)) lv_draw_rect(layer, &d, &a);
    }
    // Angles: 0 = 3 o'clock, 90 = 6 o'clock, drawn clockwise.
    void arc(int cx, int cy, int radius, int width, int start, int end, uint32_t color,
             lv_opa_t opa = LV_OPA_COVER) {
        lv_draw_arc_dsc_t d;
        lv_draw_arc_dsc_init(&d);
        d.color = lv_color_hex(color);
        d.width = width;
        d.start_angle = start;
        d.end_angle = end;
        d.center.x = ox + cx;
        d.center.y = oy + cy;
        d.radius = static_cast<uint16_t>(radius);
        d.opa = opa;
        d.rounded = 1;
        lv_draw_arc(layer, &d);
    }
    void tri(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color) {
        lv_draw_triangle_dsc_t d;
        lv_draw_triangle_dsc_init(&d);
        d.p[0].x = ox + x0; d.p[0].y = oy + y0;
        d.p[1].x = ox + x1; d.p[1].y = oy + y1;
        d.p[2].x = ox + x2; d.p[2].y = oy + y2;
        d.color = lv_color_hex(color);
        d.opa = LV_OPA_COVER;
        lv_draw_triangle(layer, &d);
    }
    void line(int x0, int y0, int x1, int y1, int width, uint32_t color, lv_opa_t opa = LV_OPA_COVER) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.p1.x = ox + x0; d.p1.y = oy + y0;
        d.p2.x = ox + x1; d.p2.y = oy + y1;
        d.width = width;
        d.color = lv_color_hex(color);
        d.opa = opa;
        d.round_start = 1;
        d.round_end = 1;
        lv_draw_line(layer, &d);
    }
};

enum class Eyes : uint8_t { Open, Happy, Closed, Round, Heart, Sad, Angry, Sleepy, Wink, Shades, Squint };
enum class Mouth : uint8_t { Smile, Grin, Laugh, Talk, O, Flat, Frown, Smirk, Wavy, Tiny };

struct Look {
    Eyes eyes;
    Mouth mouth;
    uint8_t blush;  // 0 none, 1 soft, 2 shy
    bool tears;
};

Look look_for(const Pose &p) {
    switch (p.activity) {
    case Activity::Offline:    return {Eyes::Closed, Mouth::Tiny, 0, false};
    case Activity::Error:      return {Eyes::Sad, Mouth::Frown, 0, false};
    case Activity::Connecting: return {Eyes::Open, Mouth::Flat, 0, false};
    case Activity::Listening:  return {Eyes::Open, Mouth::O, 1, false};
    case Activity::Thinking:   return {Eyes::Open, Mouth::Flat, 0, false};
    default: break;
    }
    const bool talking = p.activity == Activity::Speaking;
    const Mouth talk = talking ? Mouth::Talk : Mouth::Smile;
    switch (p.mood) {
    case Mood::Happy:     return {Eyes::Happy, talking ? Mouth::Talk : Mouth::Grin, 1, false};
    case Mood::Laugh:     return {Eyes::Happy, Mouth::Laugh, 1, false};
    case Mood::Sad:       return {Eyes::Sad, talking ? Mouth::Talk : Mouth::Frown, 0, false};
    case Mood::Cry:       return {Eyes::Sad, talking ? Mouth::Talk : Mouth::Frown, 0, true};
    case Mood::Angry:     return {Eyes::Angry, talking ? Mouth::Talk : Mouth::Frown, 0, false};
    case Mood::Surprised: return {Eyes::Round, Mouth::O, 0, false};
    case Mood::Love:      return {Eyes::Heart, talk, 1, false};
    case Mood::Wink:      return {Eyes::Wink, talking ? Mouth::Talk : Mouth::Grin, 1, false};
    case Mood::Cool:      return {Eyes::Shades, talking ? Mouth::Talk : Mouth::Smirk, 0, false};
    case Mood::Sleepy:    return {Eyes::Sleepy, talking ? Mouth::Talk : Mouth::Tiny, 0, false};
    case Mood::Confused:  return {Eyes::Squint, talking ? Mouth::Talk : Mouth::Wavy, 0, false};
    case Mood::Shy:       return {Eyes::Happy, talking ? Mouth::Talk : Mouth::Smile, 2, false};
    default:              return {Eyes::Open, talk, 1, false};
    }
}

int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// ---- portrait -------------------------------------------------------------

constexpr int kCx = 62;
constexpr int kEyeY = 49, kEyeLx = 52, kEyeRx = 72;
constexpr int kMouthY = 67;

uint32_t skin_of(const Palette &c) { return c.skin ? c.skin : c.shell; }
uint32_t hair_of(const Palette &c) { return c.hair ? c.hair : c.edge; }
uint32_t cloth_of(const Palette &c) { return c.cloth ? c.cloth : c.shell; }

void open_eye(Pen &pen, int cx, int cy, int w, int h, uint8_t open, const Palette &c) {
    const int eh = h * open / 100 < 3 ? 3 : h * open / 100;
    const int x = cx - w / 2, y = cy - eh / 2;
    // Dark lash/iris around a themed pupil keeps the eyes visible on warm skin.
    pen.rect(x, y, w, eh, hair_of(c), (w < eh ? w : eh) / 2);
    if (eh >= 9) pen.rect(cx - 2, y + eh / 2 - 3, 4, 6, c.eye, 2);
    if (eh >= 12) {
        pen.rect(x + w - 7, y + 3, 4, 5, c.glint, 2);
        pen.rect(x + 3, y + eh - 6, 3, 3, c.glint, 2, LV_OPA_60);
    }
}

void happy_eye(Pen &pen, int cx, int cy, const Palette &c) {
    pen.arc(cx, cy + 5, 8, 4, 200, 340, hair_of(c));
}

void heart(Pen &pen, int cx, int cy, int s, uint32_t color, uint32_t glint) {
    const int r = 5 + s;
    pen.rect(cx - 5 - r, cy - 3 - r, 2 * r, 2 * r, color, r);
    pen.rect(cx + 5 - r, cy - 3 - r, 2 * r, 2 * r, color, r);
    pen.tri(cx - 10 - s, cy - 1, cx + 10 + s, cy - 1, cx, cy + 10 + s, color);
    pen.rect(cx - 8, cy - 7, 3, 3, glint, 2);
}

// Eyelid wedge in the skin colour: sad lowers the outer corner, angry the inner.
void lid(Pen &pen, int cx, int cy, bool lower_left, uint32_t cover) {
    const int x0 = cx - 10, x1 = cx + 10, y0 = cy - 12, drop = cy - 1;
    pen.tri(x0, y0, x1, y0, lower_left ? x0 : x1, drop, cover);
}

void draw_brows(Pen &pen, const Look &look, int lx, int rx, int ly, const Palette &c) {
    const uint32_t color = hair_of(c);
    const int y = ly - 13, w = 8;
    switch (look.eyes) {
    case Eyes::Happy:
    case Eyes::Wink:
    case Eyes::Heart:
        pen.line(lx - w, y + 2, lx + w - 2, y, 2, color);
        pen.line(rx - w + 2, y, rx + w, y + 2, 2, color);
        break;
    case Eyes::Sad:
        // Inner ends lift; the outer corners drop.
        pen.line(lx - w, y + 2, lx + w - 2, y - 1, 2, color);
        pen.line(rx - w + 2, y - 1, rx + w, y + 2, 2, color);
        break;
    case Eyes::Angry:
        pen.line(lx - w, y - 1, lx + w - 2, y + 2, 2, color);
        pen.line(rx - w + 2, y + 2, rx + w, y - 1, 2, color);
        break;
    case Eyes::Round:
        pen.line(lx - w, y - 2, lx + w - 2, y - 2, 2, color);
        pen.line(rx - w + 2, y - 2, rx + w, y - 2, 2, color);
        break;
    case Eyes::Sleepy:
        pen.line(lx - w, y + 2, lx + w - 2, y + 2, 2, color);
        pen.line(rx - w + 2, y + 2, rx + w, y + 2, 2, color);
        break;
    case Eyes::Squint:
        pen.line(lx - w, y - 1, lx + w - 2, y + 1, 2, color);
        pen.line(rx - w + 2, y - 3, rx + w, y - 3, 2, color);
        break;
    default:
        pen.line(lx - w, y + 1, lx + w - 2, y, 2, color);
        pen.line(rx - w + 2, y, rx + w, y + 1, 2, color);
        break;
    }
}

void draw_eyes(Pen &pen, const Pose &p, const Look &look, int bob, const Palette &c) {
    const bool listening = p.activity == Activity::Listening;
    const int w = listening ? 16 : 14, h = listening ? 22 : 20;
    const int ly = kEyeY + bob + p.gaze_y;
    const int lx = kEyeLx + p.gaze_x, rx = kEyeRx + p.gaze_x;
    draw_brows(pen, look, lx, rx, ly, c);
    switch (look.eyes) {
    case Eyes::Open:
        open_eye(pen, lx, ly, w, h, p.open, c);
        open_eye(pen, rx, ly, w, h, p.open, c);
        break;
    case Eyes::Happy:
        happy_eye(pen, lx, ly, c);
        happy_eye(pen, rx, ly, c);
        break;
    case Eyes::Closed:
        pen.arc(lx, ly - 4, 7, 3, 25, 155, hair_of(c));
        pen.arc(rx, ly - 4, 7, 3, 25, 155, hair_of(c));
        break;
    case Eyes::Round:
        open_eye(pen, lx, ly, 18, 19, p.open, c);
        open_eye(pen, rx, ly, 18, 19, p.open, c);
        break;
    case Eyes::Heart: {
        const int s = (p.phase & 7) < 2 ? 1 : 0;  // heartbeat
        heart(pen, lx, ly, s, c.blush, c.glint);
        heart(pen, rx, ly, s, c.blush, c.glint);
        break;
    }
    case Eyes::Sad:
    case Eyes::Angry: {
        const bool sad = look.eyes == Eyes::Sad;
        open_eye(pen, lx, ly, w, h, p.open, c);
        open_eye(pen, rx, ly, w, h, p.open, c);
        lid(pen, lx, ly, sad, skin_of(c));
        lid(pen, rx, ly, !sad, skin_of(c));
        break;
    }
    case Eyes::Sleepy:
        open_eye(pen, lx, ly, w, h, p.open, c);
        open_eye(pen, rx, ly, w, h, p.open, c);
        pen.rect(lx - 9, ly - 11, 18, 12, skin_of(c));
        pen.rect(rx - 9, ly - 11, 18, 12, skin_of(c));
        pen.rect(lx - 8, ly, 16, 2, hair_of(c), 1);
        pen.rect(rx - 8, ly, 16, 2, hair_of(c), 1);
        break;
    case Eyes::Wink:
        open_eye(pen, lx, ly, w, h, p.open, c);
        happy_eye(pen, rx, ly, c);
        break;
    case Eyes::Shades:
        pen.rect(lx - 12, ly - 7, 24, 14, hair_of(c), 5);
        pen.rect(rx - 12, ly - 7, 24, 14, hair_of(c), 5);
        pen.rect(lx + 9, ly - 5, rx - lx - 18, 3, hair_of(c));
        pen.line(lx + 2, ly - 3, lx + 6, ly - 3, 2, c.glint, LV_OPA_80);
        pen.line(rx + 2, ly - 3, rx + 6, ly - 3, 2, c.glint, LV_OPA_80);
        break;
    case Eyes::Squint:
        open_eye(pen, lx, ly, w, h, p.open, c);
        open_eye(pen, rx + 1, ly + 3, 12, 9, 100, c);
        break;
    }
    if (look.tears) {
        const int fall = (p.phase & 7) * 2;
        pen.rect(lx - 8, ly + 8 + fall, 4, 6, c.tear, 2);
        pen.rect(rx + 4, ly + 8 + ((fall + 6) & 15), 4, 6, c.tear, 2);
    }
}

void draw_mouth(Pen &pen, const Pose &p, const Look &look, int bob, const Palette &c) {
    const int mx = kCx + p.gaze_x / 2 + (p.activity == Activity::Thinking ? 4 : 0);
    const int my = kMouthY + bob + (p.gaze_y > 0 ? 1 : 0);
    switch (look.mouth) {
    case Mouth::Smile: pen.arc(mx, my - 6, 6, 3, 25, 155, c.eye); break;
    case Mouth::Grin:  pen.arc(mx, my - 7, 8, 3, 15, 165, c.eye); break;
    case Mouth::Laugh: {
        const int h = 8 + (p.mouth > 4 ? 2 : 0);
        pen.rect(mx - 8, my - 3, 16, h, c.eye, 5);
        pen.rect(mx - 8, my - 3, 16, 3, c.eye, 1);
        pen.rect(mx - 4, my + h - 6, 8, 3, c.blush, 2);
        break;
    }
    case Mouth::Talk: {
        // Open mouth: lip ring, dark cavity, tongue once it is wide enough.
        const int h = clamp(p.mouth, 2, 9), w = 10 + h / 2;
        const int x = mx - w / 2, y = my - h / 2;
        pen.rect(x, y, w, h, c.eye, (h < w ? h : w) / 2);
        if (h >= 6) {
            pen.rect(x + 2, y + 2, w - 4, h - 4, c.screen, (h - 4) / 2);
            pen.rect(x + 3, y + h - 4, w - 6, 2, c.blush, 1);
        }
        break;
    }
    case Mouth::O: {
        const int grow = p.activity == Activity::Listening ? ((p.phase >> 2) & 1) : 1;
        pen.ring(mx - 3 - grow, my - 4 - grow, 6 + 2 * grow, 8 + 2 * grow, c.eye, 4 + grow, 2);
        break;
    }
    case Mouth::Flat:  pen.rect(mx - 5, my - 1, 10, 2, c.eye, 1); break;
    case Mouth::Frown: pen.arc(mx, my + 6, 6, 2, 205, 335, c.eye); break;
    case Mouth::Smirk: pen.arc(mx + 2, my - 6, 6, 3, 15, 95, c.eye); break;
    case Mouth::Wavy:
        for (int i = 0; i < 4; ++i) pen.line(mx - 7 + i * 4, my - (i & 1 ? -1 : 1), mx - 3 + i * 4, my + (i & 1 ? -1 : 1), 2, c.eye);
        break;
    case Mouth::Tiny:  pen.rect(mx - 3, my - 1, 6, 2, c.eye, 1); break;
    }
}

void draw_bust(Pen &pen, const Palette &c) {
    pen.panel(18, 76, 88, 36, cloth_of(c), c.edge, 14, 2);
    pen.line(50, 78, 60, 92, 2, c.edge);
    pen.line(74, 78, 64, 92, 2, c.edge);
}

void draw_head(Pen &pen, const Pose &p, const Look &look, int b, const Palette &c) {
    const uint32_t skin = skin_of(c), hair = hair_of(c);
    // Shoulders are fixed; the head and its neck bob together.
    pen.rect(30, 6 + b, 64, 70, hair, 26);         // back hair stops at the jaw
    pen.rect(55, 66 + b, 14, 14, skin, 4);          // neck, mostly under the collar
    pen.rect(57, 68 + b, 10, 2, hair, 1, LV_OPA_40);
    pen.rect(36, 14 + b, 52, 58, skin, 22);        // face
    pen.rect(32, 6 + b, 60, 24, hair, 12);         // fringe
    pen.rect(31, 22 + b, 10, 34, hair, 5);         // side locks
    pen.rect(83, 22 + b, 10, 34, hair, 5);
    pen.line(62, 7 + b, 65, 1 + b, 2, hair);       // cowlick
    pen.line(65, 1 + b, 69, 3 + b, 2, hair);

    // Headset band and cups keep the assistant identity.
    pen.arc(kCx, 40 + b, 35, 3, 200, 340, c.edge);
    pen.rect(20, 38 + b, 13, 24, c.edge, 6);
    pen.rect(24, 43 + b, 5, 14, c.eye, 3);
    pen.rect(89, 38 + b, 13, 24, c.edge, 6);
    pen.rect(93, 43 + b, 5, 14, c.eye, 3);
    pen.line(92, 58 + b, 77, 67 + b, 2, c.edge);
    pen.rect(73, 66 + b, 4, 4, c.eye, 2);

    draw_eyes(pen, p, look, b, c);
    if (look.blush) {
        const lv_opa_t opa = look.blush > 1 ? LV_OPA_90 : LV_OPA_50;
        pen.rect(42, 60 + b, 10, 5, c.blush, 3, opa);
        pen.rect(72, 60 + b, 10, 5, c.blush, 3, opa);
    }
    pen.rect(61, 59 + b, 2, 3, c.edge, 1, LV_OPA_60);  // nose
    draw_mouth(pen, p, look, b, c);
}

void draw_letter_z(Pen &pen, int x, int y, int s, uint32_t color, lv_opa_t opa) {
    pen.line(x, y, x + s, y, 2, color, opa);
    pen.line(x + s, y, x, y + s, 2, color, opa);
    pen.line(x, y + s, x + s, y + s, 2, color, opa);
}

void draw_extras(Pen &pen, const Pose &p, int bob, const Palette &c) {
    switch (p.activity) {
    case Activity::Listening: {
        // Sound ripples beside the headset cups, stepping outward.
        const int step = (p.phase >> 1) % 3;
        for (int i = 0; i < 3; ++i) {
            const lv_opa_t opa = i == step ? LV_OPA_COVER : LV_OPA_30;
            const int r = 47 + i * 4;
            pen.arc(kCx, 50 + bob, r, 2, 346, 14, c.tear, opa);
            pen.arc(kCx, 50 + bob, r, 2, 166, 194, c.tear, opa);
        }
        break;
    }
    case Activity::Thinking: {
        const int shown = (p.phase >> 2) & 3;
        if (shown > 0) pen.rect(98, 14, 5, 5, c.warn, 3);
        if (shown > 1) pen.rect(105, 7, 7, 7, c.warn, 4);
        if (shown > 2) pen.rect(113, 0, 10, 10, c.warn, 5);
        break;
    }
    case Activity::Offline: {
        const int rise = p.phase >> 2;
        draw_letter_z(pen, 97, 14 - rise, 6, c.edge, LV_OPA_COVER);
        draw_letter_z(pen, 107, 6 - rise / 2, 8, c.edge, rise > 2 ? LV_OPA_50 : LV_OPA_COVER);
        break;
    }
    case Activity::Error: {
        const int slide = (p.phase & 7) / 2;
        pen.tri(108, 24 + slide + bob, 104, 32 + slide + bob, 112, 32 + slide + bob, c.tear);
        pen.rect(104, 28 + slide + bob, 9, 9, c.tear, 5);
        break;
    }
    default: break;
    }
}

}  // namespace

Mood mood_from_emotion(const char *e) {
    if (!e) return Mood::Neutral;
    struct Entry { const char *name; Mood mood; };
    static constexpr Entry kTable[] = {
        {"happy", Mood::Happy},       {"relaxed", Mood::Happy},     {"confident", Mood::Happy},
        {"delicious", Mood::Happy},   {"funny", Mood::Laugh},       {"silly", Mood::Laugh},
        {"laughing", Mood::Laugh},    {"sad", Mood::Sad},           {"crying", Mood::Cry},
        {"angry", Mood::Angry},       {"surprised", Mood::Surprised}, {"shocked", Mood::Surprised},
        {"loving", Mood::Love},       {"kissy", Mood::Love},        {"winking", Mood::Wink},
        {"cool", Mood::Cool},         {"sleepy", Mood::Sleepy},     {"thinking", Mood::Confused},
        {"confused", Mood::Confused}, {"embarrassed", Mood::Shy},
    };
    for (const auto &entry : kTable) {
        if (std::strcmp(e, entry.name) == 0) return entry.mood;
    }
    return Mood::Neutral;
}

uint32_t Animator::random() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_;
}

void Animator::set_mood(Mood mood) {
    mood_ = mood;
    mood_ttl_ = kMoodAfterglowFrames;
}

Pose Animator::step(Activity a) {
    ++tick_;
    if (a != last_) {
        last_ = a;
        if (a == Activity::Listening || a == Activity::Connecting || a == Activity::Offline ||
            a == Activity::Error) mood_ = Mood::Neutral;
        glance_at_ = tick_;
    }
    if (a == Activity::Idle && mood_ != Mood::Neutral && mood_ttl_ && --mood_ttl_ == 0) mood_ = Mood::Neutral;

    // Where the eyes want to look.
    switch (a) {
    case Activity::Thinking:
        target_x_ = (tick_ / 12) & 1 ? 4 : 5;
        target_y_ = -4;
        break;
    case Activity::Connecting: {
        const int t = tick_ % 32;
        target_x_ = static_cast<int8_t>((t < 16 ? t : 32 - t) * 10 / 16 - 5);
        target_y_ = 0;
        break;
    }
    case Activity::Listening: target_x_ = 0; target_y_ = 0; break;
    case Activity::Offline:   target_x_ = 0; target_y_ = 2; break;
    case Activity::Error:     target_x_ = 0; target_y_ = 1; break;
    default:
        if (tick_ >= glance_at_) {
            static constexpr int8_t kGlances[][2] = {
                {0, 0}, {0, 0}, {0, 0}, {-5, 0}, {5, 0}, {-4, -3}, {4, -3}, {0, 2}, {-3, 1}, {3, 1},
            };
            const auto &g = kGlances[random() % (sizeof(kGlances) / sizeof(kGlances[0]))];
            const bool calm = a == Activity::Speaking;
            target_x_ = calm ? g[0] / 2 : g[0];
            target_y_ = calm ? g[1] / 2 : g[1];
            glance_at_ = tick_ + 30 + random() % 60;
        }
        if (mood_ == Mood::Shy) target_y_ = 3;
        break;
    }
    // Quick saccade: up to 3 px per frame.
    gaze_x_ = static_cast<int8_t>(gaze_x_ + clamp(target_x_ - gaze_x_, -3, 3));
    gaze_y_ = static_cast<int8_t>(gaze_y_ + clamp(target_y_ - gaze_y_, -3, 3));

    // Blink every 2.5-6 s, sometimes twice.
    uint8_t open = 100;
    if (a != Activity::Offline) {
        if (!blink_ && tick_ >= blink_at_) blink_ = 1;
        if (blink_) {
            open = kBlinkOpen[blink_];
            if (++blink_ >= sizeof(kBlinkOpen)) {
                blink_ = 0;
                if (blink_twice_) {
                    blink_twice_ = false;
                    blink_at_ = tick_ + 3;
                } else {
                    blink_twice_ = random() % 4 == 0;
                    blink_at_ = tick_ + 50 + random() % 70;
                }
            }
        }
    }

    if (a == Activity::Speaking) {
        if (tick_ % 2 == 0) mouth_ = random() % 6 == 0 ? 2 : static_cast<uint8_t>(3 + random() % 8);
    } else {
        mouth_ = 0;
    }

    static constexpr int8_t kBob[] = {0, 0, 1, 2, 2, 1};
    int8_t bob = 0;
    uint8_t phase = 0;
    switch (a) {
    case Activity::Idle:       bob = kBob[(tick_ / 8) % 6]; break;
    case Activity::Speaking:   bob = kBob[(tick_ / 4) % 6]; break;
    case Activity::Thinking:   bob = kBob[(tick_ / 10) % 6]; phase = (tick_ / 5) & 15; break;
    case Activity::Connecting: bob = kBob[(tick_ / 6) % 6]; phase = (tick_ / 4) & 15; break;
    case Activity::Offline:    bob = kBob[(tick_ / 14) % 6]; phase = (tick_ / 5) & 15; break;
    case Activity::Listening:  phase = (tick_ / 3) & 15; break;
    case Activity::Error:      phase = (tick_ / 3) & 15; break;
    }
    if (mood_ == Mood::Love || mood_ == Mood::Cry) phase = (tick_ / 2) & 15;

    return Pose{a, mood_, bob, gaze_x_, gaze_y_, open, mouth_, phase};
}

void draw_big(lv_layer_t *layer, const lv_area_t &area, const Pose &p, const Palette &c) {
    Pen pen{layer, area.x1, area.y1};
    const Look look = look_for(p);
    const int b = p.bob;

    draw_bust(pen, c);
    draw_head(pen, p, look, b, c);
    draw_extras(pen, p, b, c);

    // A compact amplitude history sits on the chest. Silent columns rest as
    // quiet dots; it fits the existing host without stealing text space.
    for (int i = 0; i < kWaveBars; ++i) {
        const int height = 2 + (p.bars[i] * 12 + 50) / 100;
        const uint32_t active_col = (i % 3 == 1 && c.wave_mid) ? c.wave_mid
                                  : (i % 3 == 2 && c.wave_alt) ? c.wave_alt : c.eye;
        pen.rect(kCx - 38 + i * 6, 104 - height / 2, 4, height,
                 p.bars[i] ? active_col : c.edge, 2, p.bars[i] ? LV_OPA_COVER : LV_OPA_50);
    }
}

void draw_mini(lv_layer_t *layer, const lv_area_t &area, const Pose &p, const Palette &c, uint32_t frame) {
    Pen pen{layer, area.x1, area.y1};
    const Look look = look_for(p);
    const uint32_t skin = skin_of(c), hair = hair_of(c);
    pen.panel(0, 0, kMiniW, kMiniH, c.screen, frame, 7, 2);
    pen.rect(4, 15, 18, 5, cloth_of(c), 2);   // shoulders
    pen.rect(5, 3, 16, 14, hair, 7);          // hair
    pen.rect(8, 6, 10, 10, skin, 4);          // face
    pen.rect(7, 3, 12, 4, hair, 2);           // fringe
    pen.rect(5, 10, 2, 4, c.eye, 1);          // headset cup
    const int gx = p.gaze_x / 2, gy = p.gaze_y / 3;
    const int lx = 11 + gx, rx = 16 + gx, ey = 10 + gy;
    switch (look.eyes) {
    case Eyes::Happy:
        pen.arc(lx, ey + 2, 2, 2, 200, 340, hair);
        pen.arc(rx, ey + 2, 2, 2, 200, 340, hair);
        break;
    case Eyes::Closed:
    case Eyes::Sleepy:
        pen.rect(lx - 1, ey + 1, 3, 1, hair);
        pen.rect(rx - 1, ey + 1, 3, 1, hair);
        break;
    case Eyes::Heart:
        pen.rect(lx - 1, ey - 1, 3, 3, c.blush, 1);
        pen.rect(rx - 1, ey - 1, 3, 3, c.blush, 1);
        break;
    case Eyes::Shades:
        pen.rect(lx - 2, ey - 1, rx - lx + 5, 3, hair, 1);
        break;
    case Eyes::Wink:
        pen.rect(lx - 1, ey - 2, 2, 4, hair, 1);
        pen.arc(rx, ey + 2, 2, 2, 200, 340, hair);
        break;
    default: {
        const int h = clamp(4 * p.open / 100, 1, 4) + (look.eyes == Eyes::Round ? 1 : 0);
        const int w = look.eyes == Eyes::Round ? 3 : 2;
        pen.rect(lx - w / 2, ey - h / 2, w, h, hair, 1);
        pen.rect(rx - w / 2, ey - h / 2, w, h, hair, 1);
        break;
    }
    }
    const int mx = 13 + gx;
    if (look.mouth == Mouth::Talk || look.mouth == Mouth::Laugh) {
        const int h = clamp(p.mouth / 3 + 1, 1, 3);
        pen.rect(mx - 2, 14 - h / 2, 4, h, c.eye, 1);
    } else if (look.mouth == Mouth::O) {
        pen.rect(mx - 1, 13, 2, 2, c.eye, 1);
    } else if (look.mouth == Mouth::Frown) {
        pen.rect(mx - 2, 14, 4, 1, c.eye);
        pen.rect(mx - 3, 15, 1, 1, c.eye);
        pen.rect(mx + 2, 15, 1, 1, c.eye);
    } else {
        pen.rect(mx - 2, 14, 4, 1, c.eye);
        if (look.mouth == Mouth::Smile || look.mouth == Mouth::Grin) {
            pen.rect(mx - 3, 13, 1, 1, c.eye);
            pen.rect(mx + 2, 13, 1, 1, c.eye);
        }
    }
}

}  // namespace xiaozhi::face
