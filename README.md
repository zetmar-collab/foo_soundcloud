# foo_soundcloud — SoundCloud component for foobar2000

A foobar2000 (v2.x, 64-bit) component for listening to music from SoundCloud.

## Features

- **Track search** — `Library > SoundCloud > Search tracks…` (results list with
  *Add to playlist* and *Play* buttons; double-click plays).
- **Albums and playlists** — `Library > SoundCloud > Open URL…` (paste a track,
  playlist or album URL from soundcloud.com; playlists/albums load into a new
  playlist named `SC: <title>`).
- **My likes / My playlists and albums / My tracks** — loads data from your
  SoundCloud account (see configuration below).
- Streaming playback (progressive MP3 128 kbps) with seeking and full metadata
  (title, artist, album, genre, date, duration).
- Custom URL scheme `soundcloud://track/<id>` — playlist entries stay playable
  across restarts (the stream URL is resolved freshly on every playback).

## Installation

1. Download `foo_soundcloud.fb2k-component` from the
   [latest release](https://github.com/zetmar-collab/foo_soundcloud/releases).
2. In foobar2000 open `File > Preferences > Components`, click `Install…`,
   point it at the downloaded file and restart foobar2000.

## Account configuration (Preferences > Tools > SoundCloud)

- **client_id** — normally nothing to do: the component scrapes it from
  soundcloud.com automatically and refreshes it when it expires. The field only
  overrides this mechanism.
- **Profile URL** — e.g. `https://soundcloud.com/your-name`. Enough for the
  "My…" commands if your likes/playlists are public.
- **OAuth token** (optional) — needed only for private account data. After
  signing in to soundcloud.com in a browser, copy the `oauth_token` cookie value
  (DevTools → Application → Cookies) and paste it into preferences.

## Notes and limitations

- Tracks available only with a SoundCloud Go+ subscription (encrypted streams)
  are not supported — the component plays free streams (progressive MP3, HLS as
  a fallback).
- If you also have **foo_youtube** installed, it intercepts pasted
  `https://soundcloud.com/…` locations (e.g. via *Add location*). Use
  `Library > SoundCloud > Open URL…` instead — it avoids the conflict.
- The component uses the unofficial `api-v2.soundcloud.com` API — the same one
  the soundcloud.com web app uses. Changes on SoundCloud's side may require a
  component update.

## Building from source

Requirements: Visual Studio 2022 (Build Tools are enough, toolset v143) and the
[foobar2000 SDK](https://www.foobar2000.org/SDK) extracted into `SDK\`
(so that `SDK\pfc`, `SDK\foobar2000\SDK`, … exist).

```
msbuild SDK\pfc\pfc.vcxproj /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143
msbuild SDK\foobar2000\SDK\foobar2000_SDK.vcxproj /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143
msbuild SDK\foobar2000\foobar2000_component_client\foobar2000_component_client.vcxproj /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143
msbuild foo_soundcloud\foo_soundcloud.vcxproj /p:Configuration=Release /p:Platform=x64
```

Output: `foo_soundcloud\x64\Release\foo_soundcloud.dll`. The
`.fb2k-component` package is a zip containing `x64\foo_soundcloud.dll`.

## Code layout

| File | Role |
|---|---|
| `foo_soundcloud/sc_api.cpp` | SoundCloud API client (fb2k `http_client` + nlohmann/json), client_id scraping, metadata cache |
| `foo_soundcloud/sc_input.cpp` | `soundcloud://` input (decoding delegated to the built-in MP3 decoder) + `filesystem` service for the custom scheme |
| `foo_soundcloud/sc_menu.cpp` | `Library > SoundCloud` main menu |
| `foo_soundcloud/sc_dialogs.cpp` | dialogs: search, open URL, my playlists |
| `foo_soundcloud/sc_helpers.cpp` | adding tracks to playlists (`process_locations_async`), worker threads |
| `foo_soundcloud/sc_prefs.cpp` | preferences page (Tools > SoundCloud) |

Third-party: [nlohmann/json](https://github.com/nlohmann/json) (MIT), single
header vendored as `foo_soundcloud/json.hpp`.

## License

[MIT](LICENSE)
