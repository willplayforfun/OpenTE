"""Extracts terrain texture-page, shore-overlay, and map-edge textures from
`m_ui,u.{}`, plus the `terrain_textures.json` palette table.

`m_ui,u.{}`'s `terr/` directory has 93 leaves, each a 256x256 RGBA8888
`bg6a` sprite (e.g. `terr/deep`, `terr/ts11`, `terr/edge`, `terr/coa0`).

Each tile's `mapp.terr` byte names one of 13 texture pages. `_CULTURES` says
which leaf each culture uses for each page; page 11 is never used and its
sprite id is empty.

The pages are:
  1=deep  2=seas  3=alps  4=bld0  5=bld1  6=bld2  7=hill  8=mntn
  9=undr  10=soil  [11 unused]  12=dsr0  13=dsr1

Sprite IDs use the form `terrain.<culture>.page<NN>` so all four cultures'
assets can coexist in the same manifest.  Shore atlases (`terrain.coa0`,
`terrain.coa1`), the map-edge texture (`terrain.edge`), and the starfield
background (`terrain.hidd`) are shared across all cultures and keep their
culture-free IDs.

`terrain_textures.json` schema:
  {
    "cultures": {
      "<culture>": {
        "pages": ["", "terrain.<culture>.page01", ..., "terrain.<culture>.page13"],
        "tran": "terrain.<culture>.tran",
        "hidd": "terrain.hidd"      // same string for every culture
      },
      ...
    }
  }
  "pages" is a 14-element list (index 0 unused/empty, indices 1-13 are the
  page sprite IDs; index 11 is always empty).

Each texture page is extracted at full native resolution (256x256).  The
renderer's continuous `uv = (col/8, row/16)` scheme means each page tiles seamlessly across an 8x16-tile region -- the texture
must stay at native resolution for that math to land correctly.
"""
from __future__ import annotations

import struct
from pathlib import Path

from ..containers.container import DirNode, find_dir
from ..manifest import SpriteEntry
from ..tables.json_io import write_json
from .export import export_sprite
from .sprite import find_leaf

# Per-culture page sources.
# Key: culture name.  Value: {pages: {slot->terr/<tag>}, tran: <tag>}.
_CULTURES: dict[str, dict] = {
    "chi1": {  # palette 16
        "pages": {
            1: "deep", 2: "seas", 3: "snow",
            4: "ts17", 5: "ts16", 6: "ts15",
            7: "chhi", 8: "chmo",
            9: "ts14", 10: "ts18",
            12: "sand", 13: "sand",
        },
        "tran": "trch",
    },
    "eur1": {  # palette 15
        "pages": {
            1: "deep", 2: "seas", 3: "snow",
            4: "ts23", 5: "ts25", 6: "ts26",
            7: "chhi", 8: "bigm",
            9: "ts24", 10: "sand",
            12: "sand", 13: "sand",
        },
        "tran": "tr15",
    },
    "per1": {  # palette 17
        "pages": {
            1: "deep", 2: "seas", 3: "snow",
            4: "ts11", 5: "ts12", 6: "ts13",
            7: "chhi", 8: "bigm",
            9: "ts14", 10: "ts14",
            12: "dirt", 13: "sand",
        },
        "tran": "tr17",
    },
    "ind1": {  # palette 0
        "pages": {
            1: "deep", 2: "seas", 3: "snow",
            4: "ts19", 5: "ts20", 6: "ts21",
            7: "chhi", 8: "mntn",
            9: "ts22", 10: "ts22",
            12: "sand", 13: "sand",
        },
        "tran": "tr14",
    },
}

# Maps every culture code that appears in regi.cult to the named palette that
# holds its terrain sprites.  Only four have
# their own; the numbered variants
# (chi2, eur2-5, ind2-3, per2-3, mon1-2) differ only in city names / building
# sprites and share the same terrain art as their base palette.
_CULTURE_TO_BASE: dict[str, str] = {
    "chi1": "chi1",
    "chi2": "chi1",
    "eur1": "eur1",
    "eur2": "eur1",
    "eur3": "eur1",
    "eur4": "eur1",
    "eur5": "eur1",
    "ind1": "ind1",
    "ind2": "ind1",
    "ind3": "ind1",
    "per1": "per1",
    "per2": "per1",
    "per3": "per1",
    "mon1": "ind1",
    "mon2": "ind1",
}

_EDGE_TEXTURE_TAG = "edge"
_EDGE_SPRITE_ID = "terrain.edge"

_HIDD_TEXTURE_TAG = "hidd"
_HIDD_SPRITE_ID = "terrain.hidd"

# Shore-overlay atlases, shared across all cultures.
_SHORE_ATLAS_TAGS = {
    "coa0": "terrain.coa0",
    "coa1": "terrain.coa1",
}

