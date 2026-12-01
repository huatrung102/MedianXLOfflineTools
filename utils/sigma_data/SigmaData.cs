#:package War3Net.IO.Mpq@6.0.3
#nullable disable
// Generates the item editor data of Median XL Offline Tools from an installed Median XL Sigma game.
// The game is only read. See README.md in this folder.
// Usage: dotnet run SigmaData.cs [<game folder>]   (default: D:\Games\Diablo II\median-xl)
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text;
using War3Net.IO.Mpq;

string gameDir = args.Length > 0 ? args[0] : @"D:\Games\Diablo II\median-xl";
string scriptDir = Paths.ScriptDir();
string repoDir = Path.GetFullPath(Path.Combine(scriptDir, "..", ".."));
string dataDir = Path.Combine(repoDir, "resources", "data");
string tsvDir = Path.Combine(scriptDir, "generated");
Directory.CreateDirectory(tsvDir);

Dat.SelfTest(Path.Combine(dataDir, "en", "props.dat"));

// --- read the game's tables
var files = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
string[] wanted =
{
    @"data\global\excel\itemtypes.bin", @"data\global\excel\weapons.bin", @"data\global\excel\armor.bin", @"data\global\excel\misc.bin",
    @"data\global\excel\properties.bin", @"data\global\excel\setitems.bin", @"data\global\excel\runes.bin", @"data\global\excel\automagic.bin",
    @"data\global\excel\uniqueitems.bin", @"data\global\excel\magicprefix.bin", @"data\global\excel\magicsuffix.bin", @"data\global\excel\qualityitems.bin",
    @"data\global\excel\rareprefix.bin", @"data\global\excel\raresuffix.bin",
    @"data\global\excel\skills.bin", @"data\global\excel\skilldesc.bin", @"data\global\excel\states.bin", @"data\global\excel\missiles.bin",
    @"data\global\themes\classic_sigma\game\skills\icons-shared.dc6",
    @"data\local\lng\eng\string.tbl", @"data\local\lng\eng\expansionstring.tbl", @"data\local\lng\eng\patchstring.tbl", "version.mxl",
};
foreach (string archivePath in Directory.GetFiles(gameDir, "medianxl-*.mpq"))
{
    using MpqArchive archive = MpqArchive.Open(archivePath, true);
    foreach (string name in wanted)
        if (!files.ContainsKey(name) && archive.TryOpenFile(name, out MpqStream stream))
            using (stream)
            {
                using var ms = new MemoryStream();
                stream.CopyTo(ms);
                files[name] = ms.ToArray();
            }
}
foreach (string name in wanted)
    if (!files.ContainsKey(name))
        throw new FileNotFoundException("not found in the game archives: " + name);
// the palette of the skill icons is the game's own (Median XL doesn't replace it)
const string PalettePath = @"data\global\palette\ACT1\pal.dat";
using (MpqArchive archive = MpqArchive.Open(Path.Combine(gameDir, "d2data.mpq"), true))
using (MpqStream stream = archive.OpenFile(PalettePath))
using (var ms = new MemoryStream())
{
    stream.CopyTo(ms);
    files[PalettePath] = ms.ToArray();
}
string version = Encoding.ASCII.GetString(files["version.mxl"]).Trim();
Console.WriteLine($"Median XL version {version} in {gameDir}");

var bin = new Func<string, byte[]>(table => files[$@"data\global\excel\{table}.bin"]);
// record sizes used below; a different size means the layout changed and the offsets are wrong
var recordSizes = new Dictionary<string, int> { ["itemtypes"] = 228, ["weapons"] = 424, ["armor"] = 424, ["misc"] = 424, ["properties"] = 46, ["setitems"] = 440, ["runes"] = 384,
                                                ["automagic"] = 144, ["magicprefix"] = 144, ["magicsuffix"] = 144, ["uniqueitems"] = 332, ["qualityitems"] = 112,
                                                ["rareprefix"] = 72, ["raresuffix"] = 72, ["skills"] = 572, ["skilldesc"] = 288, ["states"] = 60, ["missiles"] = 420 };
foreach (var (table, size) in recordSizes)
{
    byte[] b = bin(table);
    if (b.Length != 4 + Bin.Count(b) * size)
        throw new InvalidDataException($"{table}.bin: {b.Length} bytes is not 4 + {Bin.Count(b)} x {size}, the record layout has changed");
}

// item types (D2ItemTypesTxt, 228 bytes)
byte[] itb = bin("itemtypes");
var itemTypes = new List<(string code, int throwable, int maxSock1, int maxSock25, int maxSock40, int varInvGfx)>();
for (int r = 0; r < Bin.Count(itb); ++r)
{
    int s = 4 + r * 228;
    itemTypes.Add((Bin.Code(itb, s), itb[s + 0x10], itb[s + 0x1A], itb[s + 0x1B], itb[s + 0x1C], itb[s + 0x23]));
}
string TypeCode(int index) => index > 0 && index < itemTypes.Count && itemTypes[index].code.Length > 0 ? itemTypes[index].code : null;

