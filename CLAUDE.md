# Memory of the project

For the next working session: read this instead of the whole code. `README.md` explains how the
game works (diagrams, role of each file). Last update: 2026-12-30.

## State

An idle game in C++20, SDL3 and OpenGL 3.3. Everything asked for so far is done:

- Island with mountains, rivers, plain and fruit trees; colliders; ZQSD, R/F, A/E, mouse wheel.
- Fruits: each tree has a fixed number of places (3 to 6); a fruit lives 5 min, the next one takes 3 min.
- Birds in flocks of 5 to 15; they land, take off, flee; never above 2/3 of the mountains' height.
- Gorillas, humans and houses, ported from an older project of the user written in C#.
- Mountain goats, on the mountains; rabbits, only on the low ground; detailed bodies with fur for all creatures.
- Side panel for what is clicked (tree, house or creature), "Next gorilla", "Next human", "Next goat" and "Next rabbit" buttons, population graph at
  the bottom with a filter per species.
- Selecting a creature locks the camera on it; only Z or S frees it.
- The field of view of the selected gorilla or human is drawn on the ground (yellow: seen, red: hidden).
- All settings are in `parameters.json`.

## Rules given by the user

- Never modify the older C# project: read only.
- All settings go in `parameters.json`; code is sorted by role in `core`, `backend`, `creatures`, `frontend`.
- Each species has its own behaviour, more species and objects will come.
- Answers in plain, concise English. Say what was not checked.
- No commit or push unless asked. The project is not in git yet (proposed, no answer).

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
- **Groups of humans always attack** (asked by the user): a couple, or a mother with at least one child
  near her, goes for any gorilla it sees, unless it is starving. Humans alone avoid gorillas.
- **Only couples build or repair houses** (asked by the user). A human alone only rests in a built one.
- **Mothers** (asked by the user, gorillas and humans): a mother dies in the step when her children
  become adults if there are a son and a daughter among those born together (`endMothers()`).
  Otherwise she lives on and can have others. If she also has younger children, they grow up alone.
- **Names of humans** (asked by the user): `Names` joins syllables, with its own random numbers. The
  children have the family name of their mother. The panel is 330 wide so that the longest one fits.
- **Couples in a family** (asked by the user): never a mother and her son. A brother and a sister
  only under `humans.few_humans` (10) living humans, if no other partner is in sight.
- **Goats** (asked by the user): live on a mountain, run in the valleys to change mountain, males that
  see each other fight and the younger one wins more often (`younger_wins`), no food, life of 15 min,
  adult at 5 min. My choices, not asked: a mountain is walkable ground above 20 m; a loser runs away,
  or dies (15 %); a father dies after having children and mothers follow the common rule; only one
  child on a crowded mountain (`crowded_home`), because without food nothing else limited them
  (hundreds, or none left). Gorillas, humans and birds ignore them. `Walkers::likes()` keeps them home.
- **Rabbits** (asked by the user: like the goats, but never on the mountains, same births and deaths):
  same class `Herds`, so a change of the rules applies to both. `Walkers::range_` is a strict limit:
  the low ground in one piece, under `goats.mountain_height`, checked by `rabbits_test`. My choices:
  meadows are squares of 160 m, more than 8 rabbits in one means one child, size 0.45 (larger than
  real, to be visible), they always run between meadows, the other species ignore them.
- **Bodies** (asked by the user: more triangles, more beautiful, never below 24 fps): `Sculpture` and
  `Bodies.cpp`, two levels of detail. The ground was not simplified: it was not needed.
- **Houses** (asked by the user: more triangles): `Buildings.cpp`, 70 000 to 127 000 triangles near
  the camera, 3 000 to 7 000 beyond `detail.house_distance` and in the shadows.
- **Graph** (asked by the user): only the last `graph.window_minutes` (30), then it rolls; `Census`
  forgets the rest. Curves closer than `point_distance` to the pointer get a label.
- Gorillas have 1 to 3 children: both limits were raised so that they do not die out.

## Measures (2026-12-29, Intel Iris Plus, 1920x1010)

| What | Time |
| --- | --- |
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

If there are many more trees one day, `Renderer::drawForest` is the first thing to improve: it
goes through all the trees every frame. After that, the shader of the ground.
Turning off antialiasing (`msaa_samples` 0) saves 1.5 ms; smaller shadow maps 0.5 ms.

## Known points

- Balance after 90 min, since mothers of a son and a daughter die and siblings can be a couple
  (4 islands, 2026-12-30): 2 to 9 humans (7 to 32 before, on 6 islands), 12 to 19 gorillas. On two
  islands only 2 or 3 humans are left: they are close to dying out. Results change a lot from one
  island to another. The user does not want it balanced again (2026-12-30): do not propose it.
  Goats: 30 to 80 after 60 min on 3 islands. Rabbits: 60 to 105 after 40 min on 3 islands.
  To change it:
  `humans.alone_chance`, `fighter_chance`, `life_per_fruit`, or the children of the gorillas.
- Cut trees never grow again and houses never disappear, as in the older game: a very long game
  slowly loses its forest.
- Very rarely, a gorilla moves further in one step than its speed allows (twice in 10 simulated
  hours). Cause unknown.
- A hill or a tree may hide the followed creature for a moment.
- Minimising then restoring the window was not checked by hand: GNOME does not let a program do it.

## Working on it

    cmake -S . -B build && cmake --build build
    ctest --test-dir build -j4                      # about 100 s
    build/humans_test parameters.json 4 60          # seed, minutes
    build/sdl_idle_game --parameters FILE           # another settings file
    SDL_VIDEO_DRIVER=offscreen build/sdl_idle_game --screenshot F.bmp   # picture without a window

- F5 in the editor builds and runs (`.vscode/`).
- A new setting: struct in `core/Parameters.hpp`, `READ(...)` in `Parameters.cpp`, same key in
  `parameters.json`. A missing key stops the game with a message.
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

- Git with a first commit.
- Trees that grow again.
- Something for the player to do: so far, one only watches.
- Saving the game, and progress while it is closed.
