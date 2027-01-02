using System;
using System.Collections.Generic;
using System.Collections.Specialized;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace MPFever
{
    /// <summary>How the game of a folder is started on this system.
    ///   Windows build, Steam's copy   : Proton (Linux), or the very command Steam gave ("MPFever --steam %command%")
    ///   Windows build, another store  : the Wine or Proton Heroic uses for it, CrossOver (macOS), or the player's (settings winebin, wineprefix)
    ///   Linux or macOS build          : started as it is, with MPFever's native library for that system
    /// Only the Windows build plays with players on Windows: same executable, same winhttp.dll, same simulation.</summary>
    sealed class GameRuntime
    {
        public string GameDir, Exe;
        public GameBuild Build;
        /// <summary>"steam" (Steam's own command), "proton", "wine", "crossover", "native", "" (cannot be started: see Problem).</summary>
        public string Kind = "";
        /// <summary>What is missing, in the player's language, or null.</summary>
        public string Problem;
        public WinePrefix Prefix;
        public string Program;
        public List<string> Before = new List<string>();
        public Dictionary<string, string> Env = new Dictionary<string, string>();

        public bool WindowsGame => Build == GameBuild.Windows;
        /// <summary>The simulation of this game, told to the host when joining: only players with the same can play together.</summary>
        public string Sim => Build == GameBuild.Linux ? "linux-" + GameFiles.ArchOf(Exe) : Build == GameBuild.Mac ? "macos-" + GameFiles.ArchOf(Exe) : MPFever.Sim.Windows;

        static GameRuntime last;
        static readonly object gate = new object();
        /// <summary>The runtime of the game MPFever uses now (looked for again when the folder changes).</summary>
        public static GameRuntime Current
        {
            get
            {
                string dir = null;
                try { dir = GameInstall.FindGameDir(); } catch { }
                lock (gate)
                {
                    if (last != null && last.GameDir == dir) return last;
                    return last = For(dir);
                }
            }
        }
        /// <summary>Forgets what was found (the game was installed again, another Proton chosen).</summary>
        public static void Reset() { lock (gate) last = null; }

        public static GameRuntime For(string gameDir)
        {
            var r = new GameRuntime { GameDir = gameDir };
            r.Exe = GameFiles.Executable(gameDir, out r.Build);
            if (r.Exe == null) return r;
            try { r.Plan(); }
            catch (Exception e) { r.Problem = e.Message; Log.W("runtime: " + e); }
            return r;
        }

        /// <summary>The Mac game (seen in build 40464) draws through a Vulkan loader. Started without Steam it finds no driver and ends
        /// before its menu; of the two in its folder only MoltenVK has what it needs. A driver the player chose is kept.</summary>
        void MacGraphics()
        {
            var driver = Path.Combine(GameDir, "MoltenVK_icd.json");
            string[] names = { "VK_DRIVER_FILES", "VK_ICD_FILENAMES" };
            if (!File.Exists(driver) || names.Any(n => !string.IsNullOrEmpty(Environment.GetEnvironmentVariable(n)))) return;
            foreach (var n in names) Env[n] = driver;
        }

        void Plan()
        {
            if (Build != GameBuild.Windows)
            {
                Kind = "native";
                Program = Exe;
                // (started without Steam, the Mac game stops with "User Profile Creation Failed" unless told its number)
                Env["SteamAppId"] = Env["SteamGameId"] = GameInstall.AppId;
                if (Shell.IsMac) MacGraphics();
                if (SteamCommand.Given && SteamCommand.IsFor(GameDir)) { Kind = "steam"; Program = SteamCommand.Program; Before.AddRange(SteamCommand.BeforeExe(Exe)); }
                return;
            }
            var steamRoot = GameInstall.SteamPath();
            var lib = SteamUnix.LibraryOf(GameDir);
            var set = MainForm.LoadSettings();
            string Own(string env, string key) => Environment.GetEnvironmentVariable(env) is string e && e != "" ? e : set.TryGetValue(key, out var v) && v != "" ? v : null;

            // 1. Steam started MPFever with the game's command: everything Steam does for the game is in it
            if (SteamCommand.Given && SteamCommand.IsFor(GameDir))
            {
                Kind = "steam"; Program = SteamCommand.Program; Before.AddRange(SteamCommand.BeforeExe(Exe));
                var data = Environment.GetEnvironmentVariable("STEAM_COMPAT_DATA_PATH");
                if (string.IsNullOrEmpty(data) && lib != null) data = Path.Combine(lib, "steamapps", "compatdata", GameInstall.AppId);
                if (!string.IsNullOrEmpty(data)) Prefix = new WinePrefix(Path.Combine(data, "pfx"));
                return;
            }
            // 2. the Wine and prefix the player gave
            var bin = Own("MPFEVER_WINEBIN", "winebin");
            var pfx = Own("MPFEVER_WINEPREFIX", "wineprefix");
            if (bin != null)
            {
                if (!File.Exists(bin)) { Problem = L.F("Wine introuvable : {0} (réglage winebin).", "Wine not found: {0} (setting winebin).", bin); return; }
                Wine(bin, pfx ?? PrefixAround(GameDir) ?? Path.Combine(Shell.Home, ".wine"));
                return;
            }
            // 3. Steam's copy on Linux: Proton
            if (lib != null && !Shell.IsMac) { PlanProton(steamRoot, lib); return; }
            // 4. Heroic's copy
            var h = HeroicStore.Of(GameDir);
            if (h != null && !string.IsNullOrEmpty(h.WineBin) && File.Exists(h.WineBin))
            {
                if (h.WineType == "crossover") CrossOver(h.WineBin, h.Bottle);
                else if (h.WineType == "proton") HeroicProton(h);
                else Wine(h.WineBin, h.Prefix);
                return;
            }
            // 5. a prefix the game is in: CrossOver's bottle (macOS), else the system's Wine
            var around = PrefixAround(GameDir);
            if (Shell.IsMac && around != null && around.Contains("/CrossOver/Bottles/"))
            {
                foreach (var app in new[] { "/Applications/CrossOver.app", Path.Combine(Shell.Home, "Applications", "CrossOver.app") })
                {
                    var cx = Path.Combine(app, "Contents", "SharedSupport", "CrossOver", "bin", "wine");
                    if (File.Exists(cx)) { CrossOver(cx, Path.GetFileName(around)); return; }
                }
                Problem = MacOnly();
                return;
            }
            var sys = (Shell.IsMac ? Bottles.WineFor(pfx ?? around, Shell.Home) : null) ?? Shell.Which("wine64") ?? Shell.Which("wine");
            if (sys != null) { Wine(sys, pfx ?? around ?? Path.Combine(Shell.Home, ".wine")); return; }
            if (Shell.IsMac) { Problem = MacOnly(); return; }
            Problem = L.T("La version Windows du jeu a besoin de Wine ou de Proton : aucun n'a été trouvé. Indiquez-le dans mpfever_settings.txt (winebin=, wineprefix=).",
                          "The Windows version of the game needs Wine or Proton: none was found. Name it in mpfever_settings.txt (winebin=, wineprefix=).");
        }

        /// <summary>The Wine prefix a folder is in (…/drive_c/…), or null.</summary>
        internal static string PrefixAround(string dir)
        {
            for (var d = dir; !string.IsNullOrEmpty(d) && d != "/"; d = Path.GetDirectoryName(d))
                if (Path.GetFileName(d) == "drive_c") return Path.GetDirectoryName(d);
            return null;
        }

        void Wine(string bin, string prefix)
        {
            Kind = "wine"; Program = bin;
            Prefix = new WinePrefix(prefix);
            Env["WINEPREFIX"] = prefix;
            if (Shell.IsMac) Bottles.Variables(Env, prefix);
        }

        static string MacOnly() => L.T("C'est la version Windows du jeu. MPFever pour Mac a besoin de la version native pour Mac : installez-la depuis Steam.", "This is the Windows version of the game. MPFever for Mac needs the native Mac version: install it from Steam.");

        void CrossOver(string bin, string bottle)
        {
            Kind = "crossover"; Program = bin;
            if (string.IsNullOrEmpty(bottle)) bottle = "Steam";
            Before.Add("--bottle"); Before.Add(bottle);
            Bottles.Variables(Env, null);
            Prefix = new WinePrefix(Path.Combine(Shell.Home, "Library", "Application Support", "CrossOver", "Bottles", bottle));
        }

        void HeroicProton(HeroicGame h)
        {
            // (Heroic's prefix folder is a compatdata: Proton makes its pfx in it)
            Kind = "proton"; Program = h.WineBin; Before.Add("waitforexitandrun");
            Prefix = new WinePrefix(Path.Combine(h.Prefix ?? "", "pfx"));
            Env["STEAM_COMPAT_DATA_PATH"] = h.Prefix ?? "";
            Env["STEAM_COMPAT_CLIENT_INSTALL_PATH"] = GameInstall.SteamPath() ?? "";
        }

        void PlanProton(string steamRoot, string lib)
        {
            var data = Path.Combine(lib, "steamapps", "compatdata", GameInstall.AppId);
            Prefix = new WinePrefix(Path.Combine(data, "pfx"));
            if (SteamUnix.IsFlatpak(steamRoot))
            {
                Problem = L.T("Steam est installé en flatpak : lancez le jeu depuis Steam, avec cette option de lancement (Propriétés du jeu) : ", "Steam is a flatpak here: start the game from Steam, with this launch option (the game's Properties): ") + SteamCommand.Option;
                return;
            }
            var libs = GameInstall.SteamLibraries().Distinct().ToList();
            var proton = SteamUnix.ProtonDir(steamRoot, libs, data, GameInstall.AppId);
            if (proton == null || !Prefix.Exists)
            {
                Problem = L.T("Lancez une fois Transport Fever 3 depuis Steam avec Proton (Propriétés > Compatibilité), jusqu'à son menu, puis relancez MPFever.",
                              "Start Transport Fever 3 once from Steam with Proton (Properties > Compatibility), up to its main menu, then start MPFever again.");
                return;
            }
            var runtime = SteamUnix.RuntimeOf(proton, libs, out var need);
            if (runtime == null && need != null)
            {
                Problem = L.F("Proton a besoin du « Steam Linux Runtime » (application Steam {0}), absent : lancez le jeu une fois depuis Steam.", "Proton needs the « Steam Linux Runtime » (Steam app {0}), which is missing: start the game once from Steam.", need);
                return;
            }
            Kind = "proton";
            var script = Path.Combine(proton, "proton");
            if (runtime != null) { Program = Path.Combine(runtime, "_v2-entry-point"); Before.AddRange(new[] { "--verb=waitforexitandrun", "--", script, "waitforexitandrun" }); }
            else { Program = script; Before.Add("waitforexitandrun"); }
            Env["STEAM_COMPAT_DATA_PATH"] = data;
            Env["STEAM_COMPAT_CLIENT_INSTALL_PATH"] = steamRoot;
            Env["STEAM_COMPAT_APP_ID"] = Env["SteamAppId"] = Env["SteamGameId"] = GameInstall.AppId;
            // (what the runtime's container must show the game: its own folder, Proton's, the libraries)
            Env["STEAM_COMPAT_INSTALL_PATH"] = GameDir;
            Env["STEAM_COMPAT_LIBRARY_PATHS"] = string.Join(":", libs.Select(l => Path.Combine(l, "steamapps")));
            Env["STEAM_COMPAT_TOOL_PATHS"] = runtime == null ? proton : proton + ":" + runtime;
            Env["STEAM_COMPAT_SHADER_PATH"] = Path.Combine(lib, "steamapps", "shadercache", GameInstall.AppId);
        }

        /// <summary>Turns the start of the Windows launcher (exe, arguments, MPFEVER_... variables) into this system's.</summary>
        public void Apply(ProcessStartInfo psi, string sessionDir)
        {
            if (Kind == "" || Program == null) throw new InvalidOperationException(Problem ?? L.T("Transport Fever 3 introuvable.", "Transport Fever 3 not found."));
            // (macOS ends a program that is told to load a library of the other processor: exit code 134, not a word to the player)
            if (Build == GameBuild.Mac && NativeLibrary.WrongProcessor(NativeLibrary.File_, Exe))
                throw new InvalidOperationException(L.T("Ce MPFever est le paquet pour les Mac à processeur Intel, et votre jeu est celui pour Apple silicon : ils ne peuvent pas fonctionner ensemble. Installez MPFever-macOS-arm64.dmg à la place ; il remplace celui-ci.", "This MPFever is the package for Macs with an Intel processor, and your game is the one for Apple silicon: they cannot work together. Install MPFever-macOS-arm64.dmg instead; it replaces this one."));
            var args = Split(psi.Arguments);
            psi.Arguments = "";
            psi.FileName = Program;
            foreach (var a in Before) psi.ArgumentList.Add(a);
            if (Kind != "native") psi.ArgumentList.Add(Kind == "steam" ? SteamCommand.Exe : Exe);
            foreach (var a in args) psi.ArgumentList.Add(a);
            var env = psi.EnvironmentVariables;
            foreach (var kv in Env) env[kv.Key] = kv.Value;
            foreach (var k in new[] { "MADEIRA_STEAM_HOST_ARGUMENTS", "MADEIRA_STEAM_HOST_LAUNCH" }) env.Remove(k);
            // (Ubuntu 24.04's Wine 9.0 aborts at once, "free(): invalid pointer", when TMPDIR is set; the game has its own TEMP)
            if (Kind == "wine") env.Remove("TMPDIR");
            if (WindowsGame)
            {
                env["MPFEVER_DIR"] = Prefix != null ? Prefix.ToWindows(sessionDir) : GameInstall.WinPath(sessionDir);
                // (copied into the session's folder, which the game sees whatever its container)
                var sigs = Value(env, "MPFEVER_SIGS");
                if (!string.IsNullOrEmpty(sigs) && File.Exists(sigs))
                {
                    var copy = Path.Combine(sessionDir, "mpfever_sigs.txt");
                    File.Copy(sigs, copy, true);
                    env["MPFEVER_SIGS"] = Prefix != null ? Prefix.ToWindows(copy) : GameInstall.WinPath(copy);
                }
                env["WINEDLLOVERRIDES"] = DllOverrides(Value(env, "WINEDLLOVERRIDES"));
            }
            else
            {
                env.Remove("MPFEVER_SIGS");
                NativeLibrary.Preload(env, sessionDir);
                NativeLibrary.Watch(sessionDir);
            }
            ServerCli.BeforeGame(psi, Kind, sessionDir);
            Log.W("Starting (" + Kind + "): " + psi.FileName + " " + string.Join(" ", psi.ArgumentList));
        }

        /// <summary>A variable, or null (.NET's own dictionary throws for one that is not set, unlike the .NET Framework's).</summary>
        internal static string Value(StringDictionary env, string name) => env.ContainsKey(name) ? env[name] : null;

        /// <summary>Wine takes the game folder's winhttp.dll (MPFever's module) before its own only when told to.</summary>
        internal static string DllOverrides(string already)
        {
            const string ours = "winhttp=n,b";
            // ("a,winhttp=n": the rule stays for the others; Wine also takes "*winhttp" and "winhttp.dll")
            bool Mine(string n) => System.Text.RegularExpressions.Regex.IsMatch(n, @"^\s*\*?winhttp(\.dll)?\s*$", System.Text.RegularExpressions.RegexOptions.IgnoreCase | System.Text.RegularExpressions.RegexOptions.CultureInvariant);
            var kept = new List<string>();
            foreach (var x in (already ?? "").Split(';'))
            {
                int eq = x.IndexOf('=');
                var names = (eq < 0 ? x : x.Substring(0, eq)).Split(',').Where(n => n.Trim() != "" && !Mine(n)).ToList();
                if (names.Count > 0) kept.Add(string.Join(",", names) + (eq < 0 ? "" : x.Substring(eq)));
            }
            kept.Add(ours);
            return string.Join(";", kept);
        }

        /// <summary>The launcher's arguments (Windows' quoting) one by one.</summary>
        internal static List<string> Split(string line)
        {
            var res = new List<string>();
            var sb = new System.Text.StringBuilder();
            bool q = false, any = false;
            foreach (char c in line ?? "")
            {
                if (c == '"') { q = !q; any = true; }
                else if (c == ' ' && !q) { if (any) res.Add(sb.ToString()); sb.Clear(); any = false; }
                else { sb.Append(c); any = true; }
            }
            if (any) res.Add(sb.ToString());
            return res;
        }

        /// <summary>Said in the log when the game's folder is known.</summary>
        public void Describe()
        {
            if (Exe == null) return;
            if (Problem != null) { Log.Err(Problem); return; }
            Log.W("The game is started with: " + Kind + " (" + Program + ")");
            Bottles.StartSteam(this);
            if (Sim == MPFever.Sim.Mac)
                Log.Warn(L.T("Version Mac native du jeu : avec d'autres Mac ou avec Windows, c'est encore un test. Tout le monde doit avoir cette même MPFever.",
                             "Native Mac version of the game: with other Macs or with Windows, this is still a test. Everybody needs this same MPFever."));
            else if (!WindowsGame)
                Log.Warn(L.T("C'est la version native du jeu. Elle ne calcule pas comme la version Windows, et le module natif de MPFever n'a pas encore d'adresses vérifiées pour elle : expérimental, et seulement avec des joueurs qui ont la même version native.",
                             "This is the native version of the game. It does not compute as the Windows version does, and MPFever's native module has no checked addresses for it yet: experimental, and only with players who have the same native version.")
                    + (Shell.IsMac ? "" : " " + L.T("Pour jouer avec Windows, choisissez Proton dans Steam (Propriétés > Compatibilité).", "To play with Windows, choose Proton in Steam (Properties > Compatibility).")));
        }
    }

    /// <summary>"MPFever --steam %command%" as the game's launch option: Steam starts MPFever with the whole command of the game
    /// (its runtime, Proton, the executable), and MPFever starts the game with it when the player asks.</summary>
    static class SteamCommand
    {
        static string[] cmd = new string[0];
        public static bool Given => cmd.Length > 0;
        public static string Program => cmd[0];
        public static IReadOnlyList<string> All => cmd;
        public static string Option => "\"" + Shell.ProgramFile + "\" --steam %command%";

        /// <summary>Takes the command out of the program's arguments.</summary>
        public static string[] Take(string[] args)
        {
            int i = Array.IndexOf(args, "--steam");
            if (i < 0) return args;
            cmd = args.Skip(i + 1).ToArray();
            return args.Take(i).ToArray();
        }

        static int ExeAt => Array.FindLastIndex(cmd, a => a.EndsWith(GameFiles.WindowsExe, StringComparison.OrdinalIgnoreCase) || (i_native != null && a == i_native));
        static string i_native;
        /// <summary>The game's executable as Steam wrote it.</summary>
        public static string Exe => cmd[ExeAt];

        /// <summary>Whether the command starts the game of that folder.</summary>
        public static bool IsFor(string gameDir)
        {
            i_native = GameFiles.Executable(gameDir, out _);
            if (ExeAt < 0) return false;
            return SteamUnix.Real(Path.GetDirectoryName(Exe)) == SteamUnix.Real(gameDir) || GameFiles.BuildOf(gameDir) == GameBuild.Mac;
        }

        /// <summary>What comes between the program and the game's executable.</summary>
        public static IEnumerable<string> BeforeExe(string exe)
        {
            int e = ExeAt;
            return e <= 0 ? new string[0] : cmd.Skip(1).Take(e - 1);
        }
    }

    /// <summary>MPFever's library for a native game (libmpfever.so, libmpfever.dylib): loaded by the system's loader, no file of
    /// the game is changed.</summary>
    static class NativeLibrary
    {
        public static string File_ => Path.Combine(Shell.ProgramDir, "native", Shell.IsMac ? "libmpfever.dylib" : "libmpfever.so");
        public static string Status = "";
        /// <summary>The Intel package on a Mac with Apple silicon: it runs there, translated, but its library cannot go into the game.</summary>
        internal static bool WrongProcessor(string library, string game) => File.Exists(library) && GameFiles.ArchOf(library) == "x64" && GameFiles.ArchOf(game) == "arm64";
        public static void Preload(StringDictionary env, string sessionDir)
        {
            if (!File.Exists(File_)) { Status = "missing"; Log.Warn("Native library missing: " + File_); return; }
            var name = Shell.IsMac ? "DYLD_INSERT_LIBRARIES" : "LD_PRELOAD";
            var had = GameRuntime.Value(env, name);
            var lib = Loadable(File_, sessionDir);
            env[name] = string.IsNullOrEmpty(had) ? lib : had + ":" + lib;
            Status = "asked";
        }

        /// <summary>Whether the library said that it is in the game (native.log), some seconds after its start: macOS leaves it out
        /// without a word when the game is signed with the Hardened Runtime.</summary>
        internal static void Watch(string sessionDir) { if (Status == "asked") System.Threading.Tasks.Task.Run(async () =>
        {
            for (int i = 0; i < 40 && !Loaded(sessionDir); i++) await System.Threading.Tasks.Task.Delay(1000);
            Status = Loaded(sessionDir) ? "loaded" : "not loaded";
            if (Status == "loaded") { Log.W("Native library: in the game"); await Told(sessionDir); }
            else Log.Warn(L.T("Le système n'a pas chargé la bibliothèque native de MPFever dans le jeu : le jeu tourne sans elle.", "The system did not load MPFever's native library into the game: the game runs without it."));
        }); }
        /// <summary>What the library says about the game's menu, into the player's log: the page in the menu is its work, and a missing
        /// one cannot be explained otherwise.</summary>
        static async System.Threading.Tasks.Task Told(string sessionDir)
        {
            var said = new HashSet<string>();
            for (int i = 0; i < 180; i++)
            {
                foreach (var l in MenuLines(Text(sessionDir))) if (said.Add(l)) Log.W("Native library: " + l);
                await System.Threading.Tasks.Task.Delay(1000);
            }
        }
        /// <summary>The lines of native.log about the menu, whole ones only, without their time.</summary>
        internal static IEnumerable<string> MenuLines(string log) => log.Substring(0, log.LastIndexOf('\n') + 1).Split('\n').Select(l => l.TrimEnd('\r'))
            .Select(l => l.Substring(l.IndexOf(' ') + 1)).Where(l => l.StartsWith("lua_load: ", StringComparison.Ordinal) || l.StartsWith("main menu: ", StringComparison.Ordinal) || l.StartsWith("Lua string hash seed: ", StringComparison.Ordinal) || l.StartsWith("engine: ", StringComparison.Ordinal));
        /// <summary>The library's path as the loader takes it: both lists end a name at ":", LD_PRELOAD at a space too. Such a path, and on macOS any:
        /// a copy in the session's folder.</summary>
        internal static string Loadable(string file, string sessionDir)
        {
            bool Bad(string p) => p.Contains(':') || !Shell.IsMac && p.Any(char.IsWhiteSpace);
            if (!Bad(file) && !Shell.IsMac) return file;
            var copy = Path.Combine(sessionDir, Path.GetFileName(file));
            if (Bad(copy)) { Log.Warn("Native library: the system cannot load it from " + file); return file; }
            // macOS: always a copy, written anew. The mark of a downloaded file stays on what lies inside an application the player has
            // allowed; a program told to load such a library is ended at once (exit code 134). File.Copy would take the mark along.
            File.WriteAllBytes(copy, File.ReadAllBytes(file));
            var sigs = Path.Combine(Path.GetDirectoryName(file), "mpfever_sigs_unix.txt");
            if (File.Exists(sigs)) File.Copy(sigs, Path.Combine(sessionDir, "mpfever_sigs_unix.txt"), true);
            return copy;
        }
        internal static bool Loaded(string sessionDir) => Text(sessionDir).Contains("mpfever_native unix ");
        static string Text(string sessionDir)
        {
            try
            {
                using (var f = new StreamReader(new FileStream(Path.Combine(sessionDir, "native.log"), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)))
                    return f.ReadToEnd();
            }
            catch { return ""; }
        }
    }

    /// <summary>The game's processes (Wine names them after the .exe).</summary>
    static class GameProcesses
    {
        const string Name = "TransportFever3";
        public static List<int> All()
        {
            var res = new List<int>();
            if (Shell.IsMac || !Directory.Exists("/proc"))
            {
                foreach (var l in (Shell.Output("/bin/ps", "-axo", "pid=,comm=") ?? "").Split('\n'))
                {
                    var t = l.Trim(); int sp = t.IndexOf(' ');
                    if (sp > 0 && Path.GetFileName(t.Substring(sp + 1).Replace('\\', '/')).Replace(" ", "").StartsWith(Name, StringComparison.OrdinalIgnoreCase) && int.TryParse(t.Substring(0, sp), out int id)) res.Add(id);
                }
                return res;
            }
            foreach (var d in Directory.GetDirectories("/proc"))
                if (int.TryParse(Path.GetFileName(d), out int pid))
                    try { if (File.ReadAllText(d + "/comm").Trim().StartsWith(Name, StringComparison.OrdinalIgnoreCase) && !Zombie(d)) res.Add(pid); } catch { }
            return res;
        }
        static bool Zombie(string d) { var s = File.ReadAllText(d + "/stat"); int i = s.LastIndexOf(')'); return i + 2 < s.Length && s[i + 2] == 'Z'; }

        /// <summary>The processes started with a session's folder in their environment (Linux): the game, and Wine's around it.</summary>
        public static List<int> OfSession(string sessionDir)
        {
            var res = new List<int>();
            if (Shell.IsMac || !Directory.Exists("/proc")) return res;
            var id = Path.GetFileName((sessionDir ?? "").TrimEnd('/'));
            if (id == "") return res;
            foreach (var d in Directory.GetDirectories("/proc"))
                if (int.TryParse(Path.GetFileName(d), out int pid) && pid != Environment.ProcessId)
                    try
                    {
                        foreach (var v in File.ReadAllText(d + "/environ").Split('\0'))
                            if (v.StartsWith("MPFEVER_DIR=", StringComparison.Ordinal) && v.EndsWith(id, StringComparison.Ordinal)) { res.Add(pid); break; }
                    }
                    catch { }
            return res;
        }

        /// <summary>Ends a session's game: the process MPFever started with its children, then what Wine left behind it.</summary>
        public static void Kill(Process started, string sessionDir)
        {
            var mine = OfSession(sessionDir);
            try { if (started != null && !started.HasExited) started.Kill(true); } catch { }
            foreach (var pid in mine) try { using (var p = Process.GetProcessById(pid)) p.Kill(); } catch { }
        }

        /// <summary>The game's own process among a session's (the largest in memory), or null.</summary>
        public static Process Main(string sessionDir)
        {
            Process best = null;
            var all = All();
            foreach (var pid in OfSession(sessionDir).Where(all.Contains))
                try { var p = Process.GetProcessById(pid); if (best == null || p.WorkingSet64 > best.WorkingSet64) { best?.Dispose(); best = p; } else p.Dispose(); } catch { }
            return best;
        }
    }
}
