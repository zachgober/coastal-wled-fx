/*
 * Coastal FX - custom WLED effects for the house
 * Target: WLED 16.0.1, classic ESP32, SK6812 RGBW pixels
 *
 * Effects (they show up in the WLED effect list, Home Assistant and the Home app):
 * Direction: everything that travels moves from the segment's first pixel toward its last, like
 * WLED's own chases. To make a strip run the other way, tick "Reversed" for its output in
 * LED Preferences (or the segment's reverse button).
 *   Holiday Bulbs    - alternating bulbs in colors 1/2/3 that chase or swap
 *   Holiday Twinkle  - alternating bulbs with warm-white sparkles
 *   Candy Cane       - moving stripes in colors 1/2
 *   Retro C9         - classic multi-color C9 bulbs with a gentle flicker
 *   Fireworks Burst  - bursts that expand and fade in colors 1/2/3
 *   Ocean Swell      - rolling blue/teal waves with white-chip whitecaps
 *   Lightning Storm  - dim storm clouds with real-looking multi-flash strikes
 *   Sunrise          - slow dawn (or dusk) fade over 1-64 minutes
 *   Boom Fireworks   - sound reactive: real bangs launch bursts (mic)
 *   Pool Shimmer     - sunlight-through-water caustics
 *   Northern Lights  - aurora curtains over a night sky
 *   Las Vegas (231-236):
 *   Vegas Marquee    - casino-sign bulb chaser with a sign's routines (chase, blink, fill, flash)
 *   Neon Sign        - neon tubes that buzz, stutter on, animate and sometimes flicker
 *   Jackpot          - slot machine reels spinning and stopping; three of a kind pays out in gold
 *   Roulette         - a ball racing around a red/black wheel, dropping and settling in a pocket
 *   Dancing Fountains- a fountain show with choreographed jets (or dancing to the mic)
 *   Showgirl Sparkle - pink, gold and violet plumes with glittering sequins
 *   Candy Land (237) - candy colors and white frosting: Candy Path, Gumdrop Pop, Lollipop Swirl
 *   UCF Knights (238)- black and gold game day that moves to sound (mic): Charge On, Bounce House, Crowd Roar
 *   Autumn Harvest (239) - fall colors: Falling Leaves, Turning Leaves, Harvest Bulbs
 *   Star Wars (240)  - Lightsaber Duel, Blaster Fight, Hyperspace, Twin Suns
 *   Psychedelic (241) - trippy and mellow: Lava Lamp, Oil Slick, Black Light, Melt
 *   Underwater (242) - under the sea: Sunlit Shallows, Coral Reef, Jellyfish, Deep Sea (made for FCOB strips)
 *   Christmas Eve (243) - Santa's Sleigh, Let It Snow, Jingle Bells, Silent Night
 *   New Year's Eve (244) - Ball Drop, Champagne, Fireworks, Tonight (counts down to the real midnight)
 *
 * Roofline link: a segment named "Roofline" over strips that run on from each other makes them one
 * strip whenever they're all on with the same look (see "Roofline link" at the end).
 *
 * Strips in step: every strip (segment) running the same effect at the same Speed keeps the
 * same timing, however far apart they were switched on: the clocks, tours, routines, game rounds
 * and lightning strikes are shared (see "strips in step" below). Each strip still draws its own
 * stars, leaves, duels and positions. Boards with this firmware keep one house clock over the
 * network (UDP 21330), so strips on different boards are in step too (see "house clock").
 *
 * Colors: effects that use color slots fall back to sensible defaults if a slot is black,
 * so "Holiday Bulbs" is red/green out of the box and Ocean Swell is blue/teal.
 * Warm white comes from the dedicated W chip. Set White management to "Dual" (not "Accurate")
 * in LED Preferences, or WLED overwrites the W values these effects send.
 *
 * Effect IDs: registered in order starting at 220 (first free id in WLED 16.0.1),
 * so presets can refer to them by number. The Info page lists the actual ids.
 */

#include "wled.h"

namespace {

// ---------------------------------------------------------------- helpers

constexpr uint32_t WARM   = RGBW32(0, 0, 0, 255);     // pure W chip
constexpr uint32_t C_RED  = RGBW32(255, 0, 0, 0);
constexpr uint32_t C_GRN  = RGBW32(0, 200, 0, 0);

// a*b/256 (FastLED scale8)
inline uint8_t sc8(uint8_t a, uint8_t b) { return ((uint16_t)a * (b + 1)) >> 8; }

inline void staticFallback() { SEGMENT.fill(SEGCOLOR(0)); }

// Collect the user's color slots. Black slots are skipped; if none are set, use defaults.
// Returns how many colors were written to out[] (1..3).
uint8_t slotColors(uint32_t out[3], uint32_t d0, uint32_t d1, uint32_t d2 = 0) {
  uint8_t n = 0;
  for (uint8_t s = 0; s < 3; s++) {
    uint32_t c = SEGCOLOR(s);
    if (c) out[n++] = c;
  }
  if (n >= 2) return n;
  // only color 1 set (WLED's default secondary is black): pair it with the default second color
  if (n == 1) { out[1] = (out[0] == d0) ? d1 : d0; return 2; }
  out[0] = d0; out[1] = d1; n = 2;
  if (d2) out[n++] = d2;
  return n;
}

// pixels per bulb from a 0-255 slider: 1..8
inline uint8_t bulbSize(uint8_t v) { return 1 + (v >> 5); }

// ---------------------------------------------------------------- strips in step
// WLED runs each segment (strip) on its own, so an effect's own clock, the start of a routine
// (a look, a show, a game round) and its pauses used to count from when that strip got the
// effect. Two strips set a few seconds apart (one group, then the other; or one after the other
// from Home Assistant) then stayed that far apart for good: the Hyperspace jump, the marquee
// chase, the reels... happened at different moments on each.
// Now every strip running the same effect at the same Speed shares one timeline:
//   fxClock()  the effect's own Speed-scaled clock
//   fxMark()   when a routine started; a strip that starts it while another strip is running it
//              picks up the same start, so it joins mid-way instead of starting its own
//   fxRound()  rounds that start together (a spin, a game, a lightning strike)
// A strip on its own carries on from its own time, so nothing jumps when it's the only one.
// What each strip draws can still differ (its own stars, leaves, duel, positions); the timing
// is what's shared. The timelines are shared between boards too (see "house clock" below).
enum : uint8_t {   // effect numbers for the shared timeline (not the WLED ids)
  SX_STORM, SX_SUNRISE, SX_MARQUEE, SX_NEON, SX_JACKPOT, SX_ROULETTE, SX_CANDY, SX_AUTUMN, SX_STARWARS, SX_TRIP, SX_SEA, SX_XMAS, SX_NYE
};
// Keys: a routine's key is its look number. Below 128 the routine's start is in house time
// (strip.now); a routine timed on its effect's own clock uses 128 + its look.
enum : uint8_t { SK_OWN_CLOCK = 128, SK_CLOCK = 250, SK_ROUND = 251, SK_CHAIN = 252 };

struct FxSync { uint32_t at, seen, lastNow, born; float rem, rate, adj; uint8_t fx, key, speed, used; };
static FxSync fxSyncs[16];
constexpr uint32_t SYNC_LIVE_MS = 600;                // a strip that ran in the last 0.6 s is still running
constexpr int32_t ROUND_SAME_MS = 1500;               // rounds two boards started this close together are one round
static bool fxDirty = false;                          // a timeline just started here: tell the other boards now

inline bool fxLive(const FxSync &s) { return s.used && strip.now - s.seen <= SYNC_LIVE_MS; }
// `at` counts in house time (so it moves when the house clock jumps)
inline bool fxHouseTime(uint8_t key) { return key < SK_OWN_CLOCK || key == SK_ROUND || key == SK_CHAIN; }
bool fxJoin(FxSync &s);                               // below: take another board's timeline for it, if one is running it

// the slot for (effect, key, speed); `fresh` says it was just made (or taken over)
FxSync *fxSlot(uint8_t fx, uint8_t key, uint8_t speed, bool &fresh) {
  fresh = false;
  FxSync *spare = nullptr;
  for (auto &s : fxSyncs) {
    if (s.used && s.fx == fx && s.key == key && s.speed == speed) return &s;
    if (!s.used) { if (!spare || spare->used) spare = &s; }
    else if (strip.now - s.seen > 5000 && (!spare || (spare->used && s.seen < spare->seen))) spare = &s;
  }
  if (!spare) return nullptr;                          // all in use: the strip keeps its own time
  spare->used = 1; spare->fx = fx; spare->key = key; spare->speed = speed;
  spare->at = 0; spare->rem = 0; spare->rate = 0; spare->adj = 0;
  spare->lastNow = strip.now; spare->seen = strip.now; spare->born = strip.now;
  fresh = true;
  return spare;
}

// An effect's own clock in whole ms of effect time: moved on by this frame at the effect's speed
// (sp 1 = real time), carrying the fraction in `rem` so it stays exact. A frame counts at most 0.2 s:
// after a pause the effect carries on instead of catching up. Returns the frame's real seconds.
float fxStep(uint32_t now, uint32_t &last, uint32_t &own, float &rem, float sp) {
  float dt = (now - last) / 1000.0f;
  last = now;
  if (dt > 0.2f) dt = 0.2f;
  const float adv = dt * sp * 1000.0f + rem;
  own += (uint32_t)adv;
  rem = adv - (uint32_t)adv;
  return dt;
}

// The effect's clock (ms of effect time), shared by every strip running it at this Speed.
// rate = effect ms per real ms; `mine` is this strip's own clock, used when no other strip is running.
uint32_t fxClock(uint8_t fx, uint8_t speed, float rate, uint32_t mine) {
  bool fresh;
  FxSync *s = fxSlot(fx, SK_CLOCK, speed, fresh);
  if (!s) return mine;
  const uint32_t now = strip.now;
  s->rate = rate;
  if (fresh || !fxLive(*s)) {
    s->at = mine; s->rem = 0; s->adj = 0; s->lastNow = now; s->born = now;
    fxJoin(*s); fxDirty = true;                        // another board running it: pick up its clock
  } else if (now != s->lastNow) {                      // advance once a frame, whichever strip comes first
    uint32_t d = now - s->lastNow;
    if ((int32_t)d < 0) d = 0;                         // the house clock stepped back
    if (d > 200) d = 200;                              // paused: don't catch up
    float adv = d * rate + s->rem;
    if (s->adj != 0) {                                 // easing onto another board's clock: up to 1.5x / 0.5x
      const float c = constrain(s->adj, -0.5f * adv, 0.5f * adv);
      adv += c; s->adj -= c;
    }
    s->at += (uint32_t)adv; s->rem = adv - (uint32_t)adv; s->lastNow = now;
  }
  s->seen = now;
  return s->at;
}

// When routine `key` started, on the caller's timeline. `mine` is this strip's own value (or a new
// start when it's just starting the routine); while another strip is running the routine, its
// start wins.
uint32_t fxMark(uint8_t fx, uint8_t key, uint8_t speed, uint32_t mine) {
  bool fresh;
  FxSync *s = fxSlot(fx, key, speed, fresh);
  if (!s) return mine;
  if (fresh || !fxLive(*s)) { s->at = mine; s->born = strip.now; fxJoin(*s); fxDirty = true; }
  s->seen = strip.now;
  return s->at;
}

// Rounds that start together. `over` = this strip is ready for its next round. Returns true when
// the strip should start one now, with `start` set to when it began: a round another strip started
// since this strip's last one (it joins it, if that was at most `late` ms ago), else a new one
// starting at `when` (when its last round ended, so boards that ended together start together;
// the others will join).
bool fxRound(uint8_t fx, uint8_t speed, uint32_t &start, bool over, uint32_t late, uint32_t when) {
  bool fresh;
  FxSync *s = fxSlot(fx, SK_ROUND, speed, fresh);
  const uint32_t now = strip.now;
  if (!s) { if (over) start = when; return over; }
  bool live = !fresh && fxLive(*s);
  if (!live) { s->born = now; live = fxJoin(*s); }    // rounds already going on another board
  s->seen = now;
  // another board started this round a moment before this strip did (both started "the same"
  // round): this strip takes theirs
  if (live && (int32_t)(start - s->at) > 0 && (int32_t)(start - s->at) <= ROUND_SAME_MS) { start = s->at; return true; }
  if (!over) return false;
  if (live && (int32_t)(s->at - start) > 0 && (int32_t)(now - s->at) >= 0 && now - s->at <= late) start = s->at;
  else { start = when; s->at = when; fxDirty = true; }
  return true;
}

// ---------------------------------------------------------------- house clock: every board in step
// Each WLED board keeps its own clock (strip.now = millis() + timebase), started when it booted
// and restarted whenever its lights are turned off, so the same effect on two boards (the patio,
// the roofline, the family room) ran at different points however they were started. The boards
// now keep one house clock between them over the network (UDP port 21330, nothing to set up):
//  - Every board says hello once a second: a broadcast with its clock and the timelines above
//    that it's running.
//  - The house clock that has been kept the longest wins (the same age: the lowest id), and
//    the board on it with the lowest MAC keeps it. The others ask that board the time every 2 s
//    (like NTP: four timestamps; the quickest reply of the last eight counts) and ease onto it,
//    at most 5% faster or slower. A board that's off by more than a quarter second (it just
//    joined) jumps instead, and its effects start over once.
//  - Turning the lights off no longer restarts the clock.
//  - The timelines are shared: a board that starts an effect another board is already running
//    joins it, rounds start together, and when two boards start the same thing at about the same
//    moment, the later one moves onto the earlier one.
// A board on its own carries on as before. WLED's own UDP sync can stay as it is.
#ifndef HC_LOG
#define HC_LOG(...)                                    // (the effect simulator prints these)
#endif
constexpr uint16_t HC_PORT = 21330;
constexpr uint8_t HC_VER = 1;
enum : uint8_t { HC_HELLO = 1, HC_PING = 2, HC_PONG = 3, HC_BANG = 4 };
constexpr uint32_t HC_GONE_MS = 3500;                  // a board not heard from for this long has gone
constexpr int32_t HC_JUMP_MS = 250;                    // further off than this: jump instead of easing
constexpr uint8_t HC_PEERS = 8;

#pragma pack(push, 1)
struct HcHead {                                        // every packet starts with this
  char magic[4];                                       // "CFXS"
  uint8_t ver, type, n, flags;                         // n: timelines that follow (hello); flags: bit 0 on the house clock,
                                                       //   bit 1 settled on it (could keep it)
  uint8_t mac[6]; uint16_t seq;
  uint32_t line, age;                                  // the sender's house clock: id, and how long it's been kept (0.1 s)
  uint32_t house;                                      // the sender's house time as it sent this
  uint32_t t1, t2;                                     // ping: t1 = asker's millis; pong: t1 echoed, t2 = house time the ping came in
};
struct HcSlot { uint32_t at, born; float rate; uint8_t fx, key, speed, pad; };
#pragma pack(pop)

struct HcPeer { uint8_t mac[6], n, flags; uint32_t ip, heard, line, age, house; HcSlot s[16]; };
static HcPeer hcPeers[HC_PEERS];

static struct HouseClock {
  WiFiUDP udp;
  bool up = false, synced = true;                      // synced: on the house clock (always, when keeping it)
  uint32_t ip = 0;
  uint8_t mac[6] = {}, leaderMac[6] = {};
  int8_t leader = -1;                                  // the peer keeping the clock; -1 = this board
  uint32_t tb = 0;                                     // house time = millis() + tb
  int32_t ease = 0; uint32_t easeAt = 0;               // ms still to ease in
  uint32_t line = 0, age = 0, ageAt = 0;               // this board's house clock: id, age (0.1 s) at ageAt (millis)
  uint32_t helloAt = 0, pingAt = 0, pingT1 = 0;
  uint16_t seq = 0;
  struct { uint32_t theta, line; uint16_t delay; } smp[8] = {};   // the keeper's house time minus my millis, on clock `line`
  uint8_t ns = 0, nextSmp = 0;
  int32_t err = 0;                                     // last measured offset from the keeper (ms)
} hc;

// Boom Fireworks with two mics: a board whose lights are driven by another one (the Exterior box, for East
// and South) listens with its own mic and tells the driving board about bangs (t1 = how far above the
// background, t2 = the background). That board runs the effect, so all its strips burst together.
static struct { uint8_t above, floor, n; uint32_t at; uint16_t sent, got; } hcBang = {};   // n changes with each bang received
constexpr uint32_t BANG_FRESH_MS = 300;                // a bang older than this is stale

inline uint32_t hcNow() { return millis() + hc.tb; }
inline uint32_t hcAge() { return hc.age + (millis() - hc.ageAt) / 100; }
inline uint32_t peerAge(const HcPeer &p) { return p.age + (millis() - p.heard) / 100; }
inline bool peerUp(const HcPeer &p) { return p.ip && millis() - p.heard < HC_GONE_MS; }
// a board whose timelines are on the same clock as ours
inline bool peerShares(const HcPeer &p) { return peerUp(p) && hc.synced && (p.flags & 1) && p.line == hc.line; }
// settled on the house clock: keeping it, or asked its keeper at least four times (so a board that
// just joined doesn't take over with its first rough measurement)
inline bool hcSettled() {
  if (!hc.synced) return false;
  if (hc.leader < 0) return true;
  uint8_t k = 0;
  for (uint8_t i = 0; i < hc.ns; i++) if (hc.smp[i].line == hc.line) k++;
  return k >= 4;
}
inline uint32_t clockAhead(int32_t ms, float rate) { return (uint32_t)(int32_t)lroundf(ms * rate); }
// a start in house time from another board that makes sense here (not seconds from now)
inline bool sane(const HcSlot &r, uint32_t now) { return !fxHouseTime(r.key) || (int32_t)(r.at - now) < 5000; }

// A timeline just started here (fresh or after a pause): if another board is running it, take its
// value: the clock or routine that started first, or the latest round / furthest strike chain.
bool fxJoin(FxSync &s) {
  const HcPeer *bp = nullptr;
  const HcSlot *br = nullptr;
  for (const auto &p : hcPeers) {
    if (!peerShares(p)) continue;
    for (uint8_t k = 0; k < p.n; k++) {
      const HcSlot &r = p.s[k];
      if (r.fx != s.fx || r.key != s.key || r.speed != s.speed || !sane(r, strip.now)) continue;
      bool better = !br;
      if (br) {
        if (s.key == SK_ROUND || s.key == SK_CHAIN) better = (int32_t)(r.at - br->at) > 0;
        else better = (int32_t)(r.born - br->born) < 0 || (r.born == br->born && memcmp(p.mac, bp->mac, 6) < 0);
      }
      if (better) { bp = &p; br = &r; }
    }
  }
  if (!br) return false;
  s.born = br->born;
  if (s.key == SK_CLOCK) {
    s.at = br->at + clockAhead((int32_t)(strip.now - bp->house), br->rate);
    s.rem = 0; s.adj = 0; s.lastNow = strip.now;
  } else s.at = br->at;
  return true;
}

// Another board's hello: line up the timelines we're both running.
void fxMerge(const HcPeer &p) {
  const uint32_t now = hcNow();
  for (uint8_t k = 0; k < p.n; k++) {
    const HcSlot &r = p.s[k];
    if (!sane(r, now)) continue;
    for (auto &s : fxSyncs) {
      if (!fxLive(s) || s.fx != r.fx || s.key != r.key || s.speed != r.speed) continue;
      const int32_t d = (int32_t)(r.at - s.at);
      if (s.key == SK_ROUND) {
        // a newer round there: join it when ours is over; one they started just before ours: it's the same round
        if (d > ROUND_SAME_MS || (d < 0 && d >= -ROUND_SAME_MS)) s.at = r.at;
      } else if (s.key == SK_CHAIN) {
        if (d > 0) s.at = r.at;                        // their strike chain is ahead: follow it
      } else if ((int32_t)(r.born - s.born) < 0 || (r.born == s.born && memcmp(p.mac, hc.mac, 6) < 0)) {
        // theirs started first: take it
        s.born = r.born;
        if (s.key != SK_CLOCK) s.at = r.at;
        else {
          const int32_t err = d + (int32_t)clockAhead((int32_t)(now - p.house), r.rate)
                                - (int32_t)clockAhead((int32_t)(now - s.lastNow), s.rate);
          if (err > 300 || err < -300) { s.at += (uint32_t)err; s.adj = 0; }
          else s.adj = (float)err;
        }
      }
      break;
    }
  }
}

// This board's clock moves by d ms at once: keep the timelines where they were, and start the
// effects over (they keep their own times in house time).
void hcJump(int32_t d) {
  HC_LOG("jump %+d ms", (int)d);
  hc.tb += (uint32_t)d; hc.ease = 0;
  for (auto &s : fxSyncs) {
    if (!s.used) continue;
    s.seen += d; s.lastNow += d; s.born += d;
    if (fxHouseTime(s.key)) s.at += d;
  }
  strip.timebase = hc.tb;
  strip.restartRuntime();
}

void hcSend(uint8_t type, uint32_t ip, uint16_t port, const HcSlot *slots, uint8_t n, uint32_t t1, uint32_t t2) {
  HcHead h;
  memcpy(h.magic, "CFXS", 4);
  h.ver = HC_VER; h.type = type; h.n = n; h.flags = (hc.synced ? 1 : 0) | (hcSettled() ? 2 : 0);
  memcpy(h.mac, hc.mac, 6); h.seq = ++hc.seq;
  h.line = hc.line; h.age = hcAge(); h.t1 = t1; h.t2 = t2;
  if (!hc.udp.beginPacket(IPAddress(ip), port)) return;
  h.house = hcNow();
  hc.udp.write((const uint8_t *)&h, sizeof(h));
  if (n) hc.udp.write((const uint8_t *)slots, n * sizeof(HcSlot));
  hc.udp.endPacket();
}

void hcHello() {
  HcSlot out[16];
  uint8_t n = 0;
  const uint32_t now = hcNow();
  if (hc.synced) for (const auto &s : fxSyncs) {
    if (!fxLive(s)) continue;
    HcSlot &o = out[n++];
    o.fx = s.fx; o.key = s.key; o.speed = s.speed; o.pad = 0; o.born = s.born; o.rate = s.rate;
    o.at = s.key == SK_CLOCK ? s.at + clockAhead((int32_t)(now - s.lastNow), s.rate) : s.at;
  }
  const uint32_t bc = ~(uint32_t)Network.subnetMask() | (uint32_t)Network.localIP();
  hcSend(HC_HELLO, bc, HC_PORT, out, n, 0, 0);
}

// the keeper's answer to this board's last ping
void hcPong(const HcHead &h, uint32_t t4) {
  if (hc.leader < 0 || memcmp(h.mac, hc.leaderMac, 6) || h.t1 != hc.pingT1) return;
  hc.pingT1 = 0;
  const uint32_t t1 = h.t1, t2 = h.t2, t3 = h.house;
  int32_t delay = (int32_t)(t4 - t1) - (int32_t)(t3 - t2);
  if (delay < -2 || delay > 300) return;               // slow (or odd) answers aren't worth much
  if (delay < 0) delay = 0;
  const uint32_t a = t2 - t1, b = t3 - t4;
  auto &m = hc.smp[hc.nextSmp];
  hc.nextSmp = (hc.nextSmp + 1) % 8;
  if (hc.ns < 8) hc.ns++;
  m.theta = a + (uint32_t)((int32_t)(b - a) / 2);
  m.delay = delay; m.line = h.line;
  int bi = -1;                                         // the quickest answer of the last eight (on this clock) is the truest
  for (int i = 0; i < hc.ns; i++)
    if (hc.smp[i].line == h.line && (bi < 0 || hc.smp[i].delay < hc.smp[bi].delay)) bi = i;
  const int32_t err = (int32_t)(hc.smp[bi].theta - hc.tb);
  hc.err = err;
  if (err > HC_JUMP_MS || err < -HC_JUMP_MS) hcJump(err);
  else hc.ease = err;
  hc.line = h.line;                                    // on its clock now, with its age
  hc.age = h.age + (t4 - t1) / 200; hc.ageAt = t4;
  hc.synced = true;
}

HcPeer *hcPeer(const uint8_t *mac) {
  HcPeer *spare = nullptr;
  for (auto &p : hcPeers) {
    if (p.ip && !memcmp(p.mac, mac, 6)) return &p;
    if (!peerUp(p) && (!spare || (spare->ip && (!p.ip || p.heard - spare->heard > 0x80000000u)))) spare = &p;
  }
  if (spare) { memcpy(spare->mac, mac, 6); spare->n = 0; }
  return spare;
}

void hcReceive() {
  static uint8_t buf[sizeof(HcHead) + 16 * sizeof(HcSlot)];
  for (uint8_t guard = 0; guard < 8; guard++) {
    if (hc.udp.parsePacket() <= 0) break;
    const uint32_t rx = hcNow(), rxMs = millis();
    const uint32_t from = (uint32_t)hc.udp.remoteIP();
    const uint16_t port = hc.udp.remotePort();
    const int got = hc.udp.read(buf, sizeof(buf));
    if (got < (int)sizeof(HcHead)) continue;
    HcHead h;
    memcpy(&h, buf, sizeof(h));
    if (memcmp(h.magic, "CFXS", 4) || h.ver != HC_VER || !memcmp(h.mac, hc.mac, 6)) continue;
    if (h.type == HC_PING) { hcSend(HC_PONG, from, port, nullptr, 0, h.t1, rx); continue; }
    if (h.type == HC_PONG) { hcPong(h, rxMs); continue; }
    if (h.type == HC_BANG) {
      hcBang.above = (uint8_t)min(h.t1, (uint32_t)255); hcBang.floor = (uint8_t)min(h.t2, (uint32_t)255);
      hcBang.at = rxMs; hcBang.n++; hcBang.got++;
      continue;
    }
    if (h.type != HC_HELLO) continue;
    HcPeer *p = hcPeer(h.mac);
    if (!p) continue;
    p->ip = from; p->heard = rxMs; p->line = h.line; p->age = h.age; p->house = h.house; p->flags = h.flags;
    p->n = (uint8_t)min((int)h.n, min(16, (got - (int)sizeof(HcHead)) / (int)sizeof(HcSlot)));
    memcpy(p->s, buf + sizeof(HcHead), p->n * sizeof(HcSlot));
    if (peerShares(*p)) fxMerge(*p);
  }
}

// Which board keeps the house clock: the oldest clock around (the same age: the lowest id),
// kept by the board on it with the lowest MAC.
void hcElect() {
  uint32_t line = hc.line, age = hcAge();
  for (const auto &p : hcPeers) {
    if (!peerUp(p) || !(p.flags & 2) || p.line == line) continue;
    const uint32_t a = peerAge(p);
    if (a > age || (a == age && p.line < line)) { line = p.line; age = a; }
  }
  int best = -1;
  const uint8_t *bMac = line == hc.line && hcSettled() ? hc.mac : nullptr;
  for (int i = 0; i < HC_PEERS; i++) {
    const HcPeer &p = hcPeers[i];
    if (!peerUp(p) || !(p.flags & 2) || p.line != line) continue;
    if (!bMac || memcmp(p.mac, bMac, 6) < 0) { best = i; bMac = p.mac; }
  }
  if (best < 0) {
    if (hc.leader >= 0) HC_LOG("keeping the clock %08x", (unsigned)hc.line);
    hc.leader = -1; hc.synced = true; return;
  }
  if (best != hc.leader || memcmp(hcPeers[best].mac, hc.leaderMac, 6)) {
    hc.leader = best; memcpy(hc.leaderMac, hcPeers[best].mac, 6);
    hc.pingAt = millis() - 10000; hc.pingT1 = 0;
    HC_LOG("follow %02x (clock %08x, age %u; mine %08x, age %u)", hcPeers[best].mac[5], (unsigned)hcPeers[best].line,
           (unsigned)peerAge(hcPeers[best]), (unsigned)hc.line, (unsigned)hcAge());
  }
  if (hcPeers[best].line != hc.line) hc.synced = false;      // not on its clock yet: until its next answer
}

void hcSetup() {
  hc.tb = strip.timebase;
  hc.line = ((uint32_t)hw_random16() << 16) | hw_random16();
  if (!hc.line) hc.line = 1;
  hc.age = 0; hc.ageAt = millis();
}

void hcLoop() {
  if (!hc.mac[0] && !hc.mac[1] && !hc.mac[2] && escapedMac.length() >= 12) {
    const char *m = escapedMac.c_str();
    for (int i = 0; i < 6; i++) { const char two[3] = { m[i * 2], m[i * 2 + 1], 0 }; hc.mac[i] = (uint8_t)strtoul(two, nullptr, 16); }
  }
  const bool on = Network.isConnected();
  if (on && (!hc.up || hc.ip != (uint32_t)Network.localIP())) {
    hc.udp.stop();
    hc.up = hc.udp.begin(HC_PORT);
    hc.ip = (uint32_t)Network.localIP();
  } else if (!on && hc.up) { hc.udp.stop(); hc.up = false; }
  if (hc.up) {
    hcReceive();
    hcElect();
    const uint32_t ms = millis();
    if (hc.leader >= 0 && ms - hc.pingAt >= (!hc.synced || hc.ns < 4 ? 250u : 2000u)) {
      hc.pingAt = ms; hc.pingT1 = ms;
      hcSend(HC_PING, hcPeers[hc.leader].ip, HC_PORT, nullptr, 0, ms, 0);
    }
    if (ms - hc.helloAt >= 1000 || (fxDirty && ms - hc.helloAt >= 150)) { hc.helloAt = ms; fxDirty = false; hcHello(); }
  } else hc.leader = -1;
  if (hc.ease && millis() - hc.easeAt >= 20) {         // ease: 1 ms every 20 ms (5%), never backwards
    hc.easeAt = millis();
    const int32_t st = hc.ease > 0 ? 1 : -1;
    hc.tb += (uint32_t)st; hc.ease -= st;
  }
  strip.timebase = hc.tb;                              // (WLED resets it when the lights go off)
}

// for the Info page
void hcStatus(char *buf, size_t len) {
  int others = 0;
  for (const auto &p : hcPeers) if (peerUp(p)) others++;
  if (!hc.up) snprintf_P(buf, len, PSTR("house clock: no network"));
  else if (!others) snprintf_P(buf, len, PSTR("house clock: on its own"));
  else if (hc.leader < 0) snprintf_P(buf, len, PSTR("house clock: keeping it for %d other board%s"), others, others > 1 ? "s" : "");
  else {
    const uint32_t ip = hcPeers[hc.leader].ip;   // IPAddress byte order: first octet lowest
    snprintf_P(buf, len, PSTR("house clock: on %u.%u.%u.%u's%s, %d board%s"), (unsigned)(ip & 255), (unsigned)(ip >> 8 & 255),
               (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 24), hc.synced ? "" : " (joining)", others + 1, others ? "s" : "");
  }
}

// ---------------------------------------------------------------- Holiday Bulbs
// Alternating bulbs. Speed = how fast colors move along (0 = still), Bulb size = pixels per bulb.
// Checkbox "Smooth" crossfades instead of stepping.
void mode_holiday_bulbs() {
  const int len = SEGLEN;
  if (len < 1) { staticFallback(); return; }
  uint32_t cols[3];
  const uint8_t n = slotColors(cols, C_RED, C_GRN);
  const uint8_t size = bulbSize(SEGMENT.intensity);

  uint32_t phase16 = 0;  // 8.8 fixed-point bulb offset
  if (SEGMENT.speed) {
    const uint32_t period = 4200 - (uint32_t)SEGMENT.speed * 16;  // ms per bulb step: ~4.2s .. ~120ms
    phase16 = (uint32_t)(((uint64_t)strip.now << 8) / period);
  }
  // colors step toward the end of the strip: bulb b shows the color bulb b-1 had
  const uint32_t back = n - (phase16 >> 8) % n;
  const uint8_t frac = SEGMENT.check1 ? (phase16 & 0xFF) : 0;

  for (int i = 0; i < len; i++) {
    const uint32_t bulb = i / size;
    const uint32_t a = cols[(bulb + back) % n];
    if (frac) {
      const uint32_t b = cols[(bulb + back + n - 1) % n];   // the color arriving from behind
      SEGMENT.setPixelColor(i, color_blend(a, b, frac));
    } else {
      SEGMENT.setPixelColor(i, a);
    }
  }
}
const char _data_holiday_bulbs[] PROGMEM =
  "Holiday Bulbs@Chase speed,Bulb size,,,,Smooth;!,!,!;;1;sx=40,ix=0,o1=0";

// ---------------------------------------------------------------- Holiday Twinkle
// Static alternating bulbs; random bulbs flare to warm white and fade back.
// Speed = how fast sparkles fade, Intensity = how many, Custom1 = bulb size.
void mode_holiday_twinkle() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(len)) { staticFallback(); return; }
  uint8_t *spark = SEGENV.data;
  uint32_t cols[3];
  const uint8_t n = slotColors(cols, C_RED, C_GRN);
  const uint8_t size = bulbSize(SEGMENT.custom1);

  // ~50 updates/s for consistent timing regardless of frame rate
  if (strip.now - SEGENV.step >= 20) {
    SEGENV.step = strip.now;
    const uint8_t decay = 2 + (SEGMENT.speed >> 4);
    for (int i = 0; i < len; i++) spark[i] = spark[i] > decay ? spark[i] - decay : 0;
    // spawn: chance per update scales with intensity and strip length
    const uint16_t tries = 1 + (uint32_t)len * SEGMENT.intensity / 2550;
    for (uint16_t t = 0; t < tries; t++) {
      if (hw_random8() < SEGMENT.intensity) {
        const int b = hw_random16(len / size + 1) * size;  // whole bulb sparkles
        for (int k = b; k < b + size && k < len; k++) spark[k] = 255;
      }
    }
  }
  for (int i = 0; i < len; i++) {
    const uint32_t base = cols[(i / size) % n];
    SEGMENT.setPixelColor(i, color_blend(base, WARM, spark[i]));
  }
}
const char _data_holiday_twinkle[] PROGMEM =
  "Holiday Twinkle@Fade speed,Sparkles,Bulb size;!,!,!;;1;sx=96,ix=60,c1=0";

