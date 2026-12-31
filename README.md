# Coastal FX — custom WLED effects

Twenty-one custom effects compiled into WLED 16.0.1 for the WeGoIOT ESP32 box (keeps the microphone / AudioReactive support).

**Direction:** everything that travels (bulbs, stripes, waves, chases, reels, candy) moves from the
segment's first pixel toward its last, the same way WLED's own chases run. To make a strip run the
other way, tick **Reversed** for its output in Config → LED Preferences.

| Effect | What it does | Controls |
|---|---|---|
| Holiday Bulbs | Alternating bulbs in colors 1/2/3, chase or still | Chase speed (0 = still), Bulb size, Smooth |
| Holiday Twinkle | Alternating bulbs with warm-white sparkles | Fade speed, Sparkles, Bulb size |
| Candy Cane | Moving stripes in colors 1/2 | Speed, Stripe width |
| Retro C9 | Classic red/green/blue/orange/gold bulbs, soft flicker | Flicker, Bulb size |
| Fireworks Burst | Bursts expanding and fading in colors 1/2/3 | Launch rate, Burst size, Trail fade |
| Ocean Swell | Rolling blue/teal waves with whitecaps | Wave speed, Whitecaps |
| Lightning Storm | Dim clouds, multi-flash strikes | Strike rate, Flash size, Cloud glow |
| Sunrise | Night → red → amber → warm white | Minutes (1–64), Sunset (reverse) |
| Boom Fireworks 🎵 | Listens to the mic: real bangs launch bursts sized by loudness; big booms flash and crackle | Sensitivity, Burst size, Fade, Cooldown, Big-boom flash, Show mic level |
| Pool Shimmer | Sunlight-through-water caustics: thin bright ribbons drifting and crossing over pool blue | Speed, Sparkle, Ripple size, Warm sun |
| Northern Lights | Aurora curtains folding over a night sky: green cores, purple fringes, fine rays, slow surges | Speed, Activity, Curtain size, Stars |

### Las Vegas (ids 231–236)

![Vegas effects](effect-preview-vegas.gif)

| Effect | What it does | Controls |
|---|---|---|
| Vegas Marquee | Casino-sign bulbs: a three-circuit chaser (two on, one off), and with Show changes up it runs a sign's routine — chase, chase back, alternate blink, fill and empty, flash, sparkle. Filament glow makes bulbs warm up and cool down like real incandescents | Chase speed, Bulb spacing, Show changes (0 = chase only), Filament glow, My colors (1 bulbs, 2 background, 3 flash) |
| Neon Sign | Neon tubes in pink, blue, red-orange, lime, violet and turquoise with a faint buzz. They stutter on at start; Animation lights them one by one, holds, blinks three times and goes dark like an animated sign. Faulty tubes flicker now and then | Animation (0 = always on), Tube length, Faulty tubes, My colors |
| Jackpot | Slot machine: the strip becomes reels of colored symbols that spin and stop one after another with a bounce. Three of a kind strobes gold, then gold chases the whole strip with sparkling coins | Pace, Jackpot odds, Reels (3–7) |
| Roulette | Red and black pockets (green zero every 37) turning one way while a white ball races the other, slows, rattles over a few pockets and settles. The winning pocket flashes and its color lights up | Spin speed, Pocket size, My colors (1 red, 2 black, 3 zero) |
| Dancing Fountains 🎵 | A fountain show: rolling waves, bursts together, call-and-response, rapid shooters and a finale. Jets leap and fall with gravity, leave mist and sparkle at the crown. *Dance to music* makes each jet follow its own slice of the music (mic) | Tempo, Jets, Jet height, Dance to music, My colors (1 water, 2 lights) |
| Showgirl Sparkle | Soft plumes of hot pink, gold and violet swaying along the strip, covered in glinting sequins; a spotlight sweeps across now and then and the sequins flash in a wave | Shimmer, Sequins, Feather size, My colors |

### Candy Land (id 237)

![Candy Land](effect-preview-candy-land.png)

