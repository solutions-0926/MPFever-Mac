using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace MPFever.Tests
{
    /// <summary>What a launcher writes for the other players or the game's Lua, from the same input: "name = text" lines, which
    /// have to be the same on every system and in every language (compared by tests/test_cross_launcher.py). The lines
    /// "value name = ..." may be written differently, only their number counts (17 digits, or the shortest text).</summary>
    static class Facts
    {
        static void P(string name, object v) => Console.Out.Write(name + " = " + Convert.ToString(v, CultureInfo.InvariantCulture).Replace("\\", "\\\\").Replace("\r", "\\r").Replace("\n", "\\n") + "\n");
        internal static string Sha(byte[] b) { using (var h = SHA256.Create()) return BitConverter.ToString(h.ComputeHash(b)).Replace("-", ""); }

        public static readonly double[] Doubles =
        {
            0, 1, -1, 0.1, 0.5, 0.1 + 0.2, 1.0 / 3, 2.0 / 3, 1e15, 1e16, 123456789012345678, 1e21, 1e-5, 1.5e-7, 1234.5678, -0.000123, Math.PI, Math.E, 5e-324, double.MaxValue,
            9007199254740993, 4503599627370497.5, 0.84551240822557006, 2.2250738585072014E-308, 100000, 16777217, 3.0000000000000004,
        };

        public static void Print(string dir)
        {
            Console.OutputEncoding = new UTF8Encoding(false);
            P("culture", CultureInfo.CurrentCulture.Name + " " + 1.5.ToString());
            P("version", MainForm.Version);

            // the mods: their fingerprint, their kind, whether they are one player's alone
            foreach (var d in Directory.GetDirectories(dir).OrderBy(x => x, StringComparer.Ordinal))
            {
                var id = Path.GetFileName(d);
                P("fingerprint " + id, Mods.Fingerprint(d));
                P("fingerprint of " + id + "/", Mods.Fingerprint(d + "/") == Mods.Fingerprint(d));
                P("kind " + id, Mods.Kind(d));
                P("personal " + id, Mods.Personal(d) == "");
                P("world " + id, Mods.WorldResources(d) != "");
                P("api " + id, Mods.UsesApi(d));
            }

            // numbers, texts
            for (int i = 0; i < Doubles.Length; i++)
            {
                var s = LuaLit.Show(Doubles[i]);
                P("value show " + i, s);
                P("back " + i, LuaLit.Parse(s) is double x && x.Equals(Doubles[i]) && s.All(c => c < 128) && s.IndexOf(',') < 0);
            }
            P("table", LuaLit.Show(LuaLit.Parse("{[\"b\"]=2,[\"a\"]=1,[\"B\"]=0,[\"_\"]=\"\u00e9\",[\"a-b\"]=4,[\"ab\"]=5,[\"\u00e4\"]=6,[3]=true,[10]={[1]=false},[2]=nil}")));
            P("quote", LuaLit.Quote("a\"b\\c\nd\r\t\0 \u00e9\u4e2d\ud83d\ude82\u00ad\u200d end"));
            P("message", Msg.Make("act", "J\u00fcrgen#2", "{[\"x\"]=" + LuaLit.Quote("\u017b\u00f3\u0142\u0107") + "}"));
            P("binary", Msg.MakeBinary("resync_bin", "Host", "[\"id\"]=" + 1234567 + ",[\"i\"]=" + 0, new byte[2048], 0, 1500));
            P("ack", SessionLink.AckMsg(1234567890123));

            // the options, sorted and written
            P("options", GameOpts.Canon("tenders=1; public=1;public.max=6;join_bans=1;Market=1;ai=1;unknown_one=3;b-c=1;bc=2;b_c=3"));
            foreach (var c in new[] { "en", "de", "fr", "pl", "ja" }) { L.Set(c); P("mod texts " + c, Sha(Encoding.UTF8.GetBytes(L.ModTable()))); P("options texts " + c, Sha(Encoding.UTF8.GetBytes(Options.InfoFile()))); }
            L.Set("en");
            P("settings", Options.ModFile());
            P("session settings", Options.SessionPayload());
            P("host state", HostRules.Payload("2500000", "12", "0", "1", "3:1:2", "market=1", 15, "\u00c9t\u00e9", new[] { "J\u00fcrgen", "Zo\u00eb" }));
            P("dlcs", Mods.SaveDlcs("b_dlc|B|DLC;;a-dlc|A|DLC;;abc|C|DLC;;a_dlc|D|DLC;;Z|Z|DLC", true));
            P("password key", JoinPasswords.Key("Example.ORG", 28090) + " " + JoinPasswords.Key("[2A02::1]:28091", 28090));
            var cfg = new ServerConfig();
            foreach (var kv in new[] { "world=W\u00f6rld", "max-players=6", "motd=Hallo \u4e16\u754c", "speed-vote=true", "password=p;w" }) { int i = kv.IndexOf('='); P("server " + kv, cfg.Set(kv.Substring(0, i), kv.Substring(i + 1))); }
            P("server file", Sha(Encoding.UTF8.GetBytes(cfg.Text())));

            // the savegame's own packing
            var raw = World(1);
            var ms = new MemoryStream();
            Zstd.WriteRawFrame(ms, raw);
            P("raw frame", Sha(ms.ToArray()));
            P("raw frame back", Sha(Zstd.Decompress(ms.ToArray())) == Sha(raw));
            P("xxh64", Zstd.XXH64(raw, 0, raw.Length).ToString("x16"));
            foreach (var bad in new[] { "St\u00f6r\u00adung", "ISTANBUL-I\u0130\u0131i", "a\u0301b" }) P("lower " + bad, "x" + bad.ToLowerInvariant());
        }

        /// <summary>A savegame's content, made up: blocks that repeat, numbers that move, noise. n: the world a little later.</summary>
        internal static byte[] World(int n)
        {
            var b = new MemoryStream();
            var w = new BinaryWriter(b);
            uint x = 2463534242;
            for (int i = 0; i < 60000; i++)
            {
                x ^= x << 13; x ^= x >> 17; x ^= x << 5;
                w.Write(i); w.Write(x); w.Write((double)(i % 97) * (i % 11 == 0 ? n : 1)); w.Write((byte)(i % 7));
                if (n > 1 && i % 5000 == 77) w.Write(Encoding.UTF8.GetBytes("new thing " + n + " " + i));
                if (n > 1 && i % 9000 == 5) i += 40;
            }
            w.Flush();
            return b.ToArray();
        }

        public static void DeltaMake(string file)
        {
            File.WriteAllBytes(file, SaveDelta.Make(World(1), World(2)));
            var big = Msg.Make("act", "A", "{[\"t\"]=" + LuaLit.Quote(string.Concat(Enumerable.Repeat("Stra\u00dfe \u4e2d ", 6000))) + "}");
            File.WriteAllBytes(file + ".z", big.Zipped());
            using (var f = File.Create(file + ".sav")) Zstd.WriteRawFrame(f, World(2));
        }
        public static int DeltaApply(string file, string who)
        {
            Shared.Check(SaveDelta.Apply(World(1), File.ReadAllBytes(file)).SequenceEqual(World(2)), who + ": the differences of a savegame give the savegame (" + new FileInfo(file).Length + " bytes for " + World(2).Length + ")");
            Shared.Check(Zstd.ReadSaveRaw(file + ".sav").SequenceEqual(World(2)), who + ": a savegame written uncompressed is read back");
            var z = File.ReadAllBytes(file + ".z");
            var m = Msg.Unzip(new Msg { Kind = Msg.ZipKind, From = "A", Payload = "{[\"k\"]=\"act\",[\"len\"]=" + z.Length + "}", Data = z });
            Shared.Check(m.Kind == "act" && m.Payload == "{[\"t\"]=" + LuaLit.Quote(string.Concat(Enumerable.Repeat("Stra\u00dfe \u4e2d ", 6000))) + "}", who + ": a big message, deflated, is the same text again");
            return Shared.bad == 0 ? 0 : 1;
        }
    }
}
