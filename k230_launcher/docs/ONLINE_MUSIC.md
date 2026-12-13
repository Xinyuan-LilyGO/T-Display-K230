# Online Music (Beta)

Open **Online Music** from the Launcher and configure a Subsonic-compatible
server address, username and password. **Test connection** checks access;
**Save** validates and stores the settings on this device with owner-only file
permissions. Use HTTPS when the server provides it. Server credentials remain
in the application and never appear in decoder arguments or diagnostic output.

The library lists albums in pages of 60. Search returns songs, albums and
artists; selecting an artist opens their albums, and selecting a song opens
its album queue. An album can contain up to 200 songs in this version. Larger
albums show a limit message and are not played as incomplete queues.

The player supports album continuation, pause/resume, previous/next, synchronized
mini-player, decoded progress and the Launcher volume/routing controls. Seeking
reopens the original stream and lets the decoder discard audio before the
selected time. This avoids requiring server transcoding preferences, but
seeking far into a large track may take longer to buffer. The client retries
failed streams twice, then offers manual retry. It does not cache audio.

The player reuses the Launcher status bar, themes and edge-back gesture. In
portrait mode the clock is hidden, the cover is centered and theme characters
sit below the controls. Landscape mode uses two columns. Playback continues
through theme changes, page navigation and the Launcher's rotation restart.
Exclusive audio applications stop the stream before taking the output.

Configuration is stored in `~/.config/k230_phone_ui/online_music.bin`. Runtime
queue metadata and decoded progress live in a private temporary directory;
this session contains no server URL or authentication data. Removing the
configuration file while the application is stopped removes stored login data.
Lyrics, favorites, playlist editing and offline audio are not implemented.

Protocol reference: [Subsonic API](https://www.subsonic.org/pages/api.jsp).
The existing Launcher character artwork is reused from the shared resource
archive `images/home-assistant/character-v2`. Embedded copies are reproducible
with `scripts/generate_music_character_assets.py --assets-dir <archive>
--output k230_phone_ui/src/ui_music_assets.c` (Pillow, BGRA, maximum 320 × 160).
