# Folder of the AI

The game and the AI only talk through the files of this folder. The AI is another program, that the
game starts and stops. It is locked in this folder by `bwrap`: it sees this folder and five system
libraries, nothing else on the computer, and it has no network. If it cannot be locked, it does not run.

| File | Written by | Content |
| --- | --- | --- |
| `parameters.json` | player, AI | all the settings of the game |
| `log.jsonl` | game | what happens in the current game: the last `assistant.log_hours` (3) hours |
| `logs/` | game | the logs of the `assistant.old_logs` (5) games before; older ones are deleted at each start |
| `chat.jsonl` | game, AI | the conversation |
| `status.txt` | AI | one line: what it does now |
| `engine/` | `tools/install_ai.sh` | the model and its program, that the AI can only read |
| `cache/` | AI | its instructions, already read, to start faster |

## How the AI works

```mermaid
flowchart TD
    message["The player writes a message"] --> numbers{"A question about numbers, or why a species dies or changes in number?"}
    numbers -- yes --> counted["The companion program counts in the log and answers at once, without the model"]
    numbers -- no --> clear{"Only a clear request, such as: too many goats?"}
    clear -- yes --> usual
    clear -- no --> facts["The companion program calculates the facts from the log, only about the species of the message"]
    facts --> model["The model answers in a fixed form: a text, and up to 2 changes of settings that it knows"]
    model --> way{"Does each change go the way the player wants?"}
    way -- "no: it is dropped" --> usual["The companion proposes a usual change: number of children, or length of life"]
    usual --> ask
    way -- yes --> check{"Is each change possible?"}
    check -- no --> said["The chat says why"]
    check -- yes --> ask["The chat shows the proposal"]
    ask -- "yes / oui" --> write["The companion writes parameters.json, the game applies it"]
    ask -- "anything else" --> drop["Nothing changes"]
```

- The model is Qwen3.5 2B (Apache 2.0 license), run by llama.cpp (MIT license) on the processor.
- The list of the settings that it can change is in `src/companion/Changes.cpp`. A number can be divided
  or multiplied by 4 at most in one time.
- The answer is immediate without the model, and takes about 10 to 30 seconds with it, more on a hot
  computer or next to the game. After a "no", the next usual change is
  proposed, then the model answers. If no male or no female is left, the companion says that no setting helps.
- The companion only recognises clear requests, such as "too many goats" or "plus de lapins"
  (`src/companion/Words.cpp`). For the others, the model may still go the wrong way.
- Only the program decides what "yes" means and writes the settings, never the model.
- It only takes the processor time that the game leaves. `ai_threads`: more threads answer faster, but
  slow the game more.
- To play without it: `run_ai` to `false` in the section `assistant`.

A `.jsonl` file has one JSON object per line. Times are in seconds since the start of the game.

## Log

Once per minute, the game removes the lines older than `assistant.log_hours`, in game time. Only the
first line stays. The answers then speak of "the last 180 min" and not of the start of the game.

- `start`: date and seed of the island (`terrain.seed` may be a number, a word or `"random"`; here it is always the number).
- `state`, every `assistant.log_seconds`: creatures `alive`, `trees`, ripe `fruits` out of
  `fruit_places`, `houses`, `ruins`, and the `births` and `deaths` since the line before, by species.
  Each death has its cause. `young` gives the young males and females of each species, which `alive`
  counts together as children.
- `last`: the last adult male or female of a species has died: `species`, `sex`, `cause`, and how many
  `young` of this sex can still grow up. It can happen several times, because
  fathers die after a birth and their sons grow up later. The game writes it in the chat the first time,
  and when no young one is left.
- `player`: a message of the player.
- `settings`, `settings_error`: a change of the settings, or why it was refused.

## Chat

    {"date": "2026-12-31T13:47:23", "from": "player", "text": "Why do the goats die?"}
    {"from": "ai", "text": "Most of them die after having children."}

`from` is `player`, `ai` or `game`. To answer, add one line at the end of the file, with its line
break. A text longer than 2000 bytes is cut.

The panel shows `status.txt` while the AI runs. Write it again at least every 10 seconds: after 15
seconds, the panel says that no AI is running.

## Settings

The game looks at `parameters.json` twice per second. Write the new content in
`parameters.json.new`, then rename it, so that the game never reads half a file. The game answers in
the chat with what has changed, or with the error. A file with an error, an unknown name or a missing
one changes nothing in the game, but stops it at its next start: correct it.

Read at once: `fruits`, `creatures`, `gorillas`, `humans`, `goats`, `rabbits`, `birds`. Read only at
the next start: all the other sections, and

- `initial_males`, `initial_females` of every species;
- `fruits`: `min_per_tree`, `max_per_tree`, `radius`, `colors`;
- `creatures`: `updates_per_second`, `max_slope`;
- `goats.mountain_height`, `rabbits.meadow_size`;
- `birds`: `flock_count`, `min_per_flock`, `max_per_flock`, `wingspan`, `colors`, `ceiling_mountain_ratio`.

A change applies to what comes next: a fruit or a child that is already there keeps its time. But a
shorter `life_time` kills at once the goats or rabbits that are older.
