using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace MPFever
{
    /// <summary>macOS: the Windows game inside CrossOver's or Whisky's bottles, or a plain Wine prefix, with the Windows Steam in the
    /// same bottle. The places and the variables are those of the start script of this repository's branch mac-wine-support.</summary>
    static class Bottles
    {
        internal const string WhiskyBottles = "Library/Containers/com.isaacmarovitz.Whisky/Bottles";
        internal const string CrossOverBottles = "Library/Application Support/CrossOver/Bottles";

        static IEnumerable<string> In(string dir) { try { return Directory.Exists(dir) ? Directory.GetDirectories(dir) : new string[0]; } catch { return new string[0]; } }

        /// <summary>Every prefix of that home folder.</summary>
        public static IEnumerable<string> Prefixes(string home) =>
            In(Path.Combine(home, CrossOverBottles)).Concat(In(Path.Combine(home, WhiskyBottles)))
                .Concat(new[] { Path.Combine(home, ".wine") }).Concat(In(Path.Combine(home, ".local", "share", "wineprefixes")))
                .Where(p => Directory.Exists(Path.Combine(p, "drive_c")));

        static readonly string[] steamDirs = { "Program Files (x86)/Steam", "Program Files/Steam", "Steam" };

        /// <summary>The Windows Steam of a prefix, or null.</summary>
        public static string SteamIn(string prefix) =>
            prefix == null ? null : steamDirs.Select(s => Path.Combine(prefix, "drive_c", s)).FirstOrDefault(s => File.Exists(Path.Combine(s, "steam.exe")));

        /// <summary>The Windows game's folders in the bottles: Steam's libraries, then the usual folders.</summary>
        public static IEnumerable<string> GameDirs(string home)
        {
            foreach (var p in Prefixes(home))
            {
                var steam = SteamIn(p);
                var at = new List<string>();
                if (steam != null) at.AddRange(Libraries(steam, new WinePrefix(p)).Select(l => Path.Combine(l, "steamapps", "common", "Transport Fever 3")));
                foreach (var d in new[] { "SteamLibrary/steamapps/common", "GOG Games", "Games", "Program Files/Epic Games" }) at.Add(Path.Combine(p, "drive_c", d, "Transport Fever 3"));
                foreach (var d in at) if (File.Exists(Path.Combine(d, GameFiles.WindowsExe))) yield return d;
            }
        }

        /// <summary>The libraries of a Steam in a prefix, as paths of this system.</summary>
        internal static IEnumerable<string> Libraries(string steam, WinePrefix prefix)
        {
            yield return steam;
            var list = Vdf.Load(Path.Combine(steam, "steamapps", "libraryfolders.vdf")).Node("libraryfolders");
            if (list == null) yield break;
            foreach (var n in list.Nodes)
            {
                var d = prefix.ToHost(n.Value.Value("path"));
                if (d != null && Directory.Exists(d)) yield return d;
            }
        }

        /// <summary>The Steam of the bottle the game in use is in (its savegames, mods and account), or null: not a bottle.</summary>
        public static string SteamOf(string chosen, string home)
        {
            if (GameFiles.Is(chosen)) return SteamIn(GameRuntime.PrefixAround(chosen));
            var g = GameDirs(home).FirstOrDefault();
            return g == null ? null : SteamIn(GameRuntime.PrefixAround(g));
        }

        /// <summary>The Wine program for a prefix that is not CrossOver's, or null.</summary>
        public static string WineFor(string prefix, string home)
        {
            var c = new List<string>();
            if (prefix != null && prefix.Contains("/" + WhiskyBottles + "/")) c.Add(Path.Combine(home, "Library/Application Support/com.isaacmarovitz.Whisky/Libraries/Wine/bin/wine64"));
            foreach (var app in new[] { "Wine Stable", "Wine Staging", "Wine Devel", "Wine Crossover" })
                foreach (var b in new[] { "wine64", "wine" }) c.Add("/Applications/" + app + ".app/Contents/Resources/wine/bin/" + b);
            foreach (var d in new[] { "/opt/homebrew/bin/", "/usr/local/bin/" }) foreach (var b in new[] { "wine64", "wine" }) c.Add(d + b);
            return c.FirstOrDefault(File.Exists);
        }

        /// <summary>What the game needs of Wine on a Mac: Rosetta offers AVX only when asked (macOS 15), Whisky's faster waits.</summary>
        public static void Variables(IDictionary<string, string> env, string prefix)
        {
            if (Environment.GetEnvironmentVariable("ROSETTA_ADVERTISE_AVX") == null) env["ROSETTA_ADVERTISE_AVX"] = "1";
            if (prefix != null && prefix.Contains("/" + WhiskyBottles + "/")) env["WINEMSYNC"] = "1";
        }

        static bool SteamRuns()
        {
            try
            {
                var psi = new ProcessStartInfo("/bin/ps") { RedirectStandardOutput = true, UseShellExecute = false };
                foreach (var a in new[] { "-axo", "command=" }) psi.ArgumentList.Add(a);
                using (var p = Process.Start(psi))
                {
                    var t = p.StandardOutput.ReadToEnd();
                    p.WaitForExit(5000);
                    return t.Split('\n').Any(l => l.IndexOf("steam.exe", StringComparison.OrdinalIgnoreCase) >= 0);
                }
            }
            catch { return true; }
        }

        /// <summary>The Windows game needs the Windows Steam running in its bottle, not the Mac's: started when it is not.</summary>
        public static void StartSteam(GameRuntime r)
        {
            if (!Shell.IsMac || r?.Prefix == null || !r.WindowsGame || (r.Kind != "wine" && r.Kind != "crossover")) return;
            var steam = SteamIn(r.Prefix.Dir);
            if (steam == null || SteamRuns()) return;
            try
            {
                var psi = new ProcessStartInfo(r.Program) { UseShellExecute = false };
                foreach (var a in r.Before) psi.ArgumentList.Add(a);
                psi.ArgumentList.Add(r.Prefix.ToWindows(Path.Combine(steam, "steam.exe")));
                psi.ArgumentList.Add("-silent");
                foreach (var kv in r.Env) psi.Environment[kv.Key] = kv.Value;
                using (Process.Start(psi)) { }
                Log.W("Steam started in the bottle " + r.Prefix.Dir);
            }
            catch (Exception e) { Log.Warn("Steam (" + r.Prefix.Dir + "): " + e.Message); }
        }
    }
}