// base items (D2ItemsTxt, 424 bytes); weapons, armor and misc form the global item index in this order
var itemCodes = new List<string>();
var bases = new StringBuilder("#code\tgemsockets\tmaxsock1\tmaxsock25\tmaxsock40\tminac\tmaxac\tdurability\tnodurability\tmaxstack\tlevel\tlevelreq\tvarinvgfx\tthrowable\tautoprefix\tcompactsave\tquest\n");
int baseCount = 0;
foreach (string table in new[] { "weapons", "armor", "misc" })
{
    byte[] b = bin(table);
    for (int r = 0; r < Bin.Count(b); ++r)
    {
        int s = 4 + r * 424;
        string code = Bin.Code(b, s + 0x80);
        itemCodes.Add(code);
        if (code.Length == 0)
            continue;
        int type1 = BitConverter.ToInt16(b, s + 0x11E);
        var t = type1 > 0 && type1 < itemTypes.Count ? itemTypes[type1] : (code: "", throwable: 0, maxSock1: 0, maxSock25: 0, maxSock40: 0, varInvGfx: 0);
        bases.Append(string.Join("\t", code, b[s + 0x138], t.maxSock1, t.maxSock25, t.maxSock40, BitConverter.ToInt32(b, s + 0xCC), BitConverter.ToInt32(b, s + 0xD0),
            b[s + 0x112], b[s + 0x113], BitConverter.ToUInt32(b, s + 0xE8), b[s + 0xFD], b[s + 0x13F], t.varInvGfx, t.throwable, BitConverter.ToUInt16(b, s + 0xF8),
            b[s + 0x143], b[s + 0x12A])).Append('\n'); // compactsave: saved as a simple item without properties (gems, runes, potions...); quest: quest id, 255 for Sigma's special items
        ++baseCount;
    }
}
string ItemCode(int index) => index >= 0 && index < itemCodes.Count ? itemCodes[index] : null;

// properties.txt (D2PropertiesTxt, 46 bytes): up to 7 functions per property
byte[] prb = bin("properties");
var props = new StringBuilder("#index\t" + string.Join("\t", Enumerable.Range(1, 7).Select(i => $"func{i}\tstat{i}\tval{i}\tset{i}")) + "\n");
var propFuncs = new List<int[]>();
for (int r = 0; r < Bin.Count(prb); ++r)
{
    int s = 4 + r * 46;
    var cols = new List<string> { r.ToString(CultureInfo.InvariantCulture) };
    int[] funcs = new int[7];
    for (int i = 0; i < 7; ++i)
    {
        funcs[i] = prb[s + 0x18 + i];
        if (funcs[i] == 0)
            break;
        cols.Add(funcs[i].ToString(CultureInfo.InvariantCulture));
        cols.Add(BitConverter.ToInt16(prb, s + 0x20 + 2 * i).ToString(CultureInfo.InvariantCulture));
        cols.Add(BitConverter.ToInt16(prb, s + 0x0A + 2 * i).ToString(CultureInfo.InvariantCulture));
        cols.Add(prb[s + 0x02 + i].ToString(CultureInfo.InvariantCulture));
    }
    propFuncs.Add(funcs);
    props.Append(string.Join("\t", cols)).Append('\n');
}

string Slots(byte[] b, int start, int count)
{
    var cols = new List<string>();
    for (int i = 0; i < count; ++i)
    {
        int o = start + 16 * i, prop = BitConverter.ToInt32(b, o);
        if (prop < 0)
            cols.AddRange(new[] { "", "", "", "" });
        else
            cols.AddRange(new[] { prop, BitConverter.ToInt32(b, o + 4), BitConverter.ToInt32(b, o + 8), BitConverter.ToInt32(b, o + 12) }.Select(v => v.ToString(CultureInfo.InvariantCulture)));
    }
    while (cols.Count > 0 && cols[cols.Count - 1].Length == 0)
        cols.RemoveAt(cols.Count - 1);
    return string.Join("\t", cols);
}
string SlotHeader(int count) => string.Join("\t", Enumerable.Range(1, count).Select(i => $"prop{i}\tpar{i}\tmin{i}\tmax{i}"));

// set items (D2SetItemsTxt, 440 bytes): 9 own properties, then 10 partial set bonuses
byte[] sib = bin("setitems");
var sets = new StringBuilder("#index\tcode\tlvl\tlvlreq\taddfunc\t" + SlotHeader(19) + "\n");
for (int r = 0; r < Bin.Count(sib); ++r)
{
    int s = 4 + r * 440;
    sets.Append(string.Join("\t", r, Bin.Code(sib, s + 0x28), BitConverter.ToUInt16(sib, s + 0x30), BitConverter.ToUInt16(sib, s + 0x32), sib[s + 0x87]));
    string slots = Slots(sib, s + 0x88, 19);
    sets.Append(slots.Length > 0 ? "\t" + slots : "").Append('\n');
}

