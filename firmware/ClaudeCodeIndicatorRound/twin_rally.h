// Twin Rally ’68, face 09 in docs/display-styles-extended.html.
// Pure C++ like render.h. Paint directly into the sketch's RGB565 strip buffer.
#pragma once
#include "render.h"
#include "rally_ink.h"

namespace rally {
using ui::Activity;
using ui::Canvas;
using ui::RGB;
using ui::mix;

// The current tray sends Codex dollars left and percent used, but not its cap.
// Use the design's $800 scale only when both readings agree with it.
constexpr float CODEX_SCALE = 800;
constexpr float SPAN = 69 * 3.14159265f / 180;
constexpr float RADIUS = 107;
constexpr int OFFSET = 13;
constexpr int LAMP_Y = 59, HALO = 20;
constexpr int STRIP_H = 16;
constexpr int BULB_W = 2*(OFFSET+HALO), BULB_H = 2*HALO;
constexpr int BULB_X = (ui::SCREEN-BULB_W)/2, BULB_Y = LAMP_Y-HALO;
constexpr int BULB_PIXELS = BULB_W*BULB_H;
static_assert(BULB_PIXELS <= ui::SCREEN*STRIP_H, "Lamp blend must fit the strip buffer");

struct Dial {
  float left, target;   // fraction remaining; negative means no hand
  float dollars;        // full scale, or 0 for percentage graduations
};

inline Dial claudeDial(float spent, float limit, float allowed) {
  if (!(limit > 0 && limit <= ui::MAX_DOLLARS)) return {-1, -1, 0};
  return {ui::claudeLeft(spent, limit), ui::paceLeft(limit, allowed), limit};
}

inline Dial codexDial(float used, float dollars, float allowed) {
  float left = ui::codexLeft(used);
  // cused is rounded to a tenth of a percent; cleft is rounded to cents.
  bool usd = left >= 0 && dollars >= 0 && CODEX_SCALE > 0 &&
             fabsf(left * CODEX_SCALE - dollars) <= CODEX_SCALE * 0.0005f + 0.006f;
  return {usd ? ui::clamp01(dollars / CODEX_SCALE) : left,
          ui::codexPaceLeft(used, allowed), usd ? CODEX_SCALE : 0};
}

inline RGB rgb(uint32_t c) { return RGB{uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)}; }
inline void blend(uint16_t& pixel, RGB color, float coverage) {
  if (coverage > 0) pixel = ui::to565(coverage >= 1 ? color : mix(ui::from565(pixel), color, coverage));
}

// Clip before shading, especially on the small lamp-only refreshes. Coordinates
// passed to the shader are relative to the centre of the requested rectangle.
template<class Paint>
inline void patch(Canvas& cv, float cx, float cy, float rx, float ry, Paint paint) {
  int x0 = (int)(cx - rx), x1 = (int)(cx + rx + 1);
  int y0 = (int)(cy - ry), y1 = (int)(cy + ry + 1);
  if (x0 < cv.x0) x0 = cv.x0;
  if (y0 < cv.y0) y0 = cv.y0;
  if (x1 > cv.x0 + cv.w) x1 = cv.x0 + cv.w;
  if (y1 > cv.y0 + cv.h) y1 = cv.y0 + cv.h;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x)
      paint(cv.buf[(y - cv.y0) * cv.w + x - cv.x0], x + 0.5f - cx, y + 0.5f - cy);
}

inline RGB chrome(float x, float y) {
  static const uint32_t stops[] = {0xfff5dc, 0x756956, 0x322f28, 0xeee0b9, 0x605446};
  float t = ui::clamp01((45*x + 240*y) / (45*45 + 240*240)) * 4;
  int i = t >= 4 ? 3 : (int)t;
  return mix(rgb(stops[i]), rgb(stops[i+1]), t-i);
}