// ---------------------------------------------------------------- Candy Cane
// Moving stripes with soft edges. Speed = movement (0 = still), Intensity = stripe width.
void mode_candy_cane() {
  const int len = SEGLEN;
  if (len < 1) { staticFallback(); return; }
  uint32_t cols[3];
  // red + warm white by default
  slotColors(cols, C_RED, WARM);
  const uint32_t a = cols[0], b = cols[1];
  const uint16_t width = 2 + (SEGMENT.intensity >> 4);   // 2..17 px per stripe
  const uint32_t period = (uint32_t)width * 2;          // one red + one white stripe
  // 8.8 fixed point: how far the stripes have moved toward the end, kept within one period
  const uint32_t per16 = period << 8;
  uint32_t back16 = 0;
  if (SEGMENT.speed) back16 = per16 - (uint32_t)((((uint64_t)strip.now * SEGMENT.speed) >> 7) % per16);
  for (int i = 0; i < len; i++) {
    const uint32_t p16 = ((uint32_t)i << 8) + back16;
    const uint32_t pos = (p16 >> 8) % period;
    const uint8_t frac = p16 & 0xFF;
    const bool inA = pos < width;
    // soften the pixel at each stripe boundary
    if (pos == (uint32_t)width - 1)      SEGMENT.setPixelColor(i, color_blend(a, b, frac));
    else if (pos == period - 1) SEGMENT.setPixelColor(i, color_blend(b, a, frac));
    else                        SEGMENT.setPixelColor(i, inA ? a : b);
  }
}
const char _data_candy_cane[] PROGMEM = "Candy Cane@Speed,Stripe width;!,!;;1;sx=48,ix=48";

// ---------------------------------------------------------------- Retro C9
// Vintage big-bulb look: red, green, cobalt, orange, warm gold. Speed = flicker amount.
void mode_retro_c9() {
  const int len = SEGLEN;
  if (len < 1) { staticFallback(); return; }
  static const uint32_t C9[5] = {
    RGBW32(255, 10, 0, 0),    // red
    RGBW32(0, 170, 20, 0),    // green
    RGBW32(10, 40, 255, 0),   // cobalt blue
    RGBW32(255, 70, 0, 0),    // orange
    RGBW32(120, 50, 0, 200),  // warm gold (uses W chip)
  };
  const uint8_t size = bulbSize(SEGMENT.intensity);
  const uint8_t depth = SEGMENT.speed >> 2;  // up to ~25% dimming
  for (int i = 0; i < len; i++) {
    const uint32_t bulb = i / size;
    uint32_t c = C9[bulb % 5];
    if (depth) {
      // each bulb gets its own slow wobble from 2D noise (bulb, time)
      const uint8_t nz = perlin8(bulb * 97, strip.now >> 3);
      const uint8_t dim = sc8(nz, depth);
      c = color_fade(c, 255 - dim, true);
    }
    SEGMENT.setPixelColor(i, c);
  }
}
const char _data_retro_c9[] PROGMEM = "Retro C9@Flicker,Bulb size;;;1;sx=60,ix=0";

// ---------------------------------------------------------------- Fireworks Burst
// Bursts that expand outward from a random point, flash warm white, then fade.
// Speed = launch rate, Intensity = burst size, Custom1 = trail fade.
struct Burst { uint16_t center; uint16_t age; uint8_t radius; uint8_t color; };
constexpr uint8_t MAX_BURSTS = 6;

void mode_fireworks_burst() {
  const int len = SEGLEN;
  if (len < 3 || !SEGENV.allocateData(sizeof(Burst) * MAX_BURSTS)) { staticFallback(); return; }
  Burst *bursts = reinterpret_cast<Burst *>(SEGENV.data);
  uint32_t cols[3];
  const uint8_t n = slotColors(cols, C_RED, WARM, RGBW32(0, 40, 255, 0));  // red, white, blue

  if (SEGENV.call == 0) SEGMENT.fill(BLACK);
  if (strip.now - SEGENV.step < 20) return;  // ~50 updates/s
  SEGENV.step = strip.now;

  SEGMENT.fadeToBlackBy(8 + (SEGMENT.custom1 >> 3));

  // launch
  if (hw_random8() < (SEGMENT.speed >> 3) + 1) {
    for (uint8_t k = 0; k < MAX_BURSTS; k++) {
      if (bursts[k].age == 0) {
        bursts[k].center = hw_random16(len);
        bursts[k].age = 1;
        bursts[k].radius = 3 + ((uint32_t)(SEGMENT.intensity + 1) * min(len, 120) / 512);
        bursts[k].color = hw_random8(n);
        break;
      }
    }
  }

  for (uint8_t k = 0; k < MAX_BURSTS; k++) {
    Burst &b = bursts[k];
    if (!b.age) continue;
    const uint16_t r = b.age;
    if (r == 1) SEGMENT.setPixelColor((int)b.center, WARM);   // launch flash
    if (r <= b.radius) {
      const uint8_t bright = 255 - (uint32_t)r * 200 / (b.radius + 1);
      const uint32_t c = color_fade(cols[b.color], bright, true);
      const int lo = (int)b.center - r, hi = (int)b.center + r;
      if (lo >= 0)  SEGMENT.setPixelColor(lo, c);
      if (hi < len) SEGMENT.setPixelColor(hi, c);
      b.age++;
    } else {
      b.age = 0;  // done, slot is free
    }
  }
}
const char _data_fireworks_burst[] PROGMEM =
  "Fireworks Burst@Launch rate,Burst size,Trail fade;!,!,!;;1;sx=120,ix=128,c1=96";

// ---------------------------------------------------------------- Ocean Swell
// Two sets of waves rolling toward the end of the strip at slightly different speeds, blended
// between colors 1 and 2, with whitecaps from the W chip where their crests meet (the meeting
// points roll the same way). Speed = wave speed, Intensity = whitecaps.
void mode_ocean_swell() {
  const int len = SEGLEN;
  if (len < 1) { staticFallback(); return; }
  uint32_t cols[3];
  slotColors(cols, RGBW32(0, 30, 160, 0), RGBW32(0, 150, 140, 0));  // deep blue, teal
  const uint32_t t = ((uint32_t)strip.now * (SEGMENT.speed + 8)) >> 9;
  const uint8_t foamStart = 255 - (SEGMENT.intensity >> 1);  // higher intensity = more foam
  for (int i = 0; i < len; i++) {
    const uint8_t w1 = sin8_t(i * 6 - t);                   // long swell
    const uint8_t w2 = sin8_t(i * 11 - t - (t >> 1) + 90);  // shorter, a little faster: crests meet further along
    const uint8_t mix = (w1 + w2) >> 1;
    uint32_t c = color_blend(cols[0], cols[1], mix);
    if (SEGMENT.intensity && mix > foamStart) {
      const uint8_t foam = (uint32_t)(mix - foamStart) * 255 / (256 - foamStart);
      c = color_blend(c, WARM, sc8(foam, 200));
    }
    // a slow brightness swell over the whole strip
    c = color_fade(c, 170 + (sin8_t(i * 2 - (t >> 2)) / 3), true);
    SEGMENT.setPixelColor(i, c);
  }
}
const char _data_ocean_swell[] PROGMEM = "Ocean Swell@Wave speed,Whitecaps;!,!;;1;sx=40,ix=100";

// ---------------------------------------------------------------- Lightning Storm
// Dim moving cloud glow in color 1, with lightning: a burst of 2-4 bright flashes on a
// random section, then a random pause. Speed = how often, Intensity = flash size.
// The strikes are shared by every strip in a storm at the same Strike rate, so a flash lights
// them all at once (like the whole sky), each on its own section. A strike's flashes and the pause
// after it come from when it began, so every strip works out the same ones.
struct Storm { uint32_t at, posFor; uint16_t start, width; };

inline uint32_t stormHash(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }
// is the strike that began at `at` lit `d` ms in? (2-4 flashes, each 30-99 ms, 50-199 ms apart)
bool stormLit(uint32_t at, uint32_t d, uint32_t &length) {
  const uint8_t n = 2 + stormHash(at) % 3;
  uint32_t x = 0;
  bool lit = false;
  for (uint8_t k = 0; k < n; k++) {
    const uint32_t on = 30 + stormHash(at + 977u * (k + 1)) % 70;
    if (d >= x && d < x + on) lit = true;
    x += on;
    if (k + 1 < n) x += 50 + stormHash(at + 1931u * (k + 1)) % 150;
  }
  length = x;
  return lit;
}

void mode_lightning_storm() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(Storm))) { staticFallback(); return; }
  Storm *s = reinterpret_cast<Storm *>(SEGENV.data);
  uint32_t cols[3];
  slotColors(cols, RGBW32(10, 20, 70, 0), WARM);
  const uint32_t cloud = cols[0];
  const uint32_t now = strip.now;

  // background clouds
  for (int i = 0; i < len; i++) {
    uint32_t c = BLACK;
    if (SEGMENT.check1) {
      const uint8_t nz = perlin8(i * 24, now >> 4);
      c = color_fade(cloud, 40 + sc8(nz, 120), true);
    }
    SEGMENT.setPixelColor(i, c);
  }

  // The strikes follow one chain: each starts when the last one's flashes and pause are over (the
  // pause is longer at a lower Strike rate). The first comes 0.8 s after the storm starts, unless a
  // storm is already on in another strip (on this board or another): then this strip follows its chain.
  bool fresh;
  FxSync *sh = fxSlot(SX_STORM, SK_CHAIN, SEGMENT.speed, fresh);
  bool others = sh && !fresh && fxLive(*sh);
  if (sh && !others) { sh->born = now; others = fxJoin(*sh); }   // a storm on another board: follow its chain
  if (SEGENV.call == 0) s->at = others ? sh->at : now + 800;
  else if (others && (int32_t)(sh->at - s->at) > 0) s->at = sh->at;   // another strip's chain is ahead: follow it
  uint32_t length;
  for (uint8_t guard = 0; guard < 50 && (int32_t)(now - s->at) >= 0; guard++) {
    stormLit(s->at, 0, length);
    const uint32_t next = s->at + length + 600 + (uint32_t)(255 - SEGMENT.speed) * 60 + stormHash(s->at + 7) % 4000;
    if ((int32_t)(now - next) < 0) break;
    s->at = next;
  }
  if (sh) { if (!others || (int32_t)(s->at - sh->at) > 0) sh->at = s->at; sh->seen = now; }
  if (s->posFor != s->at) {                          // a new strike: where it hits this strip
    s->posFor = s->at;
    s->width = max(2, (int)((uint32_t)len * (16 + SEGMENT.intensity) / 400));
    s->start = hw_random16(max(1, len - s->width + 1));
  }
  const bool lit = (int32_t)(now - s->at) >= 0 && stormLit(s->at, now - s->at, length);
  if (lit) {
    const uint32_t bolt = cols[1] == WARM ? RGBW32(140, 140, 255, 255) : cols[1];
    for (int i = s->start; i < s->start + s->width && i < len; i++) {
      // brighter core, softer edges
      const int edge = min(i - s->start, s->start + s->width - 1 - i);
      SEGMENT.setPixelColor(i, edge < 2 ? color_fade(bolt, 150, true) : bolt);
    }
  }
}
const char _data_lightning_storm[] PROGMEM =
  "Lightning Storm@Strike rate,Flash size,,,,Cloud glow;!,!;;1;sx=90,ix=96,o1=1";

// ---------------------------------------------------------------- Sunrise
// Night -> deep red -> orange -> warm white over 1-64 minutes (Speed). Checkbox = Sunset
// (runs backwards). Starts over whenever the effect is selected, so it works from a preset
// fired by an alarm or automation. A strip that starts it while another strip is already in a
// sunrise (same Minutes) joins that one, so the whole house brightens together.
void mode_sunrise() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(uint32_t))) { staticFallback(); return; }
  uint32_t *start = reinterpret_cast<uint32_t *>(SEGENV.data);
  if (SEGENV.call == 0) *start = strip.now;
  // a strip that starts the sunrise while another strip is in one joins it, so they brighten together
  *start = fxMark(SX_SUNRISE, 0, SEGMENT.speed, *start);
  const uint32_t duration = (1 + (SEGMENT.speed >> 2)) * 60000UL;
  const uint32_t el = strip.now - *start;
  uint16_t p = el >= duration ? 65535 : (uint16_t)(((uint64_t)el * 65535) / duration);
  if (SEGMENT.check1) p = 65535 - p;

  // color ramp keyed on progress
  static const uint32_t stops[5] = {
    RGBW32(0, 0, 0, 0),        // night
    RGBW32(90, 4, 0, 0),       // ember
    RGBW32(255, 40, 0, 0),     // red-orange
    RGBW32(255, 110, 10, 90),  // amber + warm white
    RGBW32(120, 60, 10, 255),  // daylight warm white
  };
  const uint32_t seg = (uint32_t)p * 4;          // 0 .. 4*65535
  const uint8_t idx = min(3u, (unsigned)(seg >> 16));
  const uint8_t frac = (seg >> 8) & 0xFF;
  const uint32_t c = (seg >> 16) >= 4 ? stops[4] : color_blend(stops[idx], stops[idx + 1], frac);
  SEGMENT.fill(c);
}
const char _data_sunrise[] PROGMEM = "Sunrise@Minutes,,,,,Sunset;;;1;sx=60,o1=0";

// ---------------------------------------------------------------- Boom Fireworks (sound reactive)
// Listens through the mic (AudioReactive) for sudden, bass-heavy bangs. Each bang launches
// bursts whose size, brightness and count scale with how far the bang rose above the
// background noise. Loud booms launch several bursts at once, crackle, and (optionally)
// flash the whole strip warm white. Colors come from the palette (Rainbow by default).
//   Sensitivity  - higher = reacts to quieter bangs
//   Burst size   - how far bursts spread
//   Fade         - how long trails linger
//   Cooldown     - minimum time between triggers (stops one boom echoing into many)
//   Big-boom flash, Show mic level (tuning aid: a level meter on the first pixels)
// Bangs heard by a board whose lights this one drives count too (see earLoop).
// Without the mic (AudioReactive off) it launches at random so it is never just dark.

struct Boom {
  float    pos;      // burst center
  float    maxR;     // final radius in pixels
  uint16_t age;      // frames since launch (0 = slot free)
  uint16_t life;     // frames until gone
  uint8_t  hue;      // palette index
  uint8_t  power;    // 0-255 from the sound
};
struct BoomState {
  float    floor;     // slow-moving background loudness
  float    prev;      // loudness on the previous frame
  uint32_t lastBoom;  // ms of the last trigger
  uint32_t flashUntil;
  uint32_t lastStep;
  uint8_t  heard;     // the other mic's bangs already dealt with (hcBang.n)
};
constexpr uint8_t MAX_BOOMS = 12;

// draw c at a fractional pixel position, split across the two nearest pixels
void aaPixel(float x, uint32_t c, int len) {
  if (x < 0.0f || x > len - 1) return;
  const int i = (int)x;
  const uint8_t f = (uint8_t)((x - i) * 255.0f);
  SEGMENT.setPixelColor(i, color_blend(SEGMENT.getPixelColor(i), c, 255 - f));
  if (i + 1 < len) SEGMENT.setPixelColor(i + 1, color_blend(SEGMENT.getPixelColor(i + 1), c, f));
}

void launchBoom(Boom *b, int len, uint8_t power) {
  for (uint8_t k = 0; k < MAX_BOOMS; k++) {
    if (b[k].age) continue;
    const float reach = (8 + SEGMENT.intensity) / 263.0f;          // 0.03 .. 1.0
    b[k].pos   = hw_random16(len);
    b[k].maxR  = 2.0f + reach * min(len, 150) * (0.25f + power / 340.0f);
    b[k].age   = 1;
    b[k].life  = 18 + power / 6;                                     // ~0.4 .. 1.1 s at 50 updates/s
    b[k].hue   = hw_random8();
    b[k].power = power;
    return;
  }
}

// loudness for spotting bangs, 0-255 (false: no mic)
bool bangLevel(float &level) {
  um_data_t *um = nullptr;
  if (!UsermodManager::getUMData(&um, USERMOD_ID_AUDIOREACTIVE) || !um || um->u_size < 3) return false;
  const float smth = *(float *)um->u_data[0];             // smoothed volume 0-255
  const uint8_t *fft = (const uint8_t *)um->u_data[2];   // 16 frequency channels 0-255
  const uint8_t bass = max(fft[0], max(fft[1], fft[2])); // ~43-215 Hz: where a bang's thump lives
  level = (bass * 2.0f + smth) / 3.0f;
  return true;
}

// how far above the background a sound has to jump: sensitivity 255 -> 8, 170 (default) -> 24, 0 -> ~150
float bangThresh(uint8_t sensitivity) {
  const float x = 255 - sensitivity;
  return 8.0f + x * x * 0.00218f;
}

uint8_t bangPower(float above, float floor, float thresh) {
  const float span = max(20.0f, 255.0f - floor - thresh);
  return (uint8_t)constrain(60.0f + (above - thresh) * 195.0f / span, 60.0f, 255.0f);
}

// While another board drives this one's lights, listen for bangs and report them to it. It applies its own
// Sensitivity, so anything that might count is sent, at its loudest (the top of the jump, 40 ms on).
// WLED stops the mic while the lights are driven from outside, except with Sound Sync set to Send.
void earLoop() {
  static float floor = 20.0f, prev = 0, peak = 0;
  static uint32_t stepAt = 0, bangAt = 0;
  static bool rising = false;
  const uint32_t ms = millis();
  if (ms - stepAt < 20) return;
  const bool fresh = ms - stepAt > 1000;               // just started listening
  float level = 0;
  if (!realtimeMode || realtimeOverride || !hc.up || (uint32_t)realtimeIP == 0 || !bangLevel(level)) { rising = false; return; }
  stepAt = ms;
  if (fresh) { floor = max(20.0f, level); prev = level; return; }
  const float above = level - floor;
  const bool sudden = level - prev > bangThresh(255) * 0.5f;
  prev = level;
  floor += (level - floor) * (level > floor ? 0.004f : 0.05f);
  if (rising) {
    if (above > peak) peak = above;
    if (ms - bangAt >= 40) {
      rising = false;
      hcSend(HC_BANG, (uint32_t)realtimeIP, HC_PORT, nullptr, 0, (uint32_t)constrain(peak, 1.0f, 255.0f), (uint32_t)constrain(floor, 0.0f, 255.0f));
      hcBang.sent++;
    }
  } else if (above > bangThresh(255) && sudden && ms - bangAt > 160) { rising = true; bangAt = ms; peak = above; }
}

void mode_boom_fireworks() {
  const int len = SEGLEN;
  if (len < 3 || !SEGENV.allocateData(sizeof(BoomState) + sizeof(Boom) * MAX_BOOMS)) { staticFallback(); return; }
  BoomState *st = reinterpret_cast<BoomState *>(SEGENV.data);
  Boom *booms = reinterpret_cast<Boom *>(SEGENV.data + sizeof(BoomState));

  if (SEGENV.call == 0) { SEGMENT.fill(BLACK); st->floor = 20.0f; st->heard = hcBang.n; }

  // ---- listen
  float level = 0;
  const bool haveMic = bangLevel(level);

  const uint32_t now = strip.now;
  if (now - st->lastStep < 20) return;   // run the simulation at ~50 updates/s
  st->lastStep = now;

  // ---- detect a bang: a sudden jump well above the background
  const float thresh = bangThresh(SEGMENT.speed);
  const uint16_t cooldown = 40 + SEGMENT.custom2 * 2;               // 40 .. 550 ms
  const float above = level - st->floor;
  const bool sudden = (level - st->prev) > thresh * 0.5f;
  st->prev = level;
  // background follows quiet sound quickly and loud sound slowly, so booms don't raise it much
  st->floor += (level - st->floor) * (level > st->floor ? 0.004f : 0.05f);

  uint8_t power = 0;
  if (haveMic) {
    if (above > thresh && sudden && now - st->lastBoom > cooldown) {
      power = bangPower(above, st->floor, thresh);
    }
  } else if (hw_random8() < 3 && now - st->lastBoom > 400) {
    power = hw_random8(60, 255);   // demo mode
  }
  // the other mic: if this one heard it too, the cooldown drops the second one
  if (st->heard != hcBang.n) {
    st->heard = hcBang.n;
    if (!power && hcBang.above > thresh && millis() - hcBang.at < BANG_FRESH_MS && now - st->lastBoom > max(cooldown, (uint16_t)150))
      power = bangPower(hcBang.above, hcBang.floor, thresh);
  }
  if (power) {
    st->lastBoom = now;
    const uint8_t count = 1 + power / 90;                            // 1 .. 3 bursts
    for (uint8_t n = 0; n < count; n++) launchBoom(booms, len, power);
    if (SEGMENT.check1 && power > 210) st->flashUntil = now + 60;
  }

  // ---- draw
  SEGMENT.fadeToBlackBy(10 + ((255 - SEGMENT.custom1) >> 3));       // Fade: high = long trails

  for (uint8_t k = 0; k < MAX_BOOMS; k++) {
    Boom &b = booms[k];
    if (!b.age) continue;
    const float t = (float)b.age / b.life;                             // 0 .. 1
    const float r = b.maxR * (1.0f - (1.0f - t) * (1.0f - t));         // fast out, slowing down
    const uint8_t bright = (uint8_t)((1.0f - t * 0.85f) * (155 + b.power * 100 / 255));
    const uint32_t col = color_fade(SEGMENT.color_from_palette(b.hue, false, false, 0), bright, true);

    // launch core: a warm white pop
    if (b.age < 4) {
      const int c = (int)b.pos;
      for (int i = c - 1; i <= c + 1; i++) if (i >= 0 && i < len) SEGMENT.setPixelColor(i, RGBW32(255, 200, 120, 255));
    }
    // the two edges of the ring, anti-aliased
    aaPixel(b.pos - r, col, len);
    aaPixel(b.pos + r, col, len);
    // loud booms crackle: random sparks inside the ring
    if (b.power > 150 && t > 0.3f && hw_random8() < b.power - 120) {
      const int sp = (int)(b.pos + (hw_random8() / 127.5f - 1.0f) * r);
      if (sp >= 0 && sp < len) SEGMENT.setPixelColor(sp, color_blend(col, WARM, 140));
    }
    if (++b.age > b.life) b.age = 0;
  }

  if (now < st->flashUntil) {
    for (int i = 0; i < len; i++) SEGMENT.setPixelColor(i, color_blend(SEGMENT.getPixelColor(i), WARM, 170));
  }

  // tuning aid: green bar = current loudness, red pixel = trigger point
  if (SEGMENT.check2) {
    const int bars = min(len, 30);
    const int lv = (int)(level * bars / 255.0f);
    const int tp = constrain((int)((st->floor + thresh) * bars / 255.0f), 0, bars - 1);
    for (int i = 0; i < bars; i++) SEGMENT.setPixelColor(i, i < lv ? RGBW32(0, 60, 0, 0) : BLACK);
    SEGMENT.setPixelColor(tp, RGBW32(120, 0, 0, 0));
  }
}
const char _data_boom_fireworks[] PROGMEM =
  "Boom Fireworks@Sensitivity,Burst size,Fade,Cooldown,,Big-boom flash,Show mic level;;!;1f;"
  "sx=170,ix=140,c1=110,c2=60,o1=1,o2=0,pal=11";


// ---------------------------------------------------------------- Pool Shimmer
// Sunlight through moving water, playing on a wall: thin, bright, constantly shifting
// ribbons of light (caustics) over deep pool blue. Two layers of slowly morphing noise
// drift toward the end of the strip at different speeds; where a layer's value crosses its
// midpoint a sharp bright line forms, and where both layers' lines meet they flare brighter.
//   Speed      - how fast the water moves
//   Sparkle    - brightness and sharpness of the light ribbons
//   Ripple size- width of the ripples (small = choppy, large = lazy swell)
//   Color 1 = light ribbons (default crystal aqua-white), Color 2 = water (default pool blue)
//   Checkbox "Warm sun" tints the highlights with the warm-white chip (late-afternoon look)
inline uint8_t ridge(uint8_t n) {
  // 255 on the noise midline, falling off fast either side: makes thin bright lines
  const uint8_t d = n > 128 ? n - 128 : 128 - n;   // 0..128
  uint16_t r = 255 - (d >= 51 ? 255 : d * 5);     // 255 at midline, 0 a short way off it
  r = (r * r) >> 8;                                // sharpen
  r = (r * r) >> 8;
  return (uint8_t)r;
}

void mode_pool_shimmer() {
  const int len = SEGLEN;
  if (len < 1) { staticFallback(); return; }
  uint32_t cols[3];
  slotColors(cols, RGBW32(150, 235, 255, 60), RGBW32(0, 55, 130, 0));   // aqua-white light, pool blue
  const uint32_t light = cols[0], water = cols[1];

  const uint32_t t = (uint32_t)strip.now * (SEGMENT.speed + 16) >> 8;     // shared clock
  const uint16_t cell = 3 + (SEGMENT.custom1 >> 4);                        // pixels per ripple: 3..18
  const uint16_t step = 256 / cell;                                        // noise units per pixel
  const uint16_t gain = 64 + (SEGMENT.intensity >> 1) + (SEGMENT.intensity >> 2);  // 64..255

  for (int i = 0; i < len; i++) {
    const uint16_t x = i * step;
    // two layers, drifting the same way at different speeds and morphing over time (2nd noise axis)
    const uint8_t a = ridge(perlin8(x - (t >> 1),          t >> 2));             // drifts toward the end
    const uint8_t b = ridge(perlin8(x * 3 / 2 - (t >> 2) + 9000, (t >> 3) + 31000)); // finer and slower
    uint16_t c = ((uint16_t)a + b) / 3 + (((uint16_t)a * b) >> 7);         // thin lines, crossings flare
    c = (c * gain) >> 7;
    if (c > 255) c = 255;

    // the water itself breathes slightly between deep and lighter blue
    const uint8_t depth = perlin8(x / 3 + 20000, t >> 4);
    uint32_t px = color_fade(color_blend(water, color_blend(water, light, 40), depth >> 1), 150 + (depth >> 2), true);
    uint32_t hi = SEGMENT.check1 ? color_blend(light, WARM, 110) : light;
    px = color_blend(px, hi, (uint8_t)c);
    SEGMENT.setPixelColor(i, px);
  }
}
const char _data_pool_shimmer[] PROGMEM =
  "Pool Shimmer@Speed,Sparkle,Ripple size,,,Warm sun;!,!;;1;sx=70,ix=150,c1=80,o1=0";


// ---------------------------------------------------------------- Northern Lights
// Aurora curtains over a dark night sky: broad green glows that slowly drift, fold and
// fade, fringed with purple/pink, with fine "rays" rippling through them and slow surges
// of activity. Optional faint stars twinkle in the dark gaps.
//   Speed        - drift speed of the curtains
//   Activity     - how much of the sky is lit and how bright
//   Curtain size - width of the glowing bands
//   Color 1 = main aurora (default green), Color 2 = fringe (default purple), Color 3 = sky
//   Checkbox "Stars"
void mode_northern_lights() {
  const int len = SEGLEN;
  if (len < 1) { staticFallback(); return; }
  uint32_t green = SEGCOLOR(0) ? SEGCOLOR(0) : RGBW32(10, 255, 90, 0);
  uint32_t fringe = SEGCOLOR(1) ? SEGCOLOR(1) : RGBW32(150, 30, 255, 0);
  uint32_t sky = SEGCOLOR(2) ? SEGCOLOR(2) : RGBW32(0, 2, 10, 0);

  const uint32_t t = (uint32_t)strip.now * (SEGMENT.speed + 8) >> 9;      // slow clock
  const uint16_t cell = 6 + (SEGMENT.custom1 >> 3);                        // pixels per curtain: 6..37
  const uint16_t step = 256 / cell;
  // activity: threshold for where curtains glow; a slow "substorm" surge raises it now and then
  const uint8_t surge = sin8_t((uint8_t)(strip.now >> 9)) >> 2;            // 0..63, ~2 min cycle
  const int thresh = 150 - (SEGMENT.intensity >> 1) - surge;               // lower = more lit

  for (int i = 0; i < len; i++) {
    const uint16_t x = i * step;
    // the curtain body: big, slowly folding noise
    // two layers folding against each other so curtains grow, merge and split instead of scrolling
    const int b1 = perlin8(x - t, t >> 2);                                 // drifts toward the end
    const int b2 = perlin8(x * 2 / 3 + (t >> 1) + 22000, (t >> 3) + 5000);
    int body = b1 > b2 ? b1 : b2;
    int glow = (body - thresh) * 255 / (256 - thresh > 1 ? 256 - thresh : 1);
    if (glow < 0) glow = 0;
    if (glow > 255) glow = 255;
    glow = (glow * glow) >> 8;                                             // soft edges
    // rays: fine, faster ripples inside the curtain
    const uint8_t ray = perlin8(x * 4 - (t << 1), t + 7000);
    glow = (glow * (150 + (ray >> 1) + (ray >> 2))) >> 8;                  // 150..341 / 256
    if (glow > 255) glow = 255;

    // colour: green core, purple/pink where the curtain is thin or the fringe noise says so
    const uint8_t fr = perlin8(x / 2 + 15000, (t >> 3) + 3000);
    // thin parts of a curtain and drifting patches go purple/pink; the bright core stays green
    int mixF = (glow < 170 ? (170 - glow) * 3 / 2 : 0) + (fr > 150 ? (fr - 150) * 2 : 0);
    if (mixF > 230) mixF = 230;
    uint32_t aur = color_blend(green, fringe, (uint8_t)mixF);
    uint32_t px = color_blend(sky, aur, (uint8_t)glow);

    // stars in the dark gaps
    if (SEGMENT.check1 && glow < 20) {
      const uint8_t tw = perlin8(i * 911 + 40000, (strip.now >> 3) + i * 37);
      if (((i * 2654435761u) >> 27) == 3 && tw > 140) px = color_blend(px, WARM, (tw - 140) * 2);
    }
    SEGMENT.setPixelColor(i, px);
  }
}
const char _data_northern_lights[] PROGMEM =
  "Northern Lights@Speed,Activity,Curtain size,,,Stars;!,!,!;;1;sx=60,ix=120,c1=100,o1=1";


// ================================================================ Las Vegas
// Six effects with a Las Vegas theme (ids 231-236). Each one has its own signature colors, so it
// looks right the moment it's picked, whatever colors the strip had before. Tick "My colors" to
// use color slots 1-3 instead (black slots are skipped).

constexpr uint32_t GOLD      = RGBW32(255, 100, 0, 120);    // incandescent marquee bulb
constexpr uint32_t BULB_HOT  = RGBW32(255, 190, 110, 255);  // a bulb flashing white-hot
constexpr uint32_t SPARK     = RGBW32(255, 200, 140, 255);  // glitter / spray highlight

// small integer hash: stateless "random" that stays the same for the same input
inline uint32_t vhash(uint32_t x) {
  x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
  return x;
}

// fill out[] with the non-black color slots (if "My colors" is ticked) or the given defaults.
// Returns how many colors (>= 1).
uint8_t vegasColors(bool mine, uint32_t out[3], const uint32_t *defs, uint8_t nDefs) {
  uint8_t n = 0;
  if (mine) for (uint8_t s = 0; s < 3; s++) if (SEGCOLOR(s)) out[n++] = SEGCOLOR(s);
  if (n) return n;
  for (uint8_t k = 0; k < nDefs && k < 3; k++) out[k] = defs[k];
  return nDefs < 3 ? nDefs : 3;
}

// draw a soft dot at a fractional position (adds to what's there), wraps around the strip
void softDot(float x, uint32_t c, int len) {
  while (x < 0) x += len;
  while (x >= len) x -= len;
  const int i = (int)x;
  const uint8_t f = (uint8_t)((x - i) * 255.0f);
  SEGMENT.setPixelColor(i, color_blend(SEGMENT.getPixelColor(i), c, 255 - f));
  const int j = (i + 1) % len;
  SEGMENT.setPixelColor(j, color_blend(SEGMENT.getPixelColor(j), c, f));
}

// ---------------------------------------------------------------- Vegas Marquee
// Casino-sign light bulbs. A classic three-circuit chaser (two bulbs on, one off, rolling along),
// and with "Show changes" up it runs a sign's routine: chase, chase back, alternate blink,
// fill-and-empty, flash, and sparkle. "Filament glow" makes the bulbs warm up and cool down
// like real incandescent bulbs, so the off ones never go quite dark.
//   Chase speed, Bulb spacing (1 = every pixel is a bulb, up to 1 bulb in 4 pixels),
//   Show changes (0 = chase only; higher = changes routine more often)
//   Colors (My colors): 1 = bulbs (default gold), 2 = sign background between bulbs (default dark),
//   3 = flash (default white-hot)
struct Marquee { uint32_t sceneStart; uint32_t last; uint8_t scene; };

