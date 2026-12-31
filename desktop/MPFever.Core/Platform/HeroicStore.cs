using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace MPFever
{
    /// <summary>A copy of the game installed through the Heroic Games Launcher (GOG, Epic): there is no GOG Galaxy nor Epic
    /// launcher for Linux.</summary>
    sealed class HeroicGame
    {
        public string Store, App, Dir, Platform, Prefix, WineBin, WineType, Bottle;
    }

    static class HeroicStore
    {
        internal static IEnumerable<string> ConfigDirs(string home, bool mac)
        {
            if (mac) { yield return Path.Combine(home, "Library", "Application Support", "heroic"); yield break; }
            yield return Path.Combine(home, ".config", "heroic");
            yield return Path.Combine(home, ".var", "app", "com.heroicgameslauncher.hgl", "config", "heroic");
        }

        public static List<HeroicGame> Games() => Games(Shell.Home, Shell.IsMac);

        /// <summary>Its installed games whose folder holds Transport Fever 3.</summary>
        internal static List<HeroicGame> Games(string home, bool mac)
        {
            var res = new List<HeroicGame>();
            foreach (var cfg in ConfigDirs(home, mac))
            {
                try
                {
                    var gog = Path.Combine(cfg, "gog_store", "installed.json");
                    if (File.Exists(gog) && Json.Parse(File.ReadAllText(gog)) is Dictionary<string, object> g && g.TryGetValue("installed", out var l) && l is List<object> list)
                        foreach (var o in list.OfType<Dictionary<string, object>>()) Add(res, cfg, "GOG", Str(o, "appName"), o);
                }
                catch (Exception e) { Log.W("heroic (GOG): " + e.Message); }
                foreach (var leg in new[] { Path.Combine(cfg, "legendaryConfig", "legendary", "installed.json"), Path.Combine(home, ".config", "legendary", "installed.json") })
                    try
                    {
                        if (File.Exists(leg) && Json.Parse(File.ReadAllText(leg)) is Dictionary<string, object> e)
                            foreach (var kv in e) if (kv.Value is Dictionary<string, object> o) Add(res, cfg, "Epic", kv.Key, o);
                    }
                    catch (Exception e) { Log.W("heroic (Epic): " + e.Message); }
            }
            return res;
        }

        static string Str(Dictionary<string, object> d, string k) => d != null && d.TryGetValue(k, out var v) ? v as string ?? "" : "";

        static void Add(List<HeroicGame> res, string cfg, string store, string app, Dictionary<string, object> o)
        {
            var dir = Str(o, "install_path");
            if (app == "" || !GameInstall.IsGameDir(dir) || res.Any(x => x.Dir == dir)) return;
            var g = new HeroicGame { Store = store, App = app, Dir = dir.TrimEnd('/'), Platform = Str(o, "platform") };
            try
            {
                var f = Path.Combine(cfg, "GamesConfig", app + ".json");
                if (File.Exists(f) && Json.Parse(File.ReadAllText(f)) is Dictionary<string, object> all && all.TryGetValue(app, out var so) && so is Dictionary<string, object> s)
                {
                    g.Prefix = Str(s, "winePrefix");
                    g.Bottle = Str(s, "wineCrossoverBottle");
                    if (s.TryGetValue("wineVersion", out var wv) && wv is Dictionary<string, object> w) { g.WineBin = Str(w, "bin"); g.WineType = Str(w, "type"); }
                }
            }
            catch (Exception e) { Log.W("heroic (" + app + "): " + e.Message); }
            res.Add(g);
        }

        public static HeroicGame Of(string gameDir)
        {
            var d = (gameDir ?? "").TrimEnd('/');
            return d == "" ? null : Games().FirstOrDefault(g => g.Dir == d);
        }
    }
}