// automagic, magicprefix and magicsuffix (D2MagicAffixTxt, 144 bytes); saved items store the row index + 1 of their own table
StringBuilder MagicAffixes(byte[] b)
{
    var text = new StringBuilder("#index\tgroup\tlevel\tmaxlevel\tspawnable\tfrequency\titypes\tetypes\t" + SlotHeader(3) + "\n");
    for (int r = 0; r < Bin.Count(b); ++r)
    {
        int s = 4 + r * 144;
        var itypes = Enumerable.Range(0, 7).Select(i => TypeCode(BitConverter.ToUInt16(b, s + 0x6A + 2 * i))).Where(c => c != null);
        var etypes = Enumerable.Range(0, 5).Select(i => TypeCode(BitConverter.ToUInt16(b, s + 0x78 + 2 * i))).Where(c => c != null);
        text.Append(string.Join("\t", r, BitConverter.ToUInt32(b, s + 0x5C), BitConverter.ToUInt32(b, s + 0x58), BitConverter.ToUInt32(b, s + 0x60),
            b[s + 0x54], b[s + 0x82], string.Join(",", itypes), string.Join(",", etypes)));
        string slots = Slots(b, s + 0x24, 3);
        text.Append(slots.Length > 0 ? "\t" + slots : "").Append('\n');
    }
    return text;
}
var autoMagic = MagicAffixes(bin("automagic"));
var magicPrefixes = MagicAffixes(bin("magicprefix"));
var magicSuffixes = MagicAffixes(bin("magicsuffix"));

// unique items (D2UniqueItemsTxt, 332 bytes): 12 properties; saved items store the row index
byte[] uqb = bin("uniqueitems");
var uniques = new StringBuilder("#index\tcode\tlvl\tlvlreq\t" + SlotHeader(12) + "\n");
for (int r = 0; r < Bin.Count(uqb); ++r)
{
    int s = 4 + r * 332;
    uniques.Append(string.Join("\t", r, Bin.Code(uqb, s + 0x28), BitConverter.ToUInt16(uqb, s + 0x34), BitConverter.ToUInt16(uqb, s + 0x36)));
    string slots = Slots(uqb, s + 0x8C, 12);
    uniques.Append(slots.Length > 0 ? "\t" + slots : "").Append('\n');
}

// superior item bonuses (D2QualityItemsTxt, 112 bytes): 10 item kind flags, number of mods, 2 properties; saved superior items store the row index
byte[] qib = bin("qualityitems");
var qualityItems = new StringBuilder("#index\tarmor\tweapon\tshield\tscepter\twand\tstaff\tbow\tboots\tgloves\tbelt\tnummods\t" + SlotHeader(2) + "\n");
for (int r = 0; r < Bin.Count(qib); ++r)
{
    int s = 4 + r * 112;
    qualityItems.Append(string.Join("\t", new[] { r.ToString(CultureInfo.InvariantCulture) }.Concat(Enumerable.Range(0, 11).Select(i => qib[s + i].ToString(CultureInfo.InvariantCulture)))));
    string slots = Slots(qib, s + 0x0C, 2);
    qualityItems.Append(slots.Length > 0 ? "\t" + slots : "").Append('\n');
}

// rare names (D2RareAffixTxt, 72 bytes: itypes 7 x u16 0x10, etypes 4 x u16 0x1E, name key 0x26): the game joins both tables, suffixes first,
// and rare, crafted and tempered items save index + 1 in 8 bits each, so prefix ids start after the suffixes (ids above 255 can't be saved)
var rareNames = new StringBuilder("#id\tprefix\tname\titypes\tetypes\n");
int rareId = 0;
foreach (var (table, isPrefix) in new[] { ("raresuffix", 0), ("rareprefix", 1) })
{
    byte[] b = bin(table);
    for (int r = 0; r < Bin.Count(b); ++r)
    {
        int s = 4 + r * 72;
        var itypes = Enumerable.Range(0, 7).Select(i => TypeCode(BitConverter.ToUInt16(b, s + 0x10 + 2 * i))).Where(c => c != null);
        var etypes = Enumerable.Range(0, 4).Select(i => TypeCode(BitConverter.ToUInt16(b, s + 0x1E + 2 * i))).Where(c => c != null);
        rareNames.Append(string.Join("\t", ++rareId, isPrefix, Bin.String(b, s + 0x26, 32), string.Join(",", itypes), string.Join(",", etypes))).Append('\n');
    }
}

// string tables: the runeword id saved in items is the string table index of the runeword name (D2RunesTxt.wStringId)
var tables = new (string file, int offset)[] { ("patchstring", 10000), ("expansionstring", 20000), ("string", 0) }; // lookup order
var tblKeys = tables.Select(t => Tbl.Read(files[$@"data\local\lng\eng\{t.file}.tbl"], t.file)).ToList();

// runewords (D2RunesTxt with 13 properties, 384 bytes)
byte[] rub = bin("runes");
var rws = new StringBuilder("#index\tname\tstringid\tcomplete\titypes\tetypes\trunes\t" + SlotHeader(13) + "\n");
int complete = 0, ambiguous = 0, missing = 0;
var runeCodes = new SortedSet<string>(StringComparer.Ordinal);
for (int r = 0; r < Bin.Count(rub); ++r)
{
    int s = 4 + r * 384;
    string name = Bin.String(rub, s, 64);
    var found = tables.Select((t, i) => tblKeys[i].TryGetValue(name, out int index) ? t.offset + index : -1).Where(v => v >= 0).ToList();
    int stringId = found.Count > 0 ? found[0] : 0;
    if (found.Count > 1) { ++ambiguous; Console.WriteLine($"  runeword {r} '{name}': key in several string tables ({string.Join(", ", found)}), using {stringId}"); }
    if (found.Count == 0 && rub[s + 0x80] != 0) { ++missing; Console.WriteLine($"  runeword {r} '{name}': key not found in the string tables"); }
    var itypes = Enumerable.Range(0, 6).Select(i => TypeCode(BitConverter.ToUInt16(rub, s + 0x86 + 2 * i))).Where(c => c != null);
    var etypes = Enumerable.Range(0, 3).Select(i => TypeCode(BitConverter.ToUInt16(rub, s + 0x92 + 2 * i))).Where(c => c != null);
    var runes = Enumerable.Range(0, 6).Select(i => ItemCode(BitConverter.ToInt32(rub, s + 0x98 + 4 * i))).Where(c => c != null).ToList();
    if (rub[s + 0x80] != 0) { ++complete; foreach (string c in runes) runeCodes.Add(c); }
    rws.Append(string.Join("\t", r, name, stringId, rub[s + 0x80], string.Join(",", itypes), string.Join(",", etypes), string.Join(",", runes)));
    string slots = Slots(rub, s + 0xB0, 13);
    rws.Append(slots.Length > 0 ? "\t" + slots : "").Append('\n');
}
Console.WriteLine($"runewords: {Bin.Count(rub)} records, {complete} complete, string id ambiguous {ambiguous}, missing {missing}");
Console.WriteLine("socketables used by complete runewords: " + string.Join(" ", runeCodes));