void mode_vegas_marquee() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(Marquee) + len)) { staticFallback(); return; }
  Marquee *st = reinterpret_cast<Marquee *>(SEGENV.data);
  uint8_t *lvl = SEGENV.data + sizeof(Marquee);            // bulb brightness, one per bulb
  const uint32_t now = strip.now;
  const bool filament = SEGMENT.check1, mine = SEGMENT.check2;
  const uint32_t bulb  = mine && SEGCOLOR(0) ? SEGCOLOR(0) : GOLD;
  const uint32_t bg    = mine ? SEGCOLOR(1) : BLACK;
  const uint32_t flash = mine && SEGCOLOR(2) ? SEGCOLOR(2) : BULB_HOT;
  const int cell = 1 + (SEGMENT.intensity >> 6);           // pixels per bulb: 1..4
  const int nb = (len + cell - 1) / cell;

  if (SEGENV.call == 0) { st->sceneStart = now; st->last = now; st->scene = 0; }
  // when the show started: shared with the other strips running Vegas Marquee at this Speed, so
  // the chase steps and the routines change together on every strip
  st->sceneStart = fxMark(SX_MARQUEE, 0, SEGMENT.speed, st->sceneStart);
  const uint32_t stepMs = 420 - (uint32_t)SEGMENT.speed * 3 / 2;  // 420 .. 38 ms per step
  uint32_t el = now - st->sceneStart;                       // time into the routine
  if (SEGMENT.custom1) {
    const uint32_t dur = 2500 + (uint32_t)(255 - SEGMENT.custom1) * 50;  // ~15 s .. 2.5 s per routine
    st->scene = (el / dur) % 6;
    el %= dur;
  } else st->scene = 0;
  const uint32_t steps = el / stepMs;
  const uint32_t fillMs = 1200 + stepMs * 10;               // fill / empty sweep time

  uint32_t color = bulb;
  if (st->scene == 4 && ((steps >> 1) & 1)) color = flash;   // every other flash is white-hot

  // filament: how far a bulb can warm up / cool down since the last frame
  uint32_t dt = now - st->last;
  st->last = now;
  if (dt > 200) dt = 200;
  const uint16_t up = filament ? (uint16_t)min<uint32_t>(255, dt * 255 / 45 + 1) : 255;
  const uint16_t down = filament ? (uint16_t)min<uint32_t>(255, dt * 255 / 140 + 1) : 255;

  for (int b = 0; b < nb; b++) {
    uint8_t target = 0;
    switch (st->scene) {
      case 0: target = ((b + 3 - steps % 3) % 3) ? 255 : 0; break;               // chase
      case 1: target = ((b + steps) % 3) ? 255 : 0; break;                        // chase back
      case 2: target = ((b + steps / 3) & 1) ? 255 : 0; break;                    // alternate blink
      case 3: {                                                                   // fill, then empty
        const uint32_t p = el % (2 * fillMs);
        const int edge = (int)((uint64_t)(p % fillMs) * (nb + 1) / fillMs);
        target = (p < fillMs) == (b < edge) ? 255 : 0;
        break;
      }
      case 4: target = (steps & 1) ? 0 : 255; break;                              // flash
      default: {                                                                  // sparkle
        const uint32_t h = vhash(b * 2654435761u + (now / (stepMs + 40)) * 40503u);
        target = (h & 0xFF) < 40 ? 255 : 120;
        break;
      }
    }
    uint8_t &l = lvl[b];
    if (l < target) l = (target - l > up) ? l + up : target;
    else if (l > target) l = (l - target > down) ? l - down : target;
  }

  // a bulb that's off still glows faintly with filament on
  const uint32_t offC = filament ? color_add(bg, color_fade(color, 14, true)) : bg;
  for (int i = 0; i < len; i++) {
    if (i % cell) { SEGMENT.setPixelColor(i, bg); continue; }
    const uint8_t l = lvl[i / cell];
    // incandescent light rises faster than linear with filament heat
    const uint8_t k = filament ? (uint8_t)(((uint16_t)l * l + 255) >> 8) : l;
    SEGMENT.setPixelColor(i, color_blend(offC, color, k));
  }
}
const char _data_vegas_marquee[] PROGMEM =
  "Vegas Marquee@Chase speed,Bulb spacing,Show changes,,,Filament glow,My colors;Bulbs,Background,Flash;;1;"
  "sx=150,ix=64,c1=160,o1=1,o2=0";

// ---------------------------------------------------------------- Neon Sign
// A row of neon tubes in classic sign colors with the faint buzz of real neon. When the effect
// starts the tubes stutter on one at a time. With Animation up it runs like an animated sign:
// tubes light one after another, hold, blink three times, go dark, repeat (0 = always on).
// "Faulty tubes" now and then makes one tube flicker like it's on its way out.
//   Animation, Tube length (4-35 pixels, 1 dark pixel between tubes), Faulty tubes
//   Colors (My colors): tubes cycle through slots 1-3. Default: pink, blue, red-orange, lime,
//   violet, turquoise
void mode_neon_sign() {
  const int len = SEGLEN;
  if (len < 1) { staticFallback(); return; }
  static const uint32_t NEON[6] = {
    RGBW32(255, 0, 70, 0),    // hot pink
    RGBW32(0, 80, 255, 0),    // electric blue
    RGBW32(255, 30, 0, 0),    // neon red-orange (the real neon gas color)
    RGBW32(90, 255, 0, 0),    // lime
    RGBW32(150, 0, 255, 0),   // violet
    RGBW32(0, 255, 150, 0),   // turquoise
  };
  uint32_t mineCols[3];
  uint8_t n = 0;
  if (SEGMENT.check1) for (uint8_t s = 0; s < 3; s++) if (SEGCOLOR(s)) mineCols[n++] = SEGCOLOR(s);
  const uint32_t *cols = n ? mineCols : NEON;
  if (!n) n = 6;

  const uint32_t now = strip.now;
  if (SEGENV.call == 0) SEGENV.step = now;                  // power-on time
  // shared with the other strips running Neon Sign at this Speed, so the sign animates in step
  SEGENV.step = fxMark(SX_NEON, 0, SEGMENT.speed, SEGENV.step);
  const uint32_t on = now - SEGENV.step;
  const int tl = 4 + (SEGMENT.intensity >> 3);              // tube length 4..35
  const int pitch = tl + 1;
  const int nt = (len + pitch - 1) / pitch;

  // animated sign: build (5u), hold (6u), blink x3 (3u), dark (1u)
  int lit = nt;                 // tubes 0..lit-1 are on
  bool all = true;              // whole sign on (false while blinking off or dark)
  int igniting = -1;            // tube just switched on: stutters
  uint32_t ignAge = 0;
  if (SEGMENT.speed) {
    const uint32_t u = 1300 - (uint32_t)SEGMENT.speed * 9 / 2;   // 1300 .. 152 ms
    const uint32_t ph = on % (15 * u);
    if (ph < 5 * u) {
      const uint32_t per = 5 * u / nt + 1;
      lit = ph / per + 1;
      igniting = lit - 1;
      ignAge = ph % per;
    } else if (ph < 11 * u) {
      // hold
    } else if (ph < 14 * u) {
      all = ((ph - 11 * u) / (u / 2)) % 2 == 0;
    } else {
      all = false;
    }
  }

  // which tube is faulty right now (changes every 4 s, only some windows have a fault)
  const uint32_t win = now / 4000;
  const uint32_t wh = vhash(win * 7919u + SEGENV.step);
  const bool faultNow = SEGMENT.custom1 && (wh & 0xFF) < SEGMENT.custom1 && (now % 4000) < 300 + ((wh >> 8) & 0x7FF);
  const int faulty = faultNow ? (int)((wh >> 20) % nt) : -1;

  for (int i = 0; i < len; i++) {
    const int t = i / pitch, p = i % pitch;
    if (p == tl) { SEGMENT.setPixelColor(i, BLACK); continue; }    // gap between tubes
    uint8_t bri = 0;
    if (all && t < lit) {
      bri = 224 + (perlin8(t * 211 + p * 9, now >> 1) >> 3);        // gentle buzz: 224..255
      // power-on: each tube stutters on after its own small delay
      const uint32_t delay = 120 + vhash(t + 17) % 1300;
      if (on < delay) bri = 0;
      else if (on < delay + 260 && (vhash((on / 33) * 31 + t) & 3) == 0) bri = 0;
      // the tube the animation just lit stutters on too
      if (t == igniting && ignAge < 220 && (vhash((on / 30) * 17 + t) & 1)) bri = 0;
      // failing tube: rapid irregular flicker, dimmer when it does light
      if (t == faulty) {
        const uint8_t h = vhash((now / 28) * 131 + t) & 7;
        bri = h < 3 ? 0 : (h < 5 ? 70 : 200);
      }
    }
    if (!bri) { SEGMENT.setPixelColor(i, BLACK); continue; }
    // the ends of a tube (electrodes) glow a little less
    if (p == 0 || p == tl - 1) bri = sc8(bri, 175);
    SEGMENT.setPixelColor(i, color_fade(cols[t % n], bri, true));
  }
}
const char _data_neon_sign[] PROGMEM =
  "Neon Sign@Animation,Tube length,Faulty tubes,,,My colors;!,!,!;;1;sx=90,ix=96,c1=60,o1=0";

// ---------------------------------------------------------------- Jackpot
// A slot machine. The strip is split into reels (3 by default) showing colored symbols: cherry
// red, orange, plum, emerald, sapphire and a white BAR. All reels spin, then stop one after
// another with a little bounce. Three of a kind is a jackpot: the machine strobes gold, then
// gold lights chase along the whole strip with a shower of sparkling coins. Otherwise it holds
// the result for a moment (center symbols bright, the rest dim) and spins again.
//   Pace, Jackpot odds (0 = about 1 spin in 30, max = most spins), Reels (3-7)
struct Reel { float p0, pf, v; uint32_t stop; };     // v: this reel's spin speed (pixels per ms)
struct SlotGame { uint32_t start, end; uint8_t nr, win; uint8_t sym[8]; Reel reel[8]; };
constexpr uint8_t NSYM = 6;
const uint32_t SYMBOLS[NSYM] = {
  RGBW32(255, 0, 10, 0),     // cherry
  RGBW32(255, 85, 0, 0),     // orange
  RGBW32(150, 0, 255, 0),    // plum
  RGBW32(0, 220, 30, 0),     // emerald
  RGBW32(0, 60, 255, 0),     // sapphire
  RGBW32(40, 40, 40, 255),   // BAR (white chip)
};
// symbol order on reel r: a different shuffle per reel
inline uint8_t reelSym(uint8_t r, int k) { return (uint8_t)((k * 5 + r * 2) % NSYM); }

void mode_jackpot() {
  const int len = SEGLEN;
  if (len < 4 || !SEGENV.allocateData(sizeof(SlotGame))) { staticFallback(); return; }
  SlotGame *g = reinterpret_cast<SlotGame *>(SEGENV.data);
  const uint32_t now = strip.now;
  int nr = 3 + ((SEGMENT.custom1 * 5) >> 8);               // reels 3..7
  if (nr > len / 4) nr = len / 4;
  if (nr < 1) nr = 1;
  const int L = len / nr - (nr > 1 ? 1 : 0);                // pixels per reel window (1-pixel frame between)
  const int s = max(2, (L + 1) / 3);                        // pixels per symbol: 3 symbols in view
  const float C = (float)s * NSYM;                          // one turn of the reel, in pixels
  const float v = s * (8.0f + SEGMENT.speed / 32.0f) / 1000.0f;  // spin speed, pixels per ms
  const uint32_t A = 300, D = 450;                          // spin-up and slow-down times, ms

  // ---- new round: every strip with Jackpot at this Speed plays the same game together, on every
  // board. The deal (the outcome, and when each reel stops) comes from when the round started, so
  // every strip in the round deals the same one; each reel spins a touch faster or slower to land
  // on its symbol right then.
  const bool fresh = SEGENV.call == 0 || g->nr != nr;
  uint32_t roundAt = fresh ? now - 100000 : g->start;
  const uint32_t due = !fresh && now - g->end < 1000 ? g->end : now;   // the next round starts as this one ends
  if (fxRound(SX_JACKPOT, SEGMENT.speed, roundAt, fresh || (int32_t)(now - g->end) >= 0, fresh ? UINT32_MAX : 3000, due)) {
    g->nr = nr;
    g->start = roundAt;
    uint32_t h = stormHash(roundAt * 2654435761u ^ (SEGMENT.speed * 40503u + 17));
    auto rnd = [&](uint32_t lim) { h = stormHash(h + 0x9e3779b9u); return (uint8_t)((((h >> 8) & 0xFFFF) * lim) >> 16); };
    const uint8_t odds = 8 + ((SEGMENT.intensity * 3) >> 2);   // chance out of 256: 8..199
    g->win = rnd(256) < odds;
    if (g->win) {
      const uint8_t sy = rnd(NSYM);
      for (int r = 0; r < nr; r++) g->sym[r] = sy;
    } else {
      for (int r = 0; r < nr; r++) g->sym[r] = rnd(NSYM);
      if (rnd(256) < 100) for (int r = 1; r < nr - 1; r++) g->sym[r] = g->sym[0];   // near miss
      bool same = nr > 1;
      for (int r = 1; r < nr; r++) if (g->sym[r] != g->sym[0]) same = false;
      if (same) g->sym[nr - 1] = (g->sym[0] + 1 + rnd(NSYM - 1)) % NSYM;      // not a win
    }
    const uint32_t base = 1600 - SEGMENT.speed * 3;            // 1600 .. 835 ms
    const uint32_t stagger = 650 - (SEGMENT.speed * 3) / 2;    // 650 .. 268 ms
    uint32_t stop = 0;
    for (int r = 0; r < nr; r++) {
      Reel &rl = g->reel[r];
      // where the result symbol sits centered in the window
      int k = 0;
      while (reelSym(r, k) != g->sym[r]) k++;
      float pf = (float)(k * s + s / 2 - L / 2);
      while (pf < 0) pf += C;
      rl.p0 = fresh ? (float)((hw_random8(NSYM) * s + s / 2 - L / 2 + (int)C * 2) % (int)C) : rl.pf;
      rl.pf = pf;
      // when it stops: one after another, a little later at random (the same on every strip)
      stop = (r == 0 ? base : stop + stagger) + stormHash(roundAt * 31u + r * 977u + 5) % 240;
      rl.stop = stop;
      // spin a touch faster or slower to land on the symbol then (never much slower than its speed)
      float need = fmodf(pf - rl.p0, C); if (need < 0) need += C;
      const float run = rl.stop - A / 2.0f - D / 2.0f;       // the reel covers v * run pixels
      float turns = roundf((v * run - need) / C);
      while (need + turns * C < 0.7f * v * run) turns += 1;
      rl.v = (need + turns * C) / run;
    }
    g->end = roundAt + stop + 400 + (g->win ? 5600 : 1500);
  }

  const uint32_t t = now - g->start;
  const uint32_t settled = g->reel[nr - 1].stop + 400;
  const bool done = t >= settled;
  const uint32_t after = done ? t - settled : 0;
  const bool jackpot = done && g->win;
  const uint32_t frame = jackpot && after < 1400 && (after / 70) % 2 == 0 ? GOLD : RGBW32(40, 22, 0, 12);

  for (int r = 0; r < nr; r++) {
    const Reel &rl = g->reel[r];
    float p;
    const float rv = rl.v;
    if (t < A) p = rl.p0 + rv * t * t / (2.0f * A);
    else if (t + D < rl.stop) p = rl.p0 + rv * (A / 2.0f) + rv * (t - A);
    else if (t < rl.stop) {
      const float x = (float)(t - (rl.stop - D)) / D;
      p = rl.p0 + rv * (A / 2.0f) + rv * (rl.stop - D - A) + rv * D * (x - x * x / 2.0f);
    } else {
      const float a = (float)(t - rl.stop);                       // bounce: a little past, then back
      p = rl.pf + (a < 600 ? 0.15f * s * sinf(a * 0.022f) * expf(-a * 0.009f) : 0.0f);
    }
    const bool spinning = t < rl.stop;
    const int x0 = r * (L + 1);
    float xc = fmodf(L / 2 + p + 0.5f, C);                       // which symbol is on the payline
    if (xc < 0) xc += C;
    const int kc = (int)(xc / s);
    for (int j = 0; j < L && x0 + j < len; j++) {
      float x = fmodf(j + p + 0.5f, C);
      if (x < 0) x += C;
      const int k = (int)(x / s);
      const float in = x - k * s;
      uint32_t c = SYMBOLS[reelSym(r, k)];
      if (s >= 4 && in >= s - 1) c = BLACK;                     // gap between symbols
      else if (spinning) c = color_fade(c, 200, true);           // motion blur look
      if (done) {
        const bool center = k == kc;
        if (!center) c = color_fade(c, jackpot ? 40 : 70, true);  // the rest dims: the payline shows
        else if (!jackpot) c = color_fade(c, 190 + (sin8_t(after >> 2) >> 2), true);
      }
      SEGMENT.setPixelColor(x0 + L - 1 - j, c);             // drawn back to front: symbols roll toward the end
    }
    if (nr > 1 && r < nr - 1 && x0 + L < len) SEGMENT.setPixelColor(x0 + L, frame);
  }
  for (int i = nr * (L + 1) - (nr > 1 ? 1 : 0); i < len; i++) SEGMENT.setPixelColor(i, frame);  // leftover pixels

  // jackpot: strobe, then a gold chase over everything with sparkling coins
  if (jackpot) {
    if (after < 1400) {
      if ((after / 70) % 2 == 0) for (int i = 0; i < len; i++) SEGMENT.setPixelColor(i, color_blend(SEGMENT.getPixelColor(i), BULB_HOT, 150));
    } else {
      const uint32_t chase = (after / 60) % 3;
      const uint8_t fade = after > 5000 ? (uint8_t)min<uint32_t>(255, (after - 5000) * 255 / 600) : 0;
      for (int i = 0; i < len; i++) {
        uint32_t c = SEGMENT.getPixelColor(i);
        if ((i + 3 - chase) % 3 == 0) c = color_blend(c, GOLD, 255 - fade);   // chases toward the end
        const uint32_t h = vhash(i * 977u + (after / 45) * 7151u);
        if ((h & 0xFF) < 12) c = color_blend(c, SPARK, 255 - fade);  // coins
        SEGMENT.setPixelColor(i, c);
      }
    }
  }
}
const char _data_jackpot[] PROGMEM = "Jackpot@Pace,Jackpot odds,Reels;;;1;sx=128,ix=60,c1=0";

// ---------------------------------------------------------------- Roulette
// A roulette wheel along the strip: red and black pockets with a green zero every 37 pockets,
// turning one way while a white ball races the other way. The ball slows, drops, rattles across
// a few pockets and settles. The winning pocket flashes and every pocket of the winning color
// lights up, then the croupier spins again.
//   Spin speed, Pocket size (2-9 pixels)
//   Colors (My colors): 1 = red pockets, 2 = black pockets, 3 = zero. Defaults red, dark, green.
struct Wheel { uint32_t start; float b0, w0, vb0, tDrop, bDrop, target; uint16_t win; uint8_t phase; };

void mode_roulette() {
  const int len = SEGLEN;
  if (len < 6 || !SEGENV.allocateData(sizeof(Wheel))) { staticFallback(); return; }
  Wheel *w = reinterpret_cast<Wheel *>(SEGENV.data);
  const uint32_t now = strip.now;
  const bool mine = SEGMENT.check1;
  const uint32_t red  = mine && SEGCOLOR(0) ? SEGCOLOR(0) : RGBW32(255, 0, 0, 0);
  const uint32_t blk  = mine ? SEGCOLOR(1) : BLACK;
  const uint32_t zero = mine && SEGCOLOR(2) ? SEGCOLOR(2) : RGBW32(0, 200, 30, 0);
  const uint32_t BALL = RGBW32(200, 200, 200, 255);
  int pw = 2 + (SEGMENT.intensity >> 5);                     // pocket width 2..9
  if (pw > len / 3) pw = max(1, len / 3);
  const int np = len / pw;                                   // pockets on the wheel
  const float W = (float)np * pw;                            // wheel circumference, pixels
  const float tauB = 2200.0f, tauW = 5000.0f;                // how quickly ball and wheel slow (ms)
  const float vDrop = pw * 0.006f + 0.02f;                   // ball drops below this speed (px/ms)
  const float settleMs = 1300.0f, showMs = 2800.0f;

  if (SEGENV.call == 0 || w->vb0 <= 0) {
    w->b0 = hw_random16(len); w->w0 = 0; w->phase = 2; w->start = now - 100000; w->tDrop = 0;
  }
  float t = (float)(now - w->start);
  // ball and wheel, both slowing exponentially (wheel turns backwards, slowly)
  auto wheelAt = [&](float tt) { return w->w0 - w->vb0 * 0.18f * tauW * (1.0f - expf(-tt / tauW)); };
  // new spin: when this wheel's last one is over; every strip with Roulette at this Speed spins
  // together (a strip that's done joins a spin another strip just started)
  uint32_t spinAt = w->start;
  const bool over = w->phase == 2 && t > w->tDrop + settleMs + showMs;
  const uint32_t due = w->start + (uint32_t)(w->tDrop + settleMs + showMs);   // when the last spin ended
  if (fxRound(SX_ROULETTE, SEGMENT.speed, spinAt, over, SEGENV.call == 0 ? UINT32_MAX : 3000, over && now - due < 1000 ? due : now)) {
    // start from where the ball and wheel are now
    const float wNow = wheelAt(t);
    float bNow = w->phase == 2 && w->vb0 > 0 ? w->target + wNow : w->b0;
    w->w0 = fmodf(wNow, W); if (w->w0 < 0) w->w0 += W;
    w->b0 = fmodf(bNow, (float)len); if (w->b0 < 0) w->b0 += len;
    w->vb0 = max(0.12f, len * 0.0011f) * (0.55f + SEGMENT.speed / 300.0f);   // px per ms
    w->start = spinAt; t = (float)(now - spinAt);
    w->tDrop = tauB * logf(w->vb0 / vDrop);
    if (w->tDrop < 1200) w->tDrop = 1200;
    w->phase = 0;
  }
  const float wNow = wheelAt(t);
  float ball;            // screen position of the ball
  float ballV = 0;       // ball speed, for its tail
  if (w->phase == 0 && t < w->tDrop) {
    ball = w->b0 + w->vb0 * tauB * (1.0f - expf(-t / tauB));
    ballV = w->vb0 * expf(-t / tauB);
  } else {
    if (w->phase == 0) {
      // the drop: note where the ball is on the wheel and pick its pocket a few hops ahead
      const float bScreen = w->b0 + w->vb0 * tauB * (1.0f - expf(-w->tDrop / tauB));
      float bw = fmodf(bScreen - wheelAt(w->tDrop), W); if (bw < 0) bw += W;
      w->bDrop = bw;
      int k = ((int)(bw / pw) + 1 + hw_random8(3)) % np;
      w->win = k;
      w->target = k * pw + pw / 2.0f;
      if (w->target < bw) w->target += W;    // keep moving forward
      w->phase = 1;
    }
    const float a = t - w->tDrop;
    float bw;
    if (a < settleMs) {
      // rattle: hops over the pockets toward the target, bouncing back and forth, dying out
      const float x = a / settleMs;
      const float ease = 1.0f - (1.0f - x) * (1.0f - x);
      const float bounce = (w->target - w->bDrop) * 0.35f * cosf(a * 0.02f) * expf(-a * 0.004f);
      bw = w->bDrop + (w->target - w->bDrop) * ease + bounce * (1.0f - x);
    } else {
      bw = w->target;
      w->phase = 2;
    }
    ball = bw + wNow;
  }

  // draw the wheel
  const bool show = w->phase == 2;
  const uint8_t winKind = (w->win % 37 == 0) ? 0 : ((w->win & 1) ? 1 : 2);   // 0 zero, 1 red, 2 black
  const float showT = t - w->tDrop - settleMs;
  for (int i = 0; i < len; i++) {
    float xw = fmodf(i + 0.5f - wNow, W); if (xw < 0) xw += W;
    const int k = (int)(xw / pw) % np;
    const uint8_t kind = (k % 37 == 0) ? 0 : ((k & 1) ? 1 : 2);
    uint32_t c = kind == 0 ? zero : (kind == 1 ? red : blk);
    uint8_t bri = 150;
    if (show) {
      bri = kind == winKind ? 255 : 70;
      if (k == w->win) bri = ((uint32_t)showT / 220) % 2 ? 255 : 90;   // winning pocket flashes
      if (k == w->win && kind == 2 && !blk) c = RGBW32(60, 60, 60, 60); // a black win still shows
    }
    if (pw >= 4 && (int)xw % pw == pw - 1) bri >>= 2;                   // pocket dividers
    SEGMENT.setPixelColor(i, color_fade(c, bri, true));
  }
  // the ball, with a short tail while it's racing
  if (ballV > 0.05f) {
    const int tail = min(6, (int)(ballV * 25));
    for (int k = tail; k >= 1; k--) softDot(ball - k, color_fade(BALL, 200 - k * 30, true), len);
  }
  softDot(ball, BALL, len);
}
const char _data_roulette[] PROGMEM =
  "Roulette@Spin speed,Pocket size,,,,My colors;Red,Black,Zero;;1;sx=128,ix=64,o1=0";

// ---------------------------------------------------------------- Dancing Fountains
// Rows of water jets doing a fountain show: waves rolling down the line, everything bursting
// together, call-and-response, rapid "shooters" one after another, and a big finale. Each jet
// leaps and falls with gravity and leaves a mist behind; the crowns sparkle. With "Dance to
// music" ticked (needs the mic / AudioReactive) every jet follows its own slice of the music.
//   Tempo, Jets (fewer/more), Jet height
//   Colors (My colors): 1 = water (default icy white), 2 = underwater lights (default blue)
struct Jet { float h, v; };
constexpr uint8_t MAX_JETS = 48;

void mode_dancing_fountains() {
  const int len = SEGLEN;
  if (len < 3 || !SEGENV.allocateData(sizeof(Jet) * MAX_JETS + sizeof(uint32_t))) { staticFallback(); return; }
  Jet *jets = reinterpret_cast<Jet *>(SEGENV.data);
  uint32_t *last = reinterpret_cast<uint32_t *>(SEGENV.data + sizeof(Jet) * MAX_JETS);
  const uint32_t now = strip.now;
  static const uint32_t DEF[2] = { RGBW32(120, 190, 255, 200), RGBW32(0, 40, 255, 0) };
  uint32_t cols[3];
  const uint8_t nc = vegasColors(SEGMENT.check2, cols, DEF, 2);
  const uint32_t water = cols[0], light = nc > 1 ? cols[1] : DEF[1];

  const int spacing = 10 + (255 - SEGMENT.intensity) / 6;   // pixels per jet: 10..52
  const int nj = constrain(len / spacing, 1, (int)MAX_JETS);
  const float span = (float)len / nj;
  const float hMax = span * (0.2f + 0.3f * SEGMENT.custom1 / 255.0f);   // reach either side
  const uint32_t beatMs = 120000UL / (120 + SEGMENT.speed);  // 60..160 beats a minute
  const float bpm = 60000.0f / beatMs;
  const float g = 4.0f * (bpm / 90.0f) * (bpm / 90.0f) / 1e6f;   // gravity, height per ms^2
  const auto shoot = [&](Jet &j, float h) { if (j.h < h) j.v = sqrtf(2.0f * g * (h - j.h)) ; };

  if (SEGENV.call == 0) { SEGMENT.fill(BLACK); *last = now; }
  uint32_t dtMs = now - *last;
  *last = now;
  if (dtMs > 100) dtMs = 100;
  const float dt = (float)dtMs;

  // ---- music
  um_data_t *um = nullptr;
  const uint8_t *fft = nullptr;
  if (SEGMENT.check1 && UsermodManager::getUMData(&um, USERMOD_ID_AUDIOREACTIVE) && um && um->u_size >= 3)
    fft = (const uint8_t *)um->u_data[2];

  // ---- choreography: 5 routines of 8 beats each (integer clock: stays smooth after weeks)
  const uint32_t beat = now / beatMs;
  const float beats = (beat % 64) + (float)(now % beatMs) / beatMs;   // wraps every 64 beats
  const uint8_t routine = (beat / 8) % 5;
  const bool onBeat = beat != (now - dtMs) / beatMs;
  const uint32_t halfMs = beatMs / 2;
  const uint32_t half = now / halfMs;
  const bool onHalf = half != (now - dtMs) / halfMs;

  for (int j = 0; j < nj; j++) {
    Jet &jt = jets[j];
    if (fft) {
      const uint8_t band = 1 + (j * 13) / max(1, nj - 1);     // bands 1..14
      const float lv = fft[min((int)band, 15)] / 255.0f;
      const float target = (lv - 0.06f) * 1.4f;                // quiet bands stay down
      if (target > jt.h + 0.05f) shoot(jt, min(1.0f, target));
    } else switch (routine) {
      case 0: {   // wave rolling down the line
        const float ph = beats * 0.5f - j * 0.15f;           // each jet a bit behind the last
        const float target = 0.15f + 0.8f * (0.5f + 0.5f * sinf(ph * 6.2832f));
        jt.h += (target - jt.h) * min(1.0f, dt / 120.0f); jt.v = 0;
        break;
      }
      case 1:     // everything together on the beat
        if (onBeat) shoot(jt, (beat & 3) == 3 ? 1.0f : 0.7f);
        break;
      case 2:     // call and response
        if (onBeat && (int)((beat + j) & 1)) shoot(jt, 0.85f);
        break;
      case 3:     // shooters running down the line, two per beat
        if (onHalf && (int)(half % nj) == j) shoot(jt, 1.0f);
        if (onHalf && nj > 6 && (int)((half + nj / 2) % nj) == j) shoot(jt, 1.0f);
        break;
      default: {  // finale: rising ripples, then everything to the top
        const uint32_t b = beat % 8;
        if (b < 6) { if (onBeat) shoot(jt, 0.3f + b * 0.11f + ((j & 1) ? 0.05f : 0)); }
        else if (jt.v <= 0 && jt.h < 0.9f) shoot(jt, 1.0f);
        break;
      }
    }
    // gravity
    if (!(routine == 0 && !fft)) {
      jt.h += jt.v * dt - 0.5f * g * dt * dt;
      jt.v -= g * dt;
      if (jt.h <= 0) { jt.h = 0; jt.v = 0; }
      if (jt.h > 1.05f) { jt.h = 1.05f; if (jt.v > 0) jt.v = 0; }
    }
  }

  // ---- draw: mist fades, jets drawn on top
  SEGMENT.fadeToBlackBy(28);
  for (int j = 0; j < nj; j++) {
    const Jet &jt = jets[j];
    if (jt.h <= 0.01f) continue;
    const float c = (j + 0.5f) * span;
    const float r = jt.h * hMax + 0.6f;
    const int lo = max(0, (int)(c - r - 1)), hi = min(len - 1, (int)(c + r + 1));
    for (int i = lo; i <= hi; i++) {
      const float d = fabsf(i + 0.5f - c);
      if (d > r + 0.5f) continue;
      const float x = d / r;                                  // 0 at the jet, 1 at the spray edge
      // lit from below at the base, white water higher up, brightest foam at the crown
      uint32_t px = color_blend(light, water, (uint8_t)min(255.0f, 90 + x * 200));
      uint8_t bri = (uint8_t)(110 + 145 * x);
      if (d > r - 0.5f) bri = (uint8_t)(bri * max(0.0f, (r + 0.5f - d)));   // soft edge
      if (jt.v < 0) bri = (uint8_t)(bri * (0.65f + 0.35f * jt.h));           // falling water thins
      px = color_fade(px, bri, true);
      if (x > 0.7f && (vhash(i * 7919u + (now / 40) * 104729u) & 0xFF) < 70) px = color_blend(px, SPARK, 180);
      // keep the brighter of mist and jet
      const uint32_t old = SEGMENT.getPixelColor(i);
      const auto lum = [](uint32_t q) { return ((q >> 16) & 0xFF) + ((q >> 8) & 0xFF) + (q & 0xFF) + ((q >> 24) & 0xFF) * 2; };
      SEGMENT.setPixelColor(i, lum(px) >= lum(old) ? px : old);
    }
  }
}
const char _data_dancing_fountains[] PROGMEM =
  "Dancing Fountains@Tempo,Jets,Jet height,,,Dance to music,My colors;Water,Lights;;1f;"
  "sx=110,ix=140,c1=200,o1=0,o2=0";

