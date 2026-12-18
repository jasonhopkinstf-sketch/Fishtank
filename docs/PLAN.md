# Fishtank plan

## Now: the first cove (0.1)

- A 240 x 220 m swimmable area (floor modelled 300 x 255 m) shaped like Matheson Bay, as a made-up warm-water bay.
- Sand shallows from the beach, rocky points east and west with boulders, weed and urchins.
- A sandy lagoon 10 to 15 m deep with rock bommies, a small arch and a swim-through tunnel at the foot of the east point.
- An outer reef across the bay with a channel through it, coral gardens on top (reef tops about 8 m down), crayfish under its edge, and an arch just outside it.
- Outside the reef: sand sloping to about 30 m, a wrecked wooden scow lying on its side, and a pinnacle rising to 12 m.
- A drop-off from about 31 m to 50 m, clad in rock, sea fans and sponges, where the larger sharks cruise.
- 19 original species (about 800 fish): schools of goldlines, silversides, sky darters and teal sweep; reef snapper, wrasse, butterflyfish, grazers, drummers, angelfish, puffers, eels and cleaners; trevally and yellowtail runners that hunt the bait; reef sharks and ranger sharks; spotted rays and stingrays.
- Fish school, keep to their depths, steer round rock, hunters chase smaller fish in bursts, and prey scatter from hunters and from you.
- Light: sunlight with moving caustics that fades with depth, light shafts in the water, blue-green fog, marine snow, a surface seen from below.

### Defaults chosen (change any of them)

- Engine: the newest Unreal 5 the Epic launcher installed on the PC (Earthwalk uses 5.8).
- Windows first, DirectX 12, Lumen and Nanite. Android later, once Lumen on phones is usable.
- All shapes are made from code and the layout file, so the whole sea is in git as text. An art pass can swap in scanned rock and coral later (Megascans through Fab) without moving anything.
- Player fish: reef snapper.
- The sea is warm-water and colourful, inspired by bright reef films, but no character, name or look is taken from any film.

### Not yet checked

Builds on Ernest (17 Dec, Unreal 5.8):

