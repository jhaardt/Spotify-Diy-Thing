#ifndef SCREENSAVER_H
#define SCREENSAVER_H

#include <TFT_eSPI.h>
#include <math.h>
#include <utility>

#ifndef SCREENSAVER_STATS
#define SCREENSAVER_STATS 0 // 1: log fps / frame time to Serial
#endif
#ifndef SCREENSAVER_BENCHMARK
#define SCREENSAVER_BENCHMARK 0 // 1 (with STATS): toggle anti-aliasing every 10 s
#endif

// ----------------------------------------------------------------------------
// Pause screensaver (CYD)
//
// White and grey triangles drift, spin and slowly grow on a black screen. The
// corners of nearby triangles are joined by a faint web of lines that brightens
// as they get closer. Each triangle lives for a while: it fades in small, grows,
// then shrinks away and respawns somewhere else.
//
// The frame is drawn in horizontal bands through one small sprite (320 x 20 =
// 12.5 KB, smaller if memory is tight) and pushed band by band, so there is no
// flicker and no need for a 150 KB full-screen buffer. A full-screen push
// takes ~31 ms (the panel's SPI runs at 40 MHz), so each band only sends the
// columns that have content now or had it last frame; empty areas are skipped.
//
// Edges are anti-aliased: links and triangle edges are drawn as Xiaolin Wu
// lines at sub-pixel positions, blended into what is already in the band.
// They are clipped to the band rows, so each line is rasterised only once per
// frame in total (TFT_eSPI's drawWedgeLine rescans the whole line per band).
//
// Don't add SPI DMA here: it gained only ~3 fps, made the stalls during
// Spotify polls longer and coincided with spontaneous resets on hardware.
// ----------------------------------------------------------------------------

class Screensaver
{
public:
  explicit Screensaver(TFT_eSPI &display) : tft(display), band(&display) {}

  void begin(int width, int height)
  {
    screenW = width;
    screenH = height;
    tft.fillScreen(TFT_BLACK);

    for (int b = 0; b < MAX_BANDS; b++)
    {
      prevLeft[b] = 0;
      prevRight[b] = -1; // screen was just cleared
    }

    // Short bands keep the pushed spans tight (see render)
    const int bandHeights[] = {20, 10};
    for (int bh : bandHeights)
    {
      if (band.createSprite(screenW, bh) != nullptr)
      {
        bandHeight = bh;
        break;
      }
    }
    if (!band.created())
    {
      // Plain black screen is still a screensaver
      Serial.println("Screensaver: no memory for frame buffer");
    }

    for (int i = 0; i < SHAPE_COUNT; i++)
    {
      spawn(shapes[i], true);
    }
    lastFrameAt = millis();
  }

  void end()
  {
    if (band.created())
    {
      band.deleteSprite();
    }
  }

  // Call often; draws a new frame when one is due.
  void update()
  {
    unsigned long now = millis();
    unsigned long elapsed = now - lastFrameAt;
    if (elapsed < FRAME_INTERVAL_MS || !band.created())
    {
      return;
    }
    lastFrameAt = now;

    // After a hitch (e.g. a slow frame) carry on from where the shapes were
    // instead of jumping ahead: a short hold is far less visible than a skip.
    float dt = min(elapsed, MAX_FRAME_STEP_MS) / 1000.0f;
#if SCREENSAVER_STATS
    unsigned long frameStart = micros();
#endif
    advance(dt);
    buildLinks();
    render();
#if SCREENSAVER_STATS
    logFrame(micros() - frameStart);
#endif
  }

  bool antialias = true;

private:
  static const int SHAPE_COUNT = 14;
  static const int MAX_LINKS = SHAPE_COUNT * (SHAPE_COUNT - 1) / 2;
  static const unsigned long FRAME_INTERVAL_MS = 33;
  static const unsigned long MAX_FRAME_STEP_MS = 50;
  static constexpr float LINK_DISTANCE = 210.0f; // long, spidery web between distant shapes

