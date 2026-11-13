# LevelUp

Solo Leveling RPG quest and attribute progression tracker for Omarchy.

## Keyboard Shortcuts

| Key | Action |
|---|---|
| `A` / `/` | Focus new quest input |
| `Tab` | Autocomplete or cycle `@category`, `!difficulty`, `~time`, `^deadline`, `#skill` |
| `Space` / `C` | Complete selected quest |
| `Shift+R` | Toggle today as a Rest Day (preserves 7-day Rhythm) |
| `Up` / `Down` / `J` / `K` | Navigate quests |
| `D` / `Delete` | Delete selected quest |
| `Ctrl+Z` / `U` | Undo last completed quest |
| `R` | Refresh status and quests |
| `?` | Toggle keyboard shortcuts & syntax help |
| `Q` | Quit |

## CLI Commands

- `levelup` / `levelup open` — Launch the desktop GUI
- `levelup add "Study ML @academics !hard ~45m ^fri #ml"` — Add a quest
- `levelup list [--json]` — List active quests
- `levelup done <id> [--json]` — Complete a quest
- `levelup rest [--json]` — Toggle today as a rest day
- `levelup undo [--json]` — Undo the last XP event
- `levelup status [--json]` — Print player status and 7-day Rhythm
- `levelup sim [--json]` — Replay XP events comparing baseline vs. modifier curves
