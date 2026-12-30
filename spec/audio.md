# Audio

Sound effects and music. Behaviour follows the original; its sources are in
`documentation/audio-re.md` in the reverse-engineering repo.

## Assets

The extractor (`tools/extractor/audio.py`) writes `audio/<id>.wav|mp3` and lists
each clip in `manifest.json`'s `audio` index (`{id, file, kind}`, `kind` being
`sound` or `music`). Ids are the clip's path in its container.

| Container | Ids | Format |
|---|---|---|
| `soun.{}` | `soun.inte.*`, `soun.evnt.*`, `soun.busy.*` | PCM, mono, 22050 Hz, 16 bit |
| `axvi.{}` | `axvi.bdwn bupp kbac kbad kkey ssli` | same |
| `musi.{}` | `musi.menu`, `musi.te01`-`te80`, `musi.vic1`-`vic4` | MP3, 128 kbit/s |

The market ambience scripts (`soun.btrk`) go to `tables/ambient_tracks.json`.

## Mixer (`audio::AudioSystem`, SDL2_mixer with mpg123)

- Output 22050 Hz, 16 bit, stereo.
- 6 sound channels. A sound is dropped if all are busy.
- Music and sound volumes are the player's (`set_volumes`): 0 to 100 in steps of
  5, default 75, applied on a 0..127 scale.

## Music

- `musi.menu` loops on every screen outside the game, replacing a region's music.
- Entering another region plays its `music` track **once**, unless a region
  track is still playing. Returning from the menu to the same region plays
  nothing.
- Whether region music should loop is open (`kLoopRegionMusic`): the EXE plays
  it once, the player recalls a loop.

## Cues

| Cue | When |
|---|---|
| `soun.inte.text` | main menu buttons; New Game's Select, Begin, Cancel and family and colour picks; choosing a region on the Episode Map |
| `soun.inte.donk` | a building is pinned; a path point is added |
| `soun.inte.del2` | a pinned building or a path point is taken back (right click) |
| `soun.inte.spnd` | the player pays for a building, path, market upgrade, workshop, advance or merchant |
| `soun.inte.nowy` | an error message (`uerr` icon), including refused placement |
| `soun.inte.bety` | any other message |
| `soun.inte.addi`, `remi` | a unit of cargo is added to a route's stop; one is removed from a stop, or dropped by a merchant |
| `soun.inte.savr`, `embk`, `dele` | a route is saved; a merchant embarks on one; a merchant's orders are cleared |
| `soun.inte.abil`, `lice` | the pop-up for a new advance opens; its License button is clicked |
| `axvi.kkey`, `kbac`, `kbad` | typing a route's name: a letter, a deletion, a refused key |
| `soun.evnt.spnd` | one of the player's merchants pays for a new transporter or a unit of cargo (a map event) |
| `soun.evnt.recv` | one of the player's merchants is paid for a unit it sells (a map event) |
| `soun.evnt.houn`, `houg` | a market gains or loses houses (map events) |

Every button, tab, toggle, build menu row, episode list row and saved game row
also plays `axvi.bdwn` when the left mouse button goes down on it and
`axvi.bupp` when released inside it, before any cue above. Dropdown rows and
messages have no button sounds.

In a scrollbar, the arrows and the track play `axvi.bdwn` at each step, the first
at once and the rest while they are held with the pointer on them. An arrow plays
`axvi.bupp` if let go under the pointer and the track never does. The thumb plays
`axvi.bdwn` when picked up and `axvi.bupp` when let go.

## Cues and hooks

Code raises an `audio::Cue`; `game/src/audio/cues.cpp` is the only place that
names clips, so giving a cue a sound is one line there.

| State | Cues |
|---|---|
| Raised, no clip | `ShortcutDown`/`Up` (in the game, keys bound to an action that stands in for a button; see `input::KeyBindings`), `DropdownRow`, `ListRow`, `MessageDismissed` |
| Clip, nothing raises it yet | `SliderMoved` |
| Neither | `ViewZoom` |

`play_victory_music()` exists; nothing calls it and no track is assigned.

`map_event` is heard only in the terrain view, on the region on screen, for the
player's own or unowned things. With `du`, `dv` the screen-aligned tile offsets
from the view centre and `d = max(|du|, |dv|)`: silent beyond 20, else volume
`(20 - d) * 5` %, pan `64 + du * 64 / 20`, on 12 channels of their own.

Market ambience is implemented (`set_markets`, `update`; the region's markets
are passed in) but switched off by `kMarketAmbience`. Each market plays one of
five scripts by its activity, which is not worked out yet: every market is at 0.
