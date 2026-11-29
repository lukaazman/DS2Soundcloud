# DS2 SoundCloud Walkman public release: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn the working personal build into a release anyone can install and set up in a few clicks.

**Architecture:** The ASI (`src\sc_bridge.inc` inside the SD Card mod fork) injects silent Walkman entries and drives a helper exe over a per-PID named pipe. The helper hosts the official SoundCloud widget in WebView2; without arguments it opens a DS2-styled setup window that writes `sd_music\soundcloud.txt`.

**Tech Stack:** C++17 (MSVC v145, MinHook), C# on .NET Framework 4.8 + WinForms + Microsoft.Web.WebView2, HTML/CSS/JS (SoundCloud Widget API), PowerShell for packaging.

**Spec:** `docs/superpowers/specs/2026-11-29-public-release-design.md`

## Global Constraints

- Helper targets `net48`; no .NET runtime install for users.
- Helper exe name: `DS2SoundCloud.exe` in `<game>\Ds2ScHelper\`. No args = setup. `--pipe <name>` = game mode, hidden.
- Both modes create WebView2 with the same user data folder (`%LOCALAPPDATA%\DS2SoundCloudWalkman\webview2`) and the same options (`--autoplay-policy=no-user-gesture-required`), so setup and game can run at the same time.
- `soundcloud.txt`: one URL per line, `#` comments, optional `volume=NN` (0-100, default 60).
- Preview detection: track duration exactly 30000 ms.
- Engine cap: 142 custom tracks (local + SoundCloud).
- Setup look: dark translucent panels, thin 1px lines, uppercase letter-spaced labels, one cyan accent `#5fd4ff`, font `Bahnschrift`, fallback `Segoe UI`. Usable from 800x600 to 3840x2160.
- All user-facing text follows humanizer-eng: short, plain, no filler, no em dashes.
- No git commits unless the user asks (user preference). Commit steps below are replaced by "stage nothing".
- Game: `D:\SteamLibrary\steamapps\common\DEATH STRANDING 2 - ON THE BEACH`. Close DS2 before copying the ASI.

## Review Focus

1. Pasted links with tracking params (`?si=...&utm_source=...`) or `on.soundcloud.com` short links must work. Normalize: follow redirects, drop the query string, keep secret-link path tokens (`/s-XXXX`). Test in Task 3.
2. A link to a single track or a profile (not a playlist) must still work as a group of 1+ tracks. Test in Task 3.
3. Setup open while the game starts: both processes share the WebView2 profile; neither may fail. Test in Task 6.
4. Duplicate or invalid links: setup rejects them with a one-line message, Save never writes them. Test in Task 4.
5. More than 142 tracks total: load the first ones, warn in setup and in the log. Test in Task 2.

---

### Task 1: Several playlists in the protocol, cache and mod

**Files:**
- Modify: `helper/player.html`, `helper/Program.cs`
- Modify: `src/sc_bridge.inc`, `src/ds2_musicplayer.cpp` (CustomTrack)
- Test: `tests/sc_bridge_test.cpp`, `tests/sc_e2e_test.cpp`

**Interfaces:**
- Produces (pipe, mod -> helper): `{"cmd":"load","urls":["u1","u2"]}`, `{"cmd":"play","p":P,"index":I}`.
- Produces (pipe, helper -> mod): `{"ev":"tracks","playlists":[{"title":"..."}],"tracks":[{"p":P,"title":"..","user":"..","duration":MS}]}`.
- Produces (C++): `struct ScMeta { int p; std::string title, user; double durationMs; }`; `std::vector<std::string> g_scUrls`; `std::vector<std::string> g_scPlaylistTitles`; `CustomTrack::scPlaylist` (int, -1 default) next to `scIndex`.
- Cache `sd_music\.cache\soundcloud.tsv`: line 1 = URLs joined by `\t`; `P\t<p>\t<title>` per playlist; `T\t<p>\t<durationMs>\t<user>\t<title>` per track.