// ---------------------------------------------------------------- Showgirl Sparkle
// Feathers and sequins: soft plumes of pink, gold and violet sway along the strip while
// sequins catch the light and glint. Every few seconds a "spotlight" sweeps across and the
// sequins it passes flash in a wave.
//   Shimmer (speed), Sequins (how many), Feather size
//   Colors (My colors): the plume colors. Default hot pink, gold, violet.
void mode_showgirl_sparkle() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(len + sizeof(uint32_t))) { staticFallback(); return; }
  uint32_t *last = reinterpret_cast<uint32_t *>(SEGENV.data);
  uint8_t *spark = SEGENV.data + sizeof(uint32_t);
  const uint32_t now = strip.now;
  static const uint32_t DEF[3] = { RGBW32(255, 0, 110, 0), RGBW32(255, 110, 0, 90), RGBW32(130, 0, 255, 0) };
  uint32_t cols[3];
  const uint8_t n = vegasColors(SEGMENT.check1, cols, DEF, 3);

  if (SEGENV.call == 0) *last = now;
  const uint32_t t = (uint32_t)now * (SEGMENT.speed + 16) >> 8;
  const uint16_t cell = 8 + (SEGMENT.custom1 >> 2);          // pixels per plume: 8..71
  const uint16_t step = 256 / cell;                          // noise units per pixel

  // sweeping spotlight: crosses the strip, then rests
  const uint32_t sweepMs = 2600 - SEGMENT.speed * 6;          // 2600 .. 1070 ms to cross
  const uint32_t cyc = now % (sweepMs * 3);
  const float spot = cyc < sweepMs ? (float)cyc / sweepMs * (len + 20) - 10 : -1000.0f;

  // sequins: decay and spawn ~60 times a second
  if (now - *last >= 16) {
    const uint8_t decay = 10 + (SEGMENT.speed >> 3);
    *last = now;
    for (int i = 0; i < len; i++) {
      spark[i] = spark[i] > decay ? spark[i] - decay : 0;
      int chance = 1 + (SEGMENT.intensity >> 4);                // per 1024
      if (fabsf(i - spot) < 4) chance += 120;
      if ((int)(vhash(i * 2246822519u + now * 3266489917u) & 1023) < chance) spark[i] = 255;
    }
  }

  for (int i = 0; i < len; i++) {
    // plume color: noise picks a spot along the color list, blending smoothly
    const uint8_t nz = perlin8(i * step - (t >> 2), t >> 3);
    const uint16_t pos = ((uint32_t)nz * n * 2 + (t >> 5)) % (n * 256);   // drifts through all the colors
    const uint8_t a = (pos >> 8) % n, f = pos & 0xFF;
    uint32_t c = n == 1 ? cols[0] : color_blend(cols[a], cols[(a + 1) % n], f);
    // feathers ripple in brightness
    const uint8_t br = 110 + (perlin8(i * step * 3 + 9000, (t >> 1) + 4000) >> 1);
    c = color_fade(c, br, true);
    if (spark[i]) c = color_blend(c, SPARK, spark[i]);
    SEGMENT.setPixelColor(i, c);
  }
}
const char _data_showgirl_sparkle[] PROGMEM =
  "Showgirl Sparkle@Shimmer,Sequins,Feather size,,,My colors;!,!,!;;1;sx=96,ix=128,c1=100,o1=0";

// ================================================================ Candy Land (237)
// Candy colors with white frosting from the W chip, in three looks picked with the Look slider:
//   0-63    Candy Path     - game-board spaces: 3 candy pixels and a frosting pixel, hopping one
//                            space at a time along the strip, with sugar sparkles on top
//   64-127  Gumdrop Pop    - soft pastel frosting drifting along while gumdrops pop up in random
//                            spots, flash white in the middle and melt away
//   128-191 Lollipop Swirl - stripes of 2 candy pixels and 1 frosting pixel drifting along and
//                            swaying back and forth
//   192-255 Tour           - the three in turn, 15 s each, with a short crossfade (the default)
//   Speed, Sprinkles (sugar glints on the candy, candy sprinkles on the frosting), Look
//   Checkbox "My colors": the candy colors come from slots 1-3 instead of the candy set
// Everything travels toward the end of the segment. Speed changes are smooth: the effect keeps
// its own clock ("candy time") that runs faster or slower with Speed.
struct Rgbw { float r, g, b, w; };
inline Rgbw unpackC(uint32_t c) { return { float((c >> 16) & 0xFF), float((c >> 8) & 0xFF), float(c & 0xFF), float(c >> 24) }; }
inline Rgbw mixC(const Rgbw &a, const Rgbw &b, float k) {
  return { a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, a.w + (b.w - a.w) * k };
}
inline Rgbw scaleC(const Rgbw &a, float k) { return { a.r * k, a.g * k, a.b * k, a.w * k }; }
inline uint8_t clamp8(float v) { return v <= 0.0f ? 0 : (v >= 255.0f ? 255 : (uint8_t)(v + 0.5f)); }
inline uint32_t packC(const Rgbw &c) { return RGBW32(clamp8(c.r), clamp8(c.g), clamp8(c.b), clamp8(c.w)); }
// stateless random number 0..1 from three integers
inline float h01(uint32_t a, uint32_t b, uint32_t c) {
  return (vhash(a * 2654435761u + vhash(b * 40503u + c * 0x9E3779B1u + 12345u)) >> 8) / 16777216.0f;
}
inline float easeC(float x) { return x * x * (3.0f - 2.0f * x); }

const uint32_t CANDY[8] = {
  RGBW32(255, 20, 60, 0),    // cherry
  RGBW32(255, 100, 0, 0),    // tangerine
  RGBW32(255, 190, 0, 0),    // lemon
  RGBW32(80, 220, 20, 0),    // lime
  RGBW32(20, 80, 255, 0),    // blueberry
  RGBW32(150, 30, 255, 0),   // grape
  RGBW32(255, 50, 150, 0),   // bubblegum
  RGBW32(40, 255, 150, 0),   // mint
};
const uint32_t PASTEL[4] = { RGBW32(255, 90, 170, 40), RGBW32(90, 255, 190, 40), RGBW32(255, 215, 90, 40), RGBW32(170, 120, 255, 40) };
const uint8_t SWIRL_ORDER[7] = { 0, 2, 4, 6, 3, 1, 5 };   // cherry, lemon, blueberry, bubblegum, lime, tangerine, grape
constexpr uint8_t MAX_GUMDROPS = 40;

struct CandyState { uint32_t last, ct; float rem; };
struct Gumdrop { float cen, env, tau; Rgbw col; };

struct CandyCtx {
  int len; uint32_t ct, now, seed; float den;
  Rgbw cand[8]; uint8_t nc; bool mine;
  Rgbw frost;
  Gumdrop drops[MAX_GUMDROPS]; uint8_t nd; bool dropsReady;
  // the colors each look cycles through: the user's slots, or the candy set
  Rgbw pathCol(uint32_t k) const { return mine ? cand[k % nc] : cand[k % 6]; }
  uint8_t pathN() const { return mine ? nc : 6; }
  Rgbw swirlCol(uint32_t k) const { return mine ? cand[k % nc] : cand[SWIRL_ORDER[k % 7]]; }
  uint8_t swirlN() const { return mine ? nc : 7; }
  Rgbw gumCol(float u) const { return cand[min((int)(u * nc), nc - 1)]; }   // all 8 candy colors (or the user's)
};

// sugar on top: white glints on the candy, candy-colored sprinkles on the frosting.
// Runs on real time so it twinkles the same at any Speed.
Rgbw sprinkle(const CandyCtx &x, Rgbw c, int i, float den, bool frosting) {
  const uint32_t L = 380;
  const uint32_t u = x.now + (uint32_t)(h01(i, x.seed, 1) * L);
  const uint32_t slot = u / L;
  if (h01(i, slot, x.seed + 2) >= den * 0.13f) return c;
  const float f = (float)(u % L) / L, k = (1.0f - f) * (1.0f - f);
  const Rgbw s = frosting ? x.gumCol(h01(i, slot, x.seed + 3)) : Rgbw{ 255, 255, 255, 255 };
  return mixC(c, s, k);
}

Rgbw candyPath(const CandyCtx &x, int i) {
  // one space (4 pixels) per beat of 1150 candy-ms, the hop eased over the first third of the beat
  const uint32_t beat = x.ct / 1150;
  float f = (float)(x.ct % 1150) / (1150.0f * 0.32f);
  if (f > 1.0f) f = 1.0f;
  const uint32_t np = x.pathN(), period = 4 * np;
  const uint32_t off = (beat % np) * 4 + (uint32_t)(easeC(f) * 4.0f);   // 0 .. period
  const uint32_t p = (uint32_t)i + 2 * period - off;                     // i - off, kept positive
  const bool frost = p % 4 == 3;
  return sprinkle(x, frost ? x.frost : x.pathCol((p / 4) % np), i, x.den, frost);
}

void gumdropSetup(CandyCtx &x) {
  int nd = (int)lroundf(x.len / 7.0f * (0.45f + x.den));
  nd = constrain(nd, 2, (int)MAX_GUMDROPS);
  x.nd = nd;
  for (int j = 0; j < nd; j++) {
    Gumdrop &d = x.drops[j];
    const uint32_t P = 2300 + (uint32_t)(h01(j, x.seed, 4) * 1700);       // candy-ms between pops
    const uint32_t tt = x.ct + (uint32_t)(h01(j, x.seed, 5) * P);
    const uint32_t cyc = tt / P;
    d.tau = (float)(tt % P) / 1000.0f;                                     // seconds since this pop
    d.cen = h01(j, cyc, x.seed + 6) * (x.len - 1);
    d.col = x.gumCol(h01(j, cyc, x.seed + 7));
    d.env = d.tau < 0.14f ? d.tau / 0.14f : expf(-(d.tau - 0.14f) * 2.3f);
  }
  x.dropsReady = true;
}

Rgbw gumdrop(CandyCtx &x, int i) {
  if (!x.dropsReady) gumdropSetup(x);
  // pastel frosting drifting along (one trip through the colors every ~22 s at speed 1)
  float u = i / 17.0f - (x.ct % 200000) * 0.000045f + (x.seed % 97) * 0.21f;
  u -= floorf(u);
  Rgbw c;
  if (x.mine) {
    const float v = u * x.nc; const int a = (int)v % x.nc;
    c = scaleC(mixC(x.cand[a], x.cand[(a + 1) % x.nc], v - (int)v), 0.3f);
    c.w += 12.0f;
  } else {
    const float v = u * 4; const int a = (int)v % 4;
    c = scaleC(mixC(unpackC(PASTEL[a]), unpackC(PASTEL[(a + 1) % 4]), v - (int)v), 0.3f);
  }
  for (int j = 0; j < x.nd; j++) {
    const Gumdrop &d = x.drops[j];
    if (d.env <= 0.01f) continue;
    const float dist = fabsf(i - d.cen), w = 1.0f - dist / 1.75f;
    if (w <= 0.0f) continue;
    const float k = w * d.env;
    c.r += d.col.r * k; c.g += d.col.g * k; c.b += d.col.b * k; c.w += d.col.w * k;
    if (dist < 0.6f && d.tau < 0.35f) c.w += 140.0f * (1.0f - d.tau / 0.35f);   // white flash in the middle
  }
  return c;
}

Rgbw lollipop(const CandyCtx &x, int i) {
  // 2.4 px per candy-second along the strip (wraps after 126 px: a whole number of stripe
  // cycles for 1, 2, 3 or 7 colors) plus a sway of +-7 px every 8 candy-seconds
  const float phase = (x.ct % 52500) * 0.0024f + sinf((x.ct % 8000) * (6.2831853f / 8000.0f)) * 7.0f;
  const float p = i - phase + 504.0f;                                      // kept positive
  const uint32_t q = (uint32_t)p;
  const float fr = p - q;
  const uint32_t ns = x.swirlN();
  auto at = [&](uint32_t s) { return s % 3 == 2 ? x.frost : x.swirlCol((s / 3) % ns); };
  const Rgbw c = mixC(at(q), at(q + 1), fr);                               // smooth as the stripes slide
  return sprinkle(x, c, i, x.den * 0.6f, (fr < 0.5f ? q : q + 1) % 3 == 2);
}

Rgbw candyLook(CandyCtx &x, uint8_t look, int i) {
  switch (look) {
    case 0:  return candyPath(x, i);
    case 1:  return gumdrop(x, i);
    default: return lollipop(x, i);
  }
}

void mode_candy_land() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(CandyState))) { staticFallback(); return; }
  CandyState *st = reinterpret_cast<CandyState *>(SEGENV.data);
  const uint32_t now = strip.now;
  if (SEGENV.call == 0) { st->last = now; st->ct = 4000; st->rem = 0.0f; }   // start with gumdrops already popping
  uint32_t dt = now - st->last;
  st->last = now;
  if (dt > 200) dt = 200;
  // candy time: Speed 128 = real time, 0 = a quarter, 255 = 1.75x; shared with the other strips
  // running Candy Land at this Speed, so the path, gumdrops and swirl move in step
  const float rate = 0.25f + SEGMENT.speed / 170.0f;
  const float adv = dt * rate + st->rem;
  st->ct += (uint32_t)adv;
  st->rem = adv - (uint32_t)adv;
  st->ct = fxClock(SX_CANDY, SEGMENT.speed, rate, st->ct);

  static CandyCtx x;              // big (gumdrops): static, not on the stack
  x.len = len; x.ct = st->ct; x.now = now; x.den = SEGMENT.intensity / 255.0f;
  x.seed = 1 + SEGMENT.start * 7919u;   // each segment sparkles differently
  x.frost = unpackC(WARM);
  x.nc = 0;
  if (SEGMENT.check1) for (uint8_t s = 0; s < 3; s++) if (SEGCOLOR(s)) x.cand[x.nc++] = unpackC(SEGCOLOR(s));
  x.mine = x.nc > 0;
  if (!x.mine) { for (uint8_t k = 0; k < 8; k++) x.cand[k] = unpackC(CANDY[k]); x.nc = 8; }
  x.dropsReady = false;

  const uint8_t look = SEGMENT.custom1 >> 6;     // 0 path, 1 gumdrop, 2 swirl, 3 tour
  uint8_t a = look, b = 255;
  float k = 1.0f;
  if (look == 3) {                                // tour: 15 s each, 1.4 s crossfade from the last one
    const uint32_t per = 15000, f = now % per;
    a = (now / per) % 3;
    if (f < 1400) { b = (a + 2) % 3; k = f / 1400.0f; }
  }
  for (int i = 0; i < len; i++) {
    Rgbw c = candyLook(x, a, i);
    if (b != 255) c = mixC(candyLook(x, b, i), c, k);
    SEGMENT.setPixelColor(i, packC(c));
  }
}
const char _data_candy_land[] PROGMEM =
  "Candy Land@Speed,Sprinkles,Look,,,My colors;!,!,!;;1;sx=128,ix=140,c1=255,o1=0";

// ================================================================ UCF Knights (238)
// A black and gold game-day effect that moves to sound through the microphone (AudioReactive):
// the drumline, music and the crowd. A beat is a sudden jump in the bass above the room's
// background noise (as in Boom Fireworks). Looks, picked with the Look slider:
//   0-63    Charge On     - every beat launches a gold charge from pixel 1 that races down the
//                           strip; harder hits run brighter, longer and faster, the biggest with a
//                           white-hot head; gold embers glow underneath with the loudness
//   64-127  Bounce House  - stadium sections (6 pixels and a gap) jump on the kick, alternating
//                           like the two sides of the stands, then drop with a couple of rebounds
//   128-191 Crowd Roar    - gold sparkles as loud as the crowd, a burst on each beat (white glints
//                           on big ones); when the noise stays up a gold wave sweeps down the strip
//   192-255 Tour          - the three in turn, 20 s each, with a short crossfade (the default)
// With no beat for a few seconds (between songs) it settles into slow gold and black stripes.
// Without the microphone (AudioReactive off) it plays its own game-day drumline.
//   Speed, Sensitivity (higher = quieter beats count), Look
//   Checkbox "My colors": slot 1 replaces the gold, slot 2 the white flash (another team's colors)
//   Checkbox "Show mic level": tuning aid, a meter on the first pixels (gold = bass, red = trigger)
// Colors: UCF Bold Gold (#EDB80D) as these LEDs show it, plus the white chip for the flashes.
struct KComet { float x, v, p, len; uint8_t hot; };
constexpr uint8_t MAX_KCOMETS = 10;
struct KnightState {
  uint32_t lastStep, lastBeat, beats, kickT[2];
  float floor, prev, vol, level, pow, roar, waveX, idleX, kickP[2];
  uint8_t wave, nComets;
  KComet comets[MAX_KCOMETS];
};

// what the microphone would hear from a drumline at 128 bpm with crowd swells and a big roar
// for the last 8 seconds of every 36 (used when AudioReactive isn't running)
void knightDemo(uint32_t now, float &level, float &bass) {
  float b = 0, sn = 0;
  const uint64_t t = now, k1 = t * 16 / 1875, k0 = t > 500 ? (t - 500) * 16 / 1875 : 0;   // sixteenths: 117.1875 ms
  for (uint64_t k = k0; k <= k1; k++) {
    const uint64_t te = k * 1875 / 16;
    if (te > t) continue;
    const uint32_t beat = k / 4, sub = k % 4, bar = beat / 4, inBar = beat % 4;
    const bool roar = te % 36000 > 28000, fill = bar % 8 == 7 && inBar >= 2;
    const float d = (t - te) / 1000.0f;
    if (sub == 0 && (inBar % 2 == 0 || roar)) {
      const float p = roar ? 1.0f : 0.78f + 0.12f * ((vhash((uint32_t)k) & 255) / 255.0f);
      b = max(b, p * expf(-d / 0.09f));
    } else if (sub == 0) sn = max(sn, 0.7f * expf(-d / 0.07f));
    else if (fill) sn = max(sn, (0.35f + 0.1f * sub) * expf(-d / 0.07f));
  }
  const float tt = (now % 36000) / 1000.0f;
  float r = 0;
  if (tt > 28.0f) r = constrain((tt - 28.0f) / 1.5f, 0.0f, 1.0f) * constrain((36.0f - tt) / 1.2f, 0.0f, 1.0f);
  const float c = 0.22f + 0.12f * perlin8((uint16_t)(now / 20), 777) / 255.0f + 0.62f * r;
  level = constrain(255.0f * (0.55f * c + 0.45f * b + 0.3f * sn), 0.0f, 255.0f);
  bass = constrain(255.0f * (b + 0.18f * c), 0.0f, 255.0f);
}

// one bounce of a section (0..1): up and down, then two small rebounds
inline float kBounce(float d) {
  if (d < 0) return 0;
  if (d < 0.34f) return sinf(3.14159f * d / 0.34f);
  if (d < 0.54f) return 0.3f * sinf(3.14159f * (d - 0.34f) / 0.2f);
  if (d < 0.66f) return 0.09f * sinf(3.14159f * (d - 0.54f) / 0.12f);
  return 0;
}

void mode_ucf_knights() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(KnightState) + len * 2)) { staticFallback(); return; }
  KnightState *st = reinterpret_cast<KnightState *>(SEGENV.data);
  uint8_t *spark = SEGENV.data + sizeof(KnightState), *white = spark + len;
  const uint32_t now = strip.now;
  if (SEGENV.call == 0) {
    memset(SEGENV.data, 0, sizeof(KnightState) + len * 2);
    st->lastStep = now; st->lastBeat = now - 2500; st->floor = 20.0f;
    st->kickT[0] = st->kickT[1] = now - 5000;
    SEGMENT.fill(BLACK);
  }
  if (now - st->lastStep > 200) st->lastStep = now - 20;           // paused: don't catch up
  if (now - st->lastStep < 20) return;                             // listen and move 50 times a second

  um_data_t *um = nullptr;
  const bool haveMic = UsermodManager::getUMData(&um, USERMOD_ID_AUDIOREACTIVE) && um && um->u_size >= 3;
  const float sp = 0.4f + SEGMENT.speed * (1.6f / 255.0f);          // 0.4x .. 2x, 1x at 96
  const float thresh = 8.0f + (255 - SEGMENT.intensity) * 0.45f;   // Sensitivity 255 -> 8, 0 -> ~123
  const Rgbw GOLD_C = SEGMENT.check1 && SEGCOLOR(0) ? unpackC(SEGCOLOR(0)) : Rgbw{ 255, 140, 0, 30 };
  const Rgbw HOT_C = SEGMENT.check1 && SEGCOLOR(1) ? unpackC(SEGCOLOR(1)) : Rgbw{ 255, 200, 120, 255 };

  for (uint8_t guard = 0; now - st->lastStep >= 20 && guard < 10; guard++) {
    st->lastStep += 20;
    const float dt = 0.02f;
    // ---- listen
    float smth, bass;
    if (haveMic) {
      const uint8_t *fft = (const uint8_t *)um->u_data[2];
      smth = *(float *)um->u_data[0];
      bass = max(fft[0], max(fft[1], fft[2]));                     // ~43-215 Hz: the kick drum
    } else knightDemo(st->lastStep, smth, bass);
    const float level = (bass * 2.0f + smth) / 3.0f;
    st->vol += (constrain(smth, 0.0f, 255.0f) / 255.0f - st->vol) * 0.25f;
    st->level = level;
    const float above = level - st->floor;
    const bool sudden = level - st->prev > thresh * 0.5f;
    st->prev = level;
    st->floor += (level - st->floor) * (level > st->floor ? 0.004f : 0.05f);
    bool beat = false;
    if (above > thresh && sudden && st->lastStep - st->lastBeat > 160) {
      const float span = max(20.0f, 255.0f - st->floor - thresh);
      st->pow = constrain(0.35f + (above - thresh) / span * 0.75f, 0.35f, 1.0f);
      st->lastBeat = st->lastStep; st->beats++; beat = true;
    }
    // ---- move
    if (beat) {
      if (st->nComets < MAX_KCOMETS) {
        KComet &c = st->comets[st->nComets++];
        c.x = -1; c.v = (34 + 50 * st->pow) * sp; c.p = st->pow; c.len = 4 + 8 * st->pow; c.hot = st->pow > 0.8f;
      }
      st->kickT[st->beats % 2] = st->lastStep; st->kickP[st->beats % 2] = st->pow;
      const int burst = (int)(len * (0.06f + 0.2f * st->pow));
      for (int k = 0; k < burst; k++) {
        const int i = hw_random16(len);
        spark[i] = 255; white[i] = st->pow > 0.8f && k % 3 == 0;
      }
    }
    for (uint8_t k = 0; k < st->nComets; ) {
      KComet &c = st->comets[k];
      c.x += c.v * dt;
      if (c.x - c.len >= len) st->comets[k] = st->comets[--st->nComets]; else k++;
    }
    const uint16_t chance = (uint16_t)min(65535.0f, (0.006f + 0.12f * st->vol * st->vol) * 65536.0f);
    for (int i = 0; i < len; i++) {
      spark[i] = (uint16_t)spark[i] * 229 >> 8;                    // fades in ~0.2 s
      if (hw_random16() < chance) { const uint8_t v = 140 + hw_random8(115); if (v > spark[i]) { spark[i] = v; white[i] = 0; } }
    }
    st->roar = max(0.0f, st->roar + dt * (st->vol - 0.42f) * 1.6f);   // loud for ~2-3 s -> the wave
    if (st->roar > 1.0f && !st->wave) { st->wave = 1; st->waveX = -8; st->roar = 0; }
    if (st->wave) { st->waveX += 24 * sp * dt; if (st->waveX > len + 10) st->wave = 0; }
    st->idleX += 2.2f * sp * dt; if (st->idleX >= 8.0f) st->idleX -= 8.0f;
  }

  // ---- draw
  const uint8_t look = SEGMENT.custom1 >> 6;                       // 0 charge, 1 bounce, 2 crowd, 3 tour
  uint8_t a = look, b = 255;
  float kf = 1.0f;
  if (look == 3) {
    const uint32_t per = 20000, f = now % per;
    a = (now / per) % 3;
    if (f < 1400) { b = (a + 2) % 3; kf = f / 1400.0f; }
  }
  const float quiet = constrain(((int32_t)(now - st->lastBeat) - 3000) / 2000.0f, 0.0f, 1.0f);
  const float age[2] = { (now - st->kickT[0]) / 1000.0f * sp, (now - st->kickT[1]) / 1000.0f * sp };
  auto drawLook = [&](uint8_t which, int i) -> Rgbw {
    switch (which) {
      case 0: {                                                    // Charge On
        const float nz = perlin8((uint16_t)(i * 230), (uint16_t)(now >> 2)) / 255.0f;
        Rgbw c = scaleC(GOLD_C, 0.06f + 0.14f * st->vol * nz);
        for (uint8_t k = 0; k < st->nComets; k++) {
          const KComet &m = st->comets[k];
          const float d = m.x - i;
          if (d < -1 || d > m.len) continue;
          Rgbw add;
          if (d < 1) add = scaleC(m.hot ? HOT_C : GOLD_C, d < 0 ? 1 + d : 1);     // the head, between pixels
          else { const float q = 1 - d / m.len; add = scaleC(GOLD_C, q * q * (0.35f + 0.65f * m.p)); }
          c.r += add.r; c.g += add.g; c.b += add.b; c.w += add.w;
        }
        return c;
      }
      case 1: {                                                    // Bounce House
        const int s = i / 7, j = i % 7;
        if (j == 6) return Rgbw{ 0, 0, 0, 0 };                     // the gap between sections
        const float h = kBounce(age[s % 2]) * st->kickP[s % 2];
        const float half = 0.7f + 2.8f * h, d = fabsf(j - 2.5f);
        const float lit = constrain(half - d + 0.5f, 0.0f, 1.0f);
        Rgbw c = scaleC(GOLD_C, 0.08f + 0.1f * st->vol + lit * (0.3f + 0.7f * h));
        if (h > 0.82f && d < 1) c = mixC(c, HOT_C, min(1.0f, (h - 0.82f) * 4));
        return c;
      }
      default: {                                                   // Crowd Roar
        Rgbw c = scaleC(GOLD_C, 0.05f);
        if (spark[i] > 5) {
          const float v = spark[i] / 255.0f;
          const Rgbw add = scaleC(white[i] ? HOT_C : GOLD_C, v * v);
          c.r += add.r; c.g += add.g; c.b += add.b; c.w += add.w;
        }
        if (st->wave) {
          const float d = i - st->waveX, w = expf(-(d * d) / 14.0f);
          const Rgbw add = scaleC(GOLD_C, 0.9f * w);
          c.r += add.r; c.g += add.g; c.b += add.b; c.w += add.w;
          if (fabsf(d) < 0.8f) { const Rgbw h = scaleC(HOT_C, 0.5f * (1 - fabsf(d) / 0.8f)); c.r += h.r; c.g += h.g; c.b += h.b; c.w += h.w; }
        }
        return c;
      }
    }
  };
  for (int i = 0; i < len; i++) {
    Rgbw c = drawLook(a, i);
    if (b != 255) c = mixC(drawLook(b, i), c, kf);
    if (quiet > 0) {                                               // between songs: slow gold and black stripes
      float f = fmodf(i - st->idleX + 800.0f, 8.0f);
      c = mixC(c, scaleC(GOLD_C, f < 5 ? 0.4f : 0.02f), quiet);
    }
    SEGMENT.setPixelColor(i, packC(c));
  }
  // tuning aid: gold bar = what it hears (bass and loudness), red pixel = where a beat counts
  if (SEGMENT.check2) {
    const int bars = min(len, 30);
    const int lv = (int)(st->level * bars / 255.0f);
    const int tp = constrain((int)((st->floor + thresh) * bars / 255.0f), 0, bars - 1);
    for (int i = 0; i < bars; i++) SEGMENT.setPixelColor(i, i < lv ? RGBW32(60, 34, 0, 0) : BLACK);
    SEGMENT.setPixelColor(tp, RGBW32(120, 0, 0, 0));
    if (now - st->lastBeat < 120) SEGMENT.setPixelColor(bars - 1 < len ? bars - 1 : 0, RGBW32(0, 0, 0, 160));
  }
}
const char _data_ucf_knights[] PROGMEM =
  "UCF Knights@Speed,Sensitivity,Look,,,My colors,Show mic level;Gold,Flash;;1f;sx=96,ix=160,c1=255,o1=0,o2=0";


// ================================================================ Autumn Harvest (239)
// Fall colors (maple red, pumpkin, amber, gold, cranberry, harvest yellow), warmed by the W chip,
// in three looks picked with the Look slider:
//   0-63    Falling Leaves - leaves drifting along the strip on the breeze over a low ember glow,
//                            fluttering as they turn over; gusts carry them all faster for a
//                            moment, and each one settles where it lands and fades away
//   64-127  Turning Leaves - every pixel a leaf slowly turning through the fall colors, rustling;
//                            now and then a gust runs down the strip and catches the light
//   128-191 Harvest Bulbs  - fall string lights (maple red, gold, pumpkin, warm clear) glowing like
//                            filament bulbs, the colors stepping slowly along, with twinkles
//   192-255 Tour           - the three in turn, 20 s each, with a short crossfade (the default)
//   Speed, Leaves (how many leaves, how often a gust comes, how many twinkles), Look
//   Checkbox "My colors": the leaf and bulb colors come from slots 1-3 instead of the fall set
// Everything travels toward the end of the segment. Like Candy Land it keeps its own clock
// ("fall time") that runs faster or slower with Speed, so speed changes never jump.
const uint32_t FALL[6] = {
  RGBW32(255, 14, 0, 0),     // maple red
  RGBW32(255, 58, 0, 0),     // pumpkin
  RGBW32(255, 100, 0, 10),   // amber
  RGBW32(255, 145, 0, 30),   // gold
  RGBW32(160, 0, 10, 0),     // cranberry
  RGBW32(255, 175, 12, 70),  // harvest yellow
};
// Turning Leaves goes around this loop: gold, amber, pumpkin, maple red, cranberry, then back
// through rust (cranberry into amber) to gold
const uint8_t TURN_ORDER[6] = { 3, 2, 1, 0, 4, 2 };
// Harvest Bulbs, along the string: maple red, gold, pumpkin, then a clear warm filament bulb
const uint32_t HARVEST_BULBS[4] = { RGBW32(255, 14, 0, 6), RGBW32(255, 145, 0, 36), RGBW32(255, 58, 0, 6), RGBW32(255, 80, 0, 150) };
constexpr uint8_t MAX_LEAVES = 24;

struct Leaf { float x, v, ph, sway, flip, life, age; uint8_t col; };
struct AutumnState {
  uint32_t last, ct;                                  // fall time in whole ms (stays exact for weeks)
  float rem, gust, rustleX, nextRustle;
  uint8_t rustling, n;
  Leaf leaf[MAX_LEAVES];
};

// a new leaf somewhere along the strip; the first ones start part-way through their drift
void leafSpawn(Leaf &l, int len, uint8_t nc, bool first) {
  l.x = hw_random16(len * 16) / 16.0f - 0.5f;
  l.v = 0.7f + hw_random8() / 255.0f * 1.5f;      // pixels per fall-second before the wind
  l.ph = hw_random8() / 40.0f;
  l.sway = 2.2f + hw_random8() / 255.0f * 2.0f;  // back-and-forth flutter, radians per second
  l.flip = 3.0f + hw_random8() / 255.0f * 4.0f;  // how fast it turns over (catching the light)
  l.life = 5.0f + hw_random8() / 255.0f * 6.0f;  // seconds drifting before it lands
  l.age = first ? hw_random8() / 255.0f * l.life : 0.0f;
  l.col = hw_random8(nc);
}

