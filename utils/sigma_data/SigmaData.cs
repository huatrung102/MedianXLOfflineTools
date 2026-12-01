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
string version = Encoding.ASCII.GetString(files["version.mxl"]).Trim();
Console.WriteLine($"Median XL version {version} in {gameDir}");

var bin = new Func<string, byte[]>(table => files[$@"data\global\excel\{table}.bin"]);
// record sizes used below; a different size means the layout changed and the offsets are wrong
var recordSizes = new Dictionary<string, int> { ["itemtypes"] = 228, ["weapons"] = 424, ["armor"] = 424, ["misc"] = 424, ["properties"] = 46, ["setitems"] = 440, ["runes"] = 384,
                                                ["automagic"] = 144, ["magicprefix"] = 144, ["magicsuffix"] = 144, ["uniqueitems"] = 332, ["qualityitems"] = 112,
                                                ["rareprefix"] = 72, ["raresuffix"] = 72 };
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

// --- write
var outputs = new (string name, StringBuilder text)[] { ("itembases", bases), ("txtproperties", props), ("setitemprops", sets), ("runewordprops", rws), ("automagic", autoMagic),
                                                       ("uniqueprops", uniques), ("magicprefix", magicPrefixes), ("magicsuffix", magicSuffixes), ("qualityitems", qualityItems),
                                                       ("rarenames", rareNames) };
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