  struct Shape
  {
    float x, y, vx, vy;
    float angle, spin; // radians, radians per second
    float maxSize;     // circumradius when fully grown
    // Irregular outline: each corner sits at its own angle and distance from
    // the centre, fixed for the shape's life
    float cornerAngle[3];
    float cornerRadius[3];
    float age, life;   // seconds
    uint8_t shade;     // grey level when fully visible
    bool filled;

    // Derived each frame
    float fade; // 0..1 brightness envelope
    float fx[3], fy[3]; // corners, sub-pixel
    int16_t px[3], py[3]; // corners, rounded
    int16_t top, bottom, left, right;
  };

  struct Link
  {
    float fx0, fy0, fx1, fy1;
    int16_t x0, y0, x1, y1;
    int16_t top, bottom;
    uint16_t color;
  };

  TFT_eSPI &tft;
  TFT_eSprite band;
  int bandHeight = 0;
  int screenW = 320;
  int screenH = 240;
  unsigned long lastFrameAt = 0;

  Shape shapes[SHAPE_COUNT];
  Link links[MAX_LINKS];
  int linkCount = 0;

  // Columns pushed per band last frame (prevRight < 0: band was all black)
  static const int MAX_BANDS = 240 / 10 + 1;
  int16_t prevLeft[MAX_BANDS];
  int16_t prevRight[MAX_BANDS];

  static float randomRange(float lo, float hi)
  {
    return lo + (hi - lo) * (random(10000) / 10000.0f);
  }

  static uint16_t grey(int level)
  {
    level = constrain(level, 0, 255);
    return ((level & 0xF8) << 8) | ((level & 0xFC) << 3) | (level >> 3);
  }

  void spawn(Shape &s, bool initial)
  {
    s.x = randomRange(0, screenW);
    s.y = randomRange(0, screenH);
    float heading = randomRange(0, 2 * PI);
    // Speeds spread from a slow drift (2 px/s) to brisk (24 px/s), skewed so
    // most are calm and a few move faster; fast ones also spin faster.
    float r = randomRange(0, 1);
    float pace = r * r;
    float speed = 2 + 22 * pace;
    s.vx = cosf(heading) * speed;
    s.vy = sinf(heading) * speed;
    s.angle = randomRange(0, 2 * PI);
    s.spin = (0.06f + 0.55f * pace + randomRange(0, 0.12f)) * (random(2) ? 1 : -1);
    s.maxSize = randomRange(14, 60);
    s.life = randomRange(18, 40);
    // Stagger the first batch so they don't all grow in lockstep
    s.age = initial ? randomRange(0, s.life * 0.8f) : 0;

    static const uint8_t shades[] = {245, 210, 165, 120};
    s.shade = shades[random(sizeof(shades))];
    s.filled = random(100) < 45;

    // Corners roughly 120 degrees apart (+-40), at 45-100 % of the radius:
    // never degenerate, but no two triangles alike
    for (int k = 0; k < 3; k++)
    {
      s.cornerAngle[k] = k * (2 * PI / 3) + randomRange(-0.7f, 0.7f);
      s.cornerRadius[k] = randomRange(0.45f, 1.0f);
    }
  }