// --- skills for the item editor's skill picker
// skills.bin (572 bytes): flags 0x04 (bit 4 passive, 5 aura), class 0x0C, srvmissile 0x46 + a/b/c, aura target state 0x82, summon 0xBC, maxlvl 0x12C,
// reqlevel 0x174, skilldesc 0x194, srcdam 0x1A5, mindam 0x1A8, maxdam 0x1AC, etype 0x1DC, emin 0x1E0, emax 0x1E4, states 0x22A (3 x i16)
// skilldesc.bin (288 bytes): name 0x08, short description 0x0A, icon number 0x16 (Sigma), 17 description line types 0x42, texts a 0x54, texts b 0x76
// states.bin (60 bytes): flags 0x10 (bit 11 curse); missiles.bin (420 bytes): flags 0x04 (bit 1 explosion), sub missiles 0x18 (3 x u16), hit sub missiles 0x24
// (4 x i16), min/max damage 0xB0/0xB4, element 0xE4, element min/max 0xE8/0xEC, srcdamage 0x12D
byte[] skb = bin("skills"), sdb = bin("skilldesc"), stb = bin("states"), msb = bin("missiles");
var tblTexts = tables.Select(t => (t.offset, texts: Tbl.Texts(files[$@"data\local\lng\eng\{t.file}.tbl"]))).ToList();
string Str(int id)
{
    foreach (var (offset, texts) in tblTexts)
        if (id >= offset && id - offset < texts.Length && (offset > 0 || id < 10000))
            return texts[id - offset];
    return "";
}
var keyTexts = new Dictionary<string, string>(StringComparer.Ordinal); // name key to text, looked up like the game: patchstring, expansionstring, string
foreach (var (t, i) in tables.Select((t, i) => (t, i)))
{
    string[] texts = tblTexts[i].texts;
    foreach (var (key, index) in tblKeys[i])
        keyTexts.TryAdd(key, texts[index]);
}
string CleanText(string s) => System.Text.RegularExpressions.Regex.Replace(s ?? "", "\u00FFc.", "").Replace("\r", "").Replace("\n", " ").Replace("\t", " ").Trim();

// which skills the game's items use: properties with function 11 (chance to cast) or 19 (charges) store the skill id as the param
var skillUses = new Dictionary<int, List<string>>();
void CountSkillUses(byte[] b, int recordSize, int slotsOffset, int slots, Func<int, string> name)
{
    for (int r = 0; r < Bin.Count(b); ++r)
        for (int i = 0; i < slots; ++i)
        {
            int o = 4 + r * recordSize + slotsOffset + 16 * i, prop = BitConverter.ToInt32(b, o), par = BitConverter.ToInt32(b, o + 4);
            if (prop < 0 || prop >= propFuncs.Count || par <= 0 || !propFuncs[prop].Any(f => f == 11 || f == 19))
                continue;
            if (!skillUses.TryGetValue(par, out var list))
                skillUses[par] = list = new List<string>();
            list.Add(name?.Invoke(r) ?? "");
        }
}
CountSkillUses(uqb, 332, 0x8C, 12, r => CleanText(keyTexts.GetValueOrDefault(Bin.String(uqb, 4 + r * 332 + 0x02, 32))));
CountSkillUses(sib, 440, 0x88, 19, r => CleanText(keyTexts.GetValueOrDefault(Bin.String(sib, 4 + r * 440 + 0x02, 32))));
CountSkillUses(rub, 384, 0xB0, 13, r => CleanText(keyTexts.GetValueOrDefault(Bin.String(rub, 4 + r * 384, 64))));
foreach (string table in new[] { "magicprefix", "magicsuffix", "automagic" })
    CountSkillUses(bin(table), 144, 0x24, 3, null);

