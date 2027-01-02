# SDL Idle Game

A 3D island (mountains, rivers, plain trees and fruit trees) where birds, gorillas, humans,
mountain goats and rabbits live their own lives, drawn with SDL3 and OpenGL 3.3.

![The whole island seen from the sea](assets/documentation/island.jpg)

## Gameplay

This is a game to watch. You give no orders: every creature decides alone, with only what it has
seen on its way. Fly over the island, choose a creature, follow its life, and see which species
grows and which one is about to disappear. Life goes on while the window is minimised.

The numbers below are the default settings; all of them can be changed in `IA/parameters.json`.

### Two qualities of image

![The island, a glade and an orange tree, in high quality](assets/documentation/high_quality.jpg)

The game looks for a dedicated graphics card when it starts. With one, it uses it and draws in high quality:
fur, real leaves, oranges on the fruit trees, grass of every length, stones and gravel on the slopes, thick snow, clouds
and soft shadows. The same gusts of wind move the grass, the leaves and the oranges.
Without one, the image stays simple, as in the first picture. To choose yourself, set `graphics.quality` to
`high` or `simple` instead of `auto`. The life of the island is the same in both.

### Follow a life

![A selected goat with its field of view, its panel, and the population graph](assets/documentation/interface.jpg)

Click a creature, or use the "Next" buttons, and the camera stays with it. Then you can see:

- **What it sees**, drawn on the ground: yellow where it sees, red where trees or hills hide the view.
- **What it is doing**, in the panel on the left, under the counters: its state, its hunger or the life it has left, and
  the full name of a human.
- **How its species is doing**, in the graph at the bottom. It follows the last 30 minutes; point at
  a curve to read its name, quantity and time.

You can also click a tree to count its fruits, or a house to read its state.

### The chat

The panel on the right is for talking with an AI that reads the story of the island and can change
the rules during the game. Press Enter or click at its bottom to write, Escape to go back to the
game, and click its title to hide it.

`tools/install_ai.sh` installs the AI, about 1.3 GB, all in the folder `IA`. It is a small model that
runs on your computer, without internet, and is locked in that folder. It answers slowly and can be wrong,
so it only proposes: nothing changes before you answer "yes".

### The fruits

Gorillas and humans live on the same fruits. Each fruit tree has 3 to 6 places. A fruit falls after
5 minutes, and the next one needs 3 minutes to grow. Humans cut trees to build, and a cut tree never
grows again: a long game slowly loses its forest.

### The islands

![Ten islands from ten seeds](assets/documentation/islands.png)

Each game has a new island, made from a number: its seed. The seed is shown at the top left, and the same seed always gives the same
island. To play on an island again, write its number in `terrain.seed`, or start the game with `--seed 1234`. A word also works:
`--seed gorilla`. With `"random"`, each game has another one.

`IslandPlan` draws a plan from the seed: the outline (a block with capes, a long or moon-shaped land, a star, lands joined by narrow
necks, or anything), bays, and the mountains (ranges, groups, one great mountain or scattered ones), with more or fewer hills
and rivers. A plan without enough room for the trees, the goats and the walkers is drawn again. Any piece
of land that is not connected to the island sinks. `terrain.varied_shapes` `false`
gives the round islands of the first versions.

### The rivers

![A wide and slow river that winds on flat ground, and a torrent](assets/documentation/rivers.jpg)

The rain that falls on each place runs to the place below it: this gives the water of each river (`rain_flow`, and `spring_flow` at
the source). Then `runRiver()` lets this water run down the slope, step by step, until its bed does not change any more:

- The speed and the depth follow from the slope, the width and the stones of the bed (formula of Manning).
- Too much water for the bed takes the banks away: the river becomes wider. Too little gathers in the middle.
- Fast water wears the bed and the outside of the bends, slow water puts down what it carried.

