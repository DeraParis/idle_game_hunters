# Memory of the project

For the next working session: read this instead of the whole code. `README.md` explains how the
game works (diagrams, role of each file). Last update: 2027-01-02.

## State

An idle game in C++20, SDL3 and OpenGL 3.3. Everything asked for so far is done:

- A new island for each game, drawn from a seed (shape, mountains, rivers); the seed is shown at the top left.
- Island with mountains, rivers, plain and fruit trees; colliders; ZQSD, R/F, A/E, mouse wheel.
- Fruits: each tree has a fixed number of places (3 to 6); a fruit lives 5 min, the next one takes 3 min.
- Birds in flocks of 5 to 15; they land, take off, flee; never above 2/3 of the mountains' height.
- Gorillas, humans and houses, ported from an older project of the user written in C#.
- Mountain goats, on the mountains; rabbits, only on the low ground; detailed bodies with fur for all creatures.
- Panel on the left, under the counters, for what is clicked (tree, house or creature), "Next gorilla", "Next human", "Next goat" and "Next rabbit" buttons, population graph at
  the bottom with a filter per species.
- Selecting a creature locks the camera on it; only Z or S frees it.
- The field of view of the selected gorilla or human is drawn on the ground (yellow: seen, red: hidden).
- Two qualities of image: simple (as always) and high, chosen at the start if there is a dedicated graphics card.
- All settings are in `IA/parameters.json`; most of those of the creatures are read again while the game runs.
- Log of the game, chat panel on the right, and local AI that answers and proposes settings: see `IA/README.md`.

## Rules given by the user

- Never modify the older C# project: read only.
- All settings go in `IA/parameters.json`; code is sorted by role in `core`, `assistant`, `backend`, `creatures`, `frontend`.
- The local AI must never go outside the folder `IA` (asked as important by the user).
- Each species has its own behaviour, more species and objects will come.
- Answers in plain, concise English. Say what was not checked.
- No commit or push unless asked. The project is in git since the first commit of the user.

## Decisions, and why

- **No thread per species.** The whole simulation takes about 0.5 ms per step: threads would add
  risk for nothing. The snapshot and `Actions` design keeps them possible.
- **The class hierarchy stays**: `Species`, then `Birds` and `Walkers`, then `Gorillas`,
  `Humans` and `Herds` (`Goats`, `Rabbits`). One object holds a whole species: a few virtual calls per frame, no cost.
- **Terrain**: all levels of detail stay in graphics memory, only the pieces in view are drawn.
  Rebuilding the ground around the camera would make jumps between creatures slow.
- **Gorillas and humans** are updated 20 times per second and drawn interpolated.
- **Shadow maps** are redrawn only when something changes, one per frame at most.
- **Collisions**: `World::moveSphere` has a shortcut above everything solid (`ceilings_`), which
  halves the cost of the birds. It assumes that no house is higher than `kHouseHeight`: raise it
  if a taller building is added, or add it to the ceilings.
- **Colors** are converted to linear before the pixel shaders, by `linear()` in `Renderer.cpp`.
- **Field of view**: 20 degrees on each side (asked by the user), for the real sight and for the
  drawing. `ViewField` applies the rule of `Walkers::sees()` for a body 1.2 m high; `world_test`
  compares them: change both together. Houses do not hide anything, in both.
  About 1.6 ms per frame while a creature is selected.
- **Rays and trees** (`Forest::distanceTo`) are calculated exactly, not step by step: 10 times faster.
- **A partner in sight comes first** (asked by the user). Male gorillas used to ignore females until
  they carried a fruit: now they join, and she follows him (`Following`, `Gorilla::follows`) until he
  has one. Exceptions: a gorilla about to die of hunger, a starving man on his way to a fruit, a human
  mother with children, members of the same human family (see below). The tests check it for males.
- **Search** (asked by the user: only with what they see, never with the map): each adult has a
  `GroundMemory`, filled by `Walkers::observe()` with the rule of the drawn field of view.
  `Walkers::bestPlace()` goes to the best limit between seen and unseen ground. Two exceptions use
  the real map: a goal without any known way to it (2 to 4 % of the ways around), and `wayOut()`
  when boxed in (0.1 % of the choices).