string Element(int eType) => eType switch { 1 or 11 => "fire", 2 => "lightning", 3 => "magic", 4 or 12 => "cold", 5 => "poison", _ => null };
bool StateFlag(int state, int bit) => state > 0 && state < Bin.Count(stb) && (BitConverter.ToUInt64(stb, 4 + state * 60 + 0x10) >> bit & 1) != 0;
void FollowMissile(int missile, HashSet<int> seen, HashSet<string> elements, ref bool damage, ref bool explodes)
{
    if (missile < 0 || missile >= Bin.Count(msb) || seen.Count > 16 || !seen.Add(missile))
        return;
    int m = 4 + missile * 420;
    if ((BitConverter.ToUInt32(msb, m + 0x04) & 2) != 0)
        explodes = true;
    if (BitConverter.ToInt32(msb, m + 0xB0) > 0 || BitConverter.ToInt32(msb, m + 0xB4) > 0 || msb[m + 0x12D] > 0)
    {
        damage = true;
        elements.Add("physical");
    }
    string element = Element(msb[m + 0xE4]);
    if (element != null && (BitConverter.ToInt32(msb, m + 0xE8) > 0 || BitConverter.ToInt32(msb, m + 0xEC) > 0))
    {
        damage = true;
        elements.Add(element);
    }
    var next = Enumerable.Range(0, 3).Select(i => (int)BitConverter.ToUInt16(msb, m + 0x18 + 2 * i)).Concat(Enumerable.Range(0, 4).Select(i => (int)BitConverter.ToInt16(msb, m + 0x24 + 2 * i)));
    foreach (int n in next.ToList())
        if (n != 0xFFFF)
            FollowMissile(n, seen, elements, ref damage, ref explodes);
}

string[] knownKinds = { "spell", "attack", "projectile", "melee spell", "buff", "debuff", "curse", "aura", "summon", "passive", "upgrade", "proficiency", "warp", "trap",
                        "totem", "stance", "morph" };
string Kind(string category) => category switch
{
    "special summon" or "exodia summon" => "summon",
    "corpse totem" => "totem",
    "updgrade" => "upgrade",
    "warp strike" => "warp",
    _ when category.EndsWith("proficiency") || category == "proficiency skill" => "proficiency",
    _ => knownKinds.Contains(category) ? category : null
};
var areaWords = new System.Text.RegularExpressions.Regex(@"\b(novas?|around you|around a target|around the target|all nearby|everything nearby|nearby space|all enemies|in a large area|area|explod\w*|explosions?|blasts?|blasting|bursts?|ring of|rain of|storm of|all directions|cone|radius|shockwaves?|erupt\w*|quake|vortex|cyclone|whirlwind|pentagram)\b");
const string MissingString = "FLYING POLAR BUFFALO ERROR"; // the game's text for a missing string
var elementWords = new (string element, System.Text.RegularExpressions.Regex words)[]
{
    ("fire", new(@"\b(fire|fiery|flame\w*|burn\w*|blaze\w*|inferno|lava|magma|ember\w*|pyro\w*|incinerat\w*)\b")),
    ("cold", new(@"\b(cold|ice|icy|frost\w*|freez\w*|frozen|glacia\w*|chill\w*|blizzard)\b")),
    ("lightning", new(@"\b(lightning|electric\w*|shock\w*|thunder\w*|static|spark\w*|bolts? of lightning)\b")),
    ("poison", new(@"\b(poison\w*|venom\w*|toxic|plague|acid\w*|blight\w*)\b")),
};