void mode_autumn_harvest() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(AutumnState))) { staticFallback(); return; }
  AutumnState *st = reinterpret_cast<AutumnState *>(SEGENV.data);
  const uint32_t now = strip.now;
  const uint32_t seed = 1 + SEGMENT.start * 7919u;   // each segment rustles differently
  const float den = SEGMENT.intensity / 255.0f;
  const float sp = 0.25f + SEGMENT.speed / 170.0f;   // fall time: Speed 128 = real time, 0 = a quarter, 255 = 1.75x
  Rgbw col[6];
  uint8_t nc = 0;
  if (SEGMENT.check1) for (uint8_t s = 0; s < 3; s++) if (SEGCOLOR(s)) col[nc++] = unpackC(SEGCOLOR(s));
  const bool mine = nc > 0;
  if (!mine) { for (uint8_t k = 0; k < 6; k++) col[k] = unpackC(FALL[k]); nc = 6; }

  const bool first = SEGENV.call == 0;
  if (first) {
    memset(st, 0, sizeof(AutumnState));
    st->last = now; st->ct = 30000; st->nextRustle = 32.0f;
  }
  const float dt = fxStep(now, st->last, st->ct, st->rem, sp);
  const float ft = st->ct / 1000.0f, fdt = dt * sp;
  // noise inputs from fall time, through uint32 so they wrap instead of overflowing the float conversion
  auto tq = [&](float k) { return (uint16_t)(uint32_t)(ft * k); };
  // Turning Leaves and Harvest Bulbs run on the fall time every strip with Autumn Harvest at this
  // Speed shares, so their colors turn and step together; the falling leaves and gusts are each
  // strip's own
  const uint32_t S = fxClock(SX_AUTUMN, SEGMENT.speed, sp, st->ct);
  auto sq = [&](float k) { return (uint16_t)(uint32_t)(S / 1000.0f * k); };

  // the wind: calm most of the time, a gust every so often
  float g = (perlin8(tq(40.0f), (uint16_t)seed) / 255.0f - 0.5f) / 0.3f;
  g = easeC(constrain(g, 0.0f, 1.0f));
  st->gust += (g - st->gust) * min(1.0f, dt * 3.0f);

  // falling leaves
  const int want = constrain((int)lroundf(len / 3.2f * (0.3f + den)), 2, (int)MAX_LEAVES);
  while (st->n < want) leafSpawn(st->leaf[st->n++], len, nc, first);
  if (st->n > want) st->n = want;
  const float wind = 0.55f + 2.2f * st->gust;
  for (uint8_t k = 0; k < st->n; k++) {
    Leaf &l = st->leaf[k];
    l.age += fdt;
    if (l.age < l.life) l.x += l.v * wind * fdt;
    if (l.age > l.life + 2.6f || l.x > len + 1.5f) leafSpawn(l, len, nc, false);
  }
  // turning leaves: a gust running down the strip now and then (more Leaves = more often)
  if (!st->rustling && ft >= st->nextRustle) { st->rustling = 1; st->rustleX = -4.0f; }
  if (st->rustling) {
    st->rustleX += 10.0f * fdt;
    if (st->rustleX > len + 4) { st->rustling = 0; st->nextRustle = ft + 4.0f + (1.0f - den) * 10.0f + hw_random8() / 255.0f * 5.0f; }
  }

  auto falling = [&](int i) -> Rgbw {
    const float nz = perlin8((uint16_t)(i * 70 + seed), tq(25.0f)) / 255.0f;
    Rgbw c = { 255.0f * (0.07f + 0.06f * nz), 255.0f * (0.018f + 0.016f * nz), 0.0f, 5.0f };   // a low ember glow
    for (uint8_t k = 0; k < st->n; k++) {
      const Leaf &l = st->leaf[k];
      const bool down = l.age >= l.life;
      const float fade = min(1.0f, l.age / 0.7f) * (down ? max(0.0f, 1.0f - (l.age - l.life) / 2.6f) : 1.0f);
      if (fade <= 0.0f) continue;
      const float xd = down ? l.x : l.x + sinf(l.age * l.sway + l.ph) * 0.55f;
      const float w = 1.0f - fabsf(i - xd) / 1.5f;
      if (w <= 0.0f) continue;
      const float face = 0.5f + 0.5f * sinf(l.age * l.flip + l.ph * 2.0f);
      const float k2 = w * fade * (down ? 0.6f : 0.62f + 0.38f * face * face);
      const Rgbw &lc = col[l.col % nc];
      c.r += lc.r * k2; c.g += lc.g * k2; c.b += lc.b * k2; c.w += lc.w * k2;
    }
    return c;
  };
  auto turning = [&](int i) -> Rgbw {
    // where this leaf is in its turn: neighbours drift together, each with its own lag
    float u = perlin8((uint16_t)(i * 48 + seed), sq(6.0f)) / 255.0f * 1.6f + h01(i, seed, 11) * 0.5f + (S % 100000) * 1e-5f;
    u -= floorf(u);
    Rgbw c;
    if (mine) { const float v = u * nc; const int a = (int)v % nc; c = mixC(col[a], col[(a + 1) % nc], easeC(v - (int)v)); }
    else { const float v = u * 6; const int a = (int)v % 6; c = mixC(col[TURN_ORDER[a]], col[TURN_ORDER[(a + 1) % 6]], easeC(v - (int)v)); }
    float bri = 0.62f + 0.38f * perlin8((uint16_t)(i * 97 + 500), sq(90.0f)) / 255.0f;   // rustling
    if (st->rustling) {
      const float d = i - st->rustleX, w = expf(-d * d / 6.0f);
      bri += 0.5f * w;
      if (w > 0.3f && h01(i, now / 70, seed + 12) < 0.35f) c.w += 90.0f * w;   // light glinting through
    }
    return scaleC(c, bri);
  };
  auto bulbs = [&](int i) -> Rgbw {
    const uint8_t n = mine ? nc : 4;
    auto bc = [&](int64_t k) { k %= n; if (k < 0) k += n; return mine ? col[k] : unpackC(HARVEST_BULBS[k]); };
    // the colors step one bulb toward the end every 6 fall-seconds, crossfading over 1.2 s
    const int64_t s = S / 6000;
    float f = (S % 6000) / 1200.0f;
    f = f >= 1.0f ? 1.0f : easeC(f);
    Rgbw c = mixC(bc(i - s + 1), bc(i - s), f);
    // filament: each bulb glows a little unevenly, with a faint flicker
    float bri = 0.82f + 0.13f * perlin8((uint16_t)(i * 83 + seed), sq(20.0f)) / 255.0f
              + 0.05f * h01(i, now / 90, seed + 5);
    const uint32_t L = 1100, t = now + (uint32_t)(h01(i, seed, 6) * L), slot = t / L;
    if (h01(i, slot, seed + 7) < den * 0.16f) {      // a twinkle
      const float e = sinf(3.14159f * (t % L) / L);
      bri += 0.3f * e * e; c.w += 120.0f * e * e;
    }
    return scaleC(c, bri);
  };
  auto look = [&](uint8_t which, int i) -> Rgbw {
    switch (which) { case 0: return falling(i); case 1: return turning(i); default: return bulbs(i); }
  };

  const uint8_t lk = SEGMENT.custom1 >> 6;          // 0 falling, 1 turning, 2 bulbs, 3 tour
  uint8_t a = lk, b = 255;
  float kf = 1.0f;
  if (lk == 3) {                                     // tour: 20 s each, 1.4 s crossfade from the last one
    const uint32_t per = 20000, f = now % per;
    a = (now / per) % 3;
    if (f < 1400) { b = (a + 2) % 3; kf = f / 1400.0f; }
  }
  for (int i = 0; i < len; i++) {
    Rgbw c = look(a, i);
    if (b != 255) c = mixC(look(b, i), c, kf);
    SEGMENT.setPixelColor(i, packC(c));
  }
}
const char _data_autumn_harvest[] PROGMEM =
  "Autumn Harvest@Speed,Leaves,Look,,,My colors;!,!,!;;1;sx=128,ix=128,c1=255,o1=0";


// ================================================================ Star Wars (240)
// A galaxy far, far away, in four looks picked with the Look slider (in fifths):
//   0-50    Lightsaber Duel - a blue saber ignites from pixel 1 and a red one from the far end. They
//                             meet in the middle and fight: strikes that clash in white-hot flashes
//                             with sparks flying, flurries, blade locks that crackle while one pushes
//                             the other back, stepping apart to circle. Then the finale: the loser's
//                             blade goes out, the winner's after it, and the next duel starts with a
//                             new hero color (blue, green, purple)
//   51-101  Blaster Fight   - red bolts from one end and green ones from the other, hitting cover and
//                             exploding at the far end; now and then a blue saber lights up in the
//                             middle and sends the green bolts back where they came from
//   102-152 Hyperspace      - drifting stars stretch into streaks, a flash, and the jump: blue and
//                             white hyperspace rushing along the strip, then back out to the stars
//   153-203 Twin Suns       - a desert sunset: two suns sliding slowly along the strip in a gold,
//                             coral and deep purple sky (a calm one for the whole evening)
//   204-255 Tour            - the four in turn, 25 s each, each from its beginning (the default)
//   Speed, Action (how fierce: how often they strike and shoot, how many sparks and stars), Look
//   Checkbox "My colors": slot 1 = the hero's saber, slot 2 = the villain's saber
// Everything travels toward the end of the segment, on its own clock ("star time") that runs
// faster or slower with Speed.
const uint32_t SW_HERO[3] = { RGBW32(0, 70, 255, 0), RGBW32(0, 255, 40, 0), RGBW32(150, 0, 255, 0) };   // blue, green, purple
constexpr uint32_t SW_VILLAIN = RGBW32(255, 0, 0, 0);
constexpr uint8_t SW_SPARKS = 28, SW_BOLTS = 14, SW_BOOMS = 6, SW_STARS = 24;
struct SwSpark { float x, v, life, max; };
struct SwBolt { float x, v, stop; uint8_t side; };
struct SwBoom { float x, t, p; };
enum : uint8_t { SD_DARK, SD_IGN_H, SD_IGN_V, SD_SQUARE, SD_FIGHT, SD_FINALE, SD_LOSE_OFF, SD_WIN_HOLD, SD_WIN_OFF };
enum : uint8_t { SM_STRIKE, SM_LOCK, SM_BACK };
struct StarWarsState {
  uint32_t last, st;                                  // star time in whole ms
  float rem;
  uint8_t look;                                       // the look that's running (to start each from the top)
  // duel: the blades meet around c with a gap g between the tips; fh, fv = how far each is lit
  uint8_t phase, move, flurry, contact, winner, duels, nSparks;
  uint32_t moveEnd, fightEnd, ignH, ignV, clashT;
  float c, g, cT, gT, rate, fh, fv, push, clashX, clashP;
  SwSpark sparks[SW_SPARKS];
  // blaster fight
  uint8_t nBolts, nBooms;
  SwBolt bolts[SW_BOLTS];
  SwBoom booms[SW_BOOMS];
  float jediX, jediT, nextJedi;
  // hyperspace (hyperAt is on the shared clock, sharedT the shared clock last frame)
  uint32_t hyperAt, sharedT;
  float dist, flow;
};

inline float swRnd() { return hw_random16() / 65536.0f; }
void swSparks(StarWarsState *s, float x, int n, float power) {
  for (int k = 0; k < n && s->nSparks < SW_SPARKS; k++) {
    SwSpark &p = s->sparks[s->nSparks++];
    p.x = x; p.v = (swRnd() < 0.5f ? -1.0f : 1.0f) * (4.0f + swRnd() * 12.0f) * power;
    p.max = p.life = 0.25f + swRnd() * 0.4f;
  }
}

void mode_star_wars() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(StarWarsState))) { staticFallback(); return; }
  StarWarsState *s = reinterpret_cast<StarWarsState *>(SEGENV.data);
  const uint32_t now = strip.now;
  const uint32_t seed = 1 + SEGMENT.start * 7919u;
  const float L = len, mid = L * 0.5f - 0.5f;
  const float act = SEGMENT.intensity / 255.0f;
  const float sp = 0.25f + SEGMENT.speed / 170.0f;   // Speed 128 = real time
  if (SEGENV.call == 0) {
    memset(s, 0, sizeof(StarWarsState));
    s->last = now; s->st = 100000; s->look = 255; s->nextJedi = 4.0f; s->jediT = -1.0f;
    s->phase = SD_DARK; s->moveEnd = s->st + 600; s->c = mid; s->g = L * 0.3f;
  }
  const float fdt = fxStep(now, s->last, s->st, s->rem, sp) * sp;
  const uint32_t T = s->st;                           // this strip's own time: its duel and blaster fight
  // the time every strip running Star Wars at this Speed shares: Hyperspace and Twin Suns
  const uint32_t S = fxClock(SX_STARWARS, SEGMENT.speed, sp, s->st);
  const bool rejoined = (int32_t)(S - s->sharedT) < 0 || S - s->sharedT > 1000;   // just started, or picked up another strip's time
  s->sharedT = S;

  // which look (Tour: 25 s each with a 1.5 s crossfade); a look that just came up starts from the top
  const uint8_t lk = (uint16_t)SEGMENT.custom1 * 5 >> 8;   // 0 duel, 1 blasters, 2 hyperspace, 3 suns, 4 tour
  uint8_t a = lk, b = 255;
  float kf = 1.0f;
  if (lk == 4) {
    const uint32_t per = 25000, f = now % per;
    a = (now / per) % 4;
    if (f < 1500) { b = (a + 3) % 4; kf = f / 1500.0f; }
  }
  const bool entered = a != s->look;
  if (entered) {
    if (a == 0) { s->phase = SD_DARK; s->moveEnd = T + 500; s->fh = s->fv = 0; s->nSparks = 0; }
    s->look = a;
  }
  // Hyperspace starts from the top (the jump about 3 s in), or in step with a strip already in it
  if (a == 2 || b == 2)
    s->hyperAt = fxMark(SX_STARWARS, SK_OWN_CLOCK + 2, SEGMENT.speed, (entered && a == 2) || rejoined ? S - 1500 : s->hyperAt);

  // ---------------- the duel
  Rgbw hero = unpackC(SW_HERO[s->duels % 3]), villain = unpackC(SW_VILLAIN);
  if (SEGMENT.check1 && SEGCOLOR(0)) hero = unpackC(SEGCOLOR(0));
  if (SEGMENT.check1 && SEGCOLOR(1)) villain = unpackC(SEGCOLOR(1));
  auto clash = [&](float power) {
    s->clashX = s->c; s->clashT = T; s->clashP = power;
    swSparks(s, s->c, 2 + (int)(power * (3.0f + 6.0f * act)), power);
  };
  auto pickMove = [&]() {
    const float r = swRnd(), pause = 1.0f - 0.55f * act;   // more Action, quicker moves
    if (s->flurry) {                                     // a flurry: quick strikes in a row
      s->flurry--; s->move = SM_STRIKE; s->cT = mid + (swRnd() - 0.5f) * L * 0.2f; s->gT = 0; s->rate = 22;
      s->moveEnd = T + 260 + hw_random16(120);
    } else if (r < 0.42f) {                              // a strike: blades swing in and clash
      s->move = SM_STRIKE; s->cT = mid + (swRnd() - 0.5f) * L * 0.24f; s->gT = 0; s->rate = 15;
      s->moveEnd = T + (uint32_t)((450 + hw_random16(500)) * pause) + 250;
    } else if (r < 0.6f) {
      s->flurry = 2 + hw_random8(3); s->moveEnd = T;     // starts on the next frame
    } else if (r < 0.8f) {                               // a blade lock: pushing, crackling
      s->move = SM_LOCK; s->cT = mid + (swRnd() - 0.5f) * L * 0.16f; s->gT = 0; s->rate = 10;
      s->push = (swRnd() < 0.5f ? -1.0f : 1.0f) * (0.6f + swRnd() * 1.2f);
      s->moveEnd = T + 1400 + hw_random16(1200);
    } else {                                             // step apart and circle
      s->move = SM_BACK; s->cT = mid + (swRnd() - 0.5f) * L * 0.1f; s->gT = L * (0.16f + swRnd() * 0.14f); s->rate = 4;
      s->moveEnd = T + (uint32_t)((900 + hw_random16(700)) * pause);
    }
  };
  switch (s->phase) {
    case SD_DARK:
      s->fh = s->fv = 0;
      if (T >= s->moveEnd) { s->phase = SD_IGN_H; s->c = s->cT = mid; s->g = s->gT = L * 0.28f; s->ignH = T; s->moveEnd = T + 600; }
      break;
    case SD_IGN_H:
      if (T >= s->moveEnd) { s->phase = SD_IGN_V; s->ignV = T; s->moveEnd = T + 800; }
      break;
    case SD_IGN_V:
      if (T >= s->moveEnd) { s->phase = SD_SQUARE; s->moveEnd = T + 700; }
      break;
    case SD_SQUARE:
      if (T >= s->moveEnd) { s->phase = SD_FIGHT; s->fightEnd = T + 15000 + hw_random16(4000); s->moveEnd = T; }
      break;
    case SD_FIGHT:
      if (T >= s->fightEnd && s->move != SM_LOCK) {      // the finale: the winner drives the other back
        s->phase = SD_FINALE; s->winner = hw_random8(2); s->gT = 0; s->rate = 3.5f;
        s->cT = s->winner == 0 ? L * 0.8f : L * 0.2f; s->moveEnd = T + 1700; s->flurry = 0;
      } else if (T >= s->moveEnd) {
        if (s->move == SM_LOCK && s->contact) { clash(1.0f); s->gT = 3.0f + swRnd() * 3.0f; s->rate = 9; }   // shoved apart
        pickMove();
      }
      break;
    case SD_FINALE:
      if (T >= s->moveEnd) { clash(1.3f); s->phase = SD_LOSE_OFF; s->moveEnd = T + 700; }
      break;
    case SD_LOSE_OFF:
      if (T >= s->moveEnd) { s->phase = SD_WIN_HOLD; s->moveEnd = T + 1500; }
      break;
    case SD_WIN_HOLD:
      if (T >= s->moveEnd) { s->phase = SD_WIN_OFF; s->moveEnd = T + 700; }
      break;
    case SD_WIN_OFF:
      if (T >= s->moveEnd) { s->phase = SD_DARK; s->moveEnd = T + 1500; s->duels++; }
      break;
  }
  // blades follow their targets; ignition and retraction take ~0.35 s
  const float ign = fdt / 0.35f;
  if (s->phase >= SD_IGN_H && s->phase <= SD_FINALE) s->fh = min(1.0f, s->fh + ign);
  if (s->phase >= SD_IGN_V && s->phase <= SD_FINALE) s->fv = min(1.0f, s->fv + ign);
  if (s->phase == SD_LOSE_OFF || s->phase == SD_WIN_HOLD) { float &f = s->winner == 0 ? s->fv : s->fh; f = max(0.0f, f - fdt / 0.45f); }
  if (s->phase == SD_WIN_OFF) { s->fh = max(0.0f, s->fh - fdt / 0.45f); s->fv = max(0.0f, s->fv - fdt / 0.45f); }
  if (s->phase == SD_DARK) s->fh = s->fv = 0;
  if (s->move == SM_LOCK && s->phase == SD_FIGHT && s->contact) s->cT += s->push * fdt + (swRnd() - 0.5f) * 0.3f;
  s->cT = constrain(s->cT, 2.0f, L - 3.0f);
  const float kk = min(1.0f, s->rate * fdt);
  s->c += (s->cT - s->c) * kk;
  s->g += (s->gT - s->g) * kk;
  const bool fighting = s->phase == SD_FIGHT || s->phase == SD_FINALE;
  if (fighting && s->g < 0.4f && !s->contact) {
    s->contact = 1;
    clash(s->move == SM_LOCK ? 0.7f : s->flurry ? 0.6f : 0.85f);
    if (s->move == SM_STRIKE) { s->gT = 1.5f + swRnd() * 2.5f; s->rate = 9; }   // recoil
  }
  if (s->g > 0.9f) s->contact = 0;
  if (fighting && s->contact && (s->move == SM_LOCK || s->phase == SD_FINALE) && hw_random8() < 50 + 80 * act) {
    swSparks(s, s->c + (swRnd() - 0.5f), 1, 0.5f);       // crackle
    if (hw_random8() < 90) { s->clashX = s->c; s->clashT = T; s->clashP = 0.35f + 0.3f * swRnd(); }
  }
  for (uint8_t k = 0; k < s->nSparks; ) {
    SwSpark &p = s->sparks[k];
    p.x += p.v * fdt; p.v *= max(0.0f, 1.0f - 2.5f * fdt); p.life -= fdt;
    if (p.life <= 0 || p.x < -2 || p.x > L + 1) s->sparks[k] = s->sparks[--s->nSparks]; else k++;
  }

  // ---------------- the blaster fight
  {
    const float rate = (0.35f + 1.8f * act) * fdt;      // bolts per side per star-second
    for (uint8_t side = 0; side < 2; side++) {
      if (s->nBolts < SW_BOLTS && swRnd() < rate) {
        SwBolt &q = s->bolts[s->nBolts++];
        q.side = side; q.x = side ? L - 0.5f : -0.5f;
        q.v = (side ? -1.0f : 1.0f) * (26.0f + swRnd() * 16.0f);
        q.stop = swRnd() < 0.3f ? L * (0.3f + swRnd() * 0.4f) : (side ? -0.5f : L - 0.5f);   // cover, or the far end
      }
    }
    if (s->jediT < 0.0f || s->jediT > 6.0f) {
      s->jediT = -1.0f;
      if ((s->nextJedi -= fdt) <= 0.0f) { s->jediT = 0.0f; s->jediX = L * (0.3f + swRnd() * 0.25f); s->nextJedi = 9.0f + swRnd() * 8.0f; }
    } else s->jediT += fdt;
    const bool jedi = s->jediT >= 0.3f && s->jediT <= 5.6f;
    auto boom = [&](float x, float p) {
      if (s->nBooms < SW_BOOMS) { SwBoom &o = s->booms[s->nBooms++]; o.x = x; o.t = 0; o.p = p; }
      swSparks(s, x, 2 + (int)(3 * p), 0.6f);
    };
    for (uint8_t k = 0; k < s->nBolts; ) {
      SwBolt &q = s->bolts[k];
      const float was = q.x;
      q.x += q.v * fdt;
      if (jedi && q.side == 1 && q.v < 0 && was >= s->jediX + 2.0f && q.x < s->jediX + 2.0f) {   // deflected
        q.v = -q.v; q.x = s->jediX + 2.0f; q.stop = L - 0.5f;
        s->clashX = q.x; s->clashT = T; s->clashP = 0.6f;
      }
      const bool hit = q.v > 0 ? q.x >= q.stop : q.x <= q.stop;
      if (hit) { boom(q.stop, q.stop > 0.5f && q.stop < L - 1.0f ? 0.55f : 1.0f); s->bolts[k] = s->bolts[--s->nBolts]; } else k++;
    }
    for (uint8_t k = 0; k < s->nBooms; ) {
      SwBoom &o = s->booms[k];
      o.t += fdt;
      if (o.t > 0.9f) s->booms[k] = s->booms[--s->nBooms]; else k++;
    }
  }

  // ---------------- hyperspace (a 17 s cycle: cruise, stretch, flash, tunnel, drop out)
  const uint32_t h = (S - s->hyperAt) % 17000;
  float hs;                                             // how fast the stars go by
  if (h < 4500 || h >= 15000) hs = 1.0f;
  else if (h < 6500) { const float u = (h - 4500) / 2000.0f; hs = 1.0f + 90.0f * u * u * u; }
  else if (h < 13500) hs = 91.0f;
  else { const float u = 1.0f - (h - 13500) / 1500.0f; hs = 1.0f + 90.0f * u * u; }
  s->dist += hs * fdt;
  if (s->dist > 1.0e6f) s->dist -= 1.0e6f;
  s->flow += fdt * 45.0f;
  if (s->flow > 1.0e5f) s->flow -= 1.0e5f;

  // ---------------- drawing
  const float tipH = -0.5f + s->fh * (s->c - s->g * 0.5f + 0.5f);
  const float tipV = (L - 0.5f) - s->fv * ((L - 0.5f) - (s->c + s->g * 0.5f));
  const float flash = s->clashP * expf(-(float)(T - s->clashT) / 90.0f);
  auto add = [](Rgbw &c, const Rgbw &d, float k) { c.r += d.r * k; c.g += d.g * k; c.b += d.b * k; c.w += d.w * k; };
  const Rgbw HOT = { 255, 210, 160, 255 }, SPARK_C = { 255, 140, 30, 90 };
  auto sparkle = [&](Rgbw &c, int i) {
    for (uint8_t k = 0; k < s->nSparks; k++) {
      const SwSpark &p = s->sparks[k];
      const float w = 1.0f - fabsf(i - p.x);
      if (w > 0) add(c, SPARK_C, w * p.life / p.max);
    }
  };
  auto duel = [&](int i) -> Rgbw {
    Rgbw c = { 0, 0, 0, 0 };
    for (uint8_t side = 0; side < 2; side++) {
      const float cov = side == 0 ? constrain(tipH - i + 0.5f, 0.0f, 1.0f) : constrain(i - tipV + 0.5f, 0.0f, 1.0f);
      if (cov <= 0) continue;
      const uint32_t ig = side == 0 ? s->ignH : s->ignV;
      float bri = 0.84f + 0.1f * perlin8((uint16_t)(i * 30 + side * 5000), (uint16_t)(now / 3)) / 255.0f
                + 0.06f * sinf(now * 0.06f + side * 2.0f);                       // the hum
      if (T - ig < 600) bri += 0.3f * expf(-(float)(T - ig) / 150.0f);           // snap-hiss on ignition
      bri *= 1.0f + 0.35f * flash;
      add(c, side == 0 ? hero : villain, cov * bri);
      c.w += 30.0f * cov * bri;                                                  // the white core
    }
    const float d = fabsf(i - s->clashX);
    if (flash > 0.02f && d < 2.5f) add(c, HOT, flash * (1.0f - d / 2.5f));
    sparkle(c, i);
    return c;
  };
  auto blasters = [&](int i) -> Rgbw {
    Rgbw c = { 2, 3, 9, 0 };                                                     // smoke in the dark
    const Rgbw BOLT_R = { 255, 10, 0, 30 }, BOLT_G = { 20, 255, 0, 20 }, FIRE = { 255, 110, 10, 60 };
    for (uint8_t k = 0; k < s->nBolts; k++) {
      const SwBolt &q = s->bolts[k];
      const float dd = (q.x - i) * (q.v > 0 ? 1.0f : -1.0f);                    // behind the head
      if (dd < -0.6f || dd > 3.0f) continue;
      const float w = dd < 0 ? 1.0f + dd / 0.6f : powf(1.0f - dd / 3.0f, 1.5f);
      add(c, q.side ? BOLT_G : BOLT_R, w);
      c.w += 50.0f * w * (dd < 0.5f);
    }
    for (uint8_t k = 0; k < s->nBooms; k++) {
      const SwBoom &o = s->booms[k];
      const float r = 0.8f + min(2.4f, o.t * 7.0f), d = fabsf(i - o.x);
      if (d > r) continue;
      const float e = o.p * expf(-o.t / 0.22f) * (1.0f - d / (r + 0.01f));
      add(c, o.t < 0.08f ? HOT : FIRE, e);
    }
    if (s->jediT >= 0.0f) {                                                      // the Jedi's saber, 5 px
      const float on = constrain(s->jediT / 0.3f, 0.0f, 1.0f) * constrain((6.0f - s->jediT) / 0.3f, 0.0f, 1.0f);
      const float half = 2.5f * on, d = fabsf(i - s->jediX);
      const float cov = constrain(half - d + 0.5f, 0.0f, 1.0f);
      if (cov > 0) {
        const float bri = 0.85f + 0.15f * perlin8((uint16_t)(i * 40), (uint16_t)(now / 3)) / 255.0f;
        add(c, unpackC(SW_HERO[0]), cov * bri); c.w += 30.0f * cov * bri;
      }
    }
    const float d = fabsf(i - s->clashX);
    if (flash > 0.02f && d < 2.0f) add(c, HOT, flash * (1.0f - d / 2.0f));
    sparkle(c, i);
    return c;
  };
  auto hyperspace = [&](int i) -> Rgbw {
    Rgbw c = { 0, 0, 3, 0 };
    const bool tunnel = h >= 6500 && h < 14200;
    float starK = h < 6500 ? 1.0f : h < 13500 ? 0.0f : constrain((h - 13500) / 400.0f, 0.0f, 1.0f);
    if (starK > 0) {
      const int n = constrain((int)(L / 3.0f * (0.5f + act)), 4, (int)SW_STARS);
      const Rgbw STAR = { 140, 170, 255, 120 };
      for (int j = 0; j < n; j++) {
        const float depth = 0.5f + h01(j, seed, 22), bri = 0.3f + 0.7f * h01(j, seed, 23);
        float x = fmodf(h01(j, seed, 21) * (L + 6.0f) + s->dist * depth, L + 6.0f) - 3.0f;
        const float sl = 0.4f + min(10.0f, (hs - 1.0f) * 0.2f) * depth;          // streak length
        const float dd = x - i;
        if (dd < -0.7f || dd > sl + 0.7f) continue;
        const float w = dd < 0 ? 1.0f + dd / 0.7f : (dd < sl ? 1.0f - 0.7f * dd / (sl + 0.01f) : 0.3f * (1.0f - (dd - sl) / 0.7f));
        const float tw = 0.65f + 0.35f * perlin8((uint16_t)(j * 900), (uint16_t)(now / 4)) / 255.0f;
        add(c, STAR, w * bri * tw * starK * min(1.0f, 0.7f + hs * 0.01f) / (1.0f + sl * 0.12f));
      }
    }
    if (tunnel) {
      const float in = constrain((h - 6500) / 300.0f, 0.0f, 1.0f), out = constrain((14200 - (float)h) / 700.0f, 0.0f, 1.0f);
      const float u = i * 0.2f - s->flow * 0.2f;
      const float n1 = perlin8((uint16_t)(int32_t)(u * 256.0f), (uint16_t)(now / 5)) / 255.0f;
      const float band = constrain((n1 - 0.42f) / 0.33f, 0.0f, 1.0f);
      Rgbw t = { 0, 18, 90, 0 };
      add(t, Rgbw{ 60, 150, 255, 90 }, band * band);
      if (h01(i, now / 60, seed + 24) < 0.06f + 0.06f * act) t.w += 160.0f;     // glints rushing by
      add(c, t, in * out);
    }
    if (h >= 6500 && h < 7300) add(c, Rgbw{ 150, 180, 255, 255 }, expf(-(h - 6500) / 160.0f));   // the jump
    if (h >= 13500 && h < 14000) add(c, Rgbw{ 120, 150, 255, 200 }, 0.6f * expf(-(h - 13500) / 120.0f));
    return c;
  };
  auto suns = [&](int i) -> Rgbw {
    const float span = L + 14.0f, p1 = fmodf((S % 100000) / 100000.0f * span, span) - 7.0f, p2 = p1 - L * 0.13f - 1.5f;
    const float d = min(fabsf(i - p1), fabsf(i - p2)) / max(10.0f, L * 0.45f);
    const Rgbw GOLD = { 255, 110, 8, 30 }, CORAL = { 230, 40, 50, 0 }, DUSK = { 50, 12, 100, 0 }, NIGHT = { 14, 4, 48, 0 };
    Rgbw c = d < 0.5f ? mixC(GOLD, CORAL, d * 2.0f) : d < 1.0f ? mixC(CORAL, DUSK, (d - 0.5f) * 2.0f)
           : mixC(DUSK, NIGHT, constrain((d - 1.0f) / 0.6f, 0.0f, 1.0f));
    c = scaleC(c, 0.88f + 0.12f * perlin8((uint16_t)(i * 60 + seed), (uint16_t)(S / 40)) / 255.0f);   // heat shimmer
    add(c, Rgbw{ 255, 190, 110, 190 }, expf(-(i - p1) * (i - p1) / 0.9f));
    add(c, Rgbw{ 255, 140, 50, 110 }, expf(-(i - p2) * (i - p2) / 0.6f));
    return c;
  };
  auto look = [&](uint8_t which, int i) -> Rgbw {
    switch (which) { case 0: return duel(i); case 1: return blasters(i); case 2: return hyperspace(i); default: return suns(i); }
  };
  for (int i = 0; i < len; i++) {
    Rgbw c = look(a, i);
    if (b != 255) c = mixC(look(b, i), c, kf);
    SEGMENT.setPixelColor(i, packC(c));
  }
}
const char _data_star_wars[] PROGMEM =
  "Star Wars@Speed,Action,Look,,,My colors;Hero,Villain,!;;1;sx=128,ix=128,c1=255,o1=0";

// ================================================================ Psychedelic (241)
// Trippy, slow-moving color for a mellow night, in four looks picked with the Look slider (in fifths):
//   0-50    Lava Lamp   - big soft blobs of glowing wax rising and sinking along the strip,
//                         merging and splitting; the wax slowly changes color (orange, hot pink,
//                         magenta, violet, red) over a deep glow
//   51-101  Oil Slick   - iridescent swirls like oil on water: film colors flowing and folding into
//                         each other, with dark ripples and a little sheen between them
//   102-152 Black Light - a dim ultraviolet glow, breathing slowly, where fluorescent splashes
//                         (neon green, hot pink, orange, yellow, aqua) bloom, glow and fade away
//   153-203 Melt        - a kaleidoscope: rainbow rings pouring out of the middle of the strip both
//                         ways, with moire pulses that swell and fade and a slow wave of light
//   204-255 Tour        - the four in turn, 25 s each, with a slow crossfade (the default)
//   Speed (1x at 128; the default 96 is a little slower), Trip (how much is going on: blobs,
//   splashes, swirl detail, rings), Look
//   Checkbox "My colors": slot 1 = the wax and slot 2 = the glow behind it (Lava Lamp), slots 1-3 =
//   the fluorescent colors (Black Light); Oil Slick and Melt are always the full rainbow
// It keeps its own clock ("trip time") that runs faster or slower with Speed, shared with the other
// strips running Psychedelic at the same Speed, so they melt and swirl together. The black light
// splashes are each strip's own.
const uint32_t LAVA_WAX[5] = {
  RGBW32(255, 70, 0, 0),     // orange
  RGBW32(255, 10, 90, 0),    // hot pink
  RGBW32(220, 0, 200, 0),    // magenta
  RGBW32(110, 0, 255, 0),    // violet
  RGBW32(255, 0, 20, 0),     // red
};
const uint32_t BLACKLIGHT[5] = {
  RGBW32(60, 255, 0, 0),     // neon green
  RGBW32(255, 0, 150, 0),    // hot pink
  RGBW32(255, 80, 0, 0),     // blaze orange
  RGBW32(210, 255, 0, 0),    // electric yellow
  RGBW32(0, 255, 170, 0),    // aqua
};
constexpr uint8_t MAX_SPLATS = 12;

struct Splat { float x, age, life, size, drift; uint8_t col; };
struct TripState {
  uint32_t last, tt;                                  // trip time in whole ms
  float rem, nextSplat;
  Splat sp[MAX_SPLATS];
  uint8_t n;
};

// the rainbow: 0..1 around the color wheel, full saturation
inline Rgbw hueC(float h) {
  h -= floorf(h); h *= 6.0f;
  const int k = (int)h; const float f = h - k;
  switch (k) {
    case 0:  return { 255.0f, 255.0f * f, 0, 0 };
    case 1:  return { 255.0f * (1 - f), 255.0f, 0, 0 };
    case 2:  return { 0, 255.0f, 255.0f * f, 0 };
    case 3:  return { 0, 255.0f * (1 - f), 255.0f, 0 };
    case 4:  return { 255.0f * f, 0, 255.0f, 0 };
    default: return { 255.0f, 0, 255.0f * (1 - f), 0 };
  }
}
inline Rgbw addC(const Rgbw &a, const Rgbw &b) { return { a.r + b.r, a.g + b.g, a.b + b.b, a.w + b.w }; }
inline float smoothC(float a, float b, float x) { return easeC(constrain((x - a) / (b - a), 0.0f, 1.0f)); }