# Network-overlay atlas sub-tags per base culture.
# Container layout: terr/trai/<subtag>, terr/cana/<subtag>, terr/rail/<subtag>.
# trail1/trail2 are the two 53-cell atlas pages for roads and trails.
_NETWORK_ATLAS_SUBTAGS: dict[str, dict[str, str]] = {
    "chi1": {"trail1": "chi1", "trail2": "chi2", "canal": "chi1", "rail": "chi1"},
    "eur1": {"trail1": "eur1", "trail2": "eur2", "canal": "eur1", "rail": "eur1"},
    "ind1": {"trail1": "ind1", "trail2": "ind2", "canal": "ind1", "rail": "ind1"},
    "per1": {"trail1": "per1", "trail2": "per2", "canal": "per1", "rail": "per1"},
}

# `tran` atlases decode fully opaque (alpha==255 everywhere) with near-black
# (RGB <= ~0x1F) dither-dot pixels.  Recut to hard alpha so the edge-blend
# pass (SDL_BLENDMODE_BLEND) shows only the dots.
_TRAN_DISSOLVE_THRESHOLD = 8

_TERRAIN_TEXTURES_TABLE_PATH = Path("tables") / "terrain_textures.json"

# Bridge sprite sets.  `terr/brid` = road/trail bridge
# decks, `terr/rbrd` = rail bridge decks; both live directly under `terr/`
# (shared across all cultures, like the shore atlases).  Each set holds 20
# `bg6a` sprite leaves whose *container tag is a raw little-endian int32* equal
# to its variant id (`world::bridge_variant` in the game), plus two
# `futx`/`futy` int fields that are NOT sprites:
#
#     variant = pack4(dirs) + bridge_aux
#     pack4   = (d&0x02?1) | (d&0x08?2) | (d&0x20?4) | (d&0x80?8)   # N,E,S,W
#     aux     = mask byte 5  (0x10=N / 0x20=E / 0x40=S / 0x80=W)
#
# so the id ranges over 0x01..0xaa.  Sprite leaves carry the `bg6a`-leaf
# container flag 0x61366720; the `futx`/`futy` fields (flag 0x41) and any
# "+1 spillover" trailing header are filtered out by the flag + range checks.
_BRIDGE_SETS = ("brid", "rbrd")
_BRIDGE_SPRITE_FLAG = 0x61366720
_BRIDGE_MAX_VARIANT = 0xAA  # highest valid variant id (double-aux N|E span)
_BRIDGES_TABLE_PATH = Path("tables") / "bridges.json"


def _apply_dissolve_mask(rgba: bytes, threshold: int = _TRAN_DISSOLVE_THRESHOLD) -> bytes:
    out = bytearray(rgba)
    for i in range(0, len(out), 4):
        out[i + 3] = 255 if max(out[i], out[i + 1], out[i + 2]) > threshold else 0
    return bytes(out)


def extract_terrain_textures_all_cultures(
    m_ui_data: bytes,
    m_ui_root: DirNode,
    output_dir: Path,
) -> list[SpriteEntry]:
    """Extracts terrain texture pages, tran atlases, shore overlays, and the
    map-edge texture for all four named cultures (chi1/eur1/per1/ind1).

    Writes PNGs under `<output_dir>/sprites/terrain/` and the combined
    palette table to `<output_dir>/tables/terrain_textures.json`.
    Returns a `SpriteEntry` list for the manifest.
    """
    terr_root = find_dir(m_ui_root, "terr")
    if terr_root is None:
        return []

    all_entries: list[SpriteEntry] = []
    cultures_json: dict = {}

    def export(tags: list[str], sprite_id: str, *, dissolve: bool = False) -> str:
        """Exports a texture; returns its sprite id, or "" if it is missing."""
        entry = export_sprite(m_ui_data, find_leaf(terr_root, tags), sprite_id,
                              Path("sprites") / "terrain" / f"{sprite_id}.png", output_dir,
                              recolour=_apply_dissolve_mask if dissolve else None, anchored=False)
        if entry is None:
            return ""
        all_entries.append(entry)
        return sprite_id

    for culture, spec in _CULTURES.items():
        page_sprite_ids: list[str] = [""]  # index 0 unused
        for index in range(1, 14):
            tag = spec["pages"].get(index)
            page_sprite_ids.append(
                export([tag], f"terrain.{culture}.page{index:02d}") if tag is not None else "")

        tran_tag = spec.get("tran", "")
        tran_sprite_id = (export([tran_tag], f"terrain.{culture}.tran", dissolve=True)
                          if tran_tag else "")

        # Network atlases (trail1/trail2/canal/rail) per-culture.
        net_subtags = _NETWORK_ATLAS_SUBTAGS.get(culture, {})
        network_sprite_ids: dict[str, str] = {}
        for net_key, dir_tag in (("trail1", "trai"), ("trail2", "trai"),
                                  ("canal", "cana"), ("rail", "rail")):
            subtag = net_subtags.get(net_key)
            network_sprite_ids[net_key] = (
                export([dir_tag, subtag], f"terrain.{culture}.{net_key}", dissolve=True)
                if subtag else "")

        cultures_json[culture] = {
            "pages": page_sprite_ids,
            "tran": tran_sprite_id,
            "hidd": _HIDD_SPRITE_ID,
            "trail1": network_sprite_ids.get("trail1", ""),
            "trail2": network_sprite_ids.get("trail2", ""),
            "canal": network_sprite_ids.get("canal", ""),
            "rail": network_sprite_ids.get("rail", ""),
        }

    # Shared sprites: shore overlays, map-edge skirt, starfield background.
    for tag, sprite_id in _SHORE_ATLAS_TAGS.items():
        export([tag], sprite_id, dissolve=True)
    export([_EDGE_TEXTURE_TAG], _EDGE_SPRITE_ID)
    export([_HIDD_TEXTURE_TAG], _HIDD_SPRITE_ID)

    # Populate alias entries so C++ can do a direct lookup by any regi.cult value.
    # Aliases share the base palette's sprite IDs (no extra PNGs needed).
    for alias, base in _CULTURE_TO_BASE.items():
        if alias not in cultures_json and base in cultures_json:
            cultures_json[alias] = cultures_json[base]

    write_json(output_dir / _TERRAIN_TEXTURES_TABLE_PATH, {"cultures": cultures_json})

    return all_entries