  void advance(float dt)
  {
    for (int i = 0; i < SHAPE_COUNT; i++)
    {
      Shape &s = shapes[i];
      s.age += dt;
      if (s.age >= s.life)
      {
        spawn(s, false);
      }

      s.x += s.vx * dt;
      s.y += s.vy * dt;
      s.angle += s.spin * dt;

      // Bounce off the edges so the web never jumps across the screen
      if ((s.x < 0 && s.vx < 0) || (s.x > screenW && s.vx > 0))
        s.vx = -s.vx;
      if ((s.y < 0 && s.vy < 0) || (s.y > screenH && s.vy > 0))
        s.vy = -s.vy;

      // Life cycle: fade in, grow (ease out) for most of the life, then
      // shrink and fade away during the last part.
      float t = s.age / s.life;
      float grow = min(t / 0.85f, 1.0f);
      grow = 1 - (1 - grow) * (1 - grow);
      float size = s.maxSize * (0.15f + 0.85f * grow);
      float fadeIn = min(t / 0.1f, 1.0f);
      float fadeOut = t > 0.88f ? (1 - t) / 0.12f : 1.0f;
      s.fade = min(fadeIn, fadeOut);
      size *= fadeOut;

      s.top = INT16_MAX;
      s.bottom = INT16_MIN;
      s.left = INT16_MAX;
      s.right = INT16_MIN;
      for (int k = 0; k < 3; k++)
      {
        float a = s.angle + s.cornerAngle[k];
        float r = size * s.cornerRadius[k];
        s.fx[k] = s.x + r * cosf(a);
        s.fy[k] = s.y + r * sinf(a);
        s.px[k] = (int16_t)lroundf(s.fx[k]);
        s.py[k] = (int16_t)lroundf(s.fy[k]);
        s.top = min(s.top, s.py[k]);
        s.bottom = max(s.bottom, s.py[k]);
        s.left = min(s.left, s.px[k]);
        s.right = max(s.right, s.px[k]);
      }
      // Anti-aliased edges reach one pixel past the rounded corners
      s.top--;
      s.bottom++;
    }
  }

  static int nearestCorner(const Shape &s, float x, float y)
  {
    int best = 0;
    float bestD = 1e9f;
    for (int k = 0; k < 3; k++)
    {
      float dx = s.px[k] - x;
      float dy = s.py[k] - y;
      float d = dx * dx + dy * dy;
      if (d < bestD)
      {
        bestD = d;
        best = k;
      }
    }
    return best;
  }

  // Joins the closest corners of every pair of nearby triangles. Lines get
  // brighter the closer the triangles are and fade with them.
  void buildLinks()
  {
    linkCount = 0;
    for (int i = 0; i < SHAPE_COUNT; i++)
    {
      const Shape &a = shapes[i];
      for (int j = i + 1; j < SHAPE_COUNT; j++)
      {
        const Shape &b = shapes[j];
        float dx = a.x - b.x;
        float dy = a.y - b.y;
        float d2 = dx * dx + dy * dy;
        if (d2 >= LINK_DISTANCE * LINK_DISTANCE)
        {
          continue;
        }

        float strength = (1 - sqrtf(d2) / LINK_DISTANCE) * min(a.fade, b.fade);
        int level = (int)(150 * strength);
        if (level < 18)
        {
          continue;
        }

        int ca = nearestCorner(a, b.x, b.y);
        int cb = nearestCorner(b, a.x, a.y);
        Link &l = links[linkCount++];
        l.fx0 = a.fx[ca];
        l.fy0 = a.fy[ca];
        l.fx1 = b.fx[cb];
        l.fy1 = b.fy[cb];
        l.x0 = a.px[ca];
        l.y0 = a.py[ca];
        l.x1 = b.px[cb];
        l.y1 = b.py[cb];
        l.top = min(l.y0, l.y1) - 1;
        l.bottom = max(l.y0, l.y1) + 1;
        l.color = grey(level);
      }
    }
  }

  void drawBand(TFT_eSprite &band, int top)
  {
    int bottom = top + bandHeight - 1;
    band.fillSprite(TFT_BLACK);
    bandPixels = (uint16_t *)band.getPointer();

    // Web behind the triangles
    for (int i = 0; i < linkCount; i++)
    {
      const Link &l = links[i];
      if (l.bottom < top || l.top > bottom)
        continue;
      if (antialias)
        drawSmoothLine(l.fx0, l.fy0, l.fx1, l.fy1, l.color, top);
      else
        band.drawLine(l.x0, l.y0 - top, l.x1, l.y1 - top, l.color);
    }

    for (int i = 0; i < SHAPE_COUNT; i++)
    {
      const Shape &s = shapes[i];
      if (s.fade <= 0 || s.bottom < top || s.top > bottom)
        continue;

      uint16_t color = grey((int)(s.shade * s.fade));
      if (antialias)
      {
        // Filled: solid interior, then the smooth edges over its border
        if (s.filled)
          band.fillTriangle(s.px[0], s.py[0] - top, s.px[1], s.py[1] - top, s.px[2], s.py[2] - top, color);
        for (int k = 0; k < 3; k++)
        {
          int n = (k + 1) % 3;
          drawSmoothLine(s.fx[k], s.fy[k], s.fx[n], s.fy[n], color, top);
        }
      }
      else if (s.filled)
        band.fillTriangle(s.px[0], s.py[0] - top, s.px[1], s.py[1] - top, s.px[2], s.py[2] - top, color);
      else
        band.drawTriangle(s.px[0], s.py[0] - top, s.px[1], s.py[1] - top, s.px[2], s.py[2] - top, color);
    }
  }