void mode_psychedelic() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(TripState))) { staticFallback(); return; }
  TripState *st = reinterpret_cast<TripState *>(SEGENV.data);
  const uint32_t now = strip.now;
  const uint32_t seed = 1 + SEGMENT.start * 7919u;
  const float trip = SEGMENT.intensity / 255.0f;
  const float sp = 0.25f + SEGMENT.speed / 170.0f;   // trip time: Speed 128 = real time, 0 = a quarter, 255 = 1.75x
  const float L = (float)len;

  if (SEGENV.call == 0) {
    memset(st, 0, sizeof(TripState));
    st->last = now; st->tt = 50000; st->nextSplat = 0.3f;
  }
  const float fdt = fxStep(now, st->last, st->tt, st->rem, sp) * sp;
  // the time shared with the other strips running Psychedelic at this Speed
  const uint32_t S = fxClock(SX_TRIP, SEGMENT.speed, sp, st->tt);
  st->tt = S;
  // 0..1 through a cycle of P ms of trip time (exact however long it runs)
  auto ph = [&](uint32_t P) { return (S % P) / (float)P; };
  auto wave = [&](uint32_t P, float off) { return sinf(6.2831853f * (ph(P) + off)); };
  auto nq = [&](uint32_t k) { return (uint16_t)(S / k); };   // noise input that moves with trip time

  Rgbw mc[3];
  uint8_t nmc = 0;
  if (SEGMENT.check1) for (uint8_t k = 0; k < 3; k++) if (SEGCOLOR(k)) mc[nmc++] = unpackC(SEGCOLOR(k));

  // ---------------- Lava Lamp
  const uint8_t nBlob = (uint8_t)constrain((int)(2 + trip * 2.0f + L / 30.0f), 2, 7);
  float bc[7], br[7];
  Rgbw bcol[7];
  // the wax colors drift around the lava set over about 3 minutes, each blob a step along from the
  // last; the glow behind is a deep indigo
  const float wp = ph(180000) * 5.0f;
  for (uint8_t k = 0; k < nBlob; k++) {
    // each blob rises and sinks on its own slow path; its size breathes
    bc[k] = L * (0.5f + 0.40f * wave(26000 + k * 7300, k * 0.37f) + 0.07f * wave(9100 + k * 3700, k * 0.61f));
    br[k] = L * (0.035f + 0.035f * (0.5f + 0.5f * wave(15000 + k * 4100, k * 0.23f))) + 1.0f;
    if (nmc > 0) bcol[k] = (k & 1) && nmc > 2 ? mc[2] : mc[0];
    else { const float q = wp + k * 1.3f; const int q0 = (int)q;
           bcol[k] = mixC(unpackC(LAVA_WAX[q0 % 5]), unpackC(LAVA_WAX[(q0 + 1) % 5]), easeC(q - q0)); }
  }
  const Rgbw glow = nmc > 1 ? scaleC(mc[1], 0.14f) : mixC(Rgbw{ 18, 0, 46, 0 }, Rgbw{ 0, 14, 40, 0 }, 0.5f + 0.5f * wave(70000, 0));
  auto lava = [&](int i) -> Rgbw {
    float f = 0, wr = 0, wg = 0, wb = 0;
    for (uint8_t k = 0; k < nBlob; k++) {
      const float d = (i - bc[k]) / br[k], e = expf(-d * d);
      f += e; wr += bcol[k].r * e; wg += bcol[k].g * e; wb += bcol[k].b * e;
    }
    // where blobs meet, their colors run together
    const Rgbw wax = f > 0.001f ? Rgbw{ wr / f, wg / f, wb / f, 0 } : bcol[0];
    const float m = smoothC(0.42f, 0.82f, f), core = smoothC(1.05f, 1.8f, f);
    const float shimmer = 0.85f + 0.15f * perlin8((uint16_t)(i * 50 + seed), nq(30)) / 255.0f;
    Rgbw c = mixC(scaleC(glow, 0.7f + 0.3f * perlin8((uint16_t)(i * 20), nq(90)) / 255.0f), scaleC(wax, shimmer), m);
    return mixC(c, Rgbw{ 255, 190, 120, 0 }, core * 0.3f);    // where blobs pile up, the wax glows lighter
  };

  // ---------------- Oil Slick
  const float scale = 20.0f + trip * 30.0f;          // swirl detail
  auto oil = [&](int i) -> Rgbw {
    const float n1 = perlin8((uint16_t)(i * scale + S / 28), nq(70)) / 255.0f;
    const float n2 = perlin8((uint16_t)(i * scale * 0.55f + 9000 + S / 45), (uint16_t)(nq(110) + 3000)) / 255.0f;
    const float h = n1 * 1.7f + n2 * 0.8f + ph(45000);
    const float fold = fabsf(sinf(3.14159f * (n1 * 3.0f + n2 * 2.0f + ph(23000) * 2.0f)));
    Rgbw c = scaleC(hueC(h), 0.22f + 0.78f * smoothC(0.08f, 0.55f, fold));
    const float sheen = powf(fold, 12.0f);
    c.w += 70.0f * sheen;                              // a glint of white where the film crests
    return c;
  };

  // ---------------- Black Light
  const float breathe = 0.65f + 0.35f * (0.5f + 0.5f * wave(8000, 0));
  auto uvBase = [&](int i) -> Rgbw {
    const float haze = 0.6f + 0.4f * perlin8((uint16_t)(i * 35 + seed), nq(60)) / 255.0f;
    return scaleC(Rgbw{ 40, 0, 130, 0 }, breathe * haze);
  };
  auto splatStep = [&]() {
    // splashes come every 0.6 s (Trip up) to 2.2 s (Trip down) on average, more on a longer strip
    const uint8_t maxN = (uint8_t)constrain((int)(3 + L / 7.0f * (0.4f + trip)), 3, (int)MAX_SPLATS);
    st->nextSplat -= fdt;
    if (st->nextSplat <= 0 && st->n < maxN) {
      Splat &q = st->sp[st->n++];
      q.x = hw_random16(len * 16) / 16.0f;
      q.age = 0; q.life = 3.0f + hw_random8() / 255.0f * 4.0f;
      q.size = (2.0f + hw_random8() / 255.0f * 3.0f) * max(1.0f, L / 45.0f);
      q.drift = (hw_random8() / 255.0f - 0.5f) * 1.2f;
      q.col = hw_random8(nmc > 0 ? nmc : 5);
      st->nextSplat = (1.8f - trip * 1.3f) * (0.5f + hw_random8() / 255.0f) * (40.0f / max(20.0f, L));
    }
    for (uint8_t k = 0; k < st->n;) {
      Splat &q = st->sp[k];
      q.age += fdt; q.x += q.drift * fdt;
      if (q.age >= q.life) { st->sp[k] = st->sp[--st->n]; continue; }
      k++;
    }
  };
  auto blacklight = [&](int i) -> Rgbw {
    Rgbw c = uvBase(i);
    for (uint8_t k = 0; k < st->n; k++) {
      const Splat &q = st->sp[k];
      // blooms in a third of a second, glows for a while, then fades out over the last 60% of its life
      const float hold = q.life * 0.4f;
      const float env = q.age < 0.3f ? easeC(q.age / 0.3f) : q.age < hold ? 1.0f : powf(1.0f - (q.age - hold) / (q.life - hold), 1.3f);
      const float rad = q.size * (0.45f + 0.55f * min(1.0f, q.age / 0.7f));
      const float d = (i - q.x) / rad;
      const float g = expf(-d * d) * env;
      if (g > 0.003f) c = addC(c, scaleC(nmc > 0 ? mc[q.col] : unpackC(BLACKLIGHT[q.col]), g));
    }
    return c;
  };

  // ---------------- Melt
  const float cx = (L - 1) * 0.5f, rings = 1.0f + trip * 2.6f;
  auto melt = [&](int i) -> Rgbw {
    const float d = fabsf(i - cx) / max(1.0f, cx);    // 0 in the middle, 1 at both ends
    const float h = d * rings * 0.5f - ph(14000) + 0.12f * sinf(6.2831853f * ph(31000) + d * 3.0f) + ph(90000);
    const float moire = 0.5f + 0.5f * sinf(6.2831853f * (d * rings * 1.7f - ph(7000))) * sinf(6.2831853f * (d * rings * 0.9f + ph(11000)));
    const float wv = (d - (ph(9000) * 1.5f - 0.25f)) / 0.12f;   // a slow wave of light rolling outward
    const float pulse = expf(-wv * wv);
    Rgbw c = scaleC(hueC(h), 0.18f + 0.82f * moire * moire);
    c = mixC(c, hueC(h + 0.5f), pulse * 0.35f);
    c.w += 60.0f * pulse;
    return c;
  };

  auto look = [&](uint8_t which, int i) -> Rgbw {
    switch (which) { case 0: return lava(i); case 1: return oil(i); case 2: return blacklight(i); default: return melt(i); }
  };
  const uint8_t lk = (uint16_t)SEGMENT.custom1 * 5 >> 8;   // 0 lava, 1 oil, 2 black light, 3 melt, 4 tour
  uint8_t a = lk, b = 255;
  float kf = 1.0f;
  if (lk == 4) {                                     // tour: 25 s each, a slow 2.5 s crossfade from the last one
    const uint32_t per = 25000, f = now % per;
    a = (now / per) % 4;
    if (f < 2500) { b = (a + 3) % 4; kf = easeC(f / 2500.0f); }
  }
  if (a == 2 || b == 2) splatStep();
  for (int i = 0; i < len; i++) {
    Rgbw c = look(a, i);
    if (b != 255) c = mixC(look(b, i), c, kf);
    SEGMENT.setPixelColor(i, packC(c));
  }
}
const char _data_psychedelic[] PROGMEM =
  "Psychedelic@Speed,Trip,Look,,,My colors;!,!,!;;1;sx=96,ix=160,c1=255,o1=0";

// ================================================================ Underwater (242)
// Under the sea, made first for the Family Room's FCOB strips (BTF WS2814 RGBW 24 V: 14 chips a
// meter, each chip a 7 cm bar of continuous light, warm white 3000 K), and fine on any strip.
// For those strips: everything moves smoothly between chips (a creature's light is shared across
// the chips it straddles, so nothing hops 7 cm at a time), creatures are a couple of chips long, and
// the water never goes fully dark (very dim levels step visibly on a 7 cm chip).
// Looks (Look slider, in fifths):
//   0-50    Sunlit Shallows - turquoise water with swaying shafts of sunlight, caustic ripples
//                             dancing through them and now and then a silver fish flashing as it turns
//   51-101  Coral Reef      - clear blue water over a dim glow of coral, schools of reef fish (yellow
//                             tangs, clownfish, blue tangs, pink anthias, green chromis) swimming by,
//                             and once in a while a sea turtle gliding past
//   102-152 Jellyfish       - deep indigo water where glowing jellyfish drift, each pulsing its bell to
//                             push along with its tentacles trailing, among specks of plankton
//   153-203 Deep Sea        - the dark of the deep: plankton sparking blue-green, a wave of glow when
//                             something swims through, lanternfish lights, and now and then an
//                             anglerfish's warm lure (the white chip) bobbing in the dark until it snaps
//   204-255 Tour            - the four in turn, 30 s each, with a slow crossfade (the default)
//   Speed (1x at 128; the default 110 is a little calmer), Life (how many fish, jellies and sparks)
//   Checkbox "My colors": slot 1 = the water, slots 2 and 3 = the fish, jellies and plankton
//   Checkbox "Bubbles": streams of bubbles rising along the strip (toward its end) on any look
// The water, light and sway follow a clock shared with the other strips running Underwater at the
// same Speed; the fish, jellies and sparks are each strip's own.
const uint32_t REEF_FISH[5] = {
  RGBW32(255, 165, 0, 0),    // yellow tang
  RGBW32(255, 60, 0, 30),    // clownfish (a little white chip for its stripes)
  RGBW32(0, 80, 255, 0),     // blue tang
  RGBW32(255, 30, 120, 0),   // pink anthias
  RGBW32(0, 235, 150, 0),    // green chromis
};
const uint32_t CORAL[5] = {
  RGBW32(255, 40, 100, 0),   // pink
  RGBW32(255, 85, 15, 0),    // orange
  RGBW32(150, 30, 230, 0),   // purple
  RGBW32(200, 190, 0, 0),    // yellow
  RGBW32(235, 15, 35, 0),    // red
};
const uint32_t JELLY[5] = {
  RGBW32(255, 20, 170, 0),   // magenta
  RGBW32(150, 70, 255, 0),   // lavender
  RGBW32(0, 190, 255, 0),    // cyan
  RGBW32(255, 95, 60, 0),    // peach
  RGBW32(70, 105, 255, 8),   // moon jelly
};
// sized for two FCOB strips run as one 140-chip segment (and longer pixel strips)
constexpr uint8_t SEA_SCHOOLS = 12, SEA_JELLIES = 14, SEA_SPARKS = 40, SEA_BUBBLES = 28, SEA_GLINTS = 6, SEA_LANTERNS = 6;

struct SeaSchool { float x, v, gap, wait; uint8_t n, sp, on; };
struct SeaJelly { float x, v, ph, per, r; int8_t dir; uint8_t col; };
struct SeaSpark { float x, age, life, r, hue; };
struct SeaBubble { float x, x0, v, age, dist, wob; };
struct SeaGlint { float x, v, age, life; };
struct SeaLantern { float x, v, blink, wait; uint8_t on; };
struct SeaState {
  uint32_t last, tt;
  float rem;
  SeaSchool sch[SEA_SCHOOLS];
  SeaJelly jel[SEA_JELLIES];
  SeaSpark spk[SEA_SPARKS];
  SeaBubble bub[SEA_BUBBLES];
  SeaGlint gl[SEA_GLINTS];
  SeaLantern lan[SEA_LANTERNS];
  uint8_t nJel, nSpk, nBub, nGl;
  float nextSpark, nextBurst, nextGlint;
  float turtX, turtV, turtWait, turtGo, turtDist; uint8_t turtOn;
  float waveX, waveV, waveWait; uint8_t waveOn;
  float angX, angAge, angLife, angWait; uint8_t angOn;
};

inline float rnd01() { return hw_random16() / 65535.0f; }

// add a soft spot of light (a creature, a spark) centred at x (in pixels, between chips allowed)
inline void seaSplat(Rgbw *buf, int len, float x, float r, const Rgbw &c, float a) {
  if (a <= 0.002f || r <= 0.0f) return;
  const int i0 = max(0, (int)floorf(x - r * 2.6f)), i1 = min(len - 1, (int)ceilf(x + r * 2.6f));
  for (int i = i0; i <= i1; i++) {
    const float d = (i - x) / r, g = expf(-d * d) * a;
    buf[i].r += c.r * g; buf[i].g += c.g * g; buf[i].b += c.b * g; buf[i].w += c.w * g;
  }
}

void mode_underwater() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(SeaState) + 2 * len * sizeof(Rgbw))) { staticFallback(); return; }
  SeaState *st = reinterpret_cast<SeaState *>(SEGENV.data);
  Rgbw *bufA = reinterpret_cast<Rgbw *>(SEGENV.data + sizeof(SeaState)), *bufB = bufA + len;
  const uint32_t now = strip.now;
  const uint32_t seed = 1 + SEGMENT.start * 7919u;
  const float life = SEGMENT.intensity / 255.0f;
  const float sp = 0.25f + SEGMENT.speed / 170.0f;    // Speed 128 = real time
  const float L = (float)len;
  // one FCOB strip is 70 chips: longer runs (two strips = 140) get more creatures, not bigger ones
  const float LK = max(1.0f, L / 70.0f), LR = sqrtf(LK);

  if (SEGENV.call == 0) {
    memset(st, 0, sizeof(SeaState));
    st->last = now; st->tt = 40000;
    st->nextSpark = 0.2f; st->nextBurst = 1.5f; st->nextGlint = 2.0f;
    st->turtWait = 12.0f + rnd01() * 20.0f; st->waveWait = 4.0f + rnd01() * 5.0f; st->angWait = 10.0f + rnd01() * 15.0f;
    // start with fish already on the strip, so it isn't empty while the first ones swim in
    for (uint8_t k = 0; k < SEA_SCHOOLS; k++) { st->sch[k].on = 0; st->sch[k].wait = k < 3 ? -1.0f : rnd01() * 6.0f; }
    for (uint8_t k = 0; k < SEA_LANTERNS; k++) st->lan[k].wait = rnd01() * 4.0f;
  }
  const float fdt = fxStep(now, st->last, st->tt, st->rem, sp) * sp;
  const uint32_t S = fxClock(SX_SEA, SEGMENT.speed, sp, st->tt);
  st->tt = S;
  auto ph = [&](uint32_t P) { return (S % P) / (float)P; };
  auto wave = [&](uint32_t P, float off) { return sinf(6.2831853f * (ph(P) + off)); };
  auto nq = [&](uint32_t k) { return (uint16_t)(S / k); };

  // my colors: slot 1 the water, slots 2-3 the creatures
  const bool mine = SEGMENT.check1;
  const bool hasWater = mine && SEGCOLOR(0);
  const Rgbw myWater = unpackC(SEGCOLOR(0));
  Rgbw mc[2]; uint8_t nmc = 0;
  if (mine) for (uint8_t k = 1; k < 3; k++) if (SEGCOLOR(k)) mc[nmc++] = unpackC(SEGCOLOR(k));
  auto water = [&](const Rgbw &def, float level) { return hasWater ? scaleC(myWater, level) : def; };

  // a bright caustic net: thin lines of light that ripple and drift; cell = pixels per ripple
  auto caustic = [&](int i, float cell, uint32_t drift) -> float {
    const float k = 256.0f / cell;
    const uint8_t a = ridge(perlin8((uint16_t)((uint16_t)lroundf(i * k) + seed - S / drift), nq(23)));
    const uint8_t b = ridge(perlin8((uint16_t)((uint16_t)lroundf(i * k * 1.45f) + 9000 + S / (drift * 2)), (uint16_t)(nq(37) + 31000)));
    return min(1.0f, (a + b) / 400.0f + (a * b) / 52000.0f);
  };

  // ---------------- Sunlit Shallows
  auto shallows = [&](Rgbw *buf) {
    const uint8_t nS = (uint8_t)constrain((int)(1.5f + L / 24.0f), 1, 8);
    const float span = L / nS;
    float sx[8], sr[8], sb[8];
    for (uint8_t k = 0; k < nS; k++) {
      sx[k] = span * (k + 0.5f) + span * 0.22f * wave(9000 + k * 2300, k * 0.31f) + span * 0.06f * wave(3700 + k * 900, k * 0.7f);
      sr[k] = max(1.2f, span * 0.2f);
      sb[k] = 0.45f + 0.55f * perlin8((uint16_t)(k * 997 + seed), nq(45)) / 255.0f;   // waves overhead dim and brighten it
    }
    const float cell = constrain(2.2f + L / 90.0f, 2.2f, 6.0f);
    const Rgbw deep = water(Rgbw{ 0, 50, 140, 0 }, 0.5f), lite = water(Rgbw{ 0, 120, 150, 0 }, 1.0f);
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 40 + seed), nq(80)) / 255.0f;
      float shaft = 0;
      for (uint8_t k = 0; k < nS; k++) { const float d = (i - sx[k]) / sr[k]; shaft += expf(-d * d) * sb[k]; }
      shaft = min(shaft, 1.2f);
      const float c = caustic(i, cell, 40) * (0.3f + 0.85f * shaft);
      Rgbw px = mixC(deep, lite, 0.12f + 0.5f * n);
      px = addC(px, scaleC(Rgbw{ 95, 200, 150, 75 }, shaft * 0.65f));       // sunlight, warmed by the W chip
      px = addC(px, scaleC(Rgbw{ 130, 255, 230, 25 }, c * 0.6f));
      buf[i] = px;
    }
    // a silver fish turning in the light: a quick flash darting along
    st->nextGlint -= fdt;
    if (st->nextGlint <= 0 && st->nGl < SEA_GLINTS) {
      SeaGlint &g = st->gl[st->nGl++];
      g.x = rnd01() * (L - 1); g.v = (rnd01() < 0.5f ? -1.0f : 1.0f) * (4.0f + rnd01() * 5.0f);
      g.age = 0; g.life = 0.45f + rnd01() * 0.45f;
      st->nextGlint = (3.5f - life * 2.6f) * (0.5f + rnd01()) * (60.0f / max(30.0f, L));
    }
    for (uint8_t k = 0; k < st->nGl;) {
      SeaGlint &g = st->gl[k];
      g.age += fdt; g.x += g.v * fdt;
      if (g.age >= g.life) { st->gl[k] = st->gl[--st->nGl]; continue; }
      const float e = sinf(3.14159f * g.age / g.life);
      seaSplat(buf, len, g.x, 0.6f, Rgbw{ 170, 215, 255, 40 }, e * e);
      k++;
    }
  };

  // ---------------- Coral Reef
  auto reef = [&](Rgbw *buf) {
    const Rgbw blue = water(Rgbw{ 0, 50, 140, 0 }, 0.8f);
    const uint8_t nC = (uint8_t)max(2, (int)(L / 9.0f));
    const float cspan = L / nC;
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 45 + seed + 5000), nq(90)) / 255.0f;
      Rgbw px = scaleC(blue, 0.8f + 0.3f * n);
      // the coral below glows faintly through the water, swaying a little
      const int kc = constrain((int)(i / cspan), 0, nC - 1);
      for (int k = max(0, kc - 1); k <= min(nC - 1, kc + 1); k++) {
        const float cx = cspan * (k + 0.5f) + cspan * 0.3f * (h01(seed, k, 1) - 0.5f) + 0.3f * wave(6000 + k * 1700, k * 0.2f);
        const float cr = 1.0f + 1.6f * h01(seed, k, 2), d = (i - cx) / cr;
        px = mixC(px, unpackC(CORAL[(uint8_t)(h01(seed, k, 3) * 5) % 5]), 0.42f * expf(-d * d));
      }
      px = addC(px, scaleC(Rgbw{ 60, 160, 200, 10 }, caustic(i, constrain(2.5f + L / 70.0f, 2.5f, 7.0f), 55) * 0.22f));
      buf[i] = px;
    }
    // schools of fish swimming by, each school one kind, in either direction
    const uint8_t maxS = (uint8_t)constrain((int)(2.0f + (1.5f + life * 3.0f) * L / 70.0f), 2, (int)SEA_SCHOOLS);
    for (uint8_t k = 0; k < SEA_SCHOOLS; k++) {
      SeaSchool &s = st->sch[k];
      if (!s.on) {
        if (k >= maxS) continue;
        s.wait -= fdt;
        if (s.wait > 0) continue;
        const bool first = s.wait < -0.5f && SEGENV.call < 3;      // the first few: already on the strip
        s.sp = hw_random8(5); s.n = 3 + hw_random8(5); s.gap = 1.15f + rnd01() * 0.7f;
        const float dir = rnd01() < 0.5f ? -1.0f : 1.0f;
        s.v = dir * (1.6f + rnd01() * 3.6f);
        s.x = first ? rnd01() * L : (dir > 0 ? -1.0f : L);
        s.on = 1;
      }
      s.x += s.v * fdt;
      const float dir = s.v > 0 ? 1.0f : -1.0f, tail = s.x - dir * (s.n - 1) * s.gap;
      if ((dir > 0 && tail > L + 1) || (dir < 0 && tail < -2)) { s.on = 0; s.wait = 1.0f + rnd01() * 6.0f * (1.2f - life); continue; }
      const Rgbw fc = nmc ? mc[k % nmc] : unpackC(REEF_FISH[s.sp]);
      for (uint8_t f = 0; f < s.n; f++) {
        const float fx = s.x - dir * f * s.gap + 0.35f * sinf(6.2831853f * (S / 1300.0f + f * 0.37f + k * 0.11f));
        const float fl = 0.8f + 0.2f * sinf(6.2831853f * (S / 900.0f + f * 0.53f + k));   // catching the light as they turn
        seaSplat(buf, len, fx, 0.62f, fc, fl);
      }
    }
    // a sea turtle gliding slowly past
    if (!st->turtOn) {
      st->turtWait -= fdt;
      if (st->turtWait <= 0) {
        st->turtOn = 1; st->turtV = (rnd01() < 0.5f ? -1.0f : 1.0f) * (0.9f + rnd01() * 0.7f); st->turtGo = 0;
        if (L < 40) { st->turtX = st->turtV > 0 ? -3.0f : L + 2.0f; st->turtDist = L + 6.0f; }   // short strip: swims the whole way
        else { st->turtX = 3.0f + rnd01() * (L - 6.0f); st->turtDist = 25.0f + rnd01() * 20.0f; } // long run: glides in from the blue for a stretch
      }
    } else {
      st->turtX += st->turtV * fdt; st->turtGo += fabsf(st->turtV) * fdt;
      if (st->turtX < -4 || st->turtX > L + 3 || st->turtGo >= st->turtDist) { st->turtOn = 0; st->turtWait = (30.0f + rnd01() * 40.0f) / LR; }
      const float dir = st->turtV > 0 ? 1.0f : -1.0f;
      const float tf = L < 40 ? 1.0f : min(1.0f, min(st->turtGo, st->turtDist - st->turtGo) / 2.5f);  // fades in and out
      seaSplat(buf, len, st->turtX, 1.5f, Rgbw{ 80, 120, 15, 0 }, 0.95f * tf);                         // shell
      seaSplat(buf, len, st->turtX + dir * 1.9f, 0.55f, Rgbw{ 120, 160, 50, 0 }, 0.8f * tf);          // head
      const float fl = 0.5f + 0.5f * sinf(6.2831853f * S / 1600.0f);                                   // flippers
      seaSplat(buf, len, st->turtX + dir * 0.6f, 0.5f, Rgbw{ 100, 140, 35, 0 }, (0.35f + 0.35f * fl) * tf);
    }
  };

  // ---------------- Jellyfish
  auto jellyfish = [&](Rgbw *buf) {
    const Rgbw base = water(Rgbw{ 5, 6, 58, 0 }, 0.45f);
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 35 + seed + 12000), nq(70)) / 255.0f;
      Rgbw px = mixC(scaleC(base, 0.75f), mixC(base, Rgbw{ 14, 0, 62, 0 }, 0.5f), n);
      const float m = perlin8((uint16_t)(i * 110 + seed), nq(35)) / 255.0f;               // plankton specks
      px = addC(px, scaleC(Rgbw{ 50, 80, 130, 0 }, powf(m, 7.0f) * 0.9f));
      buf[i] = px;
    }
    const uint8_t want = (uint8_t)constrain((int)(1.0f + (2.5f + life * 3.0f) * L / 70.0f), 2, (int)SEA_JELLIES);
    while (st->nJel < want) {
      const uint8_t slot = st->nJel;
      SeaJelly &j = st->jel[st->nJel++];
      j.x = (slot + 0.25f + 0.5f * rnd01()) * L / want;                          // spread out along the strip
      j.dir = rnd01() < 0.5f ? -1 : 1; j.v = 0;
      j.ph = rnd01(); j.per = 2.6f + rnd01() * 1.6f; j.r = 0.85f + rnd01() * 0.6f;
      j.col = hw_random8(nmc ? nmc : 5);
    }
    if (st->nJel > want) st->nJel = want;
    for (uint8_t k = 0; k < st->nJel; k++) {
      SeaJelly &j = st->jel[k];
      const float prev = j.ph;
      j.ph += fdt / j.per;
      if (j.ph >= 1.0f) j.ph -= 1.0f;
      // the bell squeezes for the first fifth of each pulse: a push forward, then a glide
      if (j.ph < 0.2f) j.v += j.dir * 3.2f * fdt / (0.2f * j.per);
      j.v *= expf(-1.5f * fdt);
      if (prev > j.ph) {                                                         // a new pulse: which way now
        bool crowded = false;                                                    // keep clear of the one ahead
        for (uint8_t q = 0; q < st->nJel; q++) { const float d = (st->jel[q].x - j.x) * j.dir; if (q != k && d > 0 && d < 4.0f) crowded = true; }
        if (crowded || rnd01() < 0.12f) j.dir = -j.dir;                          // and now and then it just turns
      }
      if (j.x < 1.0f && j.dir < 0) j.dir = 1;
      if (j.x > L - 2.0f && j.dir > 0) j.dir = -1;
      j.x += j.v * fdt;
      j.x = constrain(j.x, -1.0f, L);
      const float squeeze = j.ph < 0.2f ? sinf(3.14159f * j.ph / 0.2f) : 0.0f;
      const float bright = 0.66f + 0.26f * squeeze;
      const Rgbw c = nmc ? mc[j.col % nmc] : unpackC(JELLY[j.col]);
      const float r = j.r * (1.0f - 0.18f * squeeze);
      seaSplat(buf, len, j.x, r * 2.6f, c, 0.22f * bright);                     // its glow in the water
      seaSplat(buf, len, j.x, r, c, bright);                                     // the bell
      // tentacles trailing behind, waving and fading
      const Rgbw tc = mixC(c, Rgbw{ 255, 170, 220, 10 }, 0.2f);
      const int8_t back = j.v >= 0 ? -1 : 1;
      for (uint8_t t = 1; t <= 4; t++) {
        const float tx = j.x + back * (r * 0.7f + t * 0.85f);
        const float a = bright * 0.5f * expf(-t * 0.5f) * (0.7f + 0.3f * sinf(6.2831853f * (S / 650.0f + t * 0.6f + k)));
        seaSplat(buf, len, tx, 0.6f, tc, a);
      }
    }
  };

  // ---------------- Deep Sea
  auto deep = [&](Rgbw *buf) {
    const Rgbw dark = water(Rgbw{ 0, 4, 34, 0 }, 0.25f);
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 30 + seed + 20000), nq(110)) / 255.0f;
      buf[i] = mixC(scaleC(dark, 0.85f), mixC(dark, Rgbw{ 0, 12, 30, 0 }, 0.6f), n);
    }
    // plankton sparking: blooms in a quarter second and fades
    auto spark = [&](float x) {
      if (st->nSpk >= SEA_SPARKS) return;
      SeaSpark &q = st->spk[st->nSpk++];
      q.x = x; q.age = 0; q.life = 1.1f + rnd01() * 1.5f; q.r = 0.45f + rnd01() * 0.35f; q.hue = rnd01();
    };
    st->nextSpark -= fdt;
    if (st->nextSpark <= 0) {
      spark(rnd01() * (L - 1));
      st->nextSpark = 1.0f / ((0.5f + life * 3.5f) * max(0.5f, L / 50.0f)) * (0.4f + rnd01() * 1.2f);
    }
    // something swimming through lights a wave of plankton
    if (!st->waveOn) {
      st->waveWait -= fdt;
      if (st->waveWait <= 0) { st->waveOn = 1; st->waveV = (rnd01() < 0.5f ? -1.0f : 1.0f) * (4.0f + rnd01() * 4.0f) * LR; st->waveX = st->waveV > 0 ? -1.0f : L; }
    } else {
      st->waveX += st->waveV * fdt;
      if (rnd01() < fdt * 9.0f) spark(st->waveX + (rnd01() - 0.5f) * 1.5f);
      seaSplat(buf, len, st->waveX, 1.1f, Rgbw{ 0, 190, 255, 0 }, 0.55f);
      if (st->waveX < -3 || st->waveX > L + 2) { st->waveOn = 0; st->waveWait = (16.0f - life * 9.0f) * (0.6f + rnd01() * 0.8f); }
    }
    for (uint8_t k = 0; k < st->nSpk;) {
      SeaSpark &q = st->spk[k];
      q.age += fdt;
      if (q.age >= q.life) { st->spk[k] = st->spk[--st->nSpk]; continue; }
      const float e = q.age < 0.25f ? easeC(q.age / 0.25f) : expf(-2.6f * (q.age - 0.25f) / q.life);
      const Rgbw c = nmc ? mc[k % nmc] : mixC(Rgbw{ 0, 255, 170, 0 }, Rgbw{ 0, 140, 255, 0 }, q.hue);
      seaSplat(buf, len, q.x, q.r, c, e);
      k++;
    }
    // lanternfish: little lights crossing steadily, blinking now and then
    const uint8_t nLan = (uint8_t)constrain((int)(0.5f + (1.0f + life * 1.5f) * L / 70.0f), 1, (int)SEA_LANTERNS);
    for (uint8_t k = 0; k < nLan; k++) {
      SeaLantern &f = st->lan[k];
      if (!f.on) {
        f.wait -= fdt;
        if (f.wait <= 0) { f.on = 1; f.v = (rnd01() < 0.5f ? -1.0f : 1.0f) * (1.2f + rnd01() * 1.8f); f.x = f.v > 0 ? -1.0f : L; f.blink = rnd01() * 6.0f; }
        continue;
      }
      f.x += f.v * fdt; f.blink += fdt;
      if (f.x < -2 || f.x > L + 1) { f.on = 0; f.wait = 2.0f + rnd01() * 8.0f; continue; }
      const float bp = fmodf(f.blink, 5.5f + k);
      seaSplat(buf, len, f.x, 0.45f, Rgbw{ 70, 170, 255, 15 }, bp < 0.35f ? 0.05f : 0.9f);
    }
    // the anglerfish's lure: a warm glow bobbing in the dark, then a snap
    if (!st->angOn) {
      st->angWait -= fdt;
      if (st->angWait <= 0 && L >= 8) { st->angOn = 1; st->angX = 3.0f + rnd01() * (L - 6.0f); st->angAge = 0; st->angLife = 9.0f + rnd01() * 5.0f; }
    } else {
      st->angAge += fdt;
      const float t = st->angAge, T = st->angLife;
      if (t >= T + 0.35f) { st->angOn = 0; st->angWait = (25.0f + rnd01() * 20.0f) / LR; }
      else {
        const float bob = 0.55f * sinf(6.2831853f * t / 2.3f) + 0.25f * sinf(6.2831853f * t / 0.9f);
        const float x = st->angX + bob;
        float a = t < 1.5f ? easeC(t / 1.5f) : 1.0f;
        a *= 0.75f + 0.25f * sinf(6.2831853f * t / 1.7f);
        if (t >= T) a = 1.6f * (1.0f - (t - T) / 0.35f);                        // the snap
        seaSplat(buf, len, x, 2.6f, Rgbw{ 120, 55, 0, 40 }, 0.18f * a);         // the warm glow around it
        seaSplat(buf, len, x, 0.55f, Rgbw{ 255, 120, 10, 170 }, a);             // the lure (white chip, 3000 K)
      }
    }
  };

  auto render = [&](uint8_t which, Rgbw *buf) {
    switch (which) { case 0: shallows(buf); break; case 1: reef(buf); break; case 2: jellyfish(buf); break; default: deep(buf); }
  };
  const uint8_t lk = (uint16_t)SEGMENT.custom1 * 5 >> 8;  // 0 shallows, 1 reef, 2 jellyfish, 3 deep, 4 tour
  uint8_t a = lk, b = 255;
  float kf = 1.0f;
  if (lk == 4) {                                      // tour: 30 s each, a slow 3 s crossfade from the last one
    const uint32_t per = 30000, f = now % per;
    a = (now / per) % 4;
    if (f < 3000) { b = (a + 3) % 4; kf = easeC(f / 3000.0f); }
  }
  render(a, bufA);
  if (b != 255) { render(b, bufB); for (int i = 0; i < len; i++) bufA[i] = mixC(bufB[i], bufA[i], kf); }

  // bubbles: little bursts that rise (run toward the strip's end), speeding up and wobbling
  if (SEGMENT.check2) {
    st->nextBurst -= fdt;
    if (st->nextBurst <= 0) {
      const uint8_t n = 3 + hw_random8(5);
      const float x0 = rnd01() * L * 0.85f;
      for (uint8_t k = 0; k < n && st->nBub < SEA_BUBBLES; k++) {
        SeaBubble &q = st->bub[st->nBub++];
        q.x = q.x0 = x0; q.v = 1.5f + rnd01(); q.age = -k * (0.18f + rnd01() * 0.15f);
        q.dist = (8.0f + rnd01() * 12.0f) * LR; q.wob = rnd01() * 6.28f;   // how far it rises before it's gone
      }
      st->nextBurst = (7.0f - life * 4.0f) * (0.6f + rnd01() * 0.8f) / LK;
    }
    for (uint8_t k = 0; k < st->nBub;) {
      SeaBubble &q = st->bub[k];
      q.age += fdt;
      if (q.age > 0) { q.v = min(q.v + 2.2f * fdt, 7.5f); q.x += q.v * fdt; }
      if (q.x > L + 1 || q.x - q.x0 > q.dist) { st->bub[k] = st->bub[--st->nBub]; continue; }
      if (q.age > 0) {
        const float e = 0.65f + 0.35f * sinf(q.wob + q.age * 11.0f);
        seaSplat(bufA, len, q.x, 0.45f, Rgbw{ 110, 190, 255, 35 }, e);
      }
      k++;
    }
  }
  for (int i = 0; i < len; i++) SEGMENT.setPixelColor(i, packC(bufA[i]));
}
const char _data_underwater[] PROGMEM =
  "Underwater@Speed,Life,Look,,,My colors,Bubbles;!,!,!;;1;sx=110,ix=140,c1=255,o1=0,o2=0";