var skillInfo = new StringBuilder("#id\tname\tclass\tkinds\telements\taoe\titemskill\ticon\treqlevel\tmaxlevel\titems\texamples\tdescription\n");
int namedSkills = 0, areaSkills = 0, damageSkills = 0, curseSkills = 0, iconMax = 0;
var kindCounts = new SortedDictionary<string, int>();
var elementCounts = new SortedDictionary<string, int>();
for (int id = 0; id < Bin.Count(skb); ++id)
{
    int s = 4 + id * 572, descId = BitConverter.ToUInt16(skb, s + 0x194);
    if (descId <= 0 || descId >= Bin.Count(sdb))
        continue;
    int d = 4 + descId * 288;
    string name = CleanText(Str(BitConverter.ToUInt16(sdb, d + 0x08)));
    if (name.Length == 0)
        continue;
    ++namedSkills;
    int charClass = (sbyte)skb[s + 0x0C], icon = BitConverter.ToUInt16(sdb, d + 0x16);
    iconMax = Math.Max(iconMax, charClass < 0 ? icon : 0);
    uint flags = BitConverter.ToUInt32(skb, s + 0x04);

    // Sigma's category word starts a line of the short description: "spell - casts a wave of exploding firebolts"; other lines are notes like "requires a bow"
    string category = "";
    var descriptionLines = new List<string>();
    foreach (string part in Str(BitConverter.ToUInt16(sdb, d + 0x0A)).Split('\n'))
    {
        string line = CleanText(part);
        if (line.Length == 0 || line.Contains(MissingString))
            continue;
        int dash = line.IndexOf(" - ", StringComparison.Ordinal);
        string kind = dash > 0 && dash < 40 ? Kind(line.Substring(0, dash).Trim().ToLowerInvariant()) : null;
        if (kind != null && category.Length == 0)
        {
            category = kind;
            line = line.Substring(dash + 3).Trim();
        }
        descriptionLines.Add(line);
    }
    string description = string.Join(". ", descriptionLines);
    var kinds = new List<string>();
    if (category.Length > 0)
        kinds.Add(category);
    if ((flags >> 5 & 1) != 0 && !kinds.Contains("aura"))
        kinds.Add("aura");
    bool isCurse = StateFlag(BitConverter.ToInt16(skb, s + 0x82), 11) || Enumerable.Range(0, 3).Any(i => StateFlag(BitConverter.ToInt16(skb, s + 0x22A + 2 * i), 11));
    if (isCurse && !kinds.Contains("curse"))
        kinds.Add("curse");
    if (BitConverter.ToInt16(skb, s + 0xBC) > 0 && !kinds.Contains("summon"))
        kinds.Add("summon");
    if ((flags >> 4 & 1) != 0 && kinds.Count == 0)
        kinds.Add("passive");
    if (kinds.Count == 0)
        kinds.Add("other");
    curseSkills += kinds.Contains("curse") ? 1 : 0;

    // damage and elements: the skill's own damage, its missiles' damage, then the damage lines of its tooltip
    var elements = new HashSet<string>();
    bool damage = false, explodes = false;
    string skillElement = Element(skb[s + 0x1DC]);
    if (skillElement != null && (BitConverter.ToInt32(skb, s + 0x1E0) > 0 || BitConverter.ToInt32(skb, s + 0x1E4) > 0))
    {
        damage = true;
        elements.Add(skillElement);
    }
    if (skb[s + 0x1A5] > 0 || BitConverter.ToInt32(skb, s + 0x1A8) > 0 || BitConverter.ToInt32(skb, s + 0x1AC) > 0)
    {
        damage = true;
        elements.Add("physical");
    }
    var seen = new HashSet<int>();
    foreach (int offset in new[] { 0x46, 0x48, 0x4A, 0x4C })
        FollowMissile(BitConverter.ToInt16(skb, s + offset), seen, elements, ref damage, ref explodes);
    bool hasRadius = false, isItemSkill = false;
    var lineTexts = new List<string>();
    for (int i = 0; i < 17; ++i)
    {
        int type = sdb[d + 0x42 + i];
        if (type == 0)
            continue;
        string textA = CleanText(Str(BitConverter.ToUInt16(sdb, d + 0x54 + 2 * i))), textB = CleanText(Str(BitConverter.ToUInt16(sdb, d + 0x76 + 2 * i)));
        lineTexts.Add(textA + " " + textB);
        if (type == 9 || type == 10 || type == 14 || (type == 4 && textA.Contains("Damage")))
            damage = true; // the game's damage lines
        if (type == 7 && textA.Contains("Weapon Damage"))
        {
            damage = true;
            elements.Add("physical");
        }
        hasRadius = hasRadius || (type == 19 && textA.Contains("Radius")); // type 19 is also used for seek ranges
        isItemSkill = isItemSkill || textA.Contains("item granted skill");
    }
    string words = (name + " " + description).ToLowerInvariant();
    if (damage && elements.Count == 0)
        foreach (var (element, pattern) in elementWords)
            if (pattern.IsMatch(words))
                elements.Add(element);
    // area damage: it does damage and hits an area (a Radius line, an exploding missile, or the description says so); a radius alone can be a buff or a debuff
    bool isArea = damage && (hasRadius || explodes || areaWords.IsMatch(words));
    if (skillUses.ContainsKey(id) && Environment.GetEnvironmentVariable("SIGMA_DATA_AOE") == "1")
        Console.WriteLine($"  aoe check {id} {name}: damage {damage}, radius {hasRadius}, explodes {explodes}, words '{areaWords.Match(words).Value}' -> {isArea}");
    areaSkills += isArea ? 1 : 0;
    damageSkills += damage ? 1 : 0;
    foreach (string k in kinds)
        kindCounts[k] = kindCounts.GetValueOrDefault(k) + 1;
    foreach (string e in elements)
        elementCounts[e] = elementCounts.GetValueOrDefault(e) + 1;

    var uses = skillUses.GetValueOrDefault(id) ?? new List<string>();
    var examples = uses.Where(n => n.Length > 0).Distinct().Take(3);
    string[] elementOrder = { "physical", "fire", "cold", "lightning", "poison", "magic" };
    skillInfo.Append(string.Join("\t", id, name, charClass, string.Join(",", kinds), string.Join(",", elementOrder.Where(elements.Contains)), isArea ? 1 : 0, isItemSkill ? 1 : 0,
        icon, BitConverter.ToInt16(skb, s + 0x174), BitConverter.ToInt16(skb, s + 0x12C), uses.Count, string.Join("; ", examples), description)).Append('\n');
}
Console.WriteLine($"skills: {namedSkills} named, {damageSkills} do damage, {areaSkills} area damage, {curseSkills} curses; kinds: "
                  + string.Join(", ", kindCounts.Select(p => $"{p.Key} {p.Value}")) + "; elements: " + string.Join(", ", elementCounts.Select(p => $"{p.Key} {p.Value}")));

// icons of the skills without a class (Sigma's icons-shared.dc6, one frame per icon) as 48x48 PNG files, black where the icon is transparent
string sharedIconDir = Path.Combine(dataDir, "images", "skills", "shared");
Directory.CreateDirectory(sharedIconDir);
byte[] palette = files[PalettePath];
var iconFrames = Dc6.Frames(files[@"data\global\themes\classic_sigma\game\skills\icons-shared.dc6"]);
if (iconMax >= iconFrames.Count)
    throw new InvalidDataException($"icons-shared.dc6 has {iconFrames.Count} frames, a skill uses frame {iconMax}");