  // Blends color into the band pixel at x, row (band coordinates). Works on
  // the sprite buffer directly: readPixel/drawPixel per pixel cost ~8 ms a
  // frame. 16-bit sprites store colours byte-swapped.
  uint16_t *bandPixels = nullptr;

  inline void blendPixel(int x, int row, uint16_t color, int alpha)
  {
    if (alpha <= 0 || x < 0 || x >= screenW || row < 0 || row >= bandHeight)
      return;
    uint16_t &pixel = bandPixels[row * screenW + x];
    if (alpha < 255)
    {
      uint16_t bg = (pixel >> 8) | (pixel << 8);
      // Per channel: bg + (fg - bg) * alpha, alpha scaled to 0..32
      int a = (alpha + 4) >> 3;
      int r = ((bg >> 11) * (32 - a) + (color >> 11) * a) >> 5;
      int g = (((bg >> 5) & 0x3F) * (32 - a) + ((color >> 5) & 0x3F) * a) >> 5;
      int b = ((bg & 0x1F) * (32 - a) + (color & 0x1F) * a) >> 5;
      color = (r << 11) | (g << 5) | b;
    }
    pixel = (color >> 8) | (color << 8);
  }

  // Xiaolin Wu line in screen coordinates, only the rows of the band at top.
  // Each step along the major axis lights the two pixels straddling the line,
  // weighted by how close the line passes to each.
  void drawSmoothLine(float x0, float y0, float x1, float y1, uint16_t color, int top)
  {
    int bandBottom = top + bandHeight - 1;
    float dx = x1 - x0;
    float dy = y1 - y0;
    if (fabsf(dy) > fabsf(dx))
    {
      if (y0 > y1)
      {
        std::swap(x0, x1);
        std::swap(y0, y1);
      }
      float gradient = dx / dy;
      int yStart = max((int)lroundf(y0), top);
      int yEnd = min((int)lroundf(y1), bandBottom);
      for (int y = yStart; y <= yEnd; y++)
      {
        float x = x0 + (y - y0) * gradient;
        int xi = (int)floorf(x);
        int a = (int)((x - xi) * 255.0f);
        blendPixel(xi, y - top, color, 255 - a);
        blendPixel(xi + 1, y - top, color, a);
      }
      return;
    }

    if (fabsf(dx) < 0.01f)
      return; // a point
    if (x0 > x1)
    {
      std::swap(x0, x1);
      std::swap(y0, y1);
    }
    float gradient = dy / dx;
    int xStart = max((int)lroundf(x0), 0);
    int xEnd = min((int)lroundf(x1), screenW - 1);
    if (fabsf(gradient) > 0.0001f)
    {
      // Only the columns where the line is within the band rows
      float xa = x0 + (top - 1 - y0) / gradient;
      float xb = x0 + (bandBottom + 1 - y0) / gradient;
      if (xa > xb)
        std::swap(xa, xb);
      xStart = max(xStart, (int)floorf(xa));
      xEnd = min(xEnd, (int)ceilf(xb));
    }
    else if (y0 < top - 1 || y0 > bandBottom + 1)
    {
      return;
    }
    for (int x = xStart; x <= xEnd; x++)
    {
      float y = y0 + (x - x0) * gradient;
      int yi = (int)floorf(y);
      int a = (int)((y - yi) * 255.0f);
      blendPixel(x, yi - top, color, 255 - a);
      blendPixel(x, yi + 1 - top, color, a);
    }
  }

#if SCREENSAVER_STATS
  // Serial log of frame cost every few seconds. In benchmark mode anti-aliasing
  // is toggled every period so both can be compared on the same scene.
  unsigned long statsSince = 0;
  unsigned long statsFrames = 0;
  unsigned long statsTotalUs = 0;
  unsigned long statsMaxUs = 0;