*Time runs down, pixels across: Candy Path, Gumdrop Pop, Lollipop Swirl, Tour.*

| Look (slider) | What it does |
|---|---|
| Candy Path (0–63) | Game-board spaces: 3 candy pixels (cherry, tangerine, lemon, lime, blueberry, grape) and a white frosting pixel, hopping one space at a time along the strip |
| Gumdrop Pop (64–127) | Soft pastel frosting drifting along while bright gumdrops pop up in random spots, flash white in the middle and melt away |
| Lollipop Swirl (128–191) | Stripes of 2 candy pixels and 1 frosting pixel drifting along and swaying back and forth |
| Tour (192–255, default) | The three in turn, 15 seconds each, with a short fade between |

Controls: Speed, **Sprinkles** (sugar glints on the candy, candy sprinkles on the frosting), Look,
**My colors** (candy colors from slots 1–3). The frosting is the warm-white chip. Speed changes are
smooth: the effect keeps its own clock, so it never jumps.

### UCF Knights (id 238) 🎵

![UCF Knights](effect-preview-ucf.png)

*Time runs down, pixels across, with a microphone hearing a kick drum: Charge On, Bounce House, Crowd Roar, Tour with the built-in beat, and Show mic level.*

A black and gold game-day effect that moves to sound through the microphone (AudioReactive). A beat
is a sudden jump in the bass above the room's background noise, as in Boom Fireworks.

| Look (slider) | What it does |
|---|---|
| Charge On (0–63) | Every beat launches a gold charge from pixel 1 down the strip; harder hits run brighter, longer and faster, the biggest with a white-hot head. Gold embers glow with the loudness |
| Bounce House (64–127) | Stadium sections (6 pixels and a gap) jump on the kick, alternating like the two sides of the stands, then drop with a couple of rebounds |
| Crowd Roar (128–191) | Gold sparkles as loud as the crowd, a burst on every beat (white glints on big ones); when it stays loud a gold wave sweeps down the strip |
| Tour (192–255, default) | The three in turn, 20 seconds each, with a short fade between |

Controls: Speed, **Sensitivity** (higher = quieter beats count), Look, **My colors** (slot 1 replaces
the gold, slot 2 the white flash), **Show mic level** (the first 30 pixels: gold = what it hears,
red = where a beat counts; tune Sensitivity so the red sits above the background but below the kick).
With no beat for a few seconds (between songs) it settles into slow gold and black stripes. With
AudioReactive off it plays its own drumline, with a crowd roar every 36 seconds.

### Autumn Harvest (id 239)

![Autumn Harvest](effect-preview-autumn-harvest.png)

*Time runs down, pixels across: Falling Leaves, Turning Leaves, Harvest Bulbs.*

Fall colors (maple red, pumpkin, amber, gold, cranberry, harvest yellow), warmed by the W chip.

| Look (slider) | What it does |
|---|---|
| Falling Leaves (0–63) | Leaves drift along the strip on the breeze over a low ember glow, fluttering as they turn over and catch the light. Gusts carry them all faster for a moment; each leaf settles where it lands and fades away |
| Turning Leaves (64–127) | Every pixel is a leaf slowly turning gold → amber → pumpkin → maple red → cranberry and back through rust, rustling; now and then a gust runs down the strip and glints through the leaves |
| Harvest Bulbs (128–191) | Fall string lights (maple red, gold, pumpkin, warm clear) glowing a little unevenly like filament bulbs, the colors stepping one bulb along every 6 seconds, with twinkles |
| Tour (192–255, default) | The three in turn, 20 seconds each, with a short fade between |

Controls: Speed, **Leaves** (how many leaves, how often a gust comes, how many twinkles), Look,
**My colors** (the leaf and bulb colors from slots 1–3). Like Candy Land it keeps its own clock,
so speed changes are smooth.

### Star Wars (id 240)

![Star Wars](effect-preview-star-wars.png)

*Time runs down, pixels across: one Lightsaber Duel (ignition to finale), Blaster Fight, Hyperspace, Twin Suns.*