So a river is narrow, fast and white on the slopes, wide, slow and winding on flat ground. It is never deeper than `max_depth`
(0.5 m), except in some falls, and its valley has gentle sides: the creatures wade through it, at half their speed.

### The forests

![Map of the island: pines in green, fruit trees in orange](assets/documentation/forest_map.png)

The plain trees have spread like in nature, by a simulation of seed dispersal (`Forest::growWoods()`) done once at the start:
`trees.first_trees` trees drop their seeds around them (`seed_distance`), those that find free ground become trees and drop
seeds in turn. The woods grow from their edges, and a rare seed carried by the wind starts another wood
(`far_seed_chance`). Old fires have left `clearings`, and each fruit tree keeps some free ground around it. More first
trees give many small woods, fewer give some large forests. A small island has fewer plain trees (`room_per_plain_tree`), to keep
its clearings.

### Gorillas

| Male | Female |
| :---: | :---: |
| <img src="assets/documentation/gorilla_male.jpg" alt="Male gorilla with a silver back" width="420"> | <img src="assets/documentation/gorilla_female.jpg" alt="Female gorilla" width="420"> |

A male eats, then looks for a female and brings her a fruit. He dies after mating, and she raises 1
to 3 children, who become adults after 15 minutes. Hunger is the great danger of a female: she dies
after 5 minutes without a fruit, a male after 20. She also dies after eating 15 fruits as an adult.

Gorillas never attack first, but they defend themselves against the humans that come for them.

### Humans

| Man | Woman |
| :---: | :---: |
| <img src="assets/documentation/human_male.jpg" alt="Man with a spear walking along a river" width="420"> | <img src="assets/documentation/human_female.jpg" alt="Woman with a spear next to a fruit tree" width="420"> |

Humans live fast: they start with 30 seconds of life, and each fruit gives 35 more. A man looks for
a woman, then they stay together to hunt and to build. Children take the family name of their mother
and are adults after 5 minutes. A woman dies after eating 15 fruits.

A human alone keeps away from gorillas. A group, which is a couple or a mother with her children, can
hunt the gorillas, goats and rabbits that it sees. This is off at the start: turn it on with
`hunt_gorillas`, `hunt_goats` and `hunt_rabbits` in the `humans` section of `IA/parameters.json`. The
size of the group decides:

| Humans in the fight | Gorilla | Goat | Rabbit |
| :---: | :---: | :---: | :---: |
| 1 | 10 % | 50 % | 80 % |
| 2 | 45 % | 85 % | 100 % |
| 3 | 80 % | 100 % | 100 % |

Those who lose against a gorilla die. A goat or a rabbit that is not killed runs away, and nobody is
hurt.

### Houses

| Built | In ruins |
| :---: | :---: |
| <img src="assets/documentation/house.jpg" alt="Log house with a thatched roof near the beach" width="420"> | <img src="assets/documentation/ruin.jpg" alt="Broken walls covered with moss and ivy" width="420"> |

A couple cuts 5 trees to build a house, where its children are born. A human alone can rest there. A
house that stays empty for 2 minutes falls into ruins; another couple can repair it with 2 trees.

### Mountain goats

| Male | Female |
| :---: | :---: |
| <img src="assets/documentation/goat_male.jpg" alt="Male goat with long curved horns" width="420"> | <img src="assets/documentation/goat_female.jpg" alt="Female goat with short horns" width="420"> |

Goats live on the mountains. They eat nothing, are adults at 5 minutes and die at 15. One that finds
no partner leaves for another mountain, and runs as long as it is in the valley.

Two males that see each other fight. The younger one wins 7 times out of 10. The loser runs away to
another mountain, or sometimes dies.

### Rabbits

| Male | Female |
| :---: | :---: |
| <img src="assets/documentation/rabbit_male.jpg" alt="Brown male rabbit near fruit trees" width="420"> | <img src="assets/documentation/rabbit_female.jpg" alt="Light brown female rabbit leaping" width="420"> |