- **Hidden window**: life goes on, nothing is drawn.
- `house_clearing` is 5 instead of 3.6 in the older game, because houses are solid here.
- **Gorillas never attack first** (asked by the user, unlike the older game): an adult only goes for a
  human that it sees coming to attack it (`Sighting::prey`). `humans_test` checks it.
- **Hunting is an option, off by default** (asked by the user 2026-12-31; before, groups always attacked
  gorillas): `humans.hunt_gorillas`, `hunt_goats`, `hunt_rabbits`. Only groups hunt: a couple, or a
  mother with at least one child near her, not starving. Humans alone always avoid gorillas. Chance of
  one human: 10 % gorilla, 50 % goat, 80 % rabbit, plus `fighter_chance` for each other one. My
  choices: groups that do not hunt gorillas ignore them; goats and rabbits only when the group has
  nothing else to do, only adults, no danger and no reward; one that escapes runs to another home and
  cannot be hunted on its way. `Fights` sees the three species through the class `Prey`.
- **Only couples build or repair houses** (asked by the user). A human alone only rests in a built one.
- **Mothers** (asked by the user, gorillas and humans): a mother dies in the step when her children
  become adults if there are a son and a daughter among those born together (`endMothers()`).
  Otherwise she lives on and can have others. If she also has younger children, they grow up alone.
- **Last fruit** (asked by the user 2027-01-01): an adult female gorilla or a woman dies after eating
  `female_max_fruits` (15) fruits. Goats and rabbits do not eat. My choices: gifts of a male or of a child
  count, fruits eaten as a child do not, she finishes her meal first, her young children grow up alone.
- **Last male or female** (asked by the user): `GameLog` writes a line `last` and the game tells it in the
  chat when the last adult of a sex dies (first time, or no young one left: goat fathers would repeat it); `answerNumbers()` answers "when did the last man die?".
- **Log** (asked by the user): only the last `assistant.log_hours` (3) hours of game time, cleaned once per minute by
  `GameLog::removeBefore()`; `isCut()` in `Story` then avoids "since the start". Only the
  `assistant.old_logs` (5) most recent earlier games stay in `IA/logs`, deleted at the start of a game.
- **Names of humans** (asked by the user): `Names` joins syllables, with its own random numbers. The
  children have the family name of their mother. The panel is 330 wide so that the longest one fits.
- **Panel** (asked by the user): under the text at the top left, as high as its content; next to the text
  if the window is too low (`Hud::drawPanel`).
- **Couples in a family** (asked by the user): never a mother and her son. A brother and a sister
  only under `humans.few_humans` (10) living humans, if no other partner is in sight.
- **Goats** (asked by the user): live on a mountain, run in the valleys to change mountain, males that
  see each other fight and the younger one wins more often (`younger_wins`), no food, life of 15 min,
  adult at 5 min. My choices, not asked: a mountain is walkable ground above 20 m; a loser runs away,
  or dies (15 %); a father dies after having children and mothers follow the common rule; only one
  child on a crowded mountain (`crowded_home`), because without food nothing else limited them
  (hundreds, or none left). They ignore the other species. `Walkers::likes()` keeps them home.
- **Rabbits** (asked by the user: like the goats, but never on the mountains, same births and deaths):
  same class `Herds`, so a change of the rules applies to both. `Walkers::range_` is a strict limit:
  the low ground in one piece, under `goats.mountain_height`, checked by `rabbits_test`. My choices:
  meadows are squares of 160 m, more than 8 rabbits in one means one child, size 0.45 (larger than
  real, to be visible), they always run between meadows, they ignore the other species.
- **Bodies** (asked by the user: more triangles, more beautiful, never below 24 fps): `Sculpture` and
  `Bodies.cpp`, two levels of detail. The ground was not simplified: it was not needed.
- **Houses** (asked by the user: more triangles): `Buildings.cpp`, 70 000 to 127 000 triangles near
  the camera, 3 000 to 7 000 beyond `detail.house_distance` and in the shadows.