inline void bezel(Canvas& cv) {
  patch(cv, 120, 120, 120, 120, [](uint16_t& p, float x, float y) {
    float r = sqrtf(x*x + y*y);
    RGB color;
    if (r >= 113) {
      color = r < 115.5f ? rgb(0x201e1a) : r < 116.5f ? rgb(0xa1937d) : chrome(x+120,y+120);
    } else {
      // Offset paper highlight, fading to the darker edge of the bezel.
      float t = ui::clamp01((r - 24) / 91);
      float a = x + 6*(1-t), b = y + 25*(1-t);
      t = (sqrtf(a*a + b*b) - 24) / 91;
      color = t < .66f ? mix(rgb(0xf3d9b2),rgb(0xebcda2),t/.66f) :
              t < .94f ? mix(rgb(0xebcda2),rgb(0xdfbd90),(t-.66f)/.28f) :
                         mix(rgb(0xdfbd90),rgb(0xb18a62),(t-.94f)/.06f);
      if (fabsf(y) < 93) {
        if (fabsf(x) < 1) color = mix(color,rgb(0x885e3d),.27f);
        if (x > 0 && x < 2) color = mix(color,rgb(0xffefc7),.19f);
      }
      if (fabsf(x) >= r*cosf(SPAN)) {
        color = mix(color, rgb(0x30251c), 1.3f - fabsf(r-RADIUS));
        if (y > r*sinf(.75f*SPAN)) color = mix(color,rgb(0xb63c22),2.15f-fabsf(r-110));
      }
    }
    p = ui::to565(color);
  });
  for (int s = -1; s <= 1; s += 2) {
    patch(cv,120,120+102.0f*s,5,5,[s](uint16_t& p, float x, float y) {
      float r = sqrtf(x*x+y*y);
      blend(p,rgb(0x121414),4.7f-r);
      blend(p,mix(rgb(0xe1ddc6),rgb(0x353735),(y+3)/6),3.8f-r);
      if (r < 3) blend(p,rgb(0x262522),1.15f-fabsf(.85f*y+.52f*s*x));
    });
  }
}

// Use small coverage masks for the lettering, not a full-screen bitmap or font library.
inline void lettering(Canvas& cv, int x, int y, int src, int row, int width, RGB color) {
  for (int j = 0; j < 12; j++) {
    int dy = y+j-cv.y0;
    if (dy < 0 || dy >= cv.h) continue;
    for (int i = 0; i < width; i++) {
      int dx = x+i-cv.x0;
      if (dx < 0 || dx >= cv.w) continue;
      uint8_t pair = INK[row+j][(src+i)/2];
      int alpha = (src+i)%2 ? pair & 15 : pair >> 4;
      blend(cv.buf[dy*cv.w+dx],color,alpha/15.0f);
    }
  }
}

inline void scale(Canvas& cv, int s, float dollars) {
  for (int n=0; n<=32; n++) {
    float a = (1 - n/16.0f)*SPAN;
    float dx = s*cosf(a), dy = sinf(a);
    int len = n%8==0 ? 14 : n%4==0 ? 10 : 6;
    float w = n%8==0 ? 1.6f : n%4==0 ? 1.05f : .675f;
    float r = RADIUS - len*.5f;
    patch(cv,120+r*dx,120+r*dy,9,9,[=](uint16_t& p,float x,float y) {
      float across = w + .5f - fabsf(x*dy-y*dx);
      float along = (len+1)*.5f - fabsf(x*dx+y*dy);
      blend(p,rgb(n<4 ? 0xa4331a : 0x30251c),fminf(across,along));
    });
    if (n%8) continue;
    r = n==16 ? 75.f : n==0 || n==32 ? 81.f : 76.f;
    int y = (int)(120.5f + r*dy) - 7;
    if (y >= cv.y0+cv.h || y+12 <= cv.y0) continue;
    char label[12];
    if (dollars > 0) ui::formatDollars(label,dollars*(n/32.0f));
    else ui::formatPercent(label,100 - n*100/32.0f);
    int width = (int)strlen(label)*8 + (dollars>0 ? 0 : 6);
    int x = (int)(120.5f + r*dx) - width/2;
    for (char* c=label; *c; ++c) {
      // The atlas only contains digits, '$', '%' and 'k', not the unknown marker.
      if (*c!='$' && *c!='%' && *c!='k' && (*c<'0' || *c>'9')) continue;
      int start = *c=='$' ? 80 : *c=='%' ? 88 : *c=='k' ? 102 : 8*(*c-'0');
      int advance = *c=='%' ? 14 : 8;
      lettering(cv,x,y,start,0,advance,rgb(n ? 0x35261a : 0xa3321c));
      x += advance;
    }
  }
  lettering(cv,120+s*34-30,142,s<0 ? 0 : 60,12,60,rgb(0x8d633f));
}