// ================================================================ Christmas Eve (243)
// The night before Christmas, in four looks picked with the Look slider (in fifths):
//   0-50    Santa's Sleigh - a starry night with the moon up, and every so often Santa's sleigh flying
//                            the whole way along: Rudolph's red nose out in front, the reindeer with
//                            their bells glinting, the sleigh and Santa, and a trail of gold magic dust
//                            twinkling away behind. Passing the moon, they cross it in silhouette
//   51-101  Let It Snow    - snow drifting past the eaves in a soft blue night, the wind easing one way
//                            and the other, and now and then a gust that whirls it all along
//   102-152 Jingle Bells   - a bell choir: rows of red, green, gold, white and blue bells (low to high
//                            along each row) ring out the chorus of Jingle Bells, shimmering as they
//                            ring, with sleigh-bell glitter on the beat and a run up every bell to finish
//   153-203 Silent Night   - a calm, deep blue sky full of twinkling stars, the Star of Bethlehem shining
//                            warm and moving slowly across, a shooting star now and then
//   204-255 Tour           - the four in turn, 36 s each, with a slow crossfade (the default)
//   Speed (1x at 128; also the song's tempo), Magic (how many stars, flakes and sparkles, and how
//   often the sleigh comes by)
//   Checkbox "My colors": slot 1 = the sky, slots 2 and 3 = the magic dust, bells, star and snow
//   Checkbox "Snow": snow falling over any look
// The sleigh's flights, the song, the wind and the star follow a clock shared with the other strips
// running Christmas Eve at the same Speed; the stars, flakes and sparkles are each strip's own. Run on
// the Whole House segment, the sleigh flies all the way around the house.

// Jingle Bells (J. Pierpont, 1857), the chorus: note (0 C, 1 D, 2 E, 3 F, 4 G), length in eighths
const uint8_t XM_SONG[][2] = {
  {2,2},{2,2},{2,4}, {2,2},{2,2},{2,4}, {2,2},{4,2},{0,3},{1,1}, {2,8},
  {3,2},{3,2},{3,3},{3,1}, {3,2},{2,2},{2,2},{2,1},{2,1}, {2,2},{1,2},{1,2},{2,2}, {1,4},{4,4},
  {2,2},{2,2},{2,4}, {2,2},{2,2},{2,4}, {2,2},{4,2},{0,3},{1,1}, {2,8},
  {3,2},{3,2},{3,3},{3,1}, {3,2},{2,2},{2,2},{2,1},{2,1}, {4,2},{4,2},{3,2},{1,2}, {0,8},
};
constexpr uint8_t XM_NOTES = sizeof(XM_SONG) / 2;
constexpr uint32_t XM_EIGHTH = 250;                     // ms of effect time: 120 beats a minute at 1x
constexpr uint32_t XM_SONG_MS = 128 * XM_EIGHTH;        // 16 bars
constexpr uint32_t XM_RUN_AT = XM_SONG_MS - 1000, XM_RUN_MS = 1500;   // the closing run, over the last note
constexpr uint32_t XM_CYCLE = XM_SONG_MS + 2000;        // then a breath before it starts again
const uint32_t XM_BELL[5] = {
  RGBW32(255, 0, 8, 0),      // C red
  RGBW32(0, 200, 20, 0),     // D green
  RGBW32(255, 140, 0, 10),   // E gold
  RGBW32(60, 30, 0, 200),    // F warm white (the W chip)
  RGBW32(0, 60, 255, 0),     // G blue
};
constexpr uint8_t XM_FLAKES = 72, XM_DUST = 56, XM_SPARKS = 48;
struct XmFlake { float x, v, age, life, r, tw; };
struct XmBit { float x, v, age, life; uint8_t col; };  // a speck of magic dust, a spark, a glint
struct XmasState {
  uint32_t last, tt, sharedT, sleighAt, songAt;
  float rem, flakeAcc, dustAcc, shootWait, shootX, shootV, shootAge, shootLife;
  uint8_t look, nFlakes, nDust, nSpk, shootOn;
  int16_t note;                                         // the note that rang last (to spark once per note)
  int32_t beat;
  XmFlake fl[XM_FLAKES];
  XmBit du[XM_DUST];
  XmBit sp[XM_SPARKS];
};

void mode_christmas_eve() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(XmasState) + 2 * len * sizeof(Rgbw))) { staticFallback(); return; }
  XmasState *st = reinterpret_cast<XmasState *>(SEGENV.data);
  Rgbw *bufA = reinterpret_cast<Rgbw *>(SEGENV.data + sizeof(XmasState)), *bufB = bufA + len;
  const uint32_t now = strip.now;
  const uint32_t seed = 1 + SEGMENT.start * 7919u;
  const float magic = SEGMENT.intensity / 255.0f;
  const float sp = 0.25f + SEGMENT.speed / 170.0f;    // Speed 128 = real time
  const float L = (float)len;
  const float LK = max(1.0f, L / 70.0f), LR = sqrtf(LK);

  if (SEGENV.call == 0) {
    memset(st, 0, sizeof(XmasState));
    st->last = now; st->tt = 60000; st->look = 255; st->note = -1; st->beat = -1;
    st->shootWait = 3.0f + rnd01() * 6.0f;
  }
  const float fdt = fxStep(now, st->last, st->tt, st->rem, sp) * sp;
  const uint32_t S = fxClock(SX_XMAS, SEGMENT.speed, sp, st->tt);
  st->tt = S;
  const bool rejoined = (int32_t)(S - st->sharedT) < 0 || S - st->sharedT > 1000;   // just started, or took another strip's time
  st->sharedT = S;
  auto ph = [&](uint32_t P) { return (S % P) / (float)P; };
  auto wave = [&](uint32_t P, float off) { return sinf(6.2831853f * (ph(P) + off)); };
  auto nq = [&](uint32_t k) { return (uint16_t)(S / k); };

  // my colors: slot 1 the sky, slots 2-3 the lights
  const bool mine = SEGMENT.check1;
  const bool hasSky = mine && SEGCOLOR(0);
  const Rgbw mySky = unpackC(SEGCOLOR(0));
  Rgbw mc[2]; uint8_t nmc = 0;
  if (mine) for (uint8_t k = 1; k < 3; k++) if (SEGCOLOR(k)) mc[nmc++] = unpackC(SEGCOLOR(k));
  auto sky = [&](const Rgbw &def, float level) { return hasSky ? scaleC(mySky, level) : def; };

  // which look (Tour: 36 s each with a 3 s crossfade; a look that just came up starts from the top)
  const uint8_t lk = (uint16_t)SEGMENT.custom1 * 5 >> 8;   // 0 sleigh, 1 snow, 2 bells, 3 silent night, 4 tour
  uint8_t a = lk, b = 255;
  float kf = 1.0f;
  if (lk == 4) {
    const uint32_t per = 36000, f = now % per;
    a = (now / per) % 4;
    if (f < 3000) { b = (a + 3) % 4; kf = easeC(f / 3000.0f); }
  }
  const bool entered = a != st->look;
  st->look = a;
  // the sleigh's first flight comes a moment after the look comes up, the song starts from its first
  // note; or both in step with a strip that's already running them
  if (a == 0 || b == 0) st->sleighAt = fxMark(SX_XMAS, SK_OWN_CLOCK + 0, SEGMENT.speed, (entered && a == 0) || rejoined ? S : st->sleighAt);
  if (a == 2 || b == 2) st->songAt = fxMark(SX_XMAS, SK_OWN_CLOCK + 2, SEGMENT.speed, (entered && a == 2) || rejoined ? S : st->songAt);

  // a starry sky: stars on their own pixels, each twinkling (dens = share of pixels with a star)
  auto stars = [&](Rgbw *buf, float dens, float bri, uint32_t twk) {
    for (int i = 0; i < len; i++) {
      if (h01(seed, i, 5) >= dens) continue;
      const float b0 = 0.3f + 0.7f * h01(seed, i, 6);
      const float t = perlin8((uint16_t)(i * 97 + seed), nq(twk)) / 255.0f;
      const float tw = 0.25f + 0.75f * t * t;
      buf[i] = addC(buf[i], scaleC(Rgbw{ 110, 120, 175, 28 }, b0 * tw * bri));
    }
  };
  // darken the light behind something passing in front of it (the moon behind the reindeer)
  auto shade = [&](Rgbw *buf, float x, float r, float k) {
    if (k <= 0.002f) return;
    const int i0 = max(0, (int)floorf(x - r * 2.2f)), i1 = min(len - 1, (int)ceilf(x + r * 2.2f));
    for (int i = i0; i <= i1; i++) { const float d = (i - x) / r; buf[i] = scaleC(buf[i], 1.0f - k * expf(-d * d)); }
  };
  auto bits = [&](XmBit *arr, uint8_t &n, uint8_t cap, float x, float v, float life, uint8_t col) {
    if (n >= cap) return;
    XmBit &q = arr[n++]; q.x = x; q.v = v; q.age = 0; q.life = life; q.col = col;
  };

  // ---------------- Santa's Sleigh
  auto sleigh = [&](Rgbw *buf) {
    const Rgbw night = sky(Rgbw{ 0, 3, 24, 0 }, 0.3f);
    const float moonX = L * (0.28f + 0.44f * h01(seed, 71, 1)), moonR = constrain(L / 110.0f, 1.0f, 1.7f);
    auto moonAt = [&](float x) { const float d = fabsf(x - moonX) / moonR; return expf(-d * d * d * d); };
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 30 + seed), nq(90)) / 255.0f;
      buf[i] = scaleC(night, 0.8f + 0.35f * n);
      const float d = (i - moonX) / (moonR * 4.5f);
      buf[i] = addC(buf[i], scaleC(Rgbw{ 22, 26, 50, 6 }, expf(-d * d)));        // moonlight in the sky
      buf[i] = addC(buf[i], scaleC(Rgbw{ 120, 130, 175, 55 }, moonAt(i)));         // the moon
    }
    stars(buf, 0.05f + 0.1f * magic, 0.75f, 7);
    // the flights: one every P (sooner with more Magic), alternately one way and the other
    const float v = (11.0f + 4.0f * magic) * LR;                                    // pixels a second
    const uint32_t P = (uint32_t)((34.0f - 16.0f * magic) * 1000.0f), lead = 1200;
    const uint32_t u = S - st->sleighAt;
    if (u >= lead) {
      const uint32_t n = (u - lead) / P;
      const float t = ((u - lead) % P) / 1000.0f;
      const float span = L + 18.0f;
      if (t * v < span) {
        const float dir = (n & 1) ? -1.0f : 1.0f;
        const float x0 = (dir > 0 ? -1.0f : L) + dir * t * v;                       // Rudolph's nose
        auto at = [&](float back) { return x0 - dir * back; };
        // the reindeer: Rudolph and four pairs behind him, galloping, bells glinting
        for (uint8_t k = 0; k < 5; k++) {
          const float rx = at(1.3f + k * 1.6f), m = moonAt(rx);
          const float gal = 0.8f + 0.2f * sinf(6.2831853f * (S / 380.0f + k * 0.27f));
          shade(buf, rx, 0.6f, 0.85f * m);
          seaSplat(buf, len, rx, 0.55f, Rgbw{ 150, 45, 0, 0 }, 0.6f * gal * (1.0f - 0.85f * m));
          const float bell = powf(max(0.0f, sinf(6.2831853f * (S / 520.0f + k * 0.31f))), 10.0f);
          seaSplat(buf, len, rx + dir * 0.3f, 0.35f, Rgbw{ 255, 165, 15, 40 }, bell * (1.0f - 0.7f * m));
        }
        // Rudolph's nose, glowing even against the moon
        const float glow = 0.85f + 0.15f * sinf(6.2831853f * S / 600.0f);
        seaSplat(buf, len, x0, 1.8f, Rgbw{ 255, 0, 0, 0 }, 0.3f * glow);
        seaSplat(buf, len, x0, 0.55f, Rgbw{ 255, 8, 0, 0 }, glow);
        // the sleigh: gold runner curl, red sleigh, Santa (a touch of white trim), the sack of toys
        const float sx = at(9.6f), m = moonAt(sx + dir * -1.5f);
        shade(buf, at(10.9f), 1.4f, 0.85f * m);
        const float lit = 1.0f - 0.8f * m;
        seaSplat(buf, len, at(9.6f), 0.45f, Rgbw{ 255, 120, 0, 40 }, 0.9f * lit);
        seaSplat(buf, len, at(10.6f), 0.6f, Rgbw{ 230, 0, 6, 0 }, lit);
        seaSplat(buf, len, at(11.6f), 0.55f, Rgbw{ 255, 25, 20, 70 }, lit);
        seaSplat(buf, len, at(12.6f), 0.55f, Rgbw{ 15, 90, 10, 0 }, 0.8f * lit);
        // magic dust off the back of the sleigh
        st->dustAcc += fdt * (20.0f + 35.0f * magic);
        while (st->dustAcc >= 1.0f) {
          st->dustAcc -= 1.0f;
          const float r = rnd01();
          bits(st->du, st->nDust, XM_DUST, at(13.2f) + (rnd01() - 0.5f) * 1.2f, -dir * v * (0.04f + 0.1f * rnd01()) + (rnd01() - 0.5f) * 1.2f,
               0.8f + 1.6f * rnd01(), r < 0.6f ? 0 : (r < 0.85f ? 2 : 1));
        }
      }
    }
    for (uint8_t k = 0; k < st->nDust;) {
      XmBit &q = st->du[k];
      q.age += fdt; q.x += q.v * fdt; q.v *= expf(-0.8f * fdt);
      if (q.age >= q.life) { st->du[k] = st->du[--st->nDust]; continue; }
      const float e = q.age < 0.1f ? q.age / 0.1f : powf(1.0f - (q.age - 0.1f) / (q.life - 0.1f), 1.5f);
      const float tw = 0.55f + 0.45f * sinf(q.age * 23.0f + k * 1.7f);
      static const Rgbw DUST[3] = { { 255, 150, 20, 60 }, { 150, 150, 175, 120 }, { 255, 200, 110, 150 } };   // gold, white, pale gold
      const Rgbw c = nmc ? mc[q.col % nmc] : DUST[q.col];
      seaSplat(buf, len, q.x, 0.42f, c, e * tw);
      k++;
    }
  };

  // ---------------- Let It Snow (the flakes themselves are drawn over everything, below)
  auto snowSky = [&](Rgbw *buf) {
    const Rgbw night = sky(Rgbw{ 3, 9, 32, 0 }, 0.35f);
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 28 + seed + 7000), nq(70)) / 255.0f;
      buf[i] = mixC(scaleC(night, 0.75f), addC(scaleC(night, 1.2f), Rgbw{ 5, 8, 14, 2 }), n);
    }
  };

  // ---------------- Jingle Bells
  auto bells = [&](Rgbw *buf) {
    const uint8_t nBlk = (uint8_t)max(1, (int)lroundf(L / 30.0f));
    const uint8_t nB = nBlk * 5;
    const float gap = L / nB;
    const uint32_t pos = (S - st->songAt) % XM_CYCLE;
    // when each note last rang, and for how long
    int32_t rung[5]; uint8_t held[5];
    for (uint8_t p = 0; p < 5; p++) { rung[p] = -100000; held[p] = 2; }
    int16_t cur = -1; uint32_t t0 = 0;
    for (uint8_t k = 0; k < XM_NOTES; k++) {
      const uint32_t at = t0 * XM_EIGHTH;
      if (at > pos) break;
      rung[XM_SONG[k][0]] = (int32_t)at; held[XM_SONG[k][0]] = XM_SONG[k][1]; cur = k;
      t0 += XM_SONG[k][1];
    }
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 33 + seed + 3000), nq(80)) / 255.0f;
      buf[i] = scaleC(sky(Rgbw{ 1, 4, 20, 0 }, 0.25f), 0.8f + 0.35f * n);
    }
    // a new note: sparks fly off the bells that ring it
    if (cur != st->note) {
      if (cur >= 0 && pos < XM_SONG_MS) {
        const uint8_t p = XM_SONG[cur][0];
        for (uint8_t k = p; k < nB; k += 5) {
          const uint8_t m = 1 + (uint8_t)(magic * 2.5f);
          for (uint8_t j = 0; j < m; j++)
            bits(st->sp, st->nSpk, XM_SPARKS, gap * (k + 0.5f), (rnd01() < 0.5f ? -1.0f : 1.0f) * (3.0f + 6.0f * rnd01()), 0.35f + 0.4f * rnd01(), p);
        }
      }
      st->note = cur;
    }
    // sleigh-bell glitter on every beat while the song plays
    const int32_t beat = pos < XM_SONG_MS ? (int32_t)(pos / (2 * XM_EIGHTH)) : -1;
    if (beat != st->beat) {
      if (beat >= 0) {
        const uint8_t m = (uint8_t)((1.0f + 4.0f * magic) * LK);
        for (uint8_t j = 0; j < m; j++) bits(st->sp, st->nSpk, XM_SPARKS, rnd01() * (L - 1), 0, 0.22f + 0.15f * rnd01(), 5);
      }
      st->beat = beat;
    }
    for (uint8_t k = 0; k < nB; k++) {
      const uint8_t p = k % 5;
      const float x = gap * (k + 0.5f);
      const Rgbw c = nmc ? mc[p % nmc] : unpackC(XM_BELL[p]);
      float e = 0, ta = 1.0f;
      const float tr = ((int32_t)pos - rung[p]) / 1000.0f;
      if (tr >= 0 && rung[p] >= 0) {
        const float tau = 0.18f + 0.09f * held[p];
        e = tr < 0.025f ? tr / 0.025f : expf(-(tr - 0.025f) / tau);
        ta = tr;
      }
      // the closing run: every bell in turn, all along the strip
      const float tg = ((int32_t)pos - (int32_t)(XM_RUN_AT + XM_RUN_MS * k / nB)) / 1000.0f;
      if (tg >= 0) { const float g = tg < 0.025f ? tg / 0.025f : expf(-(tg - 0.025f) / 0.45f); if (g > e) { e = g; ta = tg; } }
      e *= 0.8f + 0.2f * sinf(ta * 82.0f + k);                                     // the jingle as it rings
      seaSplat(buf, len, x, 1.0f, c, 0.3f);                                         // the bell at rest
      if (e > 0.003f) {
        seaSplat(buf, len, x, min(2.8f, gap * 0.45f), c, 0.4f * e);
        seaSplat(buf, len, x, 0.8f + 0.7f * e, mixC(c, Rgbw{ 255, 190, 110, 170 }, 0.5f * e), 1.1f * e);
      }
    }
    for (uint8_t k = 0; k < st->nSpk;) {
      XmBit &q = st->sp[k];
      q.age += fdt; q.x += q.v * fdt;
      if (q.age >= q.life) { st->sp[k] = st->sp[--st->nSpk]; continue; }
      const float e = 1.0f - q.age / q.life;
      const Rgbw c = q.col == 5 ? Rgbw{ 255, 175, 40, 80 } : mixC(nmc ? mc[q.col % nmc] : unpackC(XM_BELL[q.col]), Rgbw{ 255, 220, 160, 100 }, 0.35f);
      seaSplat(buf, len, q.x, 0.4f, c, e * e * (q.col == 5 ? 0.85f : 1.0f));
      k++;
    }
  };

  // ---------------- Silent Night
  auto silent = [&](Rgbw *buf) {
    const Rgbw night = sky(Rgbw{ 1, 3, 26, 0 }, 0.3f);
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 26 + seed + 11000), nq(120)) / 255.0f;
      buf[i] = mixC(scaleC(night, 0.8f), addC(night, Rgbw{ 7, 0, 8, 0 }), n);
    }
    stars(buf, 0.09f + 0.14f * magic, 0.9f, 11);
    // the Star of Bethlehem, crossing very slowly one way, then back
    const float f = ph(480000), tri = f < 0.5f ? f * 2.0f : 2.0f - f * 2.0f;
    const float x = L * (0.1f + 0.8f * easeC(tri));
    const float tw = 0.9f + 0.1f * wave(1700, 0) * wave(2300, 0.2f);
    const Rgbw star = nmc ? mc[0] : Rgbw{ 255, 150, 40, 255 };
    seaSplat(buf, len, x, 3.2f * LR, scaleC(star, 0.25f), 0.45f * tw);              // its glow over the sky
    seaSplat(buf, len, x, 0.7f, star, tw);
    for (int8_t s = -1; s <= 1; s += 2) {                                            // its rays, shimmering
      const float rr = 2.4f + 0.5f * wave(2900, s * 0.25f);
      const float ra = 0.25f + 0.2f * (perlin8((uint16_t)(s * 4000 + 9000), nq(9)) / 255.0f);
      seaSplat(buf, len, x + s * rr * LR, 0.45f, mixC(star, Rgbw{ 120, 120, 160, 60 }, 0.4f), ra);
    }
    // a shooting star now and then
    if (!st->shootOn) {
      st->shootWait -= fdt;
      if (st->shootWait <= 0 && L >= 12) {
        st->shootOn = 1; st->shootAge = 0; st->shootLife = 0.6f + 0.5f * rnd01();
        st->shootV = (rnd01() < 0.5f ? -1.0f : 1.0f) * (28.0f + 20.0f * rnd01()) * LR; st->shootX = rnd01() * L;
      }
    } else {
      st->shootAge += fdt; st->shootX += st->shootV * fdt;
      if (st->shootAge >= st->shootLife) { st->shootOn = 0; st->shootWait = (14.0f - 9.0f * magic) * (0.5f + rnd01()) / LR; }
      else {
        const float e = sinf(3.14159f * st->shootAge / st->shootLife), d = st->shootV > 0 ? 1.0f : -1.0f;
        for (uint8_t t = 0; t < 7; t++) seaSplat(buf, len, st->shootX - d * t * 0.8f, 0.5f, Rgbw{ 160, 170, 230, 60 }, e * expf(-t * 0.45f));
      }
    }
  };

  auto render = [&](uint8_t which, Rgbw *buf) {
    switch (which) { case 0: sleigh(buf); break; case 1: snowSky(buf); break; case 2: bells(buf); break; default: silent(buf); }
  };
  render(a, bufA);
  if (b != 255) { render(b, bufB); for (int i = 0; i < len; i++) bufA[i] = mixC(bufB[i], bufA[i], kf); }

  // ---------------- snow: Let It Snow's flakes, and the "Snow" checkbox on any look
  const float snowLook = a == 1 ? (b == 255 ? 1.0f : kf) : (b == 1 ? 1.0f - kf : 0.0f);
  const float snowAmt = max(snowLook, SEGMENT.check2 ? 0.75f : 0.0f);
  // the wind (shared): easing one way and the other, and a gust every 22 s
  const uint32_t GP = 22000;
  const float gt = (S % GP) / 1000.0f;
  const float gust = gt > 12.0f && gt < 17.0f ? powf(sinf(3.14159f * (gt - 12.0f) / 5.0f), 2.0f) : 0.0f;
  const float wind = 1.2f * wave(26000, 0) + 0.7f * wave(11000, 0.3f) + ((S / GP) & 1 ? 1.0f : -1.0f) * 9.0f * LR * gust;
  if (snowAmt > 0.0f || st->nFlakes) {
    const float dens = (0.08f + 0.18f * magic) * (snowLook > 0.0f ? 1.0f : 0.55f) * (1.0f + 0.8f * gust);
    if (snowAmt > 0.0f) st->flakeAcc += fdt * dens * L / 2.8f;
    while (st->flakeAcc >= 1.0f) {
      st->flakeAcc -= 1.0f;
      if (st->nFlakes >= XM_FLAKES) continue;
      XmFlake &q = st->fl[st->nFlakes++];
      const float r = rnd01();
      q.x = -3.0f + rnd01() * (L + 6.0f); q.v = (rnd01() - 0.5f) * 1.4f; q.age = 0;
      q.life = 1.6f + 2.4f * rnd01(); q.r = 0.42f + 0.45f * r * r * r; q.tw = rnd01() * 6.2831853f;
    }
    const Rgbw flake = nmc ? mc[0] : Rgbw{ 150, 175, 255, 70 };
    for (uint8_t k = 0; k < st->nFlakes;) {
      XmFlake &q = st->fl[k];
      q.age += fdt;
      q.x += (wind * (0.7f + 0.5f * q.r) + q.v + 0.8f * sinf(q.age * 2.1f + q.tw)) * fdt;
      if (q.age >= q.life || q.x < -6.0f || q.x > L + 5.0f) { st->fl[k] = st->fl[--st->nFlakes]; continue; }
      float e = q.age < 0.35f ? easeC(q.age / 0.35f) : (q.age > q.life * 0.6f ? 1.0f - (q.age - q.life * 0.6f) / (q.life * 0.4f) : 1.0f);
      e *= (0.85f + 0.15f * sinf(q.age * 7.0f + q.tw)) * (0.6f + 0.6f * (q.r - 0.42f) / 0.45f);
      if (q.tw < 0.5f) e += 0.9f * expf(-powf((q.age - q.life * 0.5f) / 0.08f, 2.0f));   // one catching the light
      seaSplat(bufA, len, q.x, q.r, flake, e * max(snowAmt, 0.3f));
      k++;
    }
  }
  for (int i = 0; i < len; i++) SEGMENT.setPixelColor(i, packC(bufA[i]));
}
const char _data_christmas_eve[] PROGMEM =
  "Christmas Eve@Speed,Magic,Look,,,My colors,Snow;!,!,!;;1;sx=128,ix=150,c1=255,o1=0,o2=0";

// ================================================================ New Year's Eve (244)
// The ball drop, along the house. Two glittering halves of the ball set off from the two ends of the
// strip and come together in the middle at midnight (on the Roofline segment that's the front of the
// house), leaving a trail of gold behind them; the last ten seconds beat like a heart, the whole strip
// at once; then a white-hot flash, a gold wave out to both ends, and fireworks.
// Four looks, picked with the Look slider (in quarters):
//   0-63    Ball Drop  - the whole show over and over: a 30 s drop, midnight, fireworks (62 s at 1x)
//   64-127  Champagne  - gold with bubbles rising through it and confetti glinting
//   128-191 Fireworks  - shells bursting all along the strip
//   192-255 Tonight    - the real thing, on the real clock (the default): Champagne through the evening of
//                        December 31, the ball waiting at the ends from 11 PM, a 60 s drop that lands at
//                        midnight, ten minutes of fireworks, then Champagne with a shell now and then
//                        through January 1. On any other day (or if the board doesn't know the time) it
//                        plays Ball Drop
//   Speed (1x at 128; the real countdown always runs in real time), Sparkle (bubbles, confetti, shells)
//   Checkbox "My colors": slot 1 = the ball and the gold, slots 2 and 3 = confetti and fireworks
// Everything is worked out from the time alone (no particles to keep), so every strip and every board
// on the right time shows the same moment, and it needs little memory.
const uint32_t NY_PARTY[6] = {
  RGBW32(255, 150, 20, 60),   // gold
  RGBW32(120, 130, 170, 200), // silver
  RGBW32(255, 0, 20, 0),      // red
  RGBW32(20, 60, 255, 0),     // blue
  RGBW32(190, 0, 255, 0),     // violet
  RGBW32(0, 230, 90, 0),      // green
};
constexpr int32_t NY_NONE = INT32_MIN;
struct NyeState { uint32_t last, tt, showAt, sharedT; float rem; uint8_t look; };

// The board's own clock: local time in seconds, 0 if it isn't set. `ms` gets the milliseconds.
// (WLED's localTime moves once a second, a moment late, so only its distance from UTC is used.)
uint32_t nyeLocal(uint16_t &ms) {
  const Toki::Time t = toki.getTime();
  ms = t.ms;
  if (toki.getTimeSource() == TOKI_TS_NONE || t.sec < 1700000000UL) return 0;
  const int32_t d = (int32_t)((uint32_t)localTime - t.sec);
  return t.sec + ((d + (d < 0 ? -450 : 450)) / 900) * 900;
}
// ms from midnight on New Year's (before: negative), or NY_NONE on other days
int32_t nyeMs() {
  uint16_t ms;
  const uint32_t lt = nyeLocal(ms);
  if (!lt) return NY_NONE;
  const int32_t day = (int32_t)(lt % 86400UL) * 1000 + ms;
  if (month(lt) == 12 && ::day(lt) == 31) return day - 86400000;
  if (month(lt) == 1 && ::day(lt) == 1) return day;
  return NY_NONE;
}