| Look (slider) | What it does |
|---|---|
| Lightsaber Duel (0–50) | A blue saber ignites from pixel 1 (snap and flash) and a red one from the far end. They meet in the middle and fight: strikes that clash in white-hot flashes with sparks flying, quick flurries, blade locks that crackle while one pushes the other back, stepping apart to circle. After 15–19 s the finale: the winner drives the other back, the loser's blade goes out, then the winner's. The next duel brings a new hero color (blue, green, purple) |
| Blaster Fight (51–101) | Red bolts from one end and green ones from the other, hitting cover mid-strip and exploding at the far end. Every 9–17 s a blue saber lights up in the middle for a few seconds and sends the green bolts back |
| Hyperspace (102–152) | Drifting stars stretch into streaks, a flash, and the jump: blue and white hyperspace rushing along the strip, then back out to the stars (a 17 s cycle) |
| Twin Suns (153–203) | A desert sunset: two suns sliding slowly along the strip in a gold, coral and deep purple sky. The calm one |
| Tour (204–255, default) | The four in turn, 25 seconds each; each starts from its beginning, so the duel always opens with the ignition |

Controls: Speed, **Action** (how often they strike and shoot, how many sparks and stars), Look,
**My colors** (slot 1 = the hero's saber, slot 2 = the villain's). Each segment fights its own duel;
Hyperspace and Twin Suns run in step on every strip.

### Psychedelic (id 241)

![Psychedelic](effect-preview-psychedelic.png)

*Time runs down, pixels across: Lava Lamp, Oil Slick, Black Light, Melt.*

Trippy, slow-moving color for a mellow night.

| Look (slider) | What it does |
|---|---|
| Lava Lamp (0–50) | Soft blobs of glowing wax drift up and down the strip, merging and splitting. Each blob is a step along the lava colors (orange, hot pink, magenta, violet, red) and their colors run together where they meet; the whole set slowly shifts over about 3 minutes, over a deep indigo glow |
| Oil Slick (51–101) | Iridescent swirls like oil on water: rainbow film colors flowing and folding into each other, with dark ripples and a glint of white sheen where the film crests |
| Black Light (102–152) | A dim ultraviolet purple, breathing slowly, where fluorescent splashes (neon green, hot pink, blaze orange, electric yellow, aqua) bloom, glow for a few seconds and fade away |
| Melt (153–203) | A kaleidoscope: rainbow rings pouring out of the middle of the strip both ways, with moiré pulses that swell and fade and a slow wave of light rolling outward |
| Tour (204–255, default) | The four in turn, 25 seconds each, with a slow 2.5 s crossfade |

Controls: Speed (1x at 128; the default 96 is a little slower), **Trip** (how much is going on: more
blobs, more splashes, finer swirls, more rings), Look, **My colors** (Lava Lamp: slot 1 = the wax,
slot 2 = the glow behind it, slot 3 = every other blob; Black Light: slots 1–3 are the fluorescent
colors). It runs on its own clock, shared with the other strips, so the whole house melts together;
the black light splashes are each strip's own.

### Underwater (id 242)

![Underwater](effect-preview-underwater.png)

*Time runs down, pixels across (a 70-chip FCOB strip): Sunlit Shallows, Coral Reef, Jellyfish, Deep Sea.*

