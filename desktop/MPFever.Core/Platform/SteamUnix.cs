using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace MPFever
{
    /// <summary>Valve's text format ("key" "value", "key" { ... }).</summary>
    sealed class Vdf
    {
        public readonly Dictionary<string, string> Values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, Vdf> Nodes = new Dictionary<string, Vdf>(StringComparer.OrdinalIgnoreCase);
        public Vdf Node(params string[] path) { var v = this; foreach (var p in path) if (v == null || !v.Nodes.TryGetValue(p, out v)) return null; return v; }
        public string Value(string k) => Values.TryGetValue(k, out var v) ? v : null;

        public static Vdf Load(string file) { try { return Parse(File.ReadAllText(file)); } catch { return new Vdf(); } }
        public static Vdf Parse(string s)
        {
            int i = 0;
            return Body(s, ref i, 0);
        }
        static Vdf Body(string s, ref int i, int depth)
        {
            var v = new Vdf();
            string key = null;
            while (Token(s, ref i, out var t, out bool brace))
            {
                if (brace && t == "}") return v;
                if (brace) { if (key == null || depth > 64) throw new FormatException("VDF"); v.Nodes[key] = Body(s, ref i, depth + 1); key = null; }
                else if (key == null) key = t;
                else { v.Values[key] = t; key = null; }
            }
            return v;
        }
        static bool Token(string s, ref int i, out string t, out bool brace)
        {
            t = null; brace = false;
            for (; ; )
            {
                while (i < s.Length && char.IsWhiteSpace(s[i])) i++;
                if (i + 1 < s.Length && s[i] == '/' && s[i + 1] == '/') { while (i < s.Length && s[i] != '\n') i++; continue; }
                break;
            }
            if (i >= s.Length) return false;
            if (s[i] == '{' || s[i] == '}') { t = s[i++].ToString(); brace = true; return true; }
            var sb = new StringBuilder();
            if (s[i] == '"')
            {
                for (i++; i < s.Length && s[i] != '"'; i++) { if (s[i] == '\\' && i + 1 < s.Length) i++; sb.Append(s[i]); }
                i++;
            }
            else while (i < s.Length && !char.IsWhiteSpace(s[i]) && s[i] != '{' && s[i] != '}' && s[i] != '"') sb.Append(s[i++]);
            t = sb.ToString();
            return true;
        }
    }

    /// <summary>Steam on Linux and macOS: its folder, its account, its compatibility tools.</summary>
    static class SteamUnix
    {
        /// <summary>The folders Steam may be in, the usual first (the system's package, then flatpak and snap).</summary>
        public static IEnumerable<string> Candidates(string home, bool mac)
        {
            if (mac) { yield return Path.Combine(home, "Library", "Application Support", "Steam"); yield break; }
            var data = Environment.GetEnvironmentVariable("XDG_DATA_HOME");
            yield return Path.Combine(home, ".steam", "root");
            yield return Path.Combine(home, ".steam", "steam");
            if (!string.IsNullOrEmpty(data)) yield return Path.Combine(data, "Steam");
            yield return Path.Combine(home, ".local", "share", "Steam");
            yield return Path.Combine(home, ".steam", "debian-installation");
            yield return Path.Combine(home, ".var", "app", "com.valvesoftware.Steam", ".local", "share", "Steam");
            yield return Path.Combine(home, ".var", "app", "com.valvesoftware.Steam", "data", "Steam");
            yield return Path.Combine(home, "snap", "steam", "common", ".local", "share", "Steam");
        }

        /// <summary>Steam's folder: the first with an account (userdata) and its libraries (steamapps); null when there is none.</summary>
        public static string Root()
        {
            var own = Environment.GetEnvironmentVariable("MPFEVER_STEAMPATH");
            if (!string.IsNullOrEmpty(own) && Directory.Exists(own)) return own;
            return Root(Shell.Home, Shell.IsMac);
        }
        internal static string Root(string home, bool mac)
        {
            string second = null;
            foreach (var c in Candidates(home, mac))
            {
                var d = Real(c);
                if (d == null) continue;
                bool apps = Directory.Exists(Path.Combine(d, "steamapps"));
                if (apps && Directory.Exists(Path.Combine(d, "userdata"))) return d;
                if (apps) second = second ?? d;
            }
            return second;
        }

        /// <summary>The folder a link leads to (~/.steam/root), or null when it is not there.</summary>
        internal static string Real(string dir)
        {
            try
            {
                if (!Directory.Exists(dir)) return null;
                // (every folder of the path: a library may be under a link, "/home/x/games -> /mnt/disk", and
                // ResolveLinkTarget follows the last part only)
                var todo = new Stack<string>(Path.GetFullPath(dir).Split('/', StringSplitOptions.RemoveEmptyEntries).Reverse());
                var at = "/";
                int links = 0;
                while (todo.Count > 0)
                {
                    var part = todo.Pop();
                    if (part == ".") continue;
                    if (part == "..") { at = Path.GetDirectoryName(at) ?? "/"; continue; }
                    var next = Path.Combine(at, part);
                    var to = new DirectoryInfo(next).LinkTarget;
                    if (to == null) { at = next; continue; }
                    if (++links > 40) return null;
                    if (to.StartsWith('/')) at = "/";
                    foreach (var p in to.Split('/', StringSplitOptions.RemoveEmptyEntries).Reverse()) todo.Push(p);
                }
                return at;
            }
            catch { return null; }
        }

        public static bool IsFlatpak(string steamRoot) => steamRoot != null && steamRoot.Contains("/.var/app/com.valvesoftware.Steam/");

        /// <summary>The account signed in last (config/loginusers.vdf), as the number of its folder in userdata.</summary>
        public static string ActiveUser(string steamRoot)
        {
            if (steamRoot == null) return null;
            var users = Vdf.Load(Path.Combine(steamRoot, "config", "loginusers.vdf")).Node("users");
            if (users == null) return null;
            var best = users.Nodes.OrderByDescending(u => u.Value.Value("MostRecent") == "1").ThenByDescending(u => long.TryParse(u.Value.Value("Timestamp"), out var t) ? t : 0).FirstOrDefault();
            return ulong.TryParse(best.Key, out var id) && id > 76561197960265728UL ? (id - 76561197960265728UL).ToString() : null;
        }

        /// <summary>The library (the folder that holds steamapps) a game folder is in, or null.</summary>
        public static string LibraryOf(string gameDir)
        {
            var common = Path.GetDirectoryName((gameDir ?? "").TrimEnd('/'));
            var apps = common == null || !Path.GetFileName(common).Equals("common", StringComparison.OrdinalIgnoreCase) ? null : Path.GetDirectoryName(common);
            return apps != null && File.Exists(Path.Combine(apps, "appmanifest_" + GameInstall.AppId + ".acf")) ? Path.GetDirectoryName(apps) : null;
        }

        /// <summary>The Proton Steam uses for the game: the one its prefix was made with (config_info names its files), else the
        /// tool chosen in Steam's settings for the game or for all games. Null: none (the native game, or never started).</summary>
        public static string ProtonDir(string steamRoot, IEnumerable<string> libraries, string compatData, string appId)
        {
            var libs = libraries.ToList();
            // the tool chosen by the player wins: config_info still names the previous one until the next start
            var map = Vdf.Load(Path.Combine(steamRoot, "config", "config.vdf")).Node("InstallConfigStore", "Software", "Valve", "Steam", "CompatToolMapping");
            foreach (var id in new[] { appId, "0" })
            {
                var name = map?.Node(id)?.Value("name");
                if (string.IsNullOrEmpty(name)) continue;
                var dir = ToolDir(steamRoot, libs, name);
                if (dir != null) return dir;
            }
            try
            {
                var info = Path.Combine(compatData, "config_info");
                if (File.Exists(info))
                    foreach (var line in File.ReadAllLines(info))
                        for (var d = Path.GetDirectoryName(line.Trim().TrimEnd('/')); !string.IsNullOrEmpty(d) && d != "/"; d = Path.GetDirectoryName(d))
                            if (File.Exists(Path.Combine(d, "proton")) && File.Exists(Path.Combine(d, "toolmanifest.vdf"))) return d;
            }
            catch { }
            return null;
        }

        /// <summary>A compatibility tool by its name in Steam: a custom one (compatibilitytools.d), or Valve's ("proton_9" is the
        /// folder "Proton 9.0 (Beta)", "proton_experimental" is "Proton - Experimental").</summary>
        internal static string ToolDir(string steamRoot, List<string> libs, string name)
        {
            foreach (var root in new[] { Path.Combine(steamRoot, "compatibilitytools.d"), "/usr/share/steam/compatibilitytools.d" })
                try
                {
                    if (!Directory.Exists(root)) continue;
                    foreach (var d in Directory.GetDirectories(root))
                    {
                        if (!File.Exists(Path.Combine(d, "proton"))) continue;
                        var tools = Vdf.Load(Path.Combine(d, "compatibilitytool.vdf")).Node("compatibilitytools", "compat_tools");
                        if (Path.GetFileName(d).Equals(name, StringComparison.OrdinalIgnoreCase) || (tools != null && tools.Nodes.ContainsKey(name))) return d;
                    }
                }
                catch { }
            string Key(string s) => new string(s.ToLowerInvariant().Where(char.IsLetterOrDigit).ToArray());
            var want = Key(name);
            var all = new List<string>();
            foreach (var lib in libs)
                try
                {
                    var common = Path.Combine(lib, "steamapps", "common");
                    if (Directory.Exists(common)) all.AddRange(Directory.GetDirectories(common, "Proton*").Where(d => File.Exists(Path.Combine(d, "proton"))));
                }
                catch { }
            // (by number: 10.0 is after 9.0; "proton_5" is 5.0 and "proton_513" 5.13)
            Version Number(string d)
            {
                var m = System.Text.RegularExpressions.Regex.Match(Path.GetFileName(d), @"^Proton (\d{1,4})\.(\d{1,4})");
                return m.Success ? new Version(int.Parse(m.Groups[1].Value), int.Parse(m.Groups[2].Value)) : new Version(0, 0);
            }
            bool Exact(string d) { var n = Number(d); return want == "proton" + n.Major + n.Minor || (n.Minor == 0 && want == "proton" + n.Major); }
            return all.Where(d => { var k = Key(Path.GetFileName(d)); return k.StartsWith(want, StringComparison.Ordinal) || Exact(d) || (want == "protonstable" && Number(d).Major > 0); })
                .OrderByDescending(Exact).ThenByDescending(Number).ThenBy(d => d, StringComparer.Ordinal).FirstOrDefault();
        }

        /// <summary>The Steam Linux Runtime a Proton asks for (toolmanifest.vdf, require_tool_appid): the folder with its
        /// _v2-entry-point, or null (none asked, or not installed).</summary>
        public static string RuntimeOf(string protonDir, IEnumerable<string> libraries, out string appId)
        {
            appId = Vdf.Load(Path.Combine(protonDir, "toolmanifest.vdf")).Node("manifest")?.Value("require_tool_appid");
            if (string.IsNullOrEmpty(appId)) { appId = null; return null; }
            foreach (var lib in libraries)
            {
                var acf = Path.Combine(lib, "steamapps", "appmanifest_" + appId + ".acf");
                if (!File.Exists(acf)) continue;
                var inst = Vdf.Load(acf).Node("AppState")?.Value("installdir");
                var dir = inst == null ? null : Path.Combine(lib, "steamapps", "common", inst);
                if (dir != null && File.Exists(Path.Combine(dir, "_v2-entry-point"))) return dir;
            }
            return null;
        }
    }
}