Rabbits live like the goats: same births, same fights, same length of life. But they stay on the low
ground and never climb a mountain. Their homes are the meadows, and they run from one to another.

### Birds

<p align="center"><img src="assets/documentation/birds.jpg" alt="Flock of brown birds in front of a mountain" width="600"></p>

Eight flocks of 5 to 15 birds fly between the mountains, never higher than two thirds of them. They
rest in the trees, and take off when one of them decides to, or when something comes too fast, even
your camera.

### One family after another

Gorilla, human, goat and rabbit fathers die after having children. The mother dies too when her children
become adults, if there are a son and a daughter among them; otherwise she can have others.
Female gorillas and women also die after their last fruit (`female_max_fruits`, 15 for each). So each
species lives only as long as its young find each other, and no two islands have the same story.

## Build and run

Needs CMake, a C++20 compiler, SDL3, SDL3_ttf and the OpenGL headers.

    cmake -S . -B build
    cmake --build build
    ./build/sdl_idle_game

`ctest --test-dir build` checks the world, the camera collisions and the life of the creatures.

## Controls

| Key | Action |
| --- | --- |
| Z / S | forward / backward |
| Q / D | left / right |
| R / F | rise / fall |
| A / E | turn left / right, or around the selected creature |
| Tab | jump to the next creature and follow it |
| "Next gorilla", "Next human", "Next goat" and "Next rabbit" buttons | select the next one and follow it |
| Mouse wheel | move towards or away from the pointer |
| Left click | show the fruits of a tree, the state of a house, or the life of a creature and follow it; click elsewhere to close |
| Buttons of the graph | show or hide a species; it shows the last 30 minutes. Point at a curve to read its name, number and time |
| Enter | write in the chat, then send; Escape goes back to the game |
| Click on "AI chat" | hide or show the chat |
| Escape | quit |

Selecting a creature locks the view on it: the other keys move the camera, which keeps looking
at the creature, and the wheel moves towards it. Z or S frees the camera; click the creature
again to lock the view.

The text at the top left gives the frame rate, the time that each species takes, the houses and
ruins, and the gorillas killed by the humans.

## Tuning

Every setting is in `IA/parameters.json`, no rebuild needed. Most of the settings of the
creatures change while the game runs; the others at the next start. See [IA/README.md](IA/README.md).
Distances are in meters, colors are RGB from 0 to 1. `terrain.seed` chooses the island.
A missing key or an impossible value stops the game with a message naming the problem.

## How it works

### One frame

```mermaid
flowchart TD
    input["Read keyboard, mouse and buttons"] --> camera["Move the camera"]
    camera --> snapshot["Copy what is visible of every creature into CreatureGrid"]
    snapshot --> gorillas["Update gorillas"] --> birds["Update birds"] --> humans["Update humans"]
    humans --> fights["Fights: settle those that are over"]
    fights --> actions["Actions: take fruits, cut trees, change houses"]
    actions --> forest["Forest: fruits fall and grow"]
    forest --> census["Census: count the creatures for the graph"]
    census --> visible{"Is the window visible?"}
    visible -- no --> input
    visible -- yes --> draw["Draw the 3D view, the panels and the graph"] --> input
```

While they are updated, all species read the same snapshot and change only their own creatures.
Whatever is shared (fruits, trees, houses, attacks) is requested through `Actions` and done
afterwards. So the order of the species does not matter, and two creatures cannot take the same
fruit.

### Classes

```mermaid
classDiagram
    class Species {
        <<abstract>>
        update()
        addTo(grid)
        population()
        pick()
        describe()
    }
    class Walkers {
        <<abstract>>
        sight
        exploration
        paths around obstacles
    }
    Species <|-- Birds
    Species <|-- Walkers
    Walkers <|-- Gorillas
    Walkers <|-- Humans
    Walkers <|-- Herds
    Herds <|-- Goats
    Herds <|-- Rabbits
    Simulation *-- World
    Simulation *-- Birds
    Simulation *-- Gorillas
    Simulation *-- Humans
    Simulation *-- Goats
    Simulation *-- Rabbits
    Herds *-- Territories
    Simulation *-- Fights
    Simulation *-- Census
    World *-- Terrain
    World *-- Paths
    World *-- Forest
    World o-- House
    Fights --> Gorillas
    Fights --> Humans
    Renderer ..> Simulation : reads
```

