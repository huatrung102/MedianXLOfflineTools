# Sigma data for the item editor

`SigmaData.cs` reads the compiled tables of an installed Median XL Sigma game and writes the data that the item editor needs. The game files are only read.

The repo's txt sources (`utils/txt_parser/txt`) are from Sigma 1.8, so this data cannot come from `txtparser.pl`.

## Requirements
- .NET SDK 10 or later (`dotnet run` of a single file; the NuGet package War3Net.IO.Mpq is downloaded on the first run).
- An installed game. The default folder is `D:\Games\Diablo II\median-xl`; pass another folder as the first argument.

## Run
```
cd utils/sigma_data
dotnet run SigmaData.cs [<game folder>]
```

## Input
From the `medianxl-*.mpq` archives: `data\global\excel\itemtypes.bin, weapons.bin, armor.bin, misc.bin, properties.bin, setitems.bin, runes.bin, automagic.bin, uniqueitems.bin, magicprefix.bin, magicsuffix.bin, qualityitems.bin`, the English `.tbl` string tables, and `version.mxl`. The script stops if a table's size doesn't match the record size it expects.

## Output
Compressed in the `utils/CompressFiles` format into `resources/data`, and as plain TSV into `generated/` for review:

| File | Rows | Content |
|---|---|---|
| itembases.dat | base items | code, gemsockets, MaxSock1/25/40 of the item's first type, minac, maxac, durability, nodurability, maxstack, level, levelreq, varinvgfx of the first type, throwable, auto prefix group, compactsave (1: saved as a simple item), quest (quest id, 255 for Sigma's special items) |
| automagic.dat | automagic.txt rows | index (saved items store index + 1), group, level, maxlevel, spawnable, frequency, allowed types, excluded types, 3 slots of prop, par, min, max |
| txtproperties.dat | properties.txt rows | index, then up to 7 groups of func, stat, val, set |
| setitemprops.dat | set items | index (= set item id in saves), base code, lvl, lvlreq, add func, 19 slots of prop, par, min, max (9 own properties, then 10 partial bonuses) |
| runewordprops.dat | runewords | index, name key, string id (the value saved in runeword items), complete, allowed types, excluded types, runes, 13 slots of prop, par, min, max |
| uniqueprops.dat | unique items | index (= unique id in saves), base code, lvl, lvlreq, 12 slots of prop, par, min, max |
| magicprefix.dat, magicsuffix.dat | magic affixes | same columns as automagic.dat; saved magic, rare and crafted items store index + 1 |
| rarenames.dat | rare name words | id (saved in rare, crafted and tempered items; the game joins raresuffix then rareprefix, id = index + 1, only ids up to 255 fit), prefix (1 for the first word), name key, allowed types, excluded types |
| qualityitems.dat | superior bonuses | index (saved in superior items), 10 item kind flags (armor, weapon, shield, scepter, wand, staff, bow, boots, gloves, belt), number of mods, 2 slots of prop, par, min, max |

The last four are used only to show the roll ranges of an item's properties. `prop` in the slots is a row of txtproperties.dat. Record layouts are described in the notes (`e:\GIT Diablo\notes\05-game-data-and-reuse.md`).
