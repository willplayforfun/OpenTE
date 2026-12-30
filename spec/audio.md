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

## Market ambience

Each market on the region on screen plays one of five scripts (`set_markets`,
`update`), `biz1` to `biz5`, the last whose threshold (0, 0.5, 1, 1.5, 2) its
activity has reached. Activity is 1 for an average market, over all markets in
the game:

    activity = (3 * trades / average + demand / average) / 4

- **Trades** count every unit a family has sold in the market since it was
  built, to anyone but that family.
- **Demand** is the coins of demand the market's goods have gathered.

A script starts at a random entry and loops. Entry times are milliseconds of
real time, the same at every game speed; scripts stand still while the game is
paused. A market that changes script starts the new one at a random entry.

An entry plays one of `variants` clips at its volume, give or take its range,
capped at 100. It is heard as a map sound (above), from the middle of the market
moved sideways by `(pan / 64 - 1) * radius * sqrt(8)` tiles, where `pan` is the
entry's, give or take its range, and `radius` the market's.