inline void lamp(Canvas& cv, int s, Activity state, bool bright) {
  bool active = state != Activity::Idle, working = state == Activity::Working;
  bright = bright && active;
  float cx = 120.f+s*OFFSET;
  patch(cv,cx,LAMP_Y,HALO,HALO,[=](uint16_t& p, float x, float y) {
    float r = sqrtf(x*x + y*y);
    if (r >= HALO) return;
    blend(p,rgb(0x724c33),10.5f-sqrtf(x*x+(y-1)*(y-1)));
    if (r < 10.5f) blend(p,chrome(cx+x,LAMP_Y+y),10.5f-r);
    blend(p,rgb(0x2d271f),8.9f-r);
    if (bright) blend(p,rgb(working ? 0xffce80 : 0xff2b17),.54f*(1-r/HALO));
    if (r >= 7.8f) return;
    static const uint32_t lens[][3] = {
      {0x454039,0x252320,0x0f0d0b}, {0x94613a,0x58351e,0x251810}, {0xfffdf1,0xffe6b5,0xce782b},
      {0xa22f1c,0x66130c,0x340c08}, {0xffdc96,0xff2913,0x8d0905}
    };
    const uint32_t* colors = lens[active ? (working ? 1 : 3) + bright : 0];
    float a = x+1, b = y+2;
    float u = sqrtf(a*a+b*b)*2/7.3f;
    blend(p, u<1 ? mix(rgb(colors[0]),rgb(colors[1]),u) : mix(rgb(colors[1]),rgb(colors[2]),u-1),7.8f-r);
    if (y < 0 && x > 1.3f*y && x < -.21f*y)
      blend(p,ui::WHITE,(bright ? .73f : .33f)*ui::clamp01(1.125f-fabsf(r-5.3f)));
  });
}

inline void hand(Canvas& cv, int s, float fraction, bool target) {
  if (fraction < 0) return;
  // Aim at the tick on the bezel, not at an angle around the offset hub.
  float a = (1-2*fraction)*SPAN;
  float dx = s*(RADIUS*cosf(a)-OFFSET), dy = RADIUS*sinf(a);
  float length = sqrtf(dx*dx+dy*dy);
  float ux = dx/length, uy = dy/length;
  patch(cv,120+s*OFFSET+dx/2,120+dy/2,fabsf(dx)/2+15,fabsf(dy)/2+15,
        [=](uint16_t& p,float x,float y) {
    float u = x*ux+y*uy+length/2, v = s*(y*ux-x*uy);
    if (target) {
      if (u < -10 || u > length+1) return;
      float w = u < length-5 ? .8f : (length+1-u)*.3833f;
      blend(p,rgb(0x100e0b),w+.5f-fabsf(v));
    } else {
      float tip = length-4;
      if (u < -11 || u > tip) return;
      float f = ui::clamp01((u-10)/(tip-10));
      float w = 3.3f - 2.1f*f;
      blend(p,rgb(0x492c26),.45f*ui::clamp01((w+2-fabsf(v-2*s*ux))*.5f));
      blend(p,rgb(0xa10e0c),w+.5f-fabsf(v));
      if (u < tip-1 && u >= -10) blend(p,rgb(0xfa1611),3.25f-1.85f*f-fabsf(v));
      if (u > 11 && u < tip-5) blend(p,rgb(0xff8272),.8f-fabsf(v+2-1.3f*f));
    }
  });
}

inline void hub(Canvas& cv, int s) {
  patch(cv,120.f+s*OFFSET,120,11,13,[s](uint16_t& p,float x,float y) {
    float r = sqrtf(x*x+y*y);
    blend(p,rgb(0x4e3929),.67f*ui::clamp01(10.5f-sqrtf(x*x+(y-1.6f)*(y-1.6f))));
    blend(p,rgb(0x201e1a),10.1f-r);
    RGB metal = y < -2.7f ? mix(rgb(0xfff7e2),rgb(0x87755d),(y+8)/5.3f) :
                y < 2.7f ? mix(rgb(0x87755d),rgb(0xc7b28d),(y+2.7f)/5.4f) :
                           mix(rgb(0xc7b28d),rgb(0x67543a),(y-2.7f)/5.3f);
    blend(p,metal,8.3f-r);
    blend(p,rgb(0x282421),5.3f-r);
    blend(p,rgb(0x3b3730),3.2f-sqrtf((x+s)*(x+s)+(y+1)*(y+1)));
  });
}