- **High quality** (asked by the user 2027-01-02: with a graphics card, more triangles for creatures and trees, grass in the
  wind, stones, snow, "like a modern video game"; without one, the display must stay as it was): `GraphicsCard` reads
  the OpenGL names; a chip inside the processor counts as no card. Same `Renderer`, `high_` adds the rest; shaders get
  `#define HIGH`. In high, colors stay linear until `PostProcess`. Settings in `graphics`, read at the start only.
  After a change of a shared shader or of `Sculpture`, compare pictures with `graphics.quality` `simple` before and after.
  My choices: grass and stones are not solid and unknown to the simulation; stones above 0.7 m only on slopes too steep to
  walk; no grass under houses; grass bends around the 24 nearest creatures, or rabbits would be hidden.
  Asked by the user the same day: fruits like oranges (all orange in high, `Renderer::fruitColor`, also in the panel; `fruits.colors`
  only counts in simple), grass of random lengths, more grain on the slopes, leaves that move like the grass (`kWind`, same gusts).
  My choice: oranges are drawn a little outside their real place, or the leaves would hide them.
  Then (asked by the user): `graphics.wind` 0.5 instead of 1, and `fruits.radius` 0.15 instead of 0.3, in both qualities.
  `Scenery::meadowAt` must follow the colors of `kTerrainHighFragment`, and the blades kept in `drawGrass` the rule of `kGrassVertex`.
- **Woods** (asked by the user 2027-01-02: forests and clearings by a simulation, for the pines only): `Forest::growWoods()`, seed
  dispersal with its own random numbers. `growOrchards()` is the old code, first, with the old numbers: the fruit trees must stay
  exactly where they were (compared on seeds 4 and 7). `grove_*` now only counts for them. Same number of pines. My choices: 70 old
  fires, 6 m free around a fruit tree, light and dense woods. `trees_test` checks that the pines are grouped.
- **Islands from a seed** (asked by the user 2027-01-02: shape and mountains, "like on minecraft"): `IslandPlan` (5 outlines x 4 reliefs, chosen
  once, then details drawn again until `measure()` is 1, at most 24 times). `terrain.seed`: number, word or `"random"` (default), 0 in
  the struct, replaced in `main.cpp`; the tests with `"random"` use the island 0. `varied_shapes` `false` = exactly the old islands
  (compared on seeds 4 and 7, before the new rivers). My choices: at least 5 mountains apart, or the goats die out; fewer pines on a small island
  (`room_per_plain_tree`), or the clearings vanish; 907 fruit trees always; the start of the camera, over the sea, moves near the coast.
  One island only (asked by the user the same day): `Terrain::sinkIslets()` sinks what is not joined by solid ground.
  `island_test` checks many seeds. Thin coasts showed two old errors, corrected: ways on foot and steps never cross the sea.
- **Rivers** (asked by the user 2027-01-02: fast on slopes, slow when wide, width from a simple fluid simulation with erosion, not deep,
  creatures can cross): `Hydraulics.cpp`, 400 steps at the start: Manning, banks, bed. Measured on 8 islands: flat 12 m wide at 0.5 m/s, steep 3 m at
  2.8 m/s. My choices: valleys with sloping sides (`kValley`), or 11 % of the places were closed by steep banks (2 % now, only falls);
  winding on flat ground; the bed is painted in the water shader, real transparency counts twice where a bend covers itself. The pattern of the water slides for
  1.5 s then fades into the next one (`flowOf`), because the speed changes along the river. `rivers_test` checks the rules.
  The old islands (`varied_shapes` `false`) also have the new rivers: same outline and mountains, but some fruit trees moved.
- **Graph** (asked by the user): only the last `graph.window_minutes` (30), then it rolls; `Census`
  forgets the rest. Curves closer than `point_distance` to the pointer get a label.
- Gorillas have 1 to 3 children: both limits were raised so that they do not die out.

- **AI through files** (asked by the user): the game and the AI only share the files of `IA`. No network and
  no waiting: a slow or stopped AI never slows the game. A wrong `parameters.json` changes nothing and the
  game says why in the chat. A new setting is live if its section is in `LiveParameters::isLive()`; add
  it to the exceptions there and in `IA/README.md` if it only matters at the start.