- [ ] **Step 1: Extend `tests/sc_bridge_test.cpp`**: `ScParseTracksEvent` on a two-playlist event returns tracks with `p` 0 and 1 and `ScParsePlaylistTitles` returns both titles; cache save/load round trip keeps `p`, titles, durations; a cache whose URL line differs from `g_scUrls` loads empty.
- [ ] **Step 2: Run `tests\run_tests.bat`**, expect compile failure (`ScParsePlaylistTitles` missing).
- [ ] **Step 3: Implement** in `sc_bridge.inc`: multi-URL `ScLoadConfig`, `ScParsePlaylistTitles(const std::string&) -> std::vector<std::string>`, new cache format, `ScPlayTrack(int p, int index)`. Track rows: artist = playlist title (fallback uploader), title = track title, album = playlist title, `stableId` from `"soundcloud|" + playlistTitle + "|" + user + "|" + title`.
- [ ] **Step 4: Helper**: `player.html` resolves each URL in order (existing resolve logic, muted), keeps per-playlist sound lists, loads playlist `p` into the widget on `play` if not current, then `skip(index)` + `play()`. `Program.cs` gets playlist titles from `https://soundcloud.com/oembed?format=json&url=<url>` (`title` field) with `HttpClient`, and sends them with the tracks.
- [ ] **Step 5: Run `tests\run_tests.bat`**, expect `sc_bridge_test OK`.
- [ ] **Step 6: e2e** with two URLs (`https://soundcloud.com/jen-toreno/sets/ncs-slowed` and `https://soundcloud.com/flume`): expect two groups, `play p=1 index=0` produces a `play` event.

### Task 2: Position sync and track cap

**Files:**
- Modify: `src/sc_bridge.inc`, `helper/player.html`
- Test: `tests/sc_e2e_test.cpp`, `tests/sc_bridge_test.cpp`

**Interfaces:**
- Produces (pipe): `{"cmd":"sync","pos":MS}`; helper seeks when `|widgetPos - MS| > 2000`.
- Produces (C++): `size_t ScCapTracks(size_t localCount, std::vector<ScMeta>& meta)` returns how many SoundCloud tracks were dropped; cap constant `SC_MAX_CUSTOM = 142`.

- [ ] **Step 1: Test** `ScCapTracks(130, 20 tracks)` keeps 12 and returns 8; `ScCapTracks(0, 5)` keeps 5 and returns 0.
- [ ] **Step 2: Run tests**, expect failure.
- [ ] **Step 3: Implement** `ScCapTracks` (call it in `ScAddTracks`, log `[SC] cap: dropped N tracks`), and in the monitor send `sync` every 3 s while the voice advances.
- [ ] **Step 4: e2e**: after `play`, send `sync` 60000; expect a later `progress` event with `pos >= 58000`.
- [ ] **Step 5: Run unit + e2e**, expect pass.

### Task 3: Helper on .NET Framework 4.8, new name, link normalization

**Files:**
- Modify: `helper/Ds2ScHelper.csproj` (`TargetFramework net48`, `AssemblyName DS2SoundCloud`, `LangVersion latest`, package `Microsoft.NETFramework.ReferenceAssemblies`)
- Modify: `helper/Program.cs` (drop `System.Text.Json`, `ApplicationConfiguration`; mode routing)
- Create: `helper/Links.cs`
- Modify: `src/sc_bridge.inc` (exe path `Ds2ScHelper\DS2SoundCloud.exe`)
- Test: `helper` `--selfcheck` mode

**Interfaces:**
- Produces: `static string Links.Normalize(string raw)` returns the canonical `https://soundcloud.com/...` URL or `null`; `static Task<string> Links.ResolveAsync(string raw)` follows `on.soundcloud.com` redirects first.

- [ ] **Step 1: Write `--selfcheck`** asserting: `Normalize("https://soundcloud.com/a/sets/b?si=x&utm_source=y")` == `https://soundcloud.com/a/sets/b`; secret `https://soundcloud.com/a/sets/b/s-AbC12?si=1` keeps `/s-AbC12`; `m.soundcloud.com` maps to `soundcloud.com`; `https://example.com/x` and `""` return `null`. Prints `SELFCHECK OK`, exit 0.
- [ ] **Step 2: Build and run** `DS2SoundCloud.exe --selfcheck`, expect failure (Links missing).
- [ ] **Step 3: Implement** `Links.cs`; mode routing: no args = setup, `--pipe` = game, `--selftest <url>`, `--selfcheck`.
- [ ] **Step 4: Run selfcheck**, expect `SELFCHECK OK`; run `--selftest https://on.soundcloud.com/<short>` resolved through `ResolveAsync` (short link taken from the share button of the test playlist) and expect a track list.
- [ ] **Step 5: e2e** with the renamed exe, expect pass.

### Task 4: Setup backend (DROPPED 2026-11-29: user wants the text file, no separate app; replaced by soundcloud_status.txt + sign-in window)

**Files:**
- Create: `helper/SetupForm.cs`, `helper/Config.cs`
- Test: `--selfcheck` additions