long iconBytes = 0;
for (int f = 0; f < iconFrames.Count; ++f)
{
    var (width, height, pixels) = iconFrames[f];
    byte[] rgb = new byte[width * height * 3];
    for (int i = 0; i < pixels.Length; ++i)
        if (pixels[i] >= 0)
        {
            int index = pixels[i];
            rgb[3 * i] = palette[3 * index + 2];
            rgb[3 * i + 1] = palette[3 * index + 1];
            rgb[3 * i + 2] = palette[3 * index];
        }
    byte[] png = Png.Rgb(width, height, rgb);
    File.WriteAllBytes(Path.Combine(sharedIconDir, f + ".png"), png);
    iconBytes += png.Length;
}
Console.WriteLine($"skill icons: {iconFrames.Count} frames of icons-shared.dc6 written to images/skills/shared ({iconBytes / 1024} KB)");

// --- write
var outputs = new (string name, StringBuilder text)[] { ("itembases", bases), ("txtproperties", props), ("setitemprops", sets), ("runewordprops", rws), ("automagic", autoMagic),
                                                       ("uniqueprops", uniques), ("magicprefix", magicPrefixes), ("magicsuffix", magicSuffixes), ("qualityitems", qualityItems),
                                                       ("rarenames", rareNames), ("skillinfo", skillInfo) };
foreach (var (name, text) in outputs)
{
    byte[] data = new UTF8Encoding(false).GetBytes(text.ToString());
    File.WriteAllBytes(Path.Combine(tsvDir, name + ".tsv"), data);
    Dat.Write(Path.Combine(dataDir, name + ".dat"), data);
    Console.WriteLine($"{name}.dat: {text.ToString().Count(c => c == '\n') - 1} rows");
}
File.WriteAllText(Path.Combine(tsvDir, "version.txt"), version + "\n");
Console.WriteLine($"base items: {baseCount}");

static class Paths
{
    public static string ScriptDir([CallerFilePath] string path = "") => Path.GetDirectoryName(path);
}

static class Bin
{
    public static int Count(byte[] b) => BitConverter.ToInt32(b, 0);
    public static string Code(byte[] b, int offset) => Encoding.Latin1.GetString(b, offset, 4).TrimEnd(' ', '\0');
    public static string String(byte[] b, int offset, int length)
    {
        int end = Array.IndexOf(b, (byte)0, offset, length);
        return Encoding.Latin1.GetString(b, offset, (end < 0 ? offset + length : end) - offset);
    }
}

static class Tbl
{
    // D2 .tbl: 21-byte header, WORD indices[count] (hash node of each string), 17-byte hash nodes, then key and string data
    public static Dictionary<string, int> Read(byte[] b, string name)
    {
        int count = BitConverter.ToUInt16(b, 2), hashSize = BitConverter.ToInt32(b, 4), nodes = 21 + 2 * count, badIndex = 0;
        var keys = new Dictionary<string, int>(StringComparer.Ordinal);
        for (int i = 0; i < count; ++i)
        {
            int node = BitConverter.ToUInt16(b, 21 + 2 * i);
            if (node >= hashSize) throw new InvalidDataException($"{name}.tbl: bad hash node {node}");
            int n = nodes + 17 * node;
            if (BitConverter.ToUInt16(b, n + 1) != i) ++badIndex;
            int keyOffset = BitConverter.ToInt32(b, n + 7), end = Array.IndexOf(b, (byte)0, keyOffset);
            string key = Encoding.Latin1.GetString(b, keyOffset, end - keyOffset);
            keys.TryAdd(key, i);
        }
        Console.WriteLine($"{name}.tbl: {count} strings, {keys.Count} distinct keys, nodes with a different index field: {badIndex}");
        return keys;
    }

    // the text of each string by index; Sigma's tables are UTF-8 (color codes are "ÿc" + a character)
    public static string[] Texts(byte[] b)
    {
        int count = BitConverter.ToUInt16(b, 2), nodes = 21 + 2 * count;
        var texts = new string[count];
        for (int i = 0; i < count; ++i)
        {
            int n = nodes + 17 * BitConverter.ToUInt16(b, 21 + 2 * i), offset = BitConverter.ToInt32(b, n + 11), end = Array.IndexOf(b, (byte)0, offset);
            texts[i] = Encoding.UTF8.GetString(b, offset, end - offset);
        }
        return texts;
    }
}

static class Dc6
{
    // D2's DC6 sprites: header (version, flags, encoding, termination, directions, frames per direction), frame pointers, then per frame
    // (flip, width, height, offset x, offset y, unknown, next block, length) and run-length data: 0x80 ends a line, 0x80 + n skips n pixels, n copies n pixels.
    // Pixels are palette indexes, -1 where nothing is drawn.
    public static List<(int width, int height, int[] pixels)> Frames(byte[] b)
    {
        int frames = BitConverter.ToInt32(b, 16) * BitConverter.ToInt32(b, 20);
        var result = new List<(int, int, int[])>();
        for (int f = 0; f < frames; ++f)
        {
            int p = BitConverter.ToInt32(b, 24 + 4 * f), flip = BitConverter.ToInt32(b, p), width = BitConverter.ToInt32(b, p + 4), height = BitConverter.ToInt32(b, p + 8);
            int length = BitConverter.ToInt32(b, p + 28), x = 0, y = flip != 0 ? 0 : height - 1, i = p + 32, end = i + length;
            int[] pixels = Enumerable.Repeat(-1, width * height).ToArray();
            while (i < end)
            {
                byte c = b[i++];
                if (c == 0x80) { x = 0; y += flip != 0 ? 1 : -1; }
                else if ((c & 0x80) != 0) x += c & 0x7F;
                else
                    for (int k = 0; k < c && i < end; ++k, ++x)
                    {
                        byte index = b[i++];
                        if (x < width && y >= 0 && y < height)
                            pixels[y * width + x] = index;
                    }
            }
            result.Add((width, height, pixels));
        }
        return result;
    }
}