- First build: the game module compiled; the editor tool couldn't find the game's headers (fixed in 0.1.1).
- Second build (0.1.1): everything built (61 sea pieces, 19 species) and five screenshots were taken. The sand, ripples and surface looked right. Shaded rock showed black, some coral and tubes floated above rock, the arch and the wreck, the player's fish showed side-on, and no shot showed kelp or sharks. Unreal also wrote an Android file-server block with a generated token into DefaultEngine.ini; it was put back and not committed.
- Fixes for the third build (0.1.2): the sky light is set up before it is spawned so real-time capture takes, a soft shadowless fill light lifts shaded sides, life is set down on the real rock, arch, cave and wreck meshes (not the smooth shapes fish steer round), the fish turns to the view in screenshots, the Android file-server plugin is off so no token is written, and Tools\shots.ps1 takes a standard set of seven views including the kelp, the cave and the drop-off.
- Third build (0.1.2): built cleanly and all seven shots came out at 1600x900 with no token written. Shaded rock is teal, not black; kelp, the cave mouth and the lagoon arch read well; the fish faces the view. Still wrong: the wreck camera was under the sand, tubes seemed to hang near the wreck, rocks on the lip hid the drop-off, and the deep water was flat bright cyan.
- Fixes for the fourth build (0.1.3): the fill light, sky light and water colour dim as the camera goes deeper; life on rock or the wreck is skipped where it would hang over a drop (a thin beam or a rock's edge); the rocks at the foot of the drop-off moved from its lip to its foot (y = 101 m); the wreck, cave and drop-off views moved. Still to look at: rock shadows on the sand have blocky edges, and kelp stalks are thin.
- Fourth build (0.1.3): built cleanly. The drop-off is dark with its wall and lip in view, shaded rock stays teal, nothing visibly floats. Still wrong: the wreck's water was bright cyan, no shark showed in any view, the drop-off wall had a checkerboard pattern, and the player's fish looked washed out with a streaky tail.
- Fixes for the fifth build (0.1.4): auto exposure is held down as the camera goes deeper; the sea floor's pattern is smooth 3D noise instead of square cells and sine products; reef and ranger sharks keep closer to home (4 and 3 of them) and a sharks view was added; the drop-off view looks level; kelp stalks are thicker at the base; the fish is less glossy and motion blur is turned down.
- Fifth build (0.1.4): built cleanly. The wreck's water is deep teal, the checkerboard is gone and two sharks show. But every view came out too dark (the drop-off almost black, the shallows a third darker), because Unreal's default exposure bias is +1 and the override started from 0. The fins still streak edge-on, and the sharks camera sat on the sand.
- Fixes for the sixth build (0.1.5): exposure starts from Unreal's +1 and drops by under a stop at the bottom of the drop-off; the lights never dim below 30%; fins have some thickness; the sharks view is 3 m higher. Still to look at: blocky rock shadows on the sand and the jagged foot of the arch.
- Sixth build (0.1.5): built cleanly; the best so far. Shallows are back near 0.1.3 (start 140, kelp 133, lagoon 125, cave 136), the wreck (108) and drop-off (55) are darker but readable, and the sharks view is in open water. Still wrong: fins show as two thin sheets edge-on, the drop-off wall pattern looks slightly blocky, the player fish is pale in bright water, shadows on the sand are hard-edged, and the arch foot is jagged.
- Fixes for the seventh build (0.1.6): the sun is treated as a wide light (4 degrees) so shadows on the sand have soft edges, as they do under water; each foot of an arch flares into a smooth skirt where it meets the sand instead of sharp shards; fins have a closed rim between their two faces; the sea floor's noise grid is turned off the world axes so the wall doesn't look blocky; fish have less sheen so their colours show.
- Seventh build (0.1.6): built cleanly, brightness unchanged. Fins no longer streak but looked like square slabs; distant shadows are soft, the lagoon boulders' still hard; the wall's grid is gone; the arch foot flares but meets the sand in a zigzag; the player fish was still pale.
- 0.1.7: a Windows download. `Tools\package-unattended.ps1` packages a Shipping build and zips it as `Fishtank-windows-<version>.zip` for the GitHub release, which Maijel offers. Also: fins taper to a third of their thickness at the tips, the arch foot loses most of its noise near the sand, and the reef snapper (the fish you are) has deeper colours.
  - 0.1.7 result on Ernest: clean; brightness as 0.1.6. Fins taper, the fish is pink-red, arch feet mostly smooth; top fin still very dark, tail tips break up slightly, boulder shadows still hard. The packaged game looked brighter and milky green (147 to 175 against 139), kept running 20 to 90 s after its window closed, and the zip held a 222 MB debug file.
- 0.1.8: the zip leaves out debug files; quitting ends the program at once; each screenshot writes its render settings to a .txt beside it, and `Tools\shot-packaged.ps1` takes the same picture from the packaged game, to find why it looks different; fin tips a little thicker.
  Results on Ernest: zip 398 MB with no debug files, the game ends 1.15 s after Esc. The packaged picture is still a milky green (open water 77,162,152 against 0,121,134 from the editor) with every recorded render setting the same.
- 0.1.9: `Tools\colour-check.ps1` takes the start view from the editor and from the packaged game with one part of the water's look switched off at a time (`-FTOff=`: fog, volumetric fog, sky light, fill light, caustics, dome, surface, Lumen, post-process; auto exposure held fixed), so the part that differs shows itself. The settings note also gives the graphics RHI, feature level and whether each built material was found.
- 0.2.0: playable without a mouse. Arrow keys or Q and E turn, Up and Down arrows look up and down, and the game takes the mouse or touchpad at launch. On screen: the controls in the bottom-left (H hides them), a map of the cove in the top-right with you as an arrow and your depth (M or Tab makes it big, with place names from the `label` fields in sea.json). `Tools\shot.ps1 -Hud` keeps these in a screenshot. Next: touch controls for the phone version.
- 0.2.1: many more fish. About 3,600 in 29 groups (was about 840 in 19), with six new kinds: ember damsels on the coral gardens, a cloud of glass minnows round the wreck, copper sweepers in the swim-through and arch, a school of blue mackerel in midwater, spotted boxfish in the lagoon, and needle barracuda hunting off the drop-off. To keep the frame rate, each fish in a big school looks at about 48 others a frame, and each swarm only checks the rocks near its home. F shows the frame rate; each test screenshot's note now records the fish count and the frame rate (fps.avg and fps.low1pct, measured from 3 to 8 seconds in). The build scripts are pinned to Unreal 5.8 (`Tools\engine.ps1`), so installing a newer Unreal alongside doesn't switch the build. The colour fix is in too: the 0.2.0 test showed the green cast was Lumen's bounced light lighting the water's fog, so that one path is switched off (`r.Lumen.TranslucencyVolume.Enable 0`) while Lumen still lights rock, sand and fish. The sun now has priority over the fill light (no more on-screen warning), the controls and map text are larger, and an empty `-FTOff=` no longer swallows the next switch. Ernest's first 0.2.1 run measured about 18 frames a second packaged (33 with Lumen off, 26 with volumetric fog off), so `Tools\perf-check.ps1` now runs the packaged game with one change at a time (no fish, no Lumen, coarser fog, 67% resolution, lower Lumen or shadow quality, all together) to choose what to trim. The game takes test settings with `-FTCvars="name=value;name=value"` and `-FTOff=fish`, and each note records the graphics card. The test showed shadows, Lumen lighting and reflections one step down at High (quality 2) take the start view from about 20 to 32 frames a second on Ernest's Intel Arc 140V, with no visible change, so the game now sets those at every start. Lower resolution and a coarser fog grid added almost nothing.
- 0.2.2: the sand by the wreck. The 0.2.1 wreck screenshot showed flat, almost white sand with no ripples and a dark green, hard-edged patch in front of the scow. Two causes. The floor's depth profile was eased separately between each pair of points, so it went flat at every point and twice as steep in between; the steep middle of the 60 m to 85 m stretch (where the wreck sits) passed the steepness where sand turns to rock, so a band of dark rock showed through green water, with flat pale terraces either side. The profile is now one smooth curve (monotone cubic, no overshoot), and sand only turns to rock above a slope of about 0.75 (the drop-off wall), so the outer slope is sand all the way down. The sand itself was too bright (albedo 0.5 to 0.68) and its ripples were colour only, so under the sun and caustics it washed out; it is now darker (0.34 to 0.58) with stronger ripple shading, the ripples bend the light as well (about 2.5 cm high, fading out from 20 m to 45 m away so they don't shimmer), and the sand-rock edge is broken up with noise. The wreck test view now looks down from 3 m above the sand, 20 m up-slope; the old one sat less than a metre off the sand.

## Next: Maijel accounts (0.2)

People with a Maijel account enter the sea like Earthwalk:

1. The game shows a short code and asks you to open Maijel.
2. In Maijel you approve the code; Maijel's server gives the game a sign-in that only works for Fishtank.
3. Fishtank shows who is in the sea; other people appear as the fish they chose.

This needs a small Maijel change (a page to approve the code and a function that issues the sign-in) and a small server for who is where. No keys or tokens go in either repository.

## Later: fish with minds of their own

Each fish gets traits (hunger, fear, curiosity, boldness, how social it is) and goals (eat, rest, guard a home, find a mate, explore). Groups form and split; hunters stalk and ambush; prey hide in the reef, the weed and the wreck; cleaners keep stations that bigger fish visit; territories get defended. It isn't a gentle place, but it isn't gory either: a catch is a quick dart and the prey is gone. The sea keeps its numbers up with fish arriving from the open water.

A first step is a simple needs-and-goals brain per fish running on the PC, then letting it grow (memory of places and of the player, groups with leaders), and maybe language-model agents for a few named characters.

## Later: a bigger sea

The cove is the first section of a larger fixed sea. More sections join along the coast and out to deeper water, each its own layout file, with the goal of about 100 kinds of life.