**Interfaces:**
- Produces: `Config.Load(string gameDir) -> Config { List<string> Urls; int Volume; }`, `Config.Save(string gameDir)` (keeps comment header, writes one URL per line); `gameDir` = parent of the helper folder.
- Produces (page <-> host messages): page sends `state`, `add {url}`, `remove {i}`, `volume {v}`, `test {i}`, `signin`, `signout`, `save`; host replies `state {playlists:[{url,title,count,previews}], volume, account, webview2, gameRunning, dirty}`, `error {msg}`.
- Account: cookie `oauth_token` on `https://soundcloud.com` = signed in; name from navigating a hidden view to `https://soundcloud.com/you` and reading the final URL path.

- [ ] **Step 1: Selfcheck** asserts Config round trip (comments kept, 2 URLs, volume 35), duplicate URL rejected by `Config.TryAdd`, invalid URL rejected.
- [ ] **Step 2: Run**, expect failure.
- [ ] **Step 3: Implement** Config and SetupForm (resizable window, min 800x600, DPI aware via `app.manifest` PerMonitorV2). Adding a link: normalize, then resolve tracks with the same muted widget logic (`sc.js`, see Task 5), fill title/count/previews. Save writes the file and the track cache in the Task 1 format.
- [ ] **Step 4: Run selfcheck**, expect pass.

### Task 5: Setup UI (DROPPED 2026-11-29, see Task 4)

**Files:**
- Create: `helper/setup.html`, `helper/setup.css`, `helper/sc.js` (shared resolve code; `player.html` uses it too)
- Test: browser pane screenshots

**Interfaces:**
- Consumes: Task 4 messages. When `window.chrome.webview` is absent, `setup.html` uses a mock host with two sample playlists, so it opens in a normal browser.

- [ ] **Step 1: Build the page**: header "SOUNDCLOUD / WALKMAN", playlist list (title, track count, preview badge, remove), link input + Add, sign-in row (shown as recommended only when any playlist has previews), volume slider + Test, footer status ("Game not running" / "Restart the game to apply changes") + Save. If WebView2 is missing, the host shows a plain WinForms message with a link to `https://go.microsoft.com/fwlink/p/?LinkId=2124703` instead of the page.
- [ ] **Step 2: Verify** in the browser pane at 800x600, 1280x720, 1920x1080, 3840x2160: no overflow, no clipped text, Tab order reaches every control, focus ring visible. Save screenshots to the scratchpad.
- [ ] **Step 3: Verify** in the real helper (setup mode) that adding the test playlist shows 21 tracks and Save writes `soundcloud.txt`.

### Task 6: Game-side cleanup and in-game check

**Files:**
- Modify: `src/ds2_musicplayer.cpp` (stop writing `sd_music\.cache\minimal_music.bnk` unless `sd_music\.debug_log` exists)
- Game folder: remove `sd_music\Baseline - Sine Test.mp3`, old `Ds2ScHelper.exe`

- [ ] **Step 1: Build, close DS2, install.**
- [ ] **Step 2: Start DS2** via `steam://rungameid/3280350`. Open setup at the same time to cover Review Focus 3. Expect in `ds2_musicplayer.DS2.log`: `[SC] helper connected`, one `created track` per SoundCloud track, no `could not connect`.
- [ ] **Step 3: Try to reach the Walkman** with PowerShell screenshots + `SendInput`. If input is ignored, ask the user to open the Walkman and play one SoundCloud track. Expect `[SC] play p=.. index=..` and helper `play` events, then `pause` when the game pauses.
- [ ] **Step 4: Close DS2**; expect the helper to exit within 5 s.

### Task 7: Package and docs

**Files:**
- Create: `tools/package.ps1`, `README.txt`, `NEXUS.md`, `CHANGELOG.md`
- Output: `out\release\DS2-SoundCloud-Walkman-<version>.zip`

- [ ] **Step 1: Write docs** (humanizer-eng): install (unzip into game folder), setup (open `Ds2ScHelper\DS2SoundCloud.exe`, paste links, Save), sign-in note (only for Go+ previews), uninstall, troubleshooting (logs, WebView2 link), credits (plyrthn, ShadelessFox, ThirteenAG), MIT, note that audio streams through the official widget and nothing is downloaded.
- [ ] **Step 2: `package.ps1`** builds ASI and helper (Release), copies `version.dll` + UAL license, ffmpeg DLLs + `LICENSE-FFmpeg.txt`, `Ds2ScHelper\` (no `.pdb`, no `helper.log`), docs; zips.
- [ ] **Step 3: Run it**; expect the zip and a printed file list matching Release contents in the spec.
- [ ] **Step 4: Clean-install test**: unzip into a temp folder named like a game folder, run `DS2SoundCloud.exe --selfcheck` from there, expect `SELFCHECK OK`.