static class Png
{
    // an 8-bit RGB PNG without filters
    public static byte[] Rgb(int width, int height, byte[] rgb)
    {
        var raw = new MemoryStream();
        for (int y = 0; y < height; ++y)
        {
            raw.WriteByte(0);
            raw.Write(rgb, y * width * 3, width * 3);
        }
        var zlib = new MemoryStream();
        using (var z = new ZLibStream(zlib, CompressionLevel.SmallestSize, true))
            raw.WriteTo(z);
        var png = new MemoryStream();
        png.Write(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A });
        byte[] header = new byte[13];
        WriteBigEndian(header, 0, width);
        WriteBigEndian(header, 4, height);
        header[8] = 8; // bit depth
        header[9] = 2; // RGB
        Chunk(png, "IHDR", header);
        Chunk(png, "IDAT", zlib.ToArray());
        Chunk(png, "IEND", Array.Empty<byte>());
        return png.ToArray();
    }

    static void Chunk(Stream s, string type, byte[] data)
    {
        byte[] length = new byte[4], typeBytes = Encoding.ASCII.GetBytes(type), crc = new byte[4];
        WriteBigEndian(length, 0, data.Length);
        WriteBigEndian(crc, 0, (int)Crc32(typeBytes.Concat(data).ToArray()));
        s.Write(length);
        s.Write(typeBytes);
        s.Write(data);
        s.Write(crc);
    }

    static void WriteBigEndian(byte[] b, int offset, int value)
    {
        b[offset] = (byte)(value >> 24); b[offset + 1] = (byte)(value >> 16); b[offset + 2] = (byte)(value >> 8); b[offset + 3] = (byte)value;
    }

    static uint Crc32(byte[] data)
    {
        uint crc = 0xFFFFFFFF;
        foreach (byte v in data)
        {
            crc ^= v;
            for (int k = 0; k < 8; ++k)
                crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320 : crc >> 1;
        }
        return ~crc;
    }
}

static class Dat
{
    static readonly ushort[] Table = { 0x0000, 0x1081, 0x2102, 0x3183, 0x4204, 0x5285, 0x6306, 0x7387, 0x8408, 0x9489, 0xa50a, 0xb58b, 0xc60c, 0xd68d, 0xe70e, 0xf78f };

    // same algorithm as Qt's qChecksum (CRC-16, ISO 3309)
    public static ushort Crc(byte[] data)
    {
        ushort crc = 0xffff;
        foreach (byte value in data)
        {
            int c = value;
            crc = (ushort)(((crc >> 4) & 0x0fff) ^ Table[(crc ^ c) & 15]);
            c >>= 4;
            crc = (ushort)(((crc >> 4) & 0x0fff) ^ Table[(crc ^ c) & 15]);
        }
        return (ushort)(~crc & 0xffff);
    }

    // utils/CompressFiles format: CRC16 of the compressed data and of the original (little endian), then qCompress output
    public static void Write(string path, byte[] data)
    {
        using var zlib = new MemoryStream();
        using (var z = new ZLibStream(zlib, CompressionLevel.SmallestSize, true))
            z.Write(data, 0, data.Length);
        byte[] compressed = new byte[4 + zlib.Length];
        compressed[0] = (byte)(data.Length >> 24); compressed[1] = (byte)(data.Length >> 16); compressed[2] = (byte)(data.Length >> 8); compressed[3] = (byte)data.Length;
        zlib.ToArray().CopyTo(compressed, 4);
        ushort crcCompressed = Crc(compressed), crcOriginal = Crc(data);
        using var f = File.Create(path);
        f.Write(new[] { (byte)crcCompressed, (byte)(crcCompressed >> 8), (byte)crcOriginal, (byte)(crcOriginal >> 8) });
        f.Write(compressed);
    }

    public static byte[] Read(string path)
    {
        byte[] b = File.ReadAllBytes(path);
        byte[] compressed = b.Skip(4).ToArray();
        using var input = new MemoryStream(compressed, 4, compressed.Length - 4);
        using var z = new ZLibStream(input, CompressionMode.Decompress);
        using var output = new MemoryStream();
        z.CopyTo(output);
        byte[] data = output.ToArray();
        if (Crc(compressed) != BitConverter.ToUInt16(b, 0) || Crc(data) != BitConverter.ToUInt16(b, 2))
            throw new InvalidDataException(path + ": CRC mismatch");
        return data;
    }

    public static void SelfTest(string existingDat)
    {
        byte[] data = Read(existingDat); // throws if the CRC algorithm differs from Qt's
        string temp = Path.GetTempFileName();
        try
        {
            Write(temp, data);
            if (!Read(temp).SequenceEqual(data)) throw new InvalidDataException("round trip failed");
        }
        finally { File.Delete(temp); }
        Console.WriteLine($"CRC and format check passed on {Path.GetFileName(existingDat)} ({data.Length} bytes)");
    }
}