A species is one object that holds all its creatures in a list. So there are only a few virtual
calls per frame, whatever the number of creatures.

### Searching the island

Gorillas and humans do not know the map. Each adult remembers only the ground that it has really
seen, and when (`GroundMemory`): what a tree or a hill hides stays unknown.

```mermaid
flowchart TD
    look["Look around, only towards ground that is not known yet"] --> choose
    choose["Among the places that it has seen, choose the best: much unknown ground around, short way, rather straight on"] --> path
    path["Find the way through the ground that it has seen"] --> walk["Walk; the eyes fill the memory"]
    walk --> partner{"Partner in sight?"}
    partner -- yes --> go["Go to the partner"]
    partner -- no --> seen{"Has it already seen most of that place from afar?"}
    seen -- yes --> choose
    seen -- no --> arrived{"Arrived?"}
    arrived -- no --> walk
    arrived -- yes --> look
```

Ground that it has seen slowly becomes interesting again (`creatures.memory_time`), because
creatures and fruits may have come since. What cannot be seen from a place, like the back of a
cliff, is given up. Two men that meet tell each other what they have seen. A fruit tree or an
enemy in sight also stops the search.

They see 20 degrees on each side of where they look, up to 60 m (`creatures.view_angle` and
`view_distance`). When a gorilla or a human is selected, this field is drawn on the ground: yellow
where it sees, red where a tree or the relief hides what is there. Colors and opacity are in
`sight`.

### Life of the humans

```mermaid
flowchart TD
    birth["Child: follows its mother"] --> adult["Adult: its life runs out, each fruit adds some"]
    adult -- man --> searches["Searches for a woman"]
    adult -- woman --> waits["Leaves her family, waits near the fruit trees"]
    searches --> couple["Couple: he leads, she follows"]
    waits --> couple
    couple --> hunt["Hunt what they see, if the parameters allow it"]
    couple --> house["Cut trees and build a house, or repair a ruin"]
    house --> children["Children are born in the house, the man dies"]
    children --> birth
    children --> mother["Mother: feeds and raises the children"]
    mother -- "adult children: sons only, or daughters only" --> waits
    mother -- "adult children: a son and a daughter" --> last["She dies at that moment"]
```

A woman also dies as soon as she has finished her last fruit (`humans.female_max_fruits`), whatever she
is doing; her young children then grow up alone.

Several times per second, a human that is free takes the first of these decisions that applies:

1. In a group (a couple, or a mother with children), not starving, if `hunt_gorillas` is on: attack a
   gorilla that it sees. Goats and rabbits are hunted only when the group has nothing else to do.
2. Alone, avoid a gorilla that is near.
3. Very little life left: go to a fruit tree.
4. A man alone: go to a free woman that he sees, even on his way to a fruit or a house.
5. Not enough life left: go to a fruit tree.
6. In a couple: build a house or repair a ruin. Alone and tired: rest in a house already built.
7. Otherwise: go on searching.

Each human has a first name, invented from syllables, and the family name of its mother. A mother
and her son are never a couple. A brother and a sister are one only when there are fewer than
`humans.few_humans` humans on the island, and if they see nobody else.

### Life of the gorillas

```mermaid
flowchart TD
    male["Male: finds a fruit and eats it"] --> gift["Takes another one to a female"]
    male -- "sees a female before" --> together["She comes with him until he finds a fruit for her"]
    together --> gift
    female["Female: looks for a male, eats when hungry"] --> mating["Mating"]
    gift --> mating
    mating --> dies["The male dies"]
    mating --> young["Children follow their mother, eat, and bring her fruits"]
    young --> grown["The children become adults"]
    grown -- "a son and a daughter" --> last["Their mother dies at that moment"]
    grown -- "sons only, or daughters only" --> female
    grown --> male
    grown --> female
```