// Each 100 ms transition follows a smoothstep curve sampled every 20 ms.
// The two plateaus require no display traffic.
inline int bulbLevel(uint32_t now) {
  static const int ramp[] = {0, 27, 90, 166, 229, 256};
  int phase = now % 1100;
  if (phase < 560) return 256;
  if (phase < 660) return ramp[5 - (phase-560)/20];
  if (phase < 1000) return 0;
  return ramp[(phase-1000)/20];
}

// Interpolate the three RGB565 channels in place without float conversions.
inline uint16_t fadePixel(uint16_t a, uint16_t b, int level) {
  if (a == b) return a;
  auto channel = [=](int shift, int mask) {
    int lo = (a >> shift) & mask, hi = (b >> shift) & mask;
    return ((lo*(256-level) + hi*level + 128) >> 8) << shift;
  };
  return uint16_t(channel(11,31) | channel(5,63) | channel(0,31));
}

// Cache the complete image under both overlapping halos, including any hands
// passing above them. Repaint only when a dial or activity actually changes.
class Display {
  uint16_t dim[BULB_PIXELS], lit[BULB_PIXELS];
  Dial previous[2] = {};
  Activity states[2] = {};
  int lastLevel = -1;
  char lastStatus[24] = {};

  void paint(Canvas& cv, bool bright) const {
    bezel(cv);
    for (int i=0; i<2; ++i) {
      int s = i ? 1 : -1;
      scale(cv,s,previous[i].dollars);
      lamp(cv,s,states[i],bright);
      hand(cv,s,previous[i].left,false);
      hand(cv,s,previous[i].target,true);
      hub(cv,s);
    }
  }

  // Keep the lamp rectangle out of the strip pass, even on a budget refresh.
  void region(ui::Sink& sink, uint16_t* strip, int x, int top, int width, int bottom) const {
    for (int y=top; y<bottom; y+=STRIP_H) {
      int h = bottom-y < STRIP_H ? bottom-y : STRIP_H;
      Canvas cv{x,y,width,h,strip};
      paint(cv,false);
      if (*lastStatus && y<183 && y+h>170) {
        int w = ui::textWidth(lastStatus,1), left = (ui::SCREEN-w)/2-x;
        cv.rect(left-4,170-y,w+8,13,ui::to565(rgb(0x30251c)));
        ui::drawText(cv,lastStatus,left,173-y,1,ui::to565(rgb(0xffefd4)));
      }
      cv.push(sink);
    }
  }

public:
  void draw(ui::Sink& sink, uint16_t* strip, Dial claude, Dial codex,
            Activity left, Activity right, uint32_t now, const char* status) {
    const Dial d[] = {claude,codex};
    bool changed = lastLevel < 0;
    for (int i=0; i<2; ++i)
      changed |= d[i].left!=previous[i].left || d[i].target!=previous[i].target || d[i].dollars!=previous[i].dollars;
    bool rebuild = changed || states[0]!=left || states[1]!=right;
    bool idle = left==Activity::Idle && right==Activity::Idle;
    int level = idle ? 0 : bulbLevel(now);
    if (rebuild) {
      previous[0]=claude; previous[1]=codex;
      states[0]=left; states[1]=right;
      Canvas bulbs{BULB_X,BULB_Y,BULB_W,BULB_H,dim};
      paint(bulbs,false);
      if (!idle) {
        bulbs.buf = lit;
        paint(bulbs,true);
      }
    }
    if (changed || strcmp(lastStatus,status)!=0) {
      strncpy(lastStatus,status,sizeof lastStatus-1);
      region(sink,strip,0,0,ui::SCREEN,BULB_Y);
      region(sink,strip,0,BULB_Y,BULB_X,BULB_Y+BULB_H);
      region(sink,strip,BULB_X+BULB_W,BULB_Y,BULB_X,BULB_Y+BULB_H);
      region(sink,strip,0,BULB_Y+BULB_H,ui::SCREEN,ui::SCREEN);
    }
    if (!rebuild && level==lastLevel) return;
    const uint16_t* pixels = level ? lit : dim;
    if (level > 0 && level < 256) {
      for (int i=0; i<BULB_PIXELS; ++i) strip[i] = fadePixel(dim[i],lit[i],level);
      pixels = strip;
    }
    sink.blit(BULB_X,BULB_Y,pixels,BULB_W,BULB_H);
    lastLevel = level;
  }
};
}  // namespace rally