Under the sea, made first for the Family Room's FCOB strips (BTF WS2814 RGBW 24 V, 14 chips a meter,
each chip a 7 cm bar of light with a 3000 K warm white) and fine on any strip. Everything moves
smoothly between chips, creatures are a couple of chips long, the water never goes fully dark (very
dim levels step visibly on a 7 cm chip), and the warm white chip only adds touches (the sun, the
anglerfish's lure, the bubbles), well clear of the strip's warning about mixed white at full power.

| Look (slider) | What it does |
|---|---|
| Sunlit Shallows (0–50) | Turquoise water with warm shafts of sunlight swaying through it, a net of caustic ripples dancing in the light and now and then a silver fish flashing as it turns |
| Coral Reef (51–101) | Clear blue water over a glow of coral (pink, orange, purple, yellow, red), schools of reef fish (yellow tangs, clownfish, blue tangs, pink anthias, green chromis) swimming by both ways, and once in a while a sea turtle gliding past |
| Jellyfish (102–152) | Jellies (magenta, lavender, cyan, peach, moon) spread along the strip in indigo water, each bell squeezing to push forward and then gliding, trailing its tentacles; they turn now and then and keep clear of each other |
| Deep Sea (153–203) | Near-dark navy where plankton sparks blue-green, lanternfish cross blinking, something unseen swims through and lights a wave of plankton, and now and then an anglerfish's warm lure bobs in the dark, then snaps |
| Tour (204–255, default) | The four in turn, 30 seconds each, with a slow 3 s crossfade |

Controls: Speed (1x at 128; the default 110 is a little calmer), **Life** (how many fish, jellies,
sparks and bubbles), Look, **My colors** (slot 1 = the water, slots 2–3 = the fish, jellies and
plankton), **Bubbles** (little trains of bubbles rising toward the strip's end, on any look).

Two FCOB strips as one segment (140 chips, e.g. two outputs of the Family Room controller) get more
creatures, not bigger ones: 7 sun shafts instead of 4, about twice the fish schools, 9 jellies
instead of 5, more plankton, lanternfish and bubbles, with ripples and creatures the same size as on
one strip. On a run that long the turtle glides in from the blue for a stretch and fades away rather
than taking two minutes to cross. The water, light and sway follow the effect's own clock, shared
with the other strips; the fish, jellies and sparks are each strip's own.

### Christmas Eve (id 243)

![Christmas Eve](effect-preview-christmas-eve.png)

*Time runs down, pixels across (the Whole House segment, 185 pixels): Santa's Sleigh, Let It Snow, Jingle Bells, Silent Night.*

The night before Christmas, made for the Whole House segment (the whole roofline as one strip), and
fine on any single strip.

| Look (slider) | What it does |
|---|---|
| Santa's Sleigh (0–50) | A starry night with the moon up, and every 20–35 s Santa's sleigh flies the whole way along, one way and then back the other: Rudolph's red nose out in front, the reindeer galloping with their bells glinting gold, the red sleigh with Santa and his sack, and a trail of gold and white magic dust twinkling away behind. Passing the moon, they cross it in silhouette |
| Let It Snow (51–101) | Snow drifting past the eaves in a soft blue night, the wind easing one way and the other, and every 22 s a gust that whirls it all along |
| Jingle Bells (102–152) | A bell choir: rows of red, green, gold, warm white and blue bells (one row of five every 30 pixels, low note to high along each row) ring out the chorus of Jingle Bells, shimmering as they ring and throwing sparks, with sleigh-bell glitter on every beat and a run up every bell along the strip to finish. About 34 s at 1x, then again |
| Silent Night (153–203) | A calm, deep blue sky full of twinkling stars, the Star of Bethlehem shining warm (the white chip) with shimmering rays and moving slowly across (about 4 minutes each way), and a shooting star now and then |
| Tour (204–255, default) | The four in turn, 36 seconds each (long enough for the whole song), with a slow 3 s crossfade |

Controls: Speed (1x at 128; it's also the song's tempo, 120 beats a minute at 1x), **Magic** (how
many stars, flakes and sparkles, and how often the sleigh comes by), Look, **My colors** (slot 1 =
the sky, slots 2–3 = the magic dust, bells, star and snow), **Snow** (snow falling over any look).
The sleigh's flights, the song, the wind and the star follow the effect's own clock, shared with the
other strips (and boards), so separate strips fly the sleigh, ring the same note and feel the same
gust together; the stars, flakes and sparkles are each strip's own. Run on the Whole House segment,
the sleigh flies all the way around the house.

The Vegas effects use their own colors, so each one looks right the moment it's picked whatever
the strip was showing before. Tick **My colors** to use color slots 1–3 instead (black slots are skipped).

If a color slot is black the effect uses a default (red/green for the holiday effects,
red/white/blue for fireworks, blue/teal for the ocean).

Effect IDs on this build: **220–243** in the order above. The WLED Info page shows
"Coastal FX: ids 220-243, strips in step" when the firmware is running.

### New Year's Eve (id 244)

![New Year's Eve](effect-preview-new-years-eve.png)

*Time runs down, pixels across: the last 75 seconds of the year and the first 25 of the next, on the Roofline segment (left) and the patio strip (right).*

The ball drop, along the house. Two glittering halves of the ball set off from the two ends of the strip and
meet in the middle at midnight (on the Roofline segment that's the front of the house), leaving a gold trail.
The last ten seconds beat, the whole strip at once; then a white flash, a gold wave out to both ends, and fireworks.

| Look (slider) | What it does |
|---|---|
| Ball Drop (0-63) | The whole show over and over: a 30 s drop, midnight, fireworks. 62 s at 1x |
| Champagne (64-127) | Gold, with bubbles rising through it and confetti glinting |
| Fireworks (128-191) | Shells bursting all along the strip |
| Tonight (192-255, default) | On the real clock: Champagne through December 31, the ball waiting at the ends from 11 PM, a 60 s drop that lands at midnight, ten minutes of fireworks, then Champagne with a shell now and then through January 1. On other days, or without the time, it plays Ball Drop |

Controls: Speed (1x at 128; the real countdown always runs in real time), **Sparkle** (bubbles, confetti,
shells), Look, **My colors** (slot 1 = the ball and the gold, slots 2-3 = confetti and fireworks).

**Power:** the effect holds itself to about 4.5 mA a pixel on average (WLED's estimate, after brightness), so the
count and the flash don't pull the supply down. After a restart from low voltage any Coastal FX board puts its lights
back by itself, at 60% of their brightness; the Info page's guard line says when that happened.

**The time:** Tonight needs the board to know the time. If the board's time settings were never touched
(internet time off, zone UTC), this firmware turns internet time on for US Eastern at start-up. The Info page
shows the board's clock and how long until midnight ("Coastal FX clock").

## Strips in step
Every strip (segment) running the same effect at the same Speed keeps the same timing, however far
apart they were switched on or set (one group and then the other, one after the other from Home
Assistant, a strip turned off and on again). Before this, each strip counted from when it got the
effect, so they stayed that many seconds apart: the Hyperspace jump came at different moments on
the patio and side strips.

| Shared now | Effects |
|---|---|
| The real clock | New Year's Eve (Tonight) |
| The effect's own clock | Star Wars (Hyperspace, Twin Suns), Candy Land, Autumn Harvest (Turning Leaves, Harvest Bulbs), Psychedelic, Underwater (the water, sunlight and sway), Christmas Eve (the sleigh's flights, the song, the wind, the star), New Year's Eve (Ball Drop's show, Champagne, Fireworks) |
| When the routine started | Vegas Marquee (chase steps and routine changes), Neon Sign (animation), Sunrise, Hyperspace's 17 s cycle |
| The rounds | Jackpot (the same game, reels stopping together, the payout together), Roulette (spins start together) |
| The strikes | Lightning Storm: every strip flashes at once, each on its own section |

Already in step (they run on the board's clock): Holiday Bulbs, Candy Cane, Ocean Swell, Pool
Shimmer, Northern Lights, Dancing Fountains, Showgirl Sparkle, and the Tours. Each strip still draws
its own stars, leaves, sparkles, duels and blaster fights; it's the timing that's shared. A strip
at a different Speed keeps its own timing. A strip that starts an effect another strip is already
running picks it up mid-way (a sunrise on one strip, then the other: both brighten together).

## Every board in step (house clock)
WLED gives every board its own clock, counted from when it booted and restarted each time its lights
are turned off, so the same effect on the patio box, the Exterior controller and the Family Room
controller ran at different points even when they were set together. Boards with this firmware now
keep one **house clock** between them over the network. Nothing to set up: they find each other on
the home network (UDP port 21330, broadcast on the board's subnet).

- Once a second each board sends a short hello with its clock and the timelines above that it's running.
- The clock that has been kept the longest wins, so a board that reboots joins the others instead of
  moving them. The board on it with the lowest MAC keeps it; the others ask it the time every 2 s
  (NTP style: the quickest of the last eight replies counts) and ease onto it, at most 5% faster or
  slower. In testing (three boards, one dropping 10% of packets with up to 30 ms of delay) they
  stayed within 1–5 ms of each other.
- A board that's more than a quarter second off (it just booted or came back on the network) jumps
  onto the house clock once, and its effects start over at that moment.
- Turning a board's lights off no longer restarts its clock.
- The shared timelines go between boards too: a board that starts an effect another board is already
  running joins it mid-way, Jackpot plays the same game on every board (the deal comes from when the
  round started) and Roulette spins start together, Lightning Storm strikes at once everywhere, and
  when two boards start the same effect a moment apart (Home Assistant sets them one after the
  other) the later one moves onto the earlier one within about a second.
- What each strip draws can still differ (random twinkles, sparkles, stars, duels); the timing is
  what's shared. Speed has to match for the effect's own clock to be shared.
- A board without this firmware, or one that can't reach the others, keeps its own time as before.
- The Info page shows a "Coastal FX sync" line: "keeping it for N other boards", "on 192.168.1.x's,
  N boards" or "on its own".

## Strips next to each other as one (Roofline)
Each segment draws its effect from its own first pixel, so strips that run on from each other
(North, East and South round the roofline) break the pattern at every corner even when they share a
look and the timing. A segment named **Roofline** fixes that. Make it span the strips (on the patio
box: from North's first pixel to South's last) and the board runs it by itself:

- Every segment inside Roofline's range is on with the same look (effect, speed, intensity, sliders,
  checkboxes, palette, colors, brightness): Roofline takes that look and turns on. It's drawn after
  them, so the pattern runs straight across the corners as one strip.
- A strip is off or has a look of its own: Roofline goes off and each strip shows its own.
- A segment that covers all of Roofline's range (Whole House) is on: Roofline stays off.
- A new look reaches the strips one at a time (Home Assistant sets segments one after the other),
  so while they're linked a difference has to last 2 s before they split; once they all have the new
  look, Roofline takes it. Turning them all off splits them at once.
- Don't set Roofline yourself: the board puts it back within a tenth of a second. Keep it out of
  Home Assistant (disable its light) and out of saved presets' looks; the boot preset only needs its
  bounds and name.
- Roofline's changes don't count as a state change, so the board still knows which preset is showing.
- The Info page shows a "Coastal FX link" line: "Roofline: one strip", "off (strips have their own
  looks)", "off (a strip is off)", "off (Whole House is on)" and so on.

## Build (GitHub, no software to install)

1. Create a new **private** repository on github.com, e.g. `coastal-wled-fx`.
2. Upload everything in this folder, keeping the folder structure:
   - `usermods/coastal_fx/coastal_fx.cpp`
   - `usermods/coastal_fx/library.json`
   - `platformio_override.ini`
   - `.github/workflows/build.yml`
   Tip: the web uploader can skip the hidden `.github` folder. If it does, use
   **Add file → Create new file**, type `.github/workflows/build.yml` as the name,
   and paste the contents.
3. Open the **Actions** tab. "Build Coastal FX firmware" runs on every upload
   (or press **Run workflow**). It takes about 10 minutes the first time.
4. Open the finished run and download **Coastal-FX-firmware** (a zip). Inside are
   `Coastal-FX_WLED-16.0.1_ESP32.bin` (boards on WLED's "ESP32" release, like the patio box) and
   `Coastal-FX_WLED-16.0.1_ESP32_Ethernet.bin` (boards on the "ESP32_Ethernet" release, like the
   Family Room RGBW Controller). Use the one whose name matches the board's release; the OTA page
   says which one the board has if you pick the wrong file.

## Install on the board (over Wi-Fi)

1. **Back up first:** WLED → Config → Security & Updates → *Backup presets* and *Backup configuration*.
2. Config → Security & Updates → **Manual OTA update** → choose the `.bin` → Update.
   Leave "Ignore firmware validation" unchecked; each build uses the same release name as the boards it's for
   (ESP32 or ESP32_Ethernet). Forcing the plain ESP32 file onto an Ethernet board would turn its Ethernet off.
3. The board reboots in about 30 s. Settings and presets are kept.
4. Check Info: version 16.0.1, "Coastal FX: ids 220-243, strips in step", and a "Coastal FX sync"
   line (once two or more boards have this build, it names the board keeping the house clock).
5. Config → LED Preferences → **White management: Dual** (not Accurate). Accurate mode
   overwrites the warm-white channel these effects (and the Warm White preset) use.
6. Restore `presets.json` from this folder (Config → Security & Updates → Restore presets)
   for the holiday presets (30–47, 47 = Candy Land), the Vegas scenes (70–77), the *Vegas Night* playlist (79), the UCF Knights scenes (80–83) the fall scenes (84–87: Autumn Harvest, Falling Leaves, Turning Leaves, Harvest Bulbs) the Star Wars scenes (88–92: Star Wars, Lightsaber Duel, Blaster Fight, Hyperspace, Twin Suns) the Psychedelic scenes (93–97: Psychedelic, Lava Lamp, Oil Slick, Black Light, Melt) the Underwater scenes (98–102: Underwater, Sunlit Shallows, Coral Reef, Jellyfish, Deep Sea) and the Christmas Eve scenes (103–107: Christmas Eve, Santa's Sleigh, Let It Snow, Jingle Bells, Silent Night),
   plus the everyday ones. This replaces the board's preset list, so if you've saved new presets
   since, merge them first. (The Home app can add just the Vegas scenes without touching the rest:
   Lights → the strip → Scenes → **Add Vegas scenes**, and the same for Candy Land, UCF Knights, Autumn Harvest, Star Wars, Psychedelic, Underwater, Christmas Eve and New Year's Eve.)

## Changing an effect

Edit `coastal_fx.cpp` on GitHub, commit, wait for the build, and OTA the new `.bin`.
Add new effects at the **end** of `setup()` so existing IDs (and presets) don't shift.
If you later move to a newer WLED version, change `WLED_VERSION` in the workflow — the
IDs may shift if that version adds built-in effects (the Info page will show the new range).

## Tuning Boom Fireworks

The mic is inside the sealed box, so test with real bangs (or a loud clap near the box):
1. In WLED → Config → Usermods → AudioReactive: make sure it's enabled, **AGC off**, Squelch around 10.
2. Pick Boom Fireworks and tick **Show mic level**. The first 30 pixels become a meter:
   green = current loudness, the red pixel = where it triggers.
3. Raise **Sensitivity** until the red pixel sits a little above the green bar's normal
   background (traffic, wind, music) but well below a bang.
4. Raise **Cooldown** if one boom fires twice (echoes); lower it for rapid finales.
5. Untick Show mic level. Pick any palette (Rainbow default; "Red & Blue" for the 4th).
Without the mic module it launches random fireworks instead of going dark.

## Guard: keeping the light sections when memory runs low

WLED clears a board's segments when its largest free block of memory stays under 14 KB: after 15 s
every segment goes to Solid, after 30 s there's one segment left, after 45 s the strip is rebuilt with
none at all and Wi-Fi drops for a moment. The patio board hit the last step on 2026-12-05 and
2026-12-17 (all six sections gone, lights not responding until they were put back by hand).

The Coastal FX usermod now keeps a copy of the lights' state (every segment with its bounds and look,
on/off, brightness) in the ESP32's RTC memory, refreshed 2 s after each change and every 10 minutes.
If the largest free block stays under 14 KB for 8 s, or the segments drop to one or none, the board
restarts cleanly and puts the copy back once the boot preset has set the segments up. A restore that
ends in another restart within a minute isn't tried a third time.

The info page row "Coastal FX guard" shows the largest free block now and its lowest since boot,
and how many times the board has restarted to recover since power-up (and why: memory low or
sections gone).
