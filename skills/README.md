# Skills for agents

These are agent skills for working with Argand: short guides an agent
loads when a task calls for them, each with deeper references it opens
only when it needs them. They are for the same reader as
[LLMs.md](https://github.com/arf-io/argand/blob/main/LLMs.md) and [AGENTS.md](https://github.com/arf-io/argand/blob/main/AGENTS.md), split by task so an
agent carries only what the task in front of it needs.

A skill gives orientation, judgment and ideas. It does not list the API:
names and fields come from the SDK itself (`scene_json --help-doc`, the
headers under `include/argand/`, `apps/studio/starters.json`), which is
always current. Where a skill shows a document or a command, it was run
against this repository.

## The skills

| Skill | Load it when you are |
|---|---|
| [`argand`](argand/SKILL.md) | starting any task with the SDK: what it is, how to build it, how to look at a frame, and which other skill to load |
| [`argand-screens`](argand-screens/SKILL.md) | composing a screen: layout, colour, data displays, motion and interaction as a scene document |
| [`argand-live-data`](argand-live-data/SKILL.md) | building an application that shows changing data: feeds, values and rules, history, replay and tests |
| [`argand-effects`](argand-effects/SKILL.md) | choosing a stock effect, or writing a new transition, weather, sky, material or look and giving it back |
| [`argand-components`](argand-components/SKILL.md) | using stock components and packs, or writing a component, a scene op or a pack and giving it back |
| [`argand-hosts`](argand-hosts/SKILL.md) | putting a tree on a terminal, a window or a web page, or choosing a language binding |
| [`argand-contributing`](argand-contributing/SKILL.md) | changing this repository: build, tests, coverage, the checks and what a pull request needs |

## How loading works

A skill is a directory:

```
skills/<name>/
  SKILL.md         frontmatter (name, description) and a body of at most about 150 lines
  references/      one topic a file; opened only when the body points at it
  examples/        scene documents and sources that run as they are
  scripts/         helpers the skill tells you to run
```

There are three levels, and an agent pays for each only when it reaches
it:

1. The `description` in the frontmatter is always in the agent's context.
   It says when the skill applies.
2. The body of `SKILL.md` is read when the skill is loaded. It gives the
   way of working, the decisions that matter and a map of the references.
3. A file under `references/` or `examples/` is read when the body sends
   the agent there for one topic.

Start with `argand`. It says which of the others a task needs.

## Installing

The skills install with the SDK to `share/argand/skills`. An agent finds
skills in a directory of its own, so link or copy them there:

```sh
skills/install.sh --project /path/to/your/project    # links into that project's agent directories
skills/install.sh --user                             # links into your home directory's
skills/install.sh --project . --copy                 # copies instead of linking
```

The script writes to `.claude/skills` (Claude Code), `.agents/skills` (Codex
and other agents that read the shared directory) and `.gemini/skills`
(Gemini CLI), and leaves anything that is already there and is not its own
link alone. `--only claude`, `--only agents` or `--only gemini` writes one of
them. An agent with a command for it can link a skill directly, for
example `gemini skills link skills/argand`.

## Writing a skill

A change to a skill is a change to the documentation and is held to the
rules in [CONTRIBUTING.md](https://github.com/arf-io/argand/blob/main/CONTRIBUTING.md). In addition:

- **Guide, do not prescribe.** Say how to think about the problem, what to
  look at, what tends to go wrong and why. Offer ideas as ideas. An agent
  reading the skill should be able to make something the skill's author
  did not think of.
- **Point at the source of truth.** Show how to list the current names
  (`--help-doc`, a header, a `count`/`name` function) in place of copying a
  list that will go stale. A table of names is allowed where the skill
  explains how to choose among them; say where the table comes from.
- **Everything shown was run.** Every command and every document in a
  skill is run before it is committed, and every document under
  `examples/` renders. `python3 tools/skills/check_skills.py --runner
  build-scene/scene_json` checks the structure, the links and the
  examples.
- **Keep the body short.** At most about 150 lines. A topic that needs
  more goes in `references/`, one topic a file, and the body says when to
  open it. A reference longer than 100 lines begins with its contents.
- **Write the description for the moment of choice.** One or two
  sentences, in the third person: what the skill covers and the tasks that
  should load it.
- **Plain text.** Say what a thing is and how to use it. No slogans, no
  superlatives. Do not state a limit of the SDK without having read the
  header.

## Giving a skill back

Add the directory, add its row to the table above, run the check, and
open a pull request. A skill that teaches something learned the hard way
(a field nobody looks up, a mistake that costs an hour) is as welcome as
one that covers a new area.