void mode_new_years_eve() {
  const int len = SEGLEN;
  if (len < 1 || !SEGENV.allocateData(sizeof(NyeState) + len * sizeof(Rgbw))) { staticFallback(); return; }
  NyeState *st = reinterpret_cast<NyeState *>(SEGENV.data);
  Rgbw *buf = reinterpret_cast<Rgbw *>(SEGENV.data + sizeof(NyeState));
  const uint32_t now = strip.now;
  const float spark = SEGMENT.intensity / 255.0f;
  const float sp = 0.25f + SEGMENT.speed / 170.0f;    // Speed 128 = real time
  const float L = (float)len, C = (L - 1) * 0.5f;
  const float LK = max(1.0f, L / 70.0f), LR = sqrtf(LK);
  if (SEGENV.call == 0) { memset(st, 0, sizeof(NyeState)); st->last = now; st->tt = 60000; st->look = 255; }
  fxStep(now, st->last, st->tt, st->rem, sp);
  const uint32_t S = fxClock(SX_NYE, SEGMENT.speed, sp, st->tt);
  st->tt = S;
  const bool rejoined = (int32_t)(S - st->sharedT) < 0 || S - st->sharedT > 1000;
  st->sharedT = S;

  const bool mine = SEGMENT.check1;
  const Rgbw gold = mine && SEGCOLOR(0) ? unpackC(SEGCOLOR(0)) : Rgbw{ 255, 125, 8, 45 };
  const Rgbw white = { 255, 190, 110, 255 };
  Rgbw mc[2]; uint8_t nmc = 0;
  if (mine) for (uint8_t k = 1; k < 3; k++) if (SEGCOLOR(k)) mc[nmc++] = unpackC(SEGCOLOR(k));
  auto party = [&](float h) { return nmc ? mc[(int)(h * 0.999f * nmc)] : unpackC(NY_PARTY[(int)(h * 5.999f)]); };
  auto wash = [&](const Rgbw &c, float a) { if (a > 0.002f) for (int i = 0; i < len; i++) buf[i] = addC(buf[i], scaleC(c, a)); };

  // ---------------- Champagne: gold, bubbles rising toward the strip's end, confetti. k = how strong
  auto champagne = [&](float k) {
    if (k <= 0.003f) return;
    for (int i = 0; i < len; i++) {
      const float n = perlin8((uint16_t)(i * 38), (uint16_t)(S / 9)) / 255.0f;
      buf[i] = addC(buf[i], scaleC(gold, k * (0.05f + 0.34f * n * n)));
      // confetti: each pixel gets a chance to glint every second and a half
      const uint32_t u = S + (uint32_t)(h01(i, 3, 1) * 1500.0f), c = u / 1500;
      if (h01(i, c, 2) < 0.025f + 0.11f * spark) {
        const float a = (u % 1500) / 420.0f;
        if (a < 1.0f) buf[i] = addC(buf[i], scaleC(party(h01(i, c, 4)), k * (1.0f - a) * (1.0f - a)));
      }
    }
    const int nb = max(2, (int)(L * (0.07f + 0.13f * spark)));
    for (int b = 0; b < nb; b++) {
      const uint32_t P = 2600 + (uint32_t)(2600.0f * h01(b, 5, 1)), u = S + (uint32_t)(h01(b, 5, 2) * P), c = u / P;
      const float a = (u % P) / (float)P;               // 0..1 over the bubble's life
      const float x = h01(b, c, 6) * L * 1.05f - 3.0f + (3.0f + 9.0f * h01(b, c, 7)) * LR * a * a + 0.35f * sinf(a * 25.0f + b);
      const float g = a < 0.12f ? a / 0.12f : (a > 0.94f ? 1.9f : 0.75f);        // it pops at the end
      seaSplat(buf, len, x, a > 0.94f ? 0.75f : 0.45f, Rgbw{ 200, 130, 50, 170 }, k * g * 0.85f);
    }
  };

  // ---------------- Fireworks: t ms into them. Each launcher fires shell after shell
  auto fireworks = [&](uint32_t t, float busy, float k) {
    if (k <= 0.003f) return;
    const int n = max(2, (int)((2.0f + L / 26.0f) * (0.55f + 0.75f * spark) * busy + 0.5f));
    for (int j = 0; j < n; j++) {
      const uint32_t P = 1700 + (uint32_t)(1500.0f * h01(j, 11, 1)), off = (uint32_t)(P * h01(j, 11, 2));
      if (t < off) continue;
      const uint32_t c = (t - off) / P;
      const float a = ((t - off) % P) / 1000.0f, life = 1.15f + 0.45f * h01(j, c, 12);
      if (a >= life) continue;
      const float x = h01(j, c, 13) * (L - 1), R = (4.0f + 6.5f * h01(j, c, 14)) * min(LR, 1.6f);
      const float r = R * (1.0f - expf(-3.6f * a)), f = 1.0f - a / life;
      const Rgbw col = party(h01(j, c, 15)), tip = mixC(col, white, 0.45f * f);
      seaSplat(buf, len, x, 0.7f + 2.2f * a, white, k * expf(-a * 13.0f) * 1.4f);     // the burst
      for (int s = -1; s <= 1; s += 2) seaSplat(buf, len, x + s * r, 0.6f, tip, k * f * 1.1f);
      const int i0 = max(0, (int)ceilf(x - r)), i1 = min(len - 1, (int)(x + r));
      for (int i = i0; i <= i1; i++) {                 // embers inside, crackling as they die
        const float h = h01(i, c * 64 + j, (uint32_t)(a * 16.0f));
        buf[i] = addC(buf[i], scaleC(col, k * f * f * (0.18f + (h > 0.55f ? 0.75f * h : 0.0f))));
      }
    }
  };

  // ---------------- one end's half of the ball: crystal panels turning through colors, p = 0 (the end) .. 1
  auto ball = [&](float p, float k, float beat) {
    if (k <= 0.003f) return;
    const float r = 1.5f * LR;
    for (int s = 0; s < 2; s++) {
      const float x = s ? (L - 1) - p * C : p * C;
      seaSplat(buf, len, x, r * 2.4f, gold, k * (0.16f + 0.2f * beat));
      const int i0 = max(0, (int)floorf(x - r * 2.0f)), i1 = min(len - 1, (int)ceilf(x + r * 2.0f));
      for (int i = i0; i <= i1; i++) {
        const float d = (i - x) / r, g = expf(-d * d * d * d);
        const uint32_t c = S / 260 + i * 3;             // each panel holds a color for a quarter second
        const float h = h01(i, c, 21);
        const Rgbw face = h > 0.45f ? white : party(h / 0.45f);
        buf[i] = mixC(buf[i], scaleC(face, k * (0.6f + 0.25f * h + 0.35f * beat)), g * k);
      }
    }
  };

  // ---------------- the show: T = ms from midnight, D = how long the drop takes, W = when the fireworks end
  auto show = [&](int32_t T, int32_t D, int32_t W, bool wait) {
    if (T < -D) {                                       // before: champagne, the ball waiting at the ends
      const float in = constrain((-D - T) / 2500.0f, 0.0f, 1.0f);
      champagne(in);
      if (wait) ball(0.0f, 0.75f + 0.25f * sinf((S % 3000) * 0.0020944f), 0.0f);
      return;
    }
    if (T < 0) {
      const float p = 1.0f + T / (float)D, fr = 1.0f - ((-T) % 1000) / 1000.0f;   // fr: 0..1 through this second
      const float s = fr >= 1.0f ? 0.0f : fr, beat = expf(-4.5f * s);
      const int left = (-T + 999) / 1000;               // seconds to go, as you'd count them
      for (int i = 0; i < len; i++) {
        const float q = 1.0f - fabsf(i - C) / max(C, 1.0f);      // 0 at the ends .. 1 in the middle
        const float tw = h01(i, 31, 1);
        buf[i] = Rgbw{ 0, 2, 16, 0 };
        if (q > p) { if (tw < 0.16f) buf[i] = addC(buf[i], scaleC(Rgbw{ 70, 80, 130, 25 }, powf(perlin8((uint16_t)(i * 97), (uint16_t)(S / 4)) / 170.0f, 3.0f))); }
        else {                                          // the trail: gold that glitters, brightest near the ball
          const float n = perlin8((uint16_t)(i * 120), (uint16_t)(S / 3)) / 255.0f, near = expf(-(p - q) * 5.0f);
          buf[i] = scaleC(gold, 0.1f + 0.3f * n * n + 0.35f * near * n);
          const uint32_t c = (S + (uint32_t)(tw * 900.0f)) / 300;
          if (h01(i, c, 32) < 0.05f + 0.1f * spark) buf[i] = addC(buf[i], scaleC(white, 0.55f));
        }
      }
      if (left <= 10) wash(mixC(gold, white, (10 - left) / 12.0f), beat * (0.22f + 0.055f * (10 - left)));   // the count
      ball(p, 1.0f, beat);
      return;
    }
    const float t = T / 1000.0f;                        // midnight
    const float out = constrain((T - W) / 4000.0f, 0.0f, 1.0f);
    if (out > 0.0f) champagne(out);
    if (out < 1.0f) {
      fireworks(T, T < 30000 ? 1.6f : 1.0f, (1.0f - out) * constrain(t / 0.6f, 0.0f, 1.0f));
      wash(gold, 0.035f * (1.0f - out));
    }
    if (t < 4.0f) {
      wash(Rgbw{ 90, 55, 25, 255 }, 1.15f * expf(-t * 1.9f));   // the flash, mostly the W chip (the most light for the power)
      const float front = t * max(C, 6.0f) / 1.1f;     // and a gold wave out to both ends
      for (int i = 0; i < len; i++) {
        const float back = front - fabsf(i - C);
        if (back > 0) buf[i] = addC(buf[i], scaleC(gold, expf(-back / (5.0f * LR)) * 0.9f + 0.3f * expf(-t * 1.2f)));
      }
    }
  };

  for (int i = 0; i < len; i++) buf[i] = Rgbw{ 0, 0, 0, 0 };
  uint8_t lk = SEGMENT.custom1 >> 6;                    // 0 ball drop, 1 champagne, 2 fireworks, 3 tonight
  const int32_t real = lk == 3 ? nyeMs() : NY_NONE;
  if (lk == 3 && real == NY_NONE) lk = 0;
  const bool entered = lk != st->look;
  st->look = lk;
  if (lk == 1) champagne(1.0f);
  else if (lk == 2) { fireworks(S % 3600000UL + 4000, 1.0f, 1.0f); wash(gold, 0.03f); }
  else if (lk == 3) {
    show(real, 60000, 600000, real > -3600000);
    if (real > 604000) fireworks((uint32_t)real, 0.3f, 0.8f);
  } else {                                              // the show over and over, from the top when it comes up
    st->showAt = fxMark(SX_NYE, SK_OWN_CLOCK + 0, SEGMENT.speed, entered || rejoined ? S : st->showAt);
    show((int32_t)((S - st->showAt) % 62000UL) - 34000, 30000, 24000, true);
  }
  // (Until 2027-01-01 a power cap held this under 600 mA; the strips now have power at both ends.)
  for (int i = 0; i < len; i++) SEGMENT.setPixelColor(i, packC(buf[i]));
}
const char _data_new_years_eve[] PROGMEM =
  "New Year's Eve@Speed,Sparkle,Look,,,My colors;!,!,!;;1;sx=128,ix=150,c1=255,o1=0";

// "Tonight" needs the real time. If the board's time settings were never touched (internet time off,
// time zone UTC), turn internet time on for US Eastern; anything set in WLED's Time settings stays.
void nyeSetup() {
  if (ntpEnabled || currentTimezone != 0 || utcOffsetSecs != 0) return;
  ntpEnabled = true;
  currentTimezone = 4;                                  // WLED's list: 4 = US-EST/EDT
}
// for the Info page
void nyeStatus(char *out, size_t n) {
  uint16_t ms;
  const uint32_t lt = nyeLocal(ms);
  if (!lt) { snprintf_P(out, n, PSTR("no time yet (needs internet time)")); return; }
  const int32_t T = nyeMs();
  const int h = hour(lt) % 12 ? hour(lt) % 12 : 12;
  int w = snprintf_P(out, n, PSTR("%d:%02d:%02d %s"), h, minute(lt), second(lt), hour(lt) < 12 ? "AM" : "PM");
  if (T != NY_NONE && T < 0) snprintf_P(out + w, n - w, PSTR(", midnight in %d h %d min"), (int)(-T / 3600000), (int)(-T / 60000 % 60));
}

// ---------------------------------------------------------------- Roofline link
// Strips that sit next to each other run as one when they share a look. Give the board a segment
// named "Roofline" spanning them (on the patio box: North, East and South, 37 to the end). The
// board runs it by itself; nobody needs to switch it:
//   - every segment inside Roofline's range is on, with the same look  -> Roofline takes that look
//     and turns on. It's drawn after them, so the pattern runs straight across the corners.
//   - a strip is off or has its own look -> Roofline goes off and each strip shows its own.
//   - a segment covering all of Roofline's range (Whole House) is on -> Roofline stays off.
// Looks reach the strips one at a time (HA sets segments one by one), so while linked, a
// difference has to last LK_HOLD_MS before the strips split; the moment they agree again Roofline
// just takes the new look. All strips off splits at once.
static const uint32_t LK_HOLD_MS = 2000;
static uint32_t lkLast = 0;
static uint32_t lkSince[32];          // per link segment: when its strips started to disagree (0 = they agree)
static char lkStatus[80] = "";

bool lkIsLink(const Segment &s) { return s.name && strcasecmp(s.name, "Roofline") == 0; }

bool lkSameLook(const Segment &a, const Segment &b) {
  return a.mode == b.mode && a.speed == b.speed && a.intensity == b.intensity &&
         a.custom1 == b.custom1 && a.custom2 == b.custom2 && a.custom3 == b.custom3 &&
         a.check1 == b.check1 && a.check2 == b.check2 && a.check3 == b.check3 &&
         a.palette == b.palette && a.opacity == b.opacity && a.cct == b.cct && a.freeze == b.freeze &&
         a.colors[0] == b.colors[0] && a.colors[1] == b.colors[1] && a.colors[2] == b.colors[2];
}

// no per-segment geometry that changes how a look draws (direction comes from the outputs)
bool lkPlain(const Segment &s) {
  return !s.reverse && !s.mirror && s.grouping <= 1 && s.spacing == 0 && s.offset == 0;
}

void lkCopy(Segment &to, const Segment &from) {
  if (to.mode != from.mode) to.setMode(from.mode);   // restarts the effect; strips-in-step slots keep it in time
  to.speed = from.speed;  to.intensity = from.intensity;
  to.custom1 = from.custom1;  to.custom2 = from.custom2;  to.custom3 = from.custom3;
  to.check1 = from.check1;  to.check2 = from.check2;  to.check3 = from.check3;
  if (to.palette != from.palette) to.setPalette(from.palette);
  for (unsigned k = 0; k < NUM_COLORS; k++) if (to.colors[k] != from.colors[k]) to.setColor(k, from.colors[k]);
  if (to.opacity != from.opacity) to.setOpacity(from.opacity);
  if (to.cct != from.cct) to.setCCT(from.cct);
  to.freeze = from.freeze;
  to.reverse = false;  to.mirror = false;
  if (to.grouping > 1 || to.spacing || to.offset) to.setGeometry(to.start, to.stop, 1, 0, 0);
}

void lkLoop() {
  const uint32_t ms = millis();
  if (ms - lkLast < 100) return;
  lkLast = ms;
  lkStatus[0] = 0;
  const unsigned n = strip.getSegmentsNum();
  for (unsigned L = 0; L < n && L < 32; L++) {
    Segment &lk = strip.getSegment(L);
    if (!lk.isActive() || !lkIsLink(lk)) continue;
    int first = -1;
    unsigned members = 0, lit = 0, dark = 0;
    bool covered = false, differ = false, plain = true;
    for (unsigned i = 0; i < n; i++) {
      if (i == L) continue;
      const Segment &s = strip.getSegment(i);
      if (!s.isActive()) continue;
      if (s.start <= lk.start && s.stop >= lk.stop) { if (s.on) covered = true; continue; }   // Whole House
      if (s.start < lk.start || s.stop > lk.stop) continue;                                   // not one of its strips
      members++;
      if (!s.on || s.opacity == 0) { dark++; continue; }
      lit++;
      if (!lkPlain(s)) plain = false;
      if (first < 0) first = i;
      else if (!lkSameLook(s, strip.getSegment(first))) differ = true;
    }
    const bool agree = members >= 2 && !dark && !differ && plain;
    if (agree || lit == 0 || covered || !plain || members < 2) lkSince[L] = 0;
    else if (!lkSince[L]) lkSince[L] = ms ? ms : 1;
    // stay linked through a short disagreement while a new look reaches the strips one by one
    const bool hold = lk.on && lkSince[L] && (ms - lkSince[L] < LK_HOLD_MS);
    const bool want = !covered && (agree || hold);
    const bool retake = want && agree && (!lkSameLook(lk, strip.getSegment(first)) || !lkPlain(lk));
    if (want != (bool)lk.on || retake) {
      // Roofline follows its strips, so its changes aren't a new state to report: keep stateChanged
      // as it was (it would also make the board forget which preset is showing)
      const bool sc = stateChanged;
      strip.suspend();
      strip.waitForIt();
      if (retake) lkCopy(lk, strip.getSegment(first));
      if (want != (bool)lk.on) lk.setOption(SEG_OPTION_ON, want);
      strip.resume();
      stateChanged = sc;
    }
    const char *why = want ? (hold ? "one strip (strips changing)" : "one strip")
                    : covered ? "off (Whole House is on)"
                    : members < 2 ? "off (needs 2 or more strips inside it)"
                    : !plain ? "off (a strip is reversed or grouped)"
                    : lit == 0 ? "off (strips off)"
                    : dark ? "off (a strip is off)"
                    : "off (strips have their own looks)";
    snprintf(lkStatus, sizeof(lkStatus), "%s: %s", lk.name, why);
  }
}

}  // namespace


// ---------------------------------------------------------------- guard
// Keeps the lights' setup safe when this board runs short of memory (Zach, 2026-12-17: the patio
// board lost all six light sections at 7:31 AM and the lights stopped responding until they were
// put back by hand). WLED, when its largest free block of memory stays under 14 KB, first sets every
// section to Solid (15 s), then cuts them to one (30 s), then rebuilds the strip with none at all and
// drops Wi-Fi for a moment (45 s). That last step is what happened.
//
// This guard keeps a copy of the lights' state (every section, its look, on/off, brightness) in the
// chip's RTC memory, which survives a restart, refreshed a moment after each change. If the memory
// stays low for 8 s, or the sections disappear, the board restarts cleanly (a few seconds dark) and
// puts the copy back. The info page shows the memory and how often it has had to do this.
// A restore that ends in another restart within a minute isn't tried a third time (no boot loop).
//
// Power dips (Zach, 2026-12-30: Lighthouse to Bright White, and the patio went dark): when the supply sags,
// the chip restarts and RTC memory is lost with it, so the lights stayed off until somebody noticed. While
// the lights are on, a copy is kept in flash too. After a restart the chip puts down to low voltage, the
// lights come back by themselves at 60% of their brightness, once: the copy is taken out of flash first and
// only written again after a while of running, so a supply that can't hold even that doesn't loop.
namespace {

#ifdef ARDUINO_ARCH_ESP32
static constexpr uint32_t GD_MAGIC = 0x43465847;     // "CFXG"
static constexpr size_t GD_SIZE = 3072;
RTC_NOINIT_ATTR static uint32_t gdMagic;
RTC_NOINIT_ATTR static uint16_t gdLen;
RTC_NOINIT_ATTR static uint32_t gdSum;
RTC_NOINIT_ATTR static char gdState[GD_SIZE];
RTC_NOINIT_ATTR static uint32_t gdCountMagic;        // the counts below are valid
RTC_NOINIT_ATTR static uint16_t gdRestores;          // restarts to recover since power-up
RTC_NOINIT_ATTR static uint8_t gdLastWhy;            // 1: memory low, 2: sections gone
RTC_NOINIT_ATTR static uint8_t gdTries;              // restores in a row that ended in another restart

static uint32_t gdHash(const char *p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) { h ^= (uint8_t)p[i]; h *= 16777619u; }
  return h;
}
#endif

static struct Guard {
  bool restore = false;                // a saved state to put back after this start
  uint32_t snapAt = 0;                 // when to save the state (0: nothing pending)
  uint32_t snapped = 0;                // when it was last saved
  uint32_t tickAt = 0, upSince = 0;
  uint8_t lowSecs = 0, lostSecs = 0, goodSegs = 0;
  uint32_t lowest = 0xFFFFFFFF, now = 0;
  bool rebooting = false;
  bool updating = false;               // a firmware update is coming in: WLED clears the sections for it, leave them be
  bool dip = false, dipRestored = false;   // this start was a power dip; its lights were put back
  uint32_t fileSum = 0, fileAt = 0, fileDue = 0;   // the copy in flash: what's in it, when written, when due
} gd;
static const char GD_FILE[] = "/cfx-lights.json";

void gdSetup() {
#ifdef ARDUINO_ARCH_ESP32
  if (gdCountMagic != GD_MAGIC) { gdCountMagic = GD_MAGIC; gdRestores = 0; gdLastWhy = 0; gdTries = 0; }
  gd.restore = gdMagic == GD_MAGIC && gdLen > 0 && gdLen < GD_SIZE && gdSum == gdHash(gdState, gdLen);
  if (gd.restore && gdTries >= 2) gd.restore = false;      // it kept ending in a restart: start clean
  if (!gd.restore) gdMagic = 0;
  gd.dip = esp_reset_reason() == ESP_RST_BROWNOUT;
  if (WLED_FS.exists(GD_FILE)) {
    if (gd.dip && !gd.restore) {
      File f = WLED_FS.open(GD_FILE, "r");
      const size_t n = f ? f.size() : 0;
      if (n > 0 && n < GD_SIZE && f.readBytes(gdState, n) == n) {
        gdLen = (uint16_t)n; gdSum = gdHash(gdState, n); gdMagic = GD_MAGIC; gd.restore = true;
      }
      if (f) f.close();
    }
    WLED_FS.remove(GD_FILE);                                      // one go: written again once it runs
  }
#endif
  gd.upSince = millis();
  gd.snapAt = gd.upSince + 20000;                                 // a first copy once the boot preset is in
}

// save the lights' state (sections, looks, on/off, brightness) to RTC memory
void gdSnap() {
#ifdef ARDUINO_ARCH_ESP32
  if (gd.restore || gd.rebooting) return;
  if (gd.goodSegs >= 3 && strip.getSegmentsNum() <= 1) return;     // broken right now: keep the last good copy
  if (!requestJSONBufferLock(JSON_LOCK_UNKNOWN)) { gd.snapAt = millis() + 2000; return; }
  pDoc->clear();
  JsonObject st = pDoc->to<JsonObject>();
  serializeState(st, true, true, true);
  st["on"] = bri > 0;
  st["bri"] = bri > 0 ? bri : briLast;
  gd.snapped = millis();
  if (measureJson(*pDoc) >= GD_SIZE - 1) { releaseJSONBufferLock(); return; }   // too big to keep: leave the last copy
  gdMagic = 0;                                                    // invalid while it's being written
  const size_t n = serializeJson(*pDoc, gdState, GD_SIZE);
  releaseJSONBufferLock();
  if (n == 0 || n >= GD_SIZE - 1) return;
  gdLen = (uint16_t)n;
  gdSum = gdHash(gdState, n);
  gdMagic = GD_MAGIC;
  // flash wears, so: only a changed look, a while after the change, and at most every 5 minutes
  if ((bri > 0 ? gdSum : 0) != gd.fileSum && !gd.fileDue) {
    const uint32_t soon = gd.snapped + (gd.dip && millis() - gd.upSince < 120000 ? 120000 : 15000);
    gd.fileDue = gd.fileAt && (int32_t)(gd.fileAt + 300000 - soon) > 0 && bri > 0 ? gd.fileAt + 300000 : soon;
    if (!gd.fileDue) gd.fileDue = 1;
  }
#endif
}

// the copy in flash: the last one saved to RTC memory while the lights are on, none while they're off
void gdFile() {
#ifdef ARDUINO_ARCH_ESP32
  gd.fileDue = 0;
  if (gd.restore || gd.rebooting || gdMagic != GD_MAGIC) return;
  if (bri == 0) { if (gd.fileSum) WLED_FS.remove(GD_FILE); gd.fileSum = 0; return; }
  File f = WLED_FS.open(GD_FILE, "w");
  if (!f) return;
  const bool ok = f.write((const uint8_t *)gdState, gdLen) == gdLen;
  f.close();
  gd.fileAt = millis();
  if (ok) gd.fileSum = gdSum; else { WLED_FS.remove(GD_FILE); gd.fileSum = 0; }
#endif
}

void gdRestore() {
#ifdef ARDUINO_ARCH_ESP32
  gd.restore = false;
  if (gdMagic != GD_MAGIC) return;
  if (!requestJSONBufferLock(JSON_LOCK_UNKNOWN)) { gd.restore = true; return; }
  pDoc->clear();
  const DeserializationError err = deserializeJson(*pDoc, gdState, gdLen);
  if (!err) {
    gdTries++;
    if (gd.dip) {                                                 // the supply couldn't hold it: come back dimmer
      const int b = (*pDoc)["bri"] | 128;
      (*pDoc)["bri"] = max(1, b * 6 / 10);
      gd.dipRestored = true;
    }
    deserializeState(pDoc->as<JsonObject>(), CALL_MODE_DIRECT_CHANGE);
  }
  releaseJSONBufferLock();
  gdMagic = 0;
  gd.snapAt = millis() + 3000;                                    // and keep a fresh copy
#endif
}

void gdReboot(uint8_t why) {
#ifdef ARDUINO_ARCH_ESP32
  if (gd.rebooting) return;
  gd.rebooting = true;
  gdRestores++;
  gdLastWhy = why;
  doReboot = true;                                                // WLED restarts cleanly in its loop
#endif
}

void gdLoop() {
  const uint32_t ms = millis();
  if (gd.updating) return;
  // put the saved state back once the boot preset has set the sections up
  if (gd.restore && ms - gd.upSince > 3000 && (strip.getSegmentsNum() > 1 || ms - gd.upSince > 10000)) gdRestore();
  if (gd.snapAt && (int32_t)(ms - gd.snapAt) >= 0) { gd.snapAt = 0; gdSnap(); }
  else if (!gd.snapAt && !gd.restore && ms - gd.snapped > 600000) gdSnap();     // and every 10 minutes anyway
  if (gd.fileDue && (int32_t)(ms - gd.fileDue) >= 0) gdFile();
  if (ms - gd.tickAt < 1000) return;
  gd.tickAt = ms;
#ifdef ARDUINO_ARCH_ESP32
  if (gdTries && ms - gd.upSince > 60000) gdTries = 0;           // a restore that stuck
  const uint32_t heap = getContiguousFreeHeap();
  gd.now = heap;
  if (heap < gd.lowest) gd.lowest = heap;
  gd.lowSecs = heap < MIN_HEAP_SIZE - 1024 ? (uint8_t)min(255, gd.lowSecs + 1) : 0;
  const uint8_t segs = strip.getSegmentsNum();
  if (ms - gd.upSince > 15000 && !gd.restore && segs > gd.goodSegs) gd.goodSegs = segs;
  gd.lostSecs = gd.goodSegs >= 3 && segs <= 1 ? (uint8_t)min(255, gd.lostSecs + 1) : 0;
  if (gd.lowSecs >= 8) gdReboot(1);
  else if (gd.lostSecs >= 3) gdReboot(2);
#endif
}

void gdStatus(char *out, size_t n) {
#ifdef ARDUINO_ARCH_ESP32
  const char *why = gdLastWhy == 1 ? "memory low" : gdLastWhy == 2 ? "sections gone" : "";
  if (gdRestores)
    snprintf_P(out, n, PSTR("memory %u KB free in one block (lowest %u KB); restored %u time%s since power-up (last: %s)"),
               (unsigned)(gd.now / 1024), (unsigned)(gd.lowest / 1024), gdRestores, gdRestores == 1 ? "" : "s", why);
  else
    snprintf_P(out, n, PSTR("memory %u KB free in one block (lowest %u KB); no restores since power-up"),
               (unsigned)(gd.now / 1024), (unsigned)(gd.lowest / 1024));
  if (gd.dip) { const size_t w = strlen(out); snprintf_P(out + w, n - w, gd.dipRestored ? PSTR("; LAST RESTART: LOW VOLTAGE, lights put back at 60%%") : PSTR("; LAST RESTART: LOW VOLTAGE")); }
#else
  snprintf_P(out, n, PSTR("off on this chip"));
#endif
}

}  // namespace

// ---------------------------------------------------------------- usermod

// ---------------------------------------------------------------- Vivid: brighter colors, same hues
// Zach, 2027-01-01: "Make the brightness of all my other scenes as bright as possible too." The scenes are
// all at full brightness already; what holds them back is the color gamma (2.8): a pixel an effect draws at
// half comes out at 14%. Just before the gamma, every pixel's largest channel is lifted (m -> m^0.6) and the
// others by the same factor, so the mix of colors, and with it the hue, stays exactly as drawn: half now
// comes out at 31%, full stays full, black stays black. Where the white chip does the work alone (white
// stripes, Warm White), red, green and blue join in as warm white.
// Not for pixels another board sends (the Exterior box): they've been through this already.
// Settings > Usermods > Coastal FX "vivid": 0 off ... 100 as above.
static uint8_t vividPct = 100;
static uint8_t vividLut[256];
static uint8_t vividFor = 255;                         // the setting the table was made for (255: none yet)

uint32_t vividPixel(uint32_t c) {
  int R_ = R(c), G_ = G(c), B_ = B(c), W_ = W(c);
  const int top = max(R_, max(G_, B_));
  if (W_ > top) {
    const int e = (W_ - top) * vividPct / 100;
    R_ = min(255, R_ + e); G_ = min(255, G_ + e * 209 / 255); B_ = min(255, B_ + e * 148 / 255);
  }
  const int m = max(max(R_, G_), max(B_, W_));
  if (!m) return 0;
  const int to = vividLut[m];
  return RGBW32((R_ * to + m / 2) / m, (G_ * to + m / 2) / m, (B_ * to + m / 2) / m, (W_ * to + m / 2) / m);
}

void vividDraw() {
  if (!vividPct || (realtimeMode && !realtimeOverride)) return;
  if (vividFor != vividPct) {
    const float ex = 1.0f - 0.4f * vividPct / 100.0f;
    vividLut[0] = 0;
    for (int i = 1; i < 256; i++) vividLut[i] = (uint8_t)min(255.0f, 255.0f * powf(i / 255.0f, ex) + 0.5f);
    vividFor = vividPct;
  }
  const unsigned n = strip.getLengthTotal();
  for (unsigned i = 0; i < n; i++) {
    const uint32_t c = strip.getPixelColorNoMap(i);
    if (c) strip.setPixelColor(i, vividPixel(c));
  }
}

class CoastalFxUsermod : public Usermod {
  uint8_t firstId = 255, lastId = 255;

  void add(void (*fn)(), const char *data) {
    // Ask for the next id at the end of the list so ids stay predictable (220, 221, ...)
    const uint8_t id = strip.addEffect(strip.getModeCount(), fn, data);
    if (id == 255) return;
    if (firstId == 255) firstId = id;
    lastId = id;
  }

 public:
  void setup() override {
    add(&mode_holiday_bulbs,    _data_holiday_bulbs);
    add(&mode_holiday_twinkle,  _data_holiday_twinkle);
    add(&mode_candy_cane,       _data_candy_cane);
    add(&mode_retro_c9,         _data_retro_c9);
    add(&mode_fireworks_burst,  _data_fireworks_burst);
    add(&mode_ocean_swell,      _data_ocean_swell);
    add(&mode_lightning_storm,  _data_lightning_storm);
    add(&mode_sunrise,          _data_sunrise);
    add(&mode_boom_fireworks,   _data_boom_fireworks);   // new effects go at the end so ids don't shift
    add(&mode_pool_shimmer,     _data_pool_shimmer);
    add(&mode_northern_lights,  _data_northern_lights);
    // Las Vegas (231-236)
    add(&mode_vegas_marquee,     _data_vegas_marquee);
    add(&mode_neon_sign,         _data_neon_sign);
    add(&mode_jackpot,           _data_jackpot);
    add(&mode_roulette,          _data_roulette);
    add(&mode_dancing_fountains, _data_dancing_fountains);
    add(&mode_showgirl_sparkle,  _data_showgirl_sparkle);
    add(&mode_candy_land,        _data_candy_land);       // 237
    add(&mode_ucf_knights,       _data_ucf_knights);      // 238 (sound reactive)
    add(&mode_autumn_harvest,    _data_autumn_harvest);   // 239
    add(&mode_star_wars,         _data_star_wars);        // 240
    add(&mode_psychedelic,       _data_psychedelic);      // 241
    add(&mode_underwater,        _data_underwater);       // 242
    add(&mode_christmas_eve,     _data_christmas_eve);    // 243
    add(&mode_new_years_eve,     _data_new_years_eve);    // 244
    nyeSetup();
    hcSetup();
    gdSetup();
  }

  // the house clock: keeps this board's effects in step with the other boards;
  // the Roofline link: strips next to each other run as one when they share a look
  // the guard: keeps the lights' setup safe when memory runs low (see above)
  void loop() override { hcLoop(); earLoop(); lkLoop(); gdLoop(); }
  void handleOverlayDraw() override { vividDraw(); }
  void addToConfig(JsonObject &root) override { root.createNestedObject(F("Coastal FX"))[F("vivid")] = vividPct; }
  bool readFromConfig(JsonObject &root) override {
    JsonObject top = root[F("Coastal FX")];
    int v = vividPct;
    const bool ok = !top.isNull() && getJsonValue(top[F("vivid")], v);
    vividPct = (uint8_t)constrain(v, 0, 100);
    return ok;
  }
  void onStateChange(uint8_t mode) override { gd.snapAt = millis() + 2000; }
  // Until 2026-12-31 the guard took the cleared sections for the fault it watches for and restarted the board
  // 3 s into every update, so a board with 3 or more sections (the patio box) could never take one.
  // An update that fails leaves one section, and the guard then puts the lights back.
  void onUpdateBegin(bool init) override { gd.updating = init; }

  // Info page: shows which effect ids were assigned, to check presets against
  void addToJsonInfo(JsonObject &root) override {
    JsonObject user = root["u"];
    if (user.isNull()) user = root.createNestedObject("u");
    JsonArray arr = user.createNestedArray(F("Coastal FX"));
    if (firstId == 255) { arr.add(F("not loaded")); return; }
    char buf[40];
    snprintf_P(buf, sizeof(buf), PSTR("ids %u-%u, strips in step"), firstId, lastId);
    arr.add(buf);
    char clk[80];
    hcStatus(clk, sizeof(clk));
    JsonArray row = user.createNestedArray(F("Coastal FX sync"));
    row.add(clk);
    if (lkStatus[0]) {
      JsonArray link = user.createNestedArray(F("Coastal FX link"));
      link.add(lkStatus);
    }
    if (hcBang.sent || hcBang.got) {
      char bg[64];
      snprintf_P(bg, sizeof(bg), PSTR("bangs: %u sent, %u from the other box"), hcBang.sent, hcBang.got);
      JsonArray ear = user.createNestedArray(F("Coastal FX mics"));
      ear.add(bg);
    }
    char ny[60];
    nyeStatus(ny, sizeof(ny));
    JsonArray nye = user.createNestedArray(F("Coastal FX clock"));
    nye.add(ny);
    char g[200];
    gdStatus(g, sizeof(g));
    JsonArray guard = user.createNestedArray(F("Coastal FX guard"));
    guard.add(g);
  }
};

static CoastalFxUsermod coastal_fx;
REGISTER_USERMOD(coastal_fx);