An adult female also dies after her last fruit (`gorillas.female_max_fruits`), whether she found it or
received it. The fruits that she ate as a child do not count.

Gorillas never attack first. An adult that sees a human coming to attack it goes for that human,
unless it is eating or busy with another gorilla. It leaves the other humans alone.

### Life of the goats and the rabbits

```mermaid
flowchart TD
    search["Searches a partner on its own mountain"] -- "partner in sight" --> mating["Mating"]
    search -- "nobody for a while" --> valley["Runs across the valley to another mountain that it has seen"]
    valley --> search
    search -- "a male sees another male" --> fight["They fight; the younger one wins more often"]
    fight -- winner --> search
    fight -- loser --> flees["Runs away to another mountain, or sometimes dies"]
    flees --> search
    mating --> father["The male dies"]
    mating --> young["The children follow their mother, who stays on her mountain"]
    young --> grown["The children become adults"]
    grown --> search
    grown -- "a son and a daughter" --> last["Their mother dies at that moment"]
```

A goat does not eat: it lives 15 minutes (`goats.life_time`) and is an adult after 5
(`goats.growth_time`). A mountain is ground above `goats.mountain_height` where one can walk. When
there are more than `goats.crowded_home` goats on a mountain, a couple has only one child:
this limits their number.

The rabbits follow the same diagram (`Herds`), with meadows instead of mountains: squares of low ground
of at most `rabbits.meadow_size` meters. All the ground above `goats.mountain_height` is forbidden to
them: their paths go around it.

### Bodies of the creatures

`Sculpture` joins simple volumes that melt into each other like clay, then covers them with a
smooth skin of triangles. `Bodies.cpp` describes each creature with it. Every body exists in two
levels of detail, the lighter one beyond `detail.creature_distance`. The shader adds the fur.

In high quality, the bodies have 4 to 5 times more triangles, and near the camera (`graphics.fur_distance`) the body
is drawn 28 times more in thin layers with holes: these are the hairs.

### Fights

```mermaid
flowchart LR
    contact["A human and a gorilla, goat or rabbit reach each other"] --> join["Partner, or mother and children, fight too"]
    join --> wait["fight_time seconds"]
    wait --> chance{"Chance: alone_chance of the prey + fighter_chance for each other human"}
    chance -- won --> dead["The prey dies"]
    dead -- gorilla --> adults["Children become adults at once and leave to find a partner"]
    chance -- "lost against a gorilla" --> killed["The humans die"]
    chance -- "lost against a goat or a rabbit" --> escapes["The prey runs away"]
```

### Drawing

```mermaid
flowchart TD
    shadows["Shadow maps, only if a tree, a house or the camera changed: one per frame at most"] --> trees
    trees["Trees: those in view, simpler when far"] --> terrain["Ground: pieces in view, near to far, coarser when far"]
    terrain --> creatures["Soft shadows, gorillas, humans, houses, birds"]
    creatures --> sky["Sky, only where nothing is drawn"]
    sky --> water["Sea and rivers"]
    water --> panels["Panels, buttons and graph"]
```

In high quality (`graphics` in the parameters), these steps change:

- the creatures have real shadows, drawn at every frame around the camera;
- `Plants` gives the trees their leaves, needles, bark and oranges, in the same volumes as the simple trees;
- `Scenery` adds the grass, calculated by the graphics card from the heights of the ground, and the stones. They
  are only to look at: nothing collides with them, so the large ones are where no creature can walk;
- the shaders of `ShadersHigh` draw rock, earth and snow with the textures calculated by `Textures`;
- `PostProcess` ends the image: darker corners, glow, and colors like on a photo.