def extract_marker_sprites(
    m_ui_data: bytes,
    m_ui_root: DirNode,
    output_dir: Path,
) -> list[SpriteEntry]:
    """Extracts `cons/endp/rot0/terr` from `m_ui,u.{}`, the marker that
    stands on every placed pathway point."""
    node = find_dir(m_ui_root, "cons", "endp", "rot0")
    if node is None:
        return []
    # `rot0` also has a same-named directory; the image is the a6g leaf.
    leaf = next((c for c in node.children
                 if c.tag == "terr" and c.flag == _BRIDGE_SPRITE_FLAG), None)
    entry = export_sprite(m_ui_data, leaf, "ui.m_ui.cons.endp",
                          Path("sprites") / "ui" / "ui.m_ui.cons.endp.png", output_dir)
    return [entry] if entry is not None else []


def extract_bridge_sprites(
    m_ui_data: bytes,
    m_ui_root: DirNode,
    output_dir: Path,
) -> list[SpriteEntry]:
    """Extracts the road/trail (`terr/brid`) and rail (`terr/rbrd`) bridge
    deck sprite sets from `m_ui,u.{}`.

    Writes one PNG per variant under `<output_dir>/sprites/terrain/` (ids
    `terrain.brid.<variant>` / `terrain.rbrd.<variant>`, variant in decimal)
    and a variant->sprite-id lookup table to
    `<output_dir>/tables/bridges.json`:

        {"sets": {"brid": {"<variant>": "terrain.brid.<variant>", ...},
                  "rbrd": {"<variant>": "terrain.rbrd.<variant>", ...}}}

    The game selects a deck sprite by (network is rail? -> rbrd : brid) and
    the variant id computed from a bridge tile's connectivity mask.
    Sprite anchor offsets (leaf off_x/off_y) ride along in each SpriteEntry.
    Returns the SpriteEntry list for the manifest.
    """
    terr_root = find_dir(m_ui_root, "terr")
    if terr_root is None:
        return []

    all_entries: list[SpriteEntry] = []
    sets_json: dict[str, dict[str, str]] = {}

    for setname in _BRIDGE_SETS:
        set_dir = find_dir(terr_root, setname)
        if set_dir is None:
            continue

        variants: dict[str, str] = {}
        for child in set_dir.children:
            if child.kind != "leaf" or child.flag != _BRIDGE_SPRITE_FLAG:
                continue
            tag_bytes = child.tag.encode("latin1", "replace")
            if len(tag_bytes) != 4:
                continue
            variant = struct.unpack("<I", tag_bytes[::-1])[0]
            if not (0 <= variant <= _BRIDGE_MAX_VARIANT):
                continue

            sprite_id = f"terrain.{setname}.{variant}"
            entry = export_sprite(m_ui_data, child, sprite_id,
                                  Path("sprites") / "terrain" / f"{sprite_id}.png", output_dir)
            if entry is None:
                continue
            all_entries.append(entry)
            variants[str(variant)] = sprite_id

        sets_json[setname] = variants

    table_path = output_dir / _BRIDGES_TABLE_PATH
    table_path.parent.mkdir(parents=True, exist_ok=True)
    write_json(table_path, {"sets": sets_json})

    return all_entries
