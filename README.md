# LevelUp

**A local-first, keyboard-driven RPG life tracker and focus system for Linux.**

Built in C++17 and Qt 6 Quick into a single native binary—with zero cloud accounts, zero coin-shop gimmicks, and full parity between the desktop UI, quick-capture popups, status-bar widgets, and a scriptable `--json` CLI.

![Main Dashboard](docs/screenshots/dashboard.png)

<p align="center">
  <img src="docs/screenshots/dhyana.jpg" width="49%" alt="Dhyana Focus Timer & Lekha Ledger" />
  <img src="docs/screenshots/nada.jpg" width="49%" alt="Nada Music & Ambient Mixer" />
</p>

---

## Why LevelUp?

Most gamified habit trackers either lock you into rigid mobile templates ("study + gym only") or hand out spendable virtual coins that are trivial to game. LevelUp takes a different approach:

- **Proof of Focused Work (`Dhyana` & `Dvara`)**: XP levels drive attribute modifiers, while **Rank (`E → S`)** is earned strictly through real accumulated focus hours (capped at 3h/day so you can't binge-grind, with offline `Log` entries capped at 25% of gate requirements and a 7-day cooldown between rank trials).
- **Canvas Personalization Without Breaking Balance**: Five core schools and eight attributes stay fixed, while you unlock custom **`@shakha` branches** (e.g., `@guitar`, `@robotics`), **`Drishti` saved parser views** (`V`), **`Dinacharya` recurring routines**, pigment themes, and manuscript **`Pustaka`** chronicle exports as you advance.
- **Non-Punitive Rhythm (`Laya` & `Khali`)**: Tracks a rolling 7-beat cycle where intentional rest days (`Khali`) preserve your rhythm instead of breaking streaks, and skipped daily/weekday routines quietly lapse without guilt states or XP penalties.
- **Dual Lore Layer**: Switch anytime between **Full Lore** (*Vidyapith* Sanskrit terminology: *Karya*, *Dhyana*, *Adhyaya*, *Margdarshak*, *Itihasa*) and **Light Mode** (plain English labels). Parser aliases work in both modes.
- **Native Desktop Integration**: Live contrast-clamped theme syncing for [Omarchy](https://omarchy.org) / Hyprland, quick-capture popup (`--capture`), Waybar/panel widget (`--widget` + `--waybar`), optional Git post-commit hooks, and **`Nada`** (built-in 14-stem ambient soundscape mixer + `cliamp` IPC player).

---

## Quick-Add Parser Syntax

Press `A` or `/` (with `Tab` autocomplete at every token) or run `levelup add`:

```text
Implement B-tree index @work !hard ~45m ^fri #cpp &storage-engine
```

| Token | Meaning | Examples |
|---|---|---|
| `@school` / `@branch` | School or custom *Shakha* branch | `@academics` (`@hetu`), `@work` (`@shilpa`), `@health` (`@chikitsa`), `@personal` (`@vyavahara`), `@selfgrowth` (`@adhyatma`), or custom `@guitar` |
| `!difficulty` | Complexity tier | `!easy`, `!med`, `!hard`, `!epic` |
| `~time` | Estimated focus duration | `~25m`, `~45m`, `~1.5h` |
| `^deadline` | Target date | `^today`, `^tomorrow`, `^fri`, `^3d`, `^2026-12-31` |
| `#skill` | Practiced *Kala* skill tag | `#rust`, `#ml`, `#systemdesign` |
| `&arc` | Link to a multi-quest *Adhyaya* (Main Arc) | `&thesis`, `&compiler` |

---

## Keyboard Shortcuts

| Key | Action |
|---|---|
| `A` / `/` | Focus quick-add quest bar (`Tab` cycles completions) |
| `J` / `K` or `↑` / `↓` | Navigate active quests |
| `Enter` | Start `Dhyana` focus timer on selected quest |
| `P` | Pause / resume active `Dhyana` session |
| `Space` / `C` | Complete selected quest |
| `B` | Bank partial XP from tracked focus time |
| `F` | Open `Dhyana` focus timer, offline `Log`, `Lekha` ledger & `Itihasa` |
| `S` | Open `Nada` music (`cliamp`) & ambient soundscape (`Blanket`) mixer |
| `M` | Open `Adhyayas` (Main Arcs) & `Margdarshak` offers |
| `W` | Open `Samiksha` weekly review, `Dvara` rank trials & skill perks |
| `V` | Open `Drishti` saved-view quick switcher |
| `I` | Open Attributes & Skills drawer |
| `Shift+R` | Toggle today as an intentional `Khali` (Rest Day) |
| `Ctrl+Z` / `U` | Exact rollback of the last XP / completion event |
| `?` | Open Glossary, Shortcuts & Settings (Pigments, Lore level, Sandbox, Mouna) |
| `Q` | Quit |

---

## CLI & Desktop Modes

Every command supports `--json` for status bars, scripts, and automation:

```bash
# Desktop windows
levelup                     # Launch main desktop app
levelup --capture           # Minimal floating quick-capture bar
levelup --widget            # Compact status/timer popover

# Daily loop
levelup add "Read chapter 4 @academics !med ~40m #distributed"
levelup list [--json]
levelup done <id> [--json]
levelup bank <id> [--json]
levelup undo [--json]
levelup rest [--json]
levelup checkin <sleep 1-5> <energy 1-5> ["intention"]

# Focus timer (Dhyana)
levelup dhyana start [quest_id] [minutes]
levelup dhyana pause | resume | stop
levelup dhyana status [--json]

# Arcs, Views, Trials, Reviews & Export
levelup quests [add <title> | rm <id>] [--json]
levelup view [list | add <name> <query> | rm <id>] [--json]
levelup trials [start <id>] [--json]
levelup review ["weekly reflection text"] [--json]
levelup export [path.md] [--json]
levelup status [--waybar | --json]
```

---

## Building & Testing

### Dependencies (Arch Linux / Omarchy)
```bash
sudo pacman -S base-devel qt6-base qt6-declarative qt6-multimedia qt6-svg qt6-wayland
```

### Compile & Run Tests
```bash
./bin/build   # Compiles single binary to ./build/levelup
./bin/test    # Runs the 95-case QtTest suite headlessly
```

### Install Arch Package (`makepkg`)
```bash
cd pkgbuild
makepkg -si
```

---

## License

Released under the [MIT License](LICENSE).