- **Local AI** (asked by the user 2026-12-31, who chose the model and that it asks before each change):
  Qwen3.5 2B Q4_K_M, run by llama.cpp 1.2.0 in the program `companion`, installed by `tools/install_ai.sh` in
  `IA/engine` (not in git). 4B is too large for this computer (8 GB). `AiProcess` starts it with
  `bwrap`: only `IA` and 5 libraries are visible, `engine` read only, no network. Never start it unlocked.
- The model only writes a text and names of known settings with values (grammar). `companion` calculates
  the facts (`Story`), checks each change (`Changes::whyNot`), understands yes or no, and writes the file. It
  shows the meaning of each setting, because the words of the model may be wrong.
- Two corrections without the model (asked by the user): `answerNumbers()` in `Story` answers "how many" and
  "how are the ...", and "why" about deaths and numbers (the model invented hunts), from the log; `wishesIn()` in `Words` finds clear requests (more or fewer of a species),
  and a change that `effectOn()` knows to go the other way is dropped. If nothing is left, `usualChange()`
  proposes one. When in doubt both leave the message to the model. A new species or setting: complete them.
- **Speed of the answers** (asked by the user 2027-01-01): `isOnlyWishes()` sends a clear request to
  `usualChange()` without the model (after a "no", the next usual change, then the model), or says that the species is lost; `tellStory()` only
  tells the species of the question; `Brain::choose()` checks the grammar on the best word first (same words
  as the full check, compared on 168). Without the game: 28 to 50 s before, 13 to 27 s now; clear requests 0 s.
- The model has a recurrent part: its memory cannot be cut, so the state after the instructions is saved
  (`IA/cache`) and restored for each question. Changing the instructions means one minute of reading:
  run the companion with `--learn`, as the script does. Only the last exchange is given again:
  with more, it repeats its old answers. Its known mistakes: wrong reasons, sometimes a useless setting.

## Measures (2026-12-29, Intel Iris Plus, 1920x1010)

| What | Time |
| --- | --- |
| AI: ready / answer / first reading of the instructions | 3 to 10 s / 13 to 27 s without the game (2027-01-01), slower with it / 35 to 66 s alone |
| AI: memory | 2.0 GB |
| Whole game on a hot computer (2026-12-31): no AI / AI waiting / AI thinking | about 41 / 41 / 32 fps |
| Usual frame, graphics chip | 4.5 to 7.2 ms, of 16.7 available at 60 fps |
| of which ground / trees | 1 to 3.3 / 1 to 2.2 ms |
| Frame that redraws a shadow map | 8 to 12.3 ms (15.7 to 17.5 in the open views before the optimisation) |
| Drawing, processor | about 1.3 ms, of which trees 0.4 to 0.8 |
| Frame next to creatures, new bodies, 1920x820 (2026-12-30) | 6 to 10.5 ms (6 to 8.5 before) |
| Frame at 6 to 9 m from a new house, 1920x820 / 24 houses together | 6.3 to 8.8 / 12.8 ms (5.6 without houses) |
| Simulation of the rabbits alone, 60 to 100 of them, 4 tests at once | 0.8 to 1.4 ms per step (20 per second), rarely above 10 |
| Simulation, usual island without rabbits | 0.35 to 0.55 ms per step, rarely up to 10 (since the memory of the ground, 2026-12-30) |
| Simulation, 200 humans, 100 gorillas, 40 flocks | 2.4 ms per step (not measured since the memory of the ground) |
| Search of female gorillas, before and after the memory | 40 then 86 m2 discovered per meter; 19 then 3 % of returns to an old place |

High quality on the computer with an NVIDIA RTX 5060 (2027-01-02, 1920x1080, waiting for the card at each frame): 4.2 ms for the
whole island, 5.1 in a meadow, 5 to 5.9 next to a gorilla (before the oranges and the new leaves); then 3.8 next to
orange trees, 4.6 on a slope, 7.1 in a forest, rarely up to 12. With the woods grown by seeds: 6.0 whole island, 7.1 in the densest wood. Simple on the same card: 0.75 ms. The
start takes about 3 s more (not measured precisely). Bodies: 118 000 to 191 000 triangles near, 37 000 to 48 000 beyond 45 m.