  void logFrame(unsigned long us)
  {
    if (statsSince == 0)
      statsSince = millis();
    statsFrames++;
    statsTotalUs += us;
    statsMaxUs = max(statsMaxUs, us);
    unsigned long period = millis() - statsSince;
    if (period < 10000)
      return;
    Serial.printf("Screensaver AA=%d: %.1f fps, frame avg %.1f ms, max %.1f ms, links %d, heap %u\n",
                  antialias ? 1 : 0, statsFrames * 1000.0f / period, statsTotalUs / 1000.0f / statsFrames,
                  statsMaxUs / 1000.0f, linkCount, (unsigned)ESP.getFreeHeap());
    statsSince = millis();
    statsFrames = 0;
    statsTotalUs = 0;
    statsMaxUs = 0;
#if SCREENSAVER_BENCHMARK
    antialias = !antialias;
#endif
  }
#endif

  // Horizontal extent of everything drawn in rows top..bottom this frame.
  // Returns false if the band is empty. Links are clipped to the band so a
  // long diagonal only widens the bands it actually crosses.
  bool bandSpan(int top, int bottom, int &left, int &right)
  {
    float lo = 1e9f;
    float hi = -1e9f;
    for (int i = 0; i < linkCount; i++)
    {
      const Link &l = links[i];
      if (l.bottom < top || l.top > bottom)
        continue;
      float xa, xb;
      if (l.y0 == l.y1)
      {
        xa = l.x0;
        xb = l.x1;
      }
      else
      {
        float slope = (float)(l.x1 - l.x0) / (float)(l.y1 - l.y0);
        xa = l.x0 + slope * (max((int)l.top, top) - l.y0);
        xb = l.x0 + slope * (min((int)l.bottom, bottom) - l.y0);
      }
      lo = min(lo, min(xa, xb));
      hi = max(hi, max(xa, xb));
    }
    for (int i = 0; i < SHAPE_COUNT; i++)
    {
      const Shape &s = shapes[i];
      if (s.fade <= 0 || s.bottom < top || s.top > bottom)
        continue;
      lo = min(lo, (float)s.left);
      hi = max(hi, (float)s.right);
    }
    if (hi < lo)
      return false;
    // Margin for line rasterisation and rounding
    left = max(0, (int)floorf(lo) - 2);
    right = min(screenW - 1, (int)ceilf(hi) + 2);
    return left <= right;
  }

  // Only the part of each band that has content now or had it last frame is
  // sent to the panel (the rest is black on both and already black on screen).
  // SPI is the bottleneck, so this is where the frame time goes down.
  void render()
  {
    tft.startWrite(); // keep the bus for the whole frame instead of per push
    int b = 0;
    for (int top = 0; top < screenH; top += bandHeight, b++)
    {
      int bottom = min(top + bandHeight, screenH) - 1;
      int left, right;
      bool hasContent = bandSpan(top, bottom, left, right);

      int pushLeft = hasContent ? left : INT16_MAX;
      int pushRight = hasContent ? right : -1;
      if (prevRight[b] >= 0)
      {
        pushLeft = min(pushLeft, (int)prevLeft[b]);
        pushRight = max(pushRight, (int)prevRight[b]);
      }
      prevLeft[b] = hasContent ? left : 0;
      prevRight[b] = hasContent ? right : -1;

      if (pushRight < pushLeft)
        continue; // black now and before

      if (hasContent)
        drawBand(band, top);
      else
        band.fillSprite(TFT_BLACK); // only erasing last frame's content
      band.pushSprite(pushLeft, top, pushLeft, 0, pushRight - pushLeft + 1, bottom - top + 1);
    }
    tft.endWrite();
  }
};

#endif