All objects of a kind are drawn in one call (instancing). Gorillas and humans think 20 times per
second (`creatures.updates_per_second`) and are drawn between two positions, so they move smoothly
at any frame rate.

## Code

`src/main.cpp` starts the game and runs its loop. The rest is sorted by role:

- `core/`: used everywhere
  - `Math`: vectors, matrices, noise, random numbers
  - `Parameters`: reads `IA/parameters.json`
- `backend/`: the world and its rules, without any display
  - `IslandPlan`: what the seed decides: outline, mountains, hills
  - `Hydraulics`: the water of a river makes its bed: width, depth and speed
  - `Terrain`: heightfield, course and valley of the rivers, ground collider
  - `Forest`: trees, life of the fruits, tree colliders. `Forest::cut(id)` fells a tree.
  - `Paths`: where one can walk, and the shortest way on foot
  - `Territories`: the mountains where the goats live, the meadows of the rabbits
  - `House`: a house, unfinished, built or in ruins
  - `ViewField`: what a creature sees from where it is, to draw it
  - `World`: everything solid; `moveSphere()` moves something without entering a collider
  - `Census`: number of creatures of each kind during the last minutes (`Species::population()`)
  - `Simulation`: the world and all its creatures, updated once per frame. `Simulation.hpp`
    says how to add a species.
- `creatures/`: the species
  - `Creatures`: common base (`Species`), search by place (`CreatureGrid`), and requests to
    change the world (`Actions`)
  - `Birds`: flocks that fly around the peaks, land on trees and flee. `Birds::isThreat()`
    lists what scares them.
  - `GroundMemory`: the ground that a creature has seen, and when
  - `Walkers`: base of the species that walk: sight, search of an unknown place, walk
    (`creatures` in the parameters)
  - `Gorillas`: hunger, couples, children and death; the rules are at the top of `Gorillas.hpp`
  - `Humans`: couples, hunting, houses, children; the rules are at the top of `Humans.hpp`
  - `Herds`: life of the goats and the rabbits, from a home to another, fights between males; the
    rules are at the top of `Herds.hpp`
  - `Goats`, `Rabbits`: what is different between them: where they live, their size
  - `Names`: invents the names of the humans from syllables
  - `Fights`: fights of the humans against gorillas, goats and rabbits
- `assistant/`: files exchanged with the AI, described in [IA/README.md](IA/README.md)
  - `Chat`: the conversation
  - `GameLog`: populations, births and deaths during the game
  - `LiveParameters`: settings changed while the game runs
- `companion/`: the AI, a program of its own, locked in the folder `IA`
  - `Story`: the log of the game in a few lines, and the answers to questions about numbers
  - `Changes`: the settings that it can change, how, and their effect on each species
  - `Words`: what the player clearly asks for, without the model
  - `Brain`: the language model
- `frontend/`: what the player sees and does
  - `AiProcess`: starts the AI, locked
  - `Window`, `Input`: window, keyboard and mouse
  - `Camera`: movement, zoom and view
  - `Sculpture`, `Bodies`: the shape of the creatures that walk
  - `Buildings`: the shape of the houses, unfinished, built or in ruins, in two levels of detail
  - `GraphicsCard`: is there a dedicated graphics card?
  - `Plants`, `Scenery`, `Textures`, `PostProcess`, `ShadersHigh`: only for the high quality, see above
  - `Drawing`: small tools shared by what draws in 3D
  - `Renderer`, `Shaders`, `Gl`: OpenGL drawing, with less detail in the distance (`detail` in
    the parameters)
  - `Hud`: buttons, text and panel of what is selected
  - `ChatPanel`: conversation with the AI, on the right
  - `Graph`: population graph at the bottom (`graph` in the parameters: one color per curve)
  - `Painter`: flat text and rectangles for both

The font is [Inter](https://github.com/rsms/inter), under the license in `assets/fonts/OFL.txt`.