If there are many more trees one day, `Renderer::drawForest` is the first thing to improve: it
goes through all the trees every frame. After that, the shader of the ground.
Turning off antialiasing (`msaa_samples` 0) saves 1.5 ms; smaller shadow maps 0.5 ms.

## Known points

- On some seeds (also old islands, 3 of 24) `simulation_test` finds a few more jumps or a farther camera than it allows when turning
  around a gorilla next to a cliff. On steep islands a couple may be apart for some seconds (seed 64: a way around a cliff).
- Of 216 life checks on islands 1 to 48 (20 min each, 2027-01-02), 3 found a glitch of at most 2 s: a goat in a trunk for one step
  (seed 13), a male gorilla slow to go to a female (24), a rabbit stuck (21). Not studied. With the new rivers, on islands 1 to 24: a
  rabbit behind a tree at the limit of its range, stuck for 54 s (island 6).

- On a hot computer, the game alone falls to 23 to 30 fps between 45 and 75 s, with freezes of 0.2 s (2026-12-31,
  seed 7). Perhaps the goats and the rabbits: their steps are the slowest at that time (27 ms alone). Not studied.
- Balance after 90 min, since mothers of a son and a daughter die and siblings can be a couple
  (4 islands, 2026-12-30): 2 to 9 humans (7 to 32 before, on 6 islands), 12 to 19 gorillas. On two
  islands only 2 or 3 humans are left: they are close to dying out. Results change a lot from one
  island to another. Measured with the hunt of the gorillas, now off by default. Since the last fruit (2027-01-01), on 2 islands without
  hunt the last woman died at 19 to 20 min, with no girl left. The user does not want it balanced again (2026-12-30): do not propose it.
  Goats: 30 to 80 after 60 min on 3 islands. Rabbits: 60 to 105 after 40 min on 3 islands.
  To change it:
  `humans.alone_chance`, `fighter_chance`, `life_per_fruit`, or the children of the gorillas.
- Cut trees never grow again and houses never disappear, as in the older game: a very long game
  slowly loses its forest.
- Very rarely, a gorilla moves further in one step than its speed allows (twice in 10 simulated
  hours). Cause unknown.
- High quality: never run on another card than the RTX 5060 (only compiled with Mesa, drawn by the processor), nor on a laptop with two
  chips (`preferDedicatedCard`). Creatures walk through the small stones.
- A hill or a tree may hide the followed creature for a moment.
- Minimising then restoring the window was not checked by hand: GNOME does not let a program do it.

## Working on it

    cmake -S . -B build && cmake --build build
    ctest --test-dir build -j4                      # about 100 s (13 s with -j6 on the computer with the RTX 5060)
    build/sdl_idle_game --seed gorilla                 # number, word or random
    build/humans_test IA/parameters.json 4 60 all      # seed, minutes, hunted: gorillas (default), all, none
    build/sdl_idle_game --parameters FILE           # another settings file
    # the folder of FILE then receives the log and the chat
    SDL_VIDEO_DRIVER=offscreen build/sdl_idle_game --screenshot F.bmp   # picture without a window

- F5 in the editor builds and runs (`.vscode/`).
- A new setting: struct in `core/Parameters.hpp`, `READ(...)` in `Parameters.cpp`, same key in
  `IA/parameters.json`. A missing key stops the game with a message.
- A new species: see the top of `backend/Simulation.hpp`. Put it at the end of `species_`, because
  the graph gives colors in that order; add a color in `graph` if it has new curves.
- A new OpenGL function: add it to the list in `frontend/Gl.hpp`.
- Pictures of `README.md`: `assets/documentation`, taken from the game on 2026-12-30. Take them again if
  the look changes.
- Library `world` (everything except the display) has no SDL: tests run without a window.
- Checked build that stops on undefined behaviour:
  `cmake -S . -B DIR -DCMAKE_CXX_FLAGS="-D_GLIBCXX_ASSERTIONS -fsanitize=undefined -fsanitize-trap=all"`
- Measure times with nothing else running: tests in parallel create false peaks above 20 ms.

## Ideas for later

- Trees that grow again.
- Something for the player to do: so far, one only watches.
- Saving the game, and progress while it is closed.
