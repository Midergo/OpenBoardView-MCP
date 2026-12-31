# OpenBoardView-Library + `boardview-gpu-id`

> **Origin Notice:** This project is a **modified fork** of the original [OpenBoardView](https://github.com/OpenBoardView/OpenBoardView) (MIT License, Copyright © 2016 Chloridite and contributors). It is not the official release and does not claim credit for the original viewer; all features listed below are extensions built on top of that foundation.

A *boardview* viewer tailored for **electronics repair and AI-assisted diagnostics** (especially **AMD and NVIDIA GPUs**), combining an enhanced OpenBoardView build with a **local MCP server** and the specialized **`boardview-gpu-id`** skill.

![AI component highlighting in OpenBoardView-Library](docs/ai-highlight-demo.jpg)

---

## Who Is This For?

- **Electronics repair technicians** (GPUs, motherboards, laptops) who need to quickly locate components, power rails, and topologies without juggling scattered files.
- **Hardware enthusiasts and students** exploring how VRMs, DrMOS stages, buck/LDO regulators, and power-sequencing chains work in real boards.
- **Diagnostics / AI tool developers** interested in connecting a live C++/Dear ImGui viewer to AI agents via **MCP (Model Context Protocol)** efficiently, without dumping entire boards into the model context.

---

## Key Enhancements Over Original OpenBoardView

### 1. Board Library with Persistent Cache & Optional Watching
- Associate one or more folders with recursive background scanning (non-blocking UI).
- Persistent cache stored next to the executable (`obv_cache/library_cache.tsv`) with automatic fallback to the user data directory.
- Incremental rescans: unchanged files are never re-read or re-parsed.
- Graceful handling of moved/deleted files (`[not found]` with **Find / Relocate...** or **Remove from cache**).

### 2. Multiple Tabs & Side-by-Side Comparison
- Open multiple boardviews in independent tabs (each preserves zoom, rotation, side, search terms, highlights, and annotations).
- **Tab locking** and **Compare mode** (side-by-side) to contrast board revisions or similar designs.

### 3. Modern UI, Multi-Language Support & Shared Footprint Handling
- Multi-language UI (currently **English** and **Español**), switchable live in **File → Program Preferences**.
- Modern graphite dark theme with subtle rounded geometry, crisp reference label contrast (`#D0D6E0E6`), and automatic dimming of `NOASSEMBLED` parts.
- **Shared footprints (*co-lay / dual footprint*):** in-bounds label stacking, corner amber indicator triangle, `Shared footprint` notice in the native hover tooltip, and a selector in the **right-click context menu** (right below `Annotations`).

### 4. Local MCP Server & AI Visual Highlighting
- Embedded local MCP (Model Context Protocol) server at `127.0.0.1:8737/mcp` (Streamable HTTP, `POST /mcp`, read-only board queries).
- Built for **context economy**: compact, paginated tools (`get_context`, `get_selection`, `search_parts`, `search_nets`, `get_part`, `get_net`, `get_pin`, `get_annotations`).
- **One-shot neighborhood topology:** `get_part_neighborhood` returns metadata, alternate footprints (`alternates`), filtered global nets, and neighbors across small nets (including `other_net` on 2-pin passives to trace straight through `UNNAMED_*` nets).
- **Batch lookups:** `get_parts_batch` and `get_nets_batch` (up to 10 items per call).
- **Bidirectional visual highlighting (`highlight_elements` / `clear_highlights` / `focus_part` / `focus_net`):**
  - Exclusive AI color palette, distinct from the user's own selection:
    - **Cyan** (`target`): primary controller or target component
    - **Amber** (`power`): DrMOS, inductors, or power rails
    - **Magenta** (`control`): `EN`, `PGOOD`, logic, and sequencing
    - **Lime** (`signal`): data, buses, I²C, or clocks
    - **Coral** (`fault`): suspected / faulty components
    - **Lavender** (`info`): secondary references
  - Clean limits (up to 6 parts and 4 nets per batch), label anti-overlap, optional auto-centering (`focus_first`), top-bar **`[✓] AI`** visibility toggle (hide without clearing), and **View → Clear AI highlights**.
- **Automatic `alternates` and `population` (GenCAD) detection:** flags overlapping alternate footprints and distinguishes `assembled` vs `no_assembled` parts (accelerated with *sweep-and-prune*).
- **Local-only security:** binds strictly to loopback (`127.0.0.1`), rejects browser requests carrying an `Origin` header (`403`), and supports an optional `OBV_MCP_TOKEN` bearer token.

---

## Example Workflow (Real GPU Diagnostic)

1. **Ask a diagnostic question** — e.g. *"If I don't have PEX voltage on my GPU, what are the most likely culprits? Point them out on the schematic so I can take measurements."*
2. The agent checks the live board via MCP, **catches the AMD vs. NVIDIA mismatch** (`PEX_VDD` is NVIDIA; on this **AMD RX 6600** the equivalent rail is **`+0.75V_S5`**), builds a measurement table, and **highlights the exact components and nets in the viewer** (`U400`/`L400` cyan, `U401`/`L401` amber, `R1021`/`R409` magenta).

![Agent diagnostic response using OpenBoardView MCP](docs/workflow-agent.png)

![OpenBoardView-Library highlighting the +0.75V_S5 / +1.8V_S5 / EN chain](docs/workflow-viewer.png)

---

## How They Work Together: Viewer + MCP + `boardview-gpu-id`

The **`boardview-gpu-id`** skill (included in [`skills/boardview-gpu-id/`](skills/boardview-gpu-id/)) teaches your AI agent (OpenCode, Antigravity, or any MCP-compatible client) to analyze GPUs **by circuit patterns**, not memorized reference designators:

1. **Select a component** in OpenBoardView (or ask directly, e.g. *"which controller drives PEX?"*).
2. The agent calls **`get_context` / `get_selection`** followed by **`get_part_neighborhood`** to capture the immediate topology in a single request.
3. If `mfgcode` is not self-explanatory, it consults the **GPU pattern references** ([`patrones-pinout.md`](skills/boardview-gpu-id/references/patrones-pinout.md)) and optionally cross-checks nearby schematic PDFs ([`uso-pdfs.md`](skills/boardview-gpu-id/references/uso-pdfs.md)).
4. It reports **what the part is, its role on the board, and pin→net→component evidence**, and can **highlight it live** on your screen with **`highlight_elements`**.

### `boardview-gpu-id` Philosophy
- **Don't memorize `refdes`:** what transfers across boards is the pattern (topology, nets, package, pin relationships).
- **Evidence over assumptions:** `board.path`, `mfgcode`, nets, and connectivity override prefixes.
- **Portable PDF cross-checks:** looks in folders surrounding the open board or a user-provided path—no hardcoded paths.
- **Lightweight and evolving:** only generalizable rules from real cases, keeping the skill compact.

*(Note: The included skill documentation is currently written in Spanish; it can be used directly by modern multilingual LLMs or translated to match your workflow.)*

---

## Quick Start (Windows x64)

Download **`openboardview.exe`** from the **[Releases](../../releases)** page.

1. Run `openboardview.exe`.
2. The MCP server starts automatically at `http://127.0.0.1:8737/mcp` (toggle or change port in **File → Program Preferences**).
3. Copy [`skills/boardview-gpu-id/`](skills/boardview-gpu-id/) into your agent's skills directory (e.g. `~/.agents/skills/` or `~/.config/opencode/skills/`).
4. Register the MCP server in your client configuration (example `opencode.json`):

```json
{
  "mcp": {
    "servers": {
      "openboardview": {
        "type": "remote",
        "url": "http://127.0.0.1:8737/mcp",
        "oauth": false,
        "protocol": "legacy"
      }
    }
  }
}
```

---

## Additional Documentation

- Library, cache, tabs & languages (ES): [README_BIBLIOTECA.md](README_BIBLIOTECA.md)
- MCP server architecture & security (ES): [README_MCP.md](README_MCP.md)
- GPU identification skill: [skills/boardview-gpu-id/SKILL.md](skills/boardview-gpu-id/SKILL.md)

---

## Building from Source (Windows, MSYS2 UCRT64)

```bash
pacman -S --needed make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-cmake
./build.sh --recompile
```

Tests:
```bash
bash tests/library/run_tests.sh
python tests/library/check_i18n.py
python tests/mcp/mcp_smoke_test.py
```

---

## Credits & License

- **Original project:** [OpenBoardView](https://github.com/OpenBoardView/OpenBoardView) — Copyright © 2016 Chloridite and contributors.
- Released under the **[MIT License](LICENSE)**.
