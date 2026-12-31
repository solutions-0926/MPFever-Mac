using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;

namespace MPFever.Tests
{
    /// <summary>The platform layer on made-up folders: a home, Steam, prefixes, Heroic, copies of the game that hold a few bytes.</summary>
    static class PlatformTests
    {
        static string tmp, home;
        static int dirs;

        static void Check(bool ok, string what) => Shared.Check(ok, what);
        // (a Mac's disk usually takes "a" for "A", as Windows does: there a path is right whatever its case)
        static readonly bool RealMac = OperatingSystem.IsMacOS();
        static readonly StringComparer Names = RealMac ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal;
        static bool Same(string got, string want) => got == want || got != null && want != null && want.StartsWith("/", StringComparison.Ordinal) && Names.Equals(got, want);
        static void Is(string got, string want, string what) => Shared.Check(Same(got, want), what + (Same(got, want) ? "" : "\n        got  " + (got ?? "null") + "\n        want " + (want ?? "null")));

        static readonly string[] Vars =
        {
            "HOME", "XDG_DATA_HOME", "MPFEVER_STEAMPATH", "MPFEVER_GAMEDIR", "MPFEVER_WINEBIN", "MPFEVER_WINEPREFIX", "STEAM_COMPAT_DATA_PATH", "PATH", "WINEDLLOVERRIDES",
            "LD_PRELOAD", "PUBLIC", "MPFEVER_GOG", "MPFEVER_SIGS",
        };

        /// <summary>A test with a home of its own and the environment as it was afterwards.</summary>
        static void Case(string name, Action act)
        {
            var kept = Vars.ToDictionary(v => v, Environment.GetEnvironmentVariable);
            Console.WriteLine("== " + name);
            home = Path.Combine(tmp, "home" + ++dirs);
            Directory.CreateDirectory(home);
            foreach (var v in Vars) if (v != "PATH") Environment.SetEnvironmentVariable(v, null);
            Environment.SetEnvironmentVariable("HOME", home);
            Shell.MacForTest = false;     // (Linux's rules, on a Mac too; the case for macOS sets its own)
            SteamCommand.Take(new[] { "--steam" });
            GameInstall.ChosenDir = null;
            lock (GameInstall.GameSaveDirs) GameInstall.GameSaveDirs.Clear();
            GameRuntime.Reset(); Mods.Rescan();
            try { act(); }
            catch (Exception e) { Check(false, name + ": " + e); }
            Shell.MacForTest = null;
            foreach (var kv in kept) Environment.SetEnvironmentVariable(kv.Key, kv.Value);
        }

        static string Dir(params string[] p) { var d = Path.Combine(p); Directory.CreateDirectory(d); return d; }
        static string Put(string file, string text) { Directory.CreateDirectory(Path.GetDirectoryName(file)); File.WriteAllText(file, text); return file; }
        static string Put(string file, byte[] b) { Directory.CreateDirectory(Path.GetDirectoryName(file)); File.WriteAllBytes(file, b); return file; }
        static string Program_(string file, string text) { Put(file, text); File.SetUnixFileMode(file, UnixFileMode.UserRead | UnixFileMode.UserWrite | UnixFileMode.UserExecute); return file; }
        static void Link(string link, string to) { Directory.CreateDirectory(Path.GetDirectoryName(link)); File.CreateSymbolicLink(link, to); }

        /// <summary>A Windows executable's start, with its link time stamp.</summary>
        static byte[] Pe(uint stamp)
        {
            var b = new byte[2048];
            b[0] = (byte)'M'; b[1] = (byte)'Z'; b[0x3c] = 0x80;
            b[0x80] = (byte)'P'; b[0x81] = (byte)'E'; b[0x84] = 0x64; b[0x85] = 0x86;
            BitConverter.GetBytes(stamp).CopyTo(b, 0x88);
            return b;
        }
        static readonly byte[] Elf = { 0x7f, (byte)'E', (byte)'L', (byte)'F', 2, 1, 1, 0, 0, 0 };
        static readonly byte[] MachO = { 0xcf, 0xfa, 0xed, 0xfe, 7, 0, 0, 1, 0, 0 };
        static readonly byte[] Fat = { 0xca, 0xfe, 0xba, 0xbe, 0, 0, 0, 2, 0, 0 };

        const string App = GameInstall.AppId;
        static string Library(string dir, bool game = true, byte[] exe = null, string exeName = "TransportFever3.exe")
        {
            Dir(dir, "steamapps", "common");
            if (!game) return dir;
            Put(Path.Combine(dir, "steamapps", "appmanifest_" + App + ".acf"), "\"AppState\"\n{\n\t\"appid\"\t\t\"" + App + "\"\n\t\"installdir\"\t\t\"Transport Fever 3\"\n\t\"UserConfig\"\n\t{\n\t\t\"language\"\t\t\"german\"\n\t}\n}\n");
            Put(Path.Combine(GameOf(dir), exeName), exe ?? Pe(0x6b226566));
            return dir;
        }
        static string GameOf(string lib) => Path.Combine(lib, "steamapps", "common", "Transport Fever 3");
        static string Steam(string dir, params string[] libs)
        {
            Library(dir, false);
            Dir(dir, "userdata");
            var sb = new StringBuilder("\"libraryfolders\"\n{\n");
            int n = 0;
            foreach (var l in new[] { dir }.Concat(libs)) sb.Append("\t\"" + n++ + "\"\n\t{\n\t\t\"path\"\t\t\"" + l.Replace("\\", "\\\\") + "\"\n\t\t\"label\"\t\t\"\"\n\t\t\"apps\"\n\t\t{\n\t\t\t\"" + App + "\"\t\t\"1\"\n\t\t}\n\t}\n");
            Put(Path.Combine(dir, "steamapps", "libraryfolders.vdf"), sb + "}\n");
            return dir;
        }
        static string Tool(string dir, string need = null)
        {
            Program_(Path.Combine(dir, "proton"), "#!/bin/sh\n");
            Put(Path.Combine(dir, "toolmanifest.vdf"), "\"manifest\"\n{\n  \"version\" \"2\"\n  \"commandline\" \"/proton %verb%\"\n" + (need == null ? "" : "  \"require_tool_appid\" \"" + need + "\"\n") + "}\n");
            return dir;
        }
        static void Choose(string steam, string app, string tool)
            => Put(Path.Combine(steam, "config", "config.vdf"), "\"InstallConfigStore\"\n{\n\t\"Software\"\n\t{\n\t\t\"Valve\"\n\t\t{\n\t\t\t\"Steam\"\n\t\t\t{\n\t\t\t\t\"CompatToolMapping\"\n\t\t\t\t{\n\t\t\t\t\t\"" + app
                + "\"\n\t\t\t\t\t{\n\t\t\t\t\t\t\"name\"\t\t\"" + tool + "\"\n\t\t\t\t\t\t\"config\"\t\t\"\"\n\t\t\t\t\t\t\"priority\"\t\t\"250\"\n\t\t\t\t\t}\n\t\t\t\t}\n\t\t\t}\n\t\t}\n\t}\n}\n");
        static string Prefix(string lib)
        {
            var p = Path.Combine(lib, "steamapps", "compatdata", App, "pfx");
            Dir(p, "drive_c", "users", "steamuser", "AppData", "Local");
            Dir(p, "drive_c", "users", "Public");
            Dir(p, "dosdevices");
            Link(Path.Combine(p, "dosdevices", "c:"), "../drive_c");
            Link(Path.Combine(p, "dosdevices", "z:"), "/");
            return p;
        }
        static ProcessStartInfo Start(string dir, string session)
        {
            // (as GameLink.Launch makes it on Windows)
            var psi = new ProcessStartInfo(Path.Combine(dir, "TransportFever3.exe")) { UseShellExecute = false, WorkingDirectory = dir, Arguments = "--script mpfever_1::/mpfever_auto.lua -x \"a b\"" };
            psi.EnvironmentVariables["MPFEVER_DIR"] = session;
            psi.EnvironmentVariables["MPFEVER_NAME"] = "J\u00fcrgen";
            GameRuntime.For(dir).Apply(psi, session);
            return psi;
        }

        public static int Run()
        {
            tmp = Path.Combine(SteamUnix.Real(Path.GetTempPath()), "mpfever-tests-" + Environment.ProcessId);
            Directory.CreateDirectory(tmp);
            try
            {
                Case("Steam's folder", SteamRoots);
                Case("Steam's libraries", Libraries);
                Case("Steam's accounts", Accounts);
                Case("Proton: the tool chosen in Steam", ProtonTools);
                Case("Proton: how the game is started", ProtonStart);
                Case("MPFever --steam %command%", SteamCommandLine);
                Case("Steam as a flatpak", Flatpak);
                Case("Heroic", Heroic);
                Case("the player's own Wine", OwnWine);
                Case("which build of the game", Builds);
                Case("macOS: bundles, CrossOver, Heroic", Mac);
                Case("paths of the prefix", Paths);
                Case("what is put into the game", Install);
                Case("links are not followed out of the game", Links);
                Case("the mods, whatever the system lists first", ModsScan);
                Case("secrets", Secrets);
                Case("quoting, lists of DLLs", Texts);
            }
            finally { try { Directory.Delete(tmp, true); } catch (Exception e) { Console.WriteLine("(left: " + e.Message + ")"); } }
            Console.WriteLine(Shared.bad == 0 ? "PLATFORM OK" : "PLATFORM FAILED (" + Shared.bad + ")");
            return Shared.bad == 0 ? 0 : 1;
        }

        static void SteamRoots()
        {
            Is(GameInstall.SteamPath(), null, "no Steam: none");
            int n = 0;
            string Fresh() { var h = Path.Combine(home, "u" + ++n); Directory.CreateDirectory(h); Environment.SetEnvironmentVariable("HOME", h); return h; }
            foreach (var at in new[] { ".steam/steam", ".local/share/Steam", ".steam/debian-installation", ".var/app/com.valvesoftware.Steam/.local/share/Steam", ".var/app/com.valvesoftware.Steam/data/Steam", "snap/steam/common/.local/share/Steam" })
            {
                var s = Steam(Path.Combine(Fresh(), at));
                Is(GameInstall.SteamPath(), s, "~/" + at);
                Check(SteamUnix.IsFlatpak(s) == at.StartsWith(".var/", StringComparison.Ordinal), "  a flatpak or not");
            }
            var h1 = Fresh();
            var real = Steam(Path.Combine(h1, ".local", "share", "Steam"));
            Link(Path.Combine(h1, ".steam", "root"), real); Link(Path.Combine(h1, ".steam", "steam"), real);
            Is(GameInstall.SteamPath(), real, "~/.steam/root and ~/.steam/steam, links: where they lead");
            var h2 = Fresh();
            Library(Path.Combine(h2, ".steam", "debian-installation"), false);
            var used = Steam(Path.Combine(h2, ".local", "share", "Steam"));
            Is(GameInstall.SteamPath(), used, "a Steam without accounts comes after the one that is used");
            Link(Path.Combine(Fresh(), ".steam", "steam"), Path.Combine(home, "gone"));
            Is(GameInstall.SteamPath(), null, "a link to nothing: none");
            Fresh();
            Environment.SetEnvironmentVariable("XDG_DATA_HOME", Path.Combine(home, "data"));
            var xdg = Steam(Path.Combine(home, "data", "Steam"));
            Is(GameInstall.SteamPath(), xdg, "XDG_DATA_HOME");
            Environment.SetEnvironmentVariable("MPFEVER_STEAMPATH", used);
            Is(GameInstall.SteamPath(), used, "MPFEVER_STEAMPATH first");
            Environment.SetEnvironmentVariable("MPFEVER_STEAMPATH", Path.Combine(home, "nowhere"));
            Is(GameInstall.SteamPath(), Path.Combine(home, "data", "Steam"), "  unless it is not there");
        }

        static void Libraries()
        {
            var second = Path.Combine(tmp, "disk two", "Spiele \u00dcn\u00ef \u4e2d", "SteamLibrary");
            var steam = Steam(Path.Combine(home, ".local", "share", "Steam"), "/mnt/not mounted/SteamLibrary", second);
            Library(second);
            Check(GameInstall.SteamLibraries().Distinct().SequenceEqual(new[] { steam, "/mnt/not mounted/SteamLibrary", second }), "libraryfolders.vdf: three libraries, spaces, other letters, a drive that is not there");
            Is(GameInstall.FindGameDir(), GameOf(second), "the game is in the third one");
            Check(GameInstall.AllCopies().SequenceEqual(new[] { GameOf(second) }), "  one copy, named once");
            Is(SteamUnix.LibraryOf(GameOf(second)), second, "  its library");
            Is(SteamUnix.LibraryOf(Path.Combine(home, "Games", "Transport Fever 3")), null, "  a folder outside of Steam has none");
            Check(GameInstall.PlatformOf(GameOf(second)) == "Steam" && !GameInstall.NotSteamCopy(GameOf(second)), "  Steam's copy");
            Is(GameInstall.GameLanguage(out var where) + " " + where, "german steam", "  the language of appmanifest_" + App + ".acf");
            // a library inside a linked folder: the same game, whichever way it is named
            var link = Path.Combine(home, "games");
            Link(link, Path.Combine(tmp, "disk two"));
            var through = Path.Combine(link, "Spiele \u00dcn\u00ef \u4e2d", "SteamLibrary", "steamapps", "common", "Transport Fever 3");
            Is(SteamUnix.Real(through), GameOf(second), "a link in the middle of a path is followed too");
            var v = Vdf.Parse("// comment\n\"a\" { \"K\" \"x \\\"y\\\" \\\\z\" b { c d } }\nplain word");
            Check(v.Node("A")?.Value("k") == "x \"y\" \\z" && v.Node("a", "b")?.Value("c") == "d" && v.Value("plain") == "word", "VDF: quotes, comments, words without quotes, keys in any case");
            Check(Vdf.Load(Path.Combine(home, "none.vdf")).Nodes.Count == 0 && Vdf.Load(Put(Path.Combine(home, "bad.vdf"), "{ { {")).Nodes.Count == 0, "  no file, a broken file: nothing");
        }

        static void Accounts()
        {
            var steam = Steam(Path.Combine(home, ".steam", "steam"));
            Is(GameInstall.ActiveSteamUser(), null, "no loginusers.vdf: nobody");
            string User(long id, string recent, string time) => "\t\"" + (76561197960265728L + id) + "\"\n\t{\n\t\t\"AccountName\"\t\t\"u" + id + "\"\n\t\t\"MostRecent\"\t\t\"" + recent + "\"\n\t\t\"Timestamp\"\t\t\"" + time + "\"\n\t}\n";
            Put(Path.Combine(steam, "config", "loginusers.vdf"), "\"users\"\n{\n" + User(111, "0", "1799999999") + User(222, "1", "1700000000") + "}\n");
            Is(GameInstall.ActiveSteamUser(), "222", "loginusers.vdf: the most recent one");
            Dir(steam, "userdata", "111"); Dir(steam, "userdata", "222"); Dir(steam, "userdata", "0"); Dir(steam, "userdata", "anonymous");
            Is(GameInstall.LocalToMake(Path.Combine(steam, "userdata"), GameInstall.ActiveSteamUser()), Path.Combine(steam, "userdata", "222", App, "local"), "  the folder to make for that account");
            Dir(steam, "userdata", "222", App, "local");
            Is(string.Join("|", GameInstall.SaveDirs()), Path.Combine(steam, "userdata", "222", App, "local", "save"), "  its savegames, the other accounts without the game left out");
            Put(Path.Combine(steam, "config", "loginusers.vdf"), "\"users\"\n{\n" + User(111, "0", "1799999999") + User(222, "0", "1700000000") + "}\n");
            Is(GameInstall.ActiveSteamUser(), "111", "  nobody marked: the latest");
        }

        static void ProtonTools()
        {
            var lib = Library(Path.Combine(tmp, "tools lib"));
            var steam = Steam(Path.Combine(home, ".steam", "steam"), lib);
            var libs = GameInstall.SteamLibraries().Distinct().ToList();
            string common = Path.Combine(steam, "steamapps", "common");
            var p9 = Tool(Path.Combine(common, "Proton 9.0 (Beta)")); var p10 = Tool(Path.Combine(lib, "steamapps", "common", "Proton 10.0"));
            var p8 = Tool(Path.Combine(common, "Proton 8.0")); var exp = Tool(Path.Combine(common, "Proton - Experimental")); var hot = Tool(Path.Combine(common, "Proton Hotfix"));
            var p5 = Tool(Path.Combine(common, "Proton 5.0")); var p513 = Tool(Path.Combine(common, "Proton 5.13")); var p63 = Tool(Path.Combine(common, "Proton 6.3"));
            Dir(common, "Proton EasyAntiCheat Runtime");
            var ge = Tool(Path.Combine(steam, "compatibilitytools.d", "GE-Proton9-20"));
            Put(Path.Combine(ge, "compatibilitytool.vdf"), "\"compatibilitytools\"\n{\n  \"compat_tools\"\n  {\n    \"GE-Proton9-20\"\n    {\n      \"install_path\" \".\"\n      \"display_name\" \"GE-Proton9-20\"\n      \"from_oslist\" \"windows\"\n      \"to_oslist\" \"linux\"\n    }\n  }\n}\n");
            var named = Tool(Path.Combine(steam, "compatibilitytools.d", "SomeFolder"));
            Put(Path.Combine(named, "compatibilitytool.vdf"), "\"compatibilitytools\" { \"compat_tools\" { \"tkg_name\" { \"install_path\" \".\" } } }");
            string For(string name) { Choose(steam, App, name); return SteamUnix.ProtonDir(steam, libs, Path.Combine(home, "none"), App); }
            Is(For("proton_9"), p9, "proton_9 is « Proton 9.0 (Beta) »");
            Is(For("proton_10"), p10, "proton_10, in another library");
            Is(For("proton_8"), p8, "proton_8");
            Is(For("proton_5"), p5, "proton_5 is 5.0, not 5.13");
            Is(For("proton_513"), p513, "proton_513 is 5.13");
            Is(For("proton_63"), p63, "proton_63 is 6.3");
            Is(For("proton_experimental"), exp, "proton_experimental");
            Is(For("proton_hotfix"), hot, "proton_hotfix");
            Is(For("proton-stable"), p10, "proton-stable: the highest number, 10 after 9");
            Is(For("GE-Proton9-20"), ge, "a custom one, by its folder");
            Is(For("tkg_name"), named, "a custom one, by the name in its compatibilitytool.vdf");
            Choose(steam, "0", "proton_9");
            Is(SteamUnix.ProtonDir(steam, libs, Path.Combine(home, "none"), App), p9, "for all games (0)");
            File.Delete(Path.Combine(steam, "config", "config.vdf"));
            Is(SteamUnix.ProtonDir(steam, libs, Path.Combine(home, "none"), App), null, "nothing chosen, never started: none");
            var data = Dir(lib, "steamapps", "compatdata", App);
            Put(Path.Combine(data, "config_info"), "8.0-200\n" + p8 + "/files/share/fonts/\n" + p8 + "/files/lib64/\n");
            Is(SteamUnix.ProtonDir(steam, libs, data, App), p8, "nothing chosen: the one that made the prefix (config_info)");
        }

        static void ProtonStart()
        {
            var lib = Library(Path.Combine(tmp, "proton lib"));
            var steam = Steam(Path.Combine(home, ".steam", "steam"), lib);
            var game = GameOf(lib);
            var rt = GameRuntime.For(game);
            Check(rt.Kind == "" && rt.Problem != null && rt.Problem.Contains("Proton") && rt.WindowsGame, "never started with Proton: the player is told to do it once");
            var proton = Tool(Path.Combine(steam, "steamapps", "common", "Proton 9.0 (Beta)"), "1628350");
            Choose(steam, App, "proton_9");
            var pfx = Prefix(lib);
            rt = GameRuntime.For(game);
            Check(rt.Kind == "" && rt.Problem.Contains("1628350"), "the Steam Linux Runtime it needs is missing: told");
            var sniper = Path.Combine(steam, "steamapps", "common", "SteamLinuxRuntime_sniper");
            Put(Path.Combine(steam, "steamapps", "appmanifest_1628350.acf"), "\"AppState\" { \"appid\" \"1628350\" \"installdir\" \"SteamLinuxRuntime_sniper\" }");
            Program_(Path.Combine(sniper, "_v2-entry-point"), "#!/bin/sh\n");
            GameRuntime.Reset();
            var root = GameLink.SessionRoot();
            Is(root, Path.Combine(pfx, "drive_c", "mpfever", "sessions"), "the sessions are in the prefix");
            var session = Dir(root, "J_rgen-1");
            Environment.SetEnvironmentVariable("MPFEVER_SIGS", Put(Path.Combine(home, "mpfever_sigs.txt"), "sig"));
            Environment.SetEnvironmentVariable("WINEDLLOVERRIDES", "dxgi=n");
            Environment.SetEnvironmentVariable("LD_PRELOAD", "/overlay.so");
            var psi = Start(game, session);
            Is(psi.FileName + "|" + string.Join("|", psi.ArgumentList), string.Join("|", Path.Combine(sniper, "_v2-entry-point"), "--verb=waitforexitandrun", "--", Path.Combine(proton, "proton"), "waitforexitandrun",
                Path.Combine(game, "TransportFever3.exe"), "--script", "mpfever_1::/mpfever_auto.lua", "-x", "a b"), "the command: the runtime, Proton, the game, its arguments one by one");
            string E(string k) => psi.EnvironmentVariables[k];
            Is(E("MPFEVER_DIR"), @"C:\mpfever\sessions\J_rgen-1", "  MPFEVER_DIR as the game sees it");
            Is(E("WINEDLLOVERRIDES"), "dxgi=n;winhttp=n,b", "  WINEDLLOVERRIDES: MPFever's winhttp.dll, the player's others kept");
            Is(E("MPFEVER_SIGS"), @"C:\mpfever\sessions\J_rgen-1\mpfever_sigs.txt", "  MPFEVER_SIGS: a copy in the session");
            Check(File.ReadAllText(Path.Combine(session, "mpfever_sigs.txt")) == "sig", "    which is there");
            Is(E("LD_PRELOAD"), "/overlay.so", "  LD_PRELOAD left alone");
            Is(E("MPFEVER_NAME"), "J\u00fcrgen", "  the player's name");
            Is(E("STEAM_COMPAT_DATA_PATH"), Path.Combine(lib, "steamapps", "compatdata", App), "  STEAM_COMPAT_DATA_PATH");
            Is(E("STEAM_COMPAT_CLIENT_INSTALL_PATH"), steam, "  STEAM_COMPAT_CLIENT_INSTALL_PATH");
            Check(E("SteamAppId") == App && E("SteamGameId") == App, "  the game's number");
            Is(E("STEAM_COMPAT_LIBRARY_PATHS"), Path.Combine(steam, "steamapps") + ":" + Path.Combine(lib, "steamapps"), "  the libraries, for the runtime's container");
            // (as on a PC where nobody set these: the usual case)
            foreach (var v in new[] { "MPFEVER_SIGS", "WINEDLLOVERRIDES", "LD_PRELOAD" }) Environment.SetEnvironmentVariable(v, null);
            psi = Start(game, session);
            Check(E("WINEDLLOVERRIDES") == "winhttp=n,b" && !psi.EnvironmentVariables.ContainsKey("MPFEVER_SIGS"), "  without any of the player's own variables too");
            Check(Sim.Of(null) == GameRuntime.For(game).Sim, "  plays with Windows");
        }

        static void SteamCommandLine()
        {
            var lib = Library(Path.Combine(tmp, "cmd lib"));
            var steam = Steam(Path.Combine(home, ".local", "share", "Steam"), lib);
            Link(Path.Combine(home, "short"), lib);
            var game = GameOf(lib);
            var pfx = Prefix(lib);
            var exe = Path.Combine(home, "short", "steamapps", "common", "Transport Fever 3", "TransportFever3.exe");
            var cmd = new[] { steam + "/ubuntu12_32/steam-launch-wrapper", "--", steam + "/ubuntu12_32/reaper", "SteamLaunch", "AppId=" + App, "--", "/x/SteamLinuxRuntime_sniper/_v2-entry-point", "--verb=waitforexitandrun", "--", "/x/Proton 9.0 (Beta)/proton", "waitforexitandrun", exe };
            var rest = SteamCommand.Take(new[] { "--join", "1.2.3.4", "--steam" }.Concat(cmd).Concat(new[] { "-windowed" }).ToArray());
            Is(string.Join("|", rest), "--join|1.2.3.4", "MPFever's own arguments are those before --steam");
            Check(SteamCommand.IsFor(game), "the command is for this game, named through a link");
            Check(!SteamCommand.IsFor(GameOf(Library(Path.Combine(tmp, "cmd other")))), "  not for another copy");
            Environment.SetEnvironmentVariable("STEAM_COMPAT_DATA_PATH", Path.Combine(lib, "steamapps", "compatdata", App));
            var rt = GameRuntime.For(game);
            Check(rt.Kind == "steam" && rt.Problem == null && rt.Prefix.Dir == pfx, "started with Steam's command, the prefix of STEAM_COMPAT_DATA_PATH");
            var psi = Start(game, Dir(rt.Prefix.Sessions, "s"));
            Is(psi.FileName + "|" + string.Join("|", psi.ArgumentList), string.Join("|", cmd) + "|--script|mpfever_1::/mpfever_auto.lua|-x|a b", "  the command as Steam wrote it, then MPFever's arguments");
            Is(psi.EnvironmentVariables["MPFEVER_DIR"], @"C:\mpfever\sessions\s", "  MPFEVER_DIR");
            Environment.SetEnvironmentVariable("STEAM_COMPAT_DATA_PATH", null);
            Is(GameRuntime.For(game).Prefix.Dir, pfx, "  without the variable: the library's compatdata");
            SteamCommand.Take(new[] { "--steam" });
            Check(!SteamCommand.Given, "--steam alone: no command");
        }

        static void Flatpak()
        {
            var steam = Steam(Path.Combine(home, ".var", "app", "com.valvesoftware.Steam", ".local", "share", "Steam"));
            Library(steam);
            Prefix(steam);
            Tool(Path.Combine(steam, "steamapps", "common", "Proton 9.0")); Choose(steam, App, "proton_9");
            var rt = GameRuntime.For(GameOf(steam));
            Check(rt.Kind == "" && rt.Problem.Contains("--steam %command%"), "the game is started from Steam: told, with the launch option");
        }

        static void Heroic()
        {
            var gog = Path.Combine(home, "Games", "Heroic", "Transport Fever 3"); Put(Path.Combine(gog, "TransportFever3.exe"), Pe(0x6ad9e27e));
            Put(Path.Combine(gog, "goggame-1.info"), "{}");
            var epic = Path.Combine(home, "Games", "Epic TF3"); Put(Path.Combine(epic, "TransportFever3.exe"), Pe(1)); Put(Path.Combine(epic, "EOSSDK-Win64-Shipping.dll"), "x");
            var other = Dir(home, "Games", "Other game");
            var cfg = Path.Combine(home, ".config", "heroic");
            var wine = Program_(Path.Combine(home, "wine ge", "bin", "wine64"), "#!/bin/sh\n");
            var proton = Program_(Path.Combine(home, "GE-Proton", "proton"), "#!/bin/sh\n");
            string S(string s) => "\"" + s.Replace("\\", "\\\\") + "\"";
            Put(Path.Combine(cfg, "gog_store", "installed.json"), "{\"installed\":[{\"appName\":\"99\",\"install_path\":" + S(other) + ",\"platform\":\"windows\"},{\"appName\":\"1207\",\"install_path\":" + S(gog) + ",\"platform\":\"windows\",\"version\":\"1\",\"is_dlc\":false}]}");
            Put(Path.Combine(cfg, "legendaryConfig", "legendary", "installed.json"), "{\"AbcEpic\":{\"app_name\":\"AbcEpic\",\"install_path\":" + S(epic) + ",\"platform\":\"Windows\"}}");
            var pre = Path.Combine(home, "Games", "Heroic", "Prefixes", "TF3");
            Put(Path.Combine(cfg, "GamesConfig", "1207.json"), "{\"1207\":{\"winePrefix\":" + S(pre) + ",\"wineVersion\":{\"bin\":" + S(wine) + ",\"name\":\"Wine\",\"type\":\"wine\"}},\"version\":\"v0\",\"explicit\":true}");
            Put(Path.Combine(cfg, "GamesConfig", "AbcEpic.json"), "{\"AbcEpic\":{\"winePrefix\":" + S(pre + "2") + ",\"wineVersion\":{\"bin\":" + S(proton) + ",\"name\":\"Proton\",\"type\":\"proton\"}}}");
            var all = HeroicStore.Games();
            Is(string.Join(";", all.Select(g => g.Store + " " + g.App + " " + g.Dir)), "GOG 1207 " + gog + ";Epic AbcEpic " + epic, "the two copies of the game, the other game left out");
            Is(GameInstall.PlatformOf(gog) + " " + GameInstall.PlatformOf(epic), "GOG Epic", "  their stores");
            Check(GameInstall.AllCopies().OrderBy(x => x, StringComparer.Ordinal).SequenceEqual(new[] { epic, gog }), "  found by MPFever");
            Is(GameInstall.EpicLaunchArgs(epic), "-EpicPortal -epicapp=AbcEpic", "  Epic's arguments");
            var a = GameRuntime.For(gog);
            Check(a.Kind == "wine" && a.Program == wine && a.Env["WINEPREFIX"] == pre && a.Prefix.Dir == pre, "GOG with Heroic's Wine, its prefix");
            var b = GameRuntime.For(epic);
            Check(b.Kind == "proton" && b.Program == proton && b.Prefix.Dir == pre + "2/pfx" && b.Env["STEAM_COMPAT_DATA_PATH"] == pre + "2" && b.Before.SequenceEqual(new[] { "waitforexitandrun" }), "Epic with Heroic's Proton: its prefix is a compatdata");

            Environment.SetEnvironmentVariable("HOME", Path.Combine(home, "flat"));
            var fcfg = Path.Combine(home, "flat", ".var", "app", "com.heroicgameslauncher.hgl", "config", "heroic");
            Put(Path.Combine(fcfg, "gog_store", "installed.json"), "{\"installed\":[{\"appName\":\"7\",\"install_path\":" + S(gog + "/") + ",\"platform\":\"windows\"}]}");
            Put(Path.Combine(fcfg, "legendaryConfig", "legendary", "installed.json"), "not json");
            Is(string.Join(";", HeroicStore.Games().Select(g => g.Store + " " + g.Dir)), "GOG " + gog, "Heroic as a flatpak; a broken file is passed over");
            Check(HeroicStore.Of(gog + "/")?.App == "7", "  found by its folder");
        }

        static void OwnWine()
        {
            var game = Path.Combine(home, "pfx dir", "drive_c", "GOG Games", "Transport Fever 3");
            Put(Path.Combine(game, "TransportFever3.exe"), Pe(0x6ad9e27e));
            Dir(home, "bin");
            Environment.SetEnvironmentVariable("PATH", Path.Combine(home, "bin"));
            var rt = GameRuntime.For(game);
            Check(rt.Kind == "" && rt.Problem.Contains("winebin="), "no Wine anywhere: told how to name one");
            var sys = Program_(Path.Combine(home, "bin", "wine"), "#!/bin/sh\n");
            rt = GameRuntime.For(game);
            Check(rt.Kind == "wine" && rt.Program == sys && rt.Env["WINEPREFIX"] == Path.Combine(home, "pfx dir"), "the system's Wine, in the prefix the game is in");
            Is(rt.Prefix.ToWindows(game), @"C:\GOG Games\Transport Fever 3", "  its drive C:");
            Environment.SetEnvironmentVariable("MPFEVER_WINEBIN", Path.Combine(home, "bin", "none"));
            Check(GameRuntime.For(game).Problem?.Contains("winebin") == true, "a Wine that is not there: told");
            var mine = Program_(Path.Combine(home, "bin", "my wine"), "#!/bin/sh\n");
            Environment.SetEnvironmentVariable("MPFEVER_WINEBIN", mine); Environment.SetEnvironmentVariable("MPFEVER_WINEPREFIX", Path.Combine(home, "other"));
            rt = GameRuntime.For(game);
            Check(rt.Program == mine && rt.Prefix.Dir == Path.Combine(home, "other"), "MPFEVER_WINEBIN, MPFEVER_WINEPREFIX first");
            var psi = Start(game, Path.Combine(home, "sess"));
            Is(psi.EnvironmentVariables["MPFEVER_DIR"], "Z:" + Path.Combine(home, "sess").Replace('/', '\\'), "  a session outside of the prefix: drive Z:");
        }

        static void Builds()
        {
            string At(string name, byte[] b) { var d = Path.Combine(home, "g" + ++dirs); Put(Path.Combine(d, name), b); return d; }
            Check(GameFiles.BuildOf(At("TransportFever3.exe", Pe(1))) == GameBuild.Windows, "TransportFever3.exe: Windows");
            foreach (var n in new[] { "TransportFever3", "transport-fever-3", "Transport Fever 3" }) Check(GameFiles.BuildOf(At(n, Elf)) == GameBuild.Linux, n + ", ELF: Linux");
            Check(!GameInstall.IsGameDir(At("TransportFever3", Encoding.ASCII.GetBytes("#!/bin/sh"))) && !GameInstall.IsGameDir(At("SomethingElse", Elf)) && !GameInstall.IsGameDir(At("TransportFever3.app", MachO)), "a script, another program, a Mac's file: no game");
            Check(!GameInstall.IsGameDir(null) && !GameInstall.IsGameDir("") && !GameInstall.IsGameDir(Path.Combine(home, "nowhere")), "no folder: no game");
            var both = At("TransportFever3.exe", Pe(1)); Put(Path.Combine(both, "TransportFever3"), Elf);
            Check(GameFiles.BuildOf(both) == GameBuild.Windows, "both in one folder: the Windows one");
            Check(Reporter.GameBuild(At("TransportFever3.exe", Pe(0x6b226566))).StartsWith("40464 (6b226566", StringComparison.Ordinal), "the build by the executable's stamp");
            var lib = Library(Path.Combine(tmp, "stamp lib"), true, Pe(0x6af6fd97));
            Is(Reporter.BuildTag(GameOf(lib)), "6af6fd97|40444|steam", "  the build as told to the other players");
            Put(Path.Combine(GameOf(lib), "TransportFever3.exe"), new byte[10]);
            File.SetLastWriteTimeUtc(Path.Combine(GameOf(lib), "TransportFever3.exe"), new DateTime(2020, 1, 1));
            Check(!Reporter.BuildTag(GameOf(lib)).Contains("40444"), "  a file cut short: no such build");

            var native = GameOf(Library(Path.Combine(tmp, "native lib"), true, Elf, "TransportFever3"));
            var rt = GameRuntime.For(native);
            var psi = Start(native, Dir(home, "sess"));
            Check(rt.Kind == "native" && !rt.WindowsGame && rt.Sim.StartsWith("linux-", StringComparison.Ordinal) && rt.Prefix == null, "a native game: started as it is, a simulation of its own (" + rt.Sim + ")");
            Check(psi.FileName == Path.Combine(native, "TransportFever3") && psi.ArgumentList[0] == "--script" && psi.EnvironmentVariables["MPFEVER_DIR"] == Path.Combine(home, "sess") && !psi.EnvironmentVariables.ContainsKey("WINEDLLOVERRIDES"), "  no Wine, this system's paths");
            var env = new System.Collections.Specialized.StringDictionary { ["LD_PRELOAD"] = "/overlay.so" };
            bool made = !File.Exists(NativeLibrary.File_);
            if (made) Put(NativeLibrary.File_, "x");
            NativeLibrary.Preload(env, Dir(home, "sess"));
            if (made) File.Delete(NativeLibrary.File_);
            Is(env["LD_PRELOAD"], "/overlay.so:" + NativeLibrary.File_, "  LD_PRELOAD: MPFever's library after the player's");
            if (made) Put(NativeLibrary.File_, "x");
            var fresh = Start(native, Path.Combine(home, "sess"));
            if (made) File.Delete(NativeLibrary.File_);
            Is(fresh.EnvironmentVariables["LD_PRELOAD"], NativeLibrary.File_, "  LD_PRELOAD: alone when there was none");
        }

        static void Mac()
        {
            Shell.MacForTest = true;
            var steam = Steam(Path.Combine(home, "Library", "Application Support", "Steam"));
            Is(GameInstall.SteamPath(), steam, "Steam in Library/Application Support");
            var dir = GameOf(steam);
            var exe = Put(Path.Combine(dir, "Transport Fever 3.app", "Contents", "MacOS", "TransportFever3"), Fat);
            Put(Path.Combine(dir, "Transport Fever 3.app", "Contents", "MacOS", "crashpad_handler"), MachO);
            Put(Path.Combine(dir, "Other.app", "Contents", "MacOS", "Other"), MachO);
            Put(Path.Combine(steam, "steamapps", "appmanifest_" + App + ".acf"), "\"AppState\" { }");
            Is(GameFiles.Executable(dir, out var b), exe, "the bundle's executable in Steam's folder"); Check(b == GameBuild.Mac, "  a Mac game");
            Is(GameFiles.Executable(Path.Combine(dir, "Transport Fever 3.app"), out b), exe, "the bundle itself as the folder");
            var rt = GameRuntime.For(dir);
            Check(rt.Kind == "native" && rt.Program == exe && rt.Sim.StartsWith("macos-", StringComparison.Ordinal), "  started as it is (" + rt.Sim + ")");
            var session = Dir(tmp, "mac session");
            string Vk(string name) => GameRuntime.Value(Start(dir, session).EnvironmentVariables, name);
            var had = new[] { "VK_DRIVER_FILES", "VK_ICD_FILENAMES" }.Select(n => (n, Environment.GetEnvironmentVariable(n))).ToArray();
            foreach (var (n, _) in had) Environment.SetEnvironmentVariable(n, null);
            Put(Path.Combine(dir, "libkosmickrisp_icd.json"), "{}");
            Check(Vk("VK_DRIVER_FILES") == null, "  no MoltenVK in its folder: no graphics driver named");
            var molten = Put(Path.Combine(dir, "MoltenVK_icd.json"), "{}");
            Check(Vk("VK_DRIVER_FILES") == molten && Vk("VK_ICD_FILENAMES") == molten, "  its MoltenVK named to the Vulkan loader");
            Environment.SetEnvironmentVariable("VK_ICD_FILENAMES", "/mine.json");
            Check(Vk("VK_DRIVER_FILES") == null && Vk("VK_ICD_FILENAMES") == "/mine.json", "  the player's own driver kept");
            foreach (var (n, v) in had) Environment.SetEnvironmentVariable(n, v);
            Is(string.Join("|", NativeLibrary.MenuLines("10:00:00.001 mpfever_native unix 1\r\n10:00:00.002 lua_load: hooked at x\r\n10:00:01.000 main menu: page added\r\n10:00:01.1 lua_load: ha")),
                "lua_load: hooked at x|main menu: page added", "what the library says about the menu, whole lines only");
            var app = Path.Combine(home, "Applications", "Transport Fever 3.app"); Put(Path.Combine(app, "Contents", "MacOS", "TransportFever3"), MachO);
            Check(GameInstall.AllCopies().SequenceEqual(new[] { dir, app }), "a copy in the user's Applications too");

            var bottle = Path.Combine(home, "Library", "Application Support", "CrossOver", "Bottles", "Steam 2");
            var win = GameOf(Library(Path.Combine(bottle, "drive_c", "Program Files (x86)", "Steam")));
            rt = GameRuntime.For(win);
            Check(rt.Kind == "" && rt.Problem.Contains("native Mac version") || File.Exists("/Applications/CrossOver.app/Contents/SharedSupport/CrossOver/bin/wine"), "a CrossOver bottle without CrossOver: the native Mac version is named");
            var cx = Program_(Path.Combine(home, "Applications", "CrossOver.app", "Contents", "SharedSupport", "CrossOver", "bin", "wine"), "#!/bin/sh\n");
            rt = GameRuntime.For(win);
            Check(rt.Kind == "crossover" && rt.Program == cx && rt.Before.SequenceEqual(new[] { "--bottle", "Steam 2" }) && rt.Prefix.Dir == bottle && rt.WindowsGame, "the game in a CrossOver bottle, started in it");
            Is(rt.Prefix.ToWindows(win), @"C:\Program Files (x86)\Steam\steamapps\common\Transport Fever 3", "  its path there");

            var gog = Path.Combine(home, "Games", "TF3"); Put(Path.Combine(gog, "TransportFever3.exe"), Pe(1));
            var h = Path.Combine(home, "Library", "Application Support", "heroic");
            Put(Path.Combine(h, "gog_store", "installed.json"), "{\"installed\":[{\"appName\":\"5\",\"install_path\":\"" + gog + "\",\"platform\":\"windows\"}]}");
            Put(Path.Combine(h, "GamesConfig", "5.json"), "{\"5\":{\"wineCrossoverBottle\":\"Heroic\",\"winePrefix\":\"/x\",\"wineVersion\":{\"bin\":\"" + cx + "\",\"type\":\"crossover\"}}}");
            rt = GameRuntime.For(gog);
            Check(rt.Kind == "crossover" && rt.Before.SequenceEqual(new[] { "--bottle", "Heroic" }), "Heroic with CrossOver: its bottle");
            var env = new System.Collections.Specialized.StringDictionary();
            Check(NativeLibrary.File_.EndsWith("libmpfever.dylib", StringComparison.Ordinal), "the library for macOS");
            byte[] Of(byte cpu) { var h = new byte[32]; new byte[] { 0xcf, 0xfa, 0xed, 0xfe, 7, 0, 0, 1 }.CopyTo(h, 0); h[4] = cpu; return h; }
            string intel = Put(Path.Combine(tmp, "cpu", "intel"), Of(7)), arm = Put(Path.Combine(tmp, "cpu", "arm"), Of(12));
            Check(NativeLibrary.WrongProcessor(intel, arm) && !NativeLibrary.WrongProcessor(arm, arm) && !NativeLibrary.WrongProcessor(intel, intel), "  the Intel package and the game for Apple silicon: told, not started");
            var mine = Put(Path.Combine(tmp, "app of mine", "libmpfever.dylib"), "code");
            string Xattr(params string[] args) { using var x = Process.Start(new ProcessStartInfo("/usr/bin/xattr", args) { RedirectStandardOutput = true }); var o = x.StandardOutput.ReadToEnd(); x.WaitForExit(); return o; }
            if (OperatingSystem.IsMacOS()) Xattr("-w", "com.apple.quarantine", "0083;00000000;Safari;", mine);
            var used = NativeLibrary.Loadable(mine, Dir(tmp, "mac library"));
            Check(used != mine && File.ReadAllText(used) == "code", "  the game is given a copy of it");
            if (OperatingSystem.IsMacOS()) Check(Xattr(mine).Contains("com.apple.quarantine") && !Xattr(used).Contains("com.apple.quarantine"), "  without the mark of a downloaded file");
        }

        static void Paths()
        {
            var lib = Library(Path.Combine(tmp, "path lib")); Steam(Path.Combine(home, ".steam", "steam"), lib);
            var px = new WinePrefix(Prefix(lib));
            var store = Dir(tmp, "Modio Store", "10640", "mods");
            Link(Path.Combine(px.Dir, "dosdevices", "e:"), Path.Combine(tmp, "Modio Store"));
            Link(Path.Combine(px.Dir, "dosdevices", "s:"), "../../../../common");
            Is(px.ToWindows(Path.Combine(px.DriveC, "mpfever", "a b.txt")), @"C:\mpfever\a b.txt", "in drive_c: C:");
            Is(px.ToWindows(px.DriveC), @"C:\", "  drive_c itself");
            Is(px.ToWindows("/home/x/y"), @"Z:\home\x\y", "elsewhere: Z:");
            Is(px.ToWindows(px.DriveC + "x/y"), "Z:" + (px.DriveC + "x/y").Replace('/', '\\'), "  a folder whose name only starts the same");
            Is(px.ToHost(@"C:\USERS\SteamUser\appdata\local"), Path.Combine(px.DriveC, "users", "steamuser", "AppData", "Local"), "back: whatever the case");
            Is(px.ToHost("c:/users/new\\File.txt"), Path.Combine(px.DriveC, "users", "new", "File.txt"), "  a file that is not there yet, both slashes");
            Is(px.ToHost(@"E:\10640\MODS"), store, "  another drive (dosdevices)");
            Is(px.ToHost(@"S:\transport fever 3"), GameOf(lib), "  a drive given as a relative link");
            Is(px.ToHost(@"z:" + home.Replace('/', '\\')), home, "  Z:, this system's root");
            Is(px.ToHost(@"Q:\x"), null, "  a drive that is not there");
            Is(px.ToHost("relative") ?? px.ToHost("") ?? px.ToHost(null), null, "  no drive at all");
            Is(px.ToHost(@"C:\users\Public\..\steamuser\.\AppData"), Path.Combine(px.DriveC, "users", "steamuser", "AppData"), "  .. and .");
            Dir(px.DriveC, "Case", "ABC"); Dir(px.DriveC, "Case", "abc");
            Is(px.ToHost(@"C:\case\abc"), Path.Combine(px.DriveC, "Case", "abc"), "  two names that differ by their case: the one written");
            Is(px.UserDir + "|" + px.LocalAppData, Path.Combine(px.DriveC, "users", "steamuser") + "|" + Path.Combine(px.DriveC, "users", "steamuser", "AppData", "Local"), "Proton's account in the prefix");
            // the folders the game names, the mods of mod.io moved to another drive
            GameRuntime.Reset();
            var saves = Dir(px.DriveC, "users", "steamuser", "Saved Games", "tf3");
            Check(GameInstall.AddGameSaveDirs(new[] { @"C:\Users\steamuser\saved games\TF3", "Q:\\none", "" }) && GameInstall.GameSaveDirs.SequenceEqual(new[] { saves }, Names), "save_dirs.txt of the game: this system's folder");
            Check(GameInstall.SaveDirs().Contains(saves, Names), "  among the folders of savegames");
            Put(Path.Combine(store, "123", "mod.json"), "{ \"modId\": \"moved_mod_1\" }");
            Put(Path.Combine(px.LocalAppData, "mod.io", "globalsettings.json"), "{\"RootLocalStoragePath\":\"E:\\\\\"}");
            Put(Path.Combine(px.Public, "mod.io", "10640", "mods", "9", "mod.json"), "{ \"modId\": \"public_mod_1\" }");
            Mods.Rescan();
            Is(Mods.Dir("moved_mod_1"), Path.Combine(store, "123"), "mod.io's own folder on drive E:");
            Mods.Rescan();
            Is(Mods.Dir("public_mod_1"), Path.Combine(px.Public, "mod.io", "10640", "mods", "9"), "  and its usual one, in the prefix");
        }

        static void Install()
        {
            var lib = Library(Path.Combine(tmp, "install lib"));
            var steam = Steam(Path.Combine(home, ".steam", "steam"), lib);
            var game = GameOf(lib);
            Dir(game, "mods", "release"); Prefix(lib);
            var local = Dir(steam, "userdata", "42", App, "local");
            var ours = Dir(home, "MPFever");
            byte[] Dll(string v) => Encoding.ASCII.GetBytes("MZ...mpfever_native " + v);
            Put(Path.Combine(ours, "winhttp.dll"), Dll("2"));
            GameRuntime.Reset();
            Is(GameInstall.InstallNative(game, ours), null, "winhttp.dll put beside the Windows game");
            Check(File.ReadAllBytes(Path.Combine(game, "winhttp.dll")).SequenceEqual(Dll("2")), "  MPFever's");
            Is(File.ReadAllText(Path.Combine(game, "mpfever_path.txt"), Encoding.Unicode), "Z:" + Shell.ProgramFile.Replace('/', '\\'), "  mpfever_path.txt: this program, as Wine sees it");
            Put(Path.Combine(game, "winhttp.dll"), Dll("1"));
            Is(GameInstall.InstallNative(game, ours), null, "an older one replaced");
            Check(File.ReadAllBytes(Path.Combine(game, "winhttp.dll")).SequenceEqual(Dll("2")), "  by this one");
            File.Delete(Path.Combine(game, "winhttp.dll")); Put(Path.Combine(game, "WinHTTP.dll"), "MZ another mod");
            Is(GameInstall.InstallNative(game, ours), "other", "another mod's WinHTTP.dll, whatever its case, is left alone");
            Check(!Directory.GetFiles(game).Any(f => Path.GetFileName(f) == "winhttp.dll") && File.ReadAllText(Path.Combine(game, "WinHTTP.dll")) == "MZ another mod", "  and no second one beside it");
            File.Delete(Path.Combine(game, "WinHTTP.dll"));
            Is(GameInstall.InstallNative(game, home), "missing", "none beside MPFever: told");
            if (GameInstall.FindModSource() == null) Put(Path.Combine(Shell.ProgramDir, "mod", "mpfever_1", "mod.json"), "{}");
            Check(GameInstall.InstallMod() == 2 && File.Exists(Path.Combine(game, "mods", "release", "mpfever_1", "mod.json")) && File.Exists(Path.Combine(local, "mods", "mpfever_1", "mod.json")), "the mod: into the game (Proton) and the account's mods");
            Put(Path.Combine(local, "mods", "mpfever_1", "old.lua"), "x");
            GameInstall.InstallMod();
            Check(!File.Exists(Path.Combine(local, "mods", "mpfever_1", "old.lua")) && !Directory.GetDirectories(local).Any(d => d.Contains("install")), "  again: a mirror, nothing left beside it");
            Put(Path.Combine(local, "settings.lua"), "return {\n\tmainMenuState = { activeModsState = { \"a_1\", }, },\n}\n");
            if (GameProcesses.All().Count == 0) { GameInstall.EnsureModActive(); Check(File.ReadAllText(Path.Combine(local, "settings.lua")).Contains("{ \"mpfever_1\", \"a_1\", }"), "  on for new games"); }

            var native = GameOf(Library(Path.Combine(tmp, "install native"), true, Elf, "TransportFever3"));
            Dir(native, "mods", "release");
            Environment.SetEnvironmentVariable("MPFEVER_GAMEDIR", native); GameRuntime.Reset();
            var before = string.Join("|", Directory.GetFileSystemEntries(native, "*", SearchOption.AllDirectories));
            GameInstall.InstallNative(native, ours); GameInstall.InstallMod();
            Is(string.Join("|", Directory.GetFileSystemEntries(native, "*", SearchOption.AllDirectories)), before, "a native game's folder is not touched");
        }

        static void Links()
        {
            var game = GameOf(Library(Path.Combine(tmp, "link lib")));
            var steam = Steam(Path.Combine(home, ".steam", "steam"), Path.Combine(tmp, "link lib"));
            Prefix(Path.Combine(tmp, "link lib"));
            var ours = Dir(home, "MPFever"); Put(Path.Combine(ours, "winhttp.dll"), "MZ mpfever_native new");
            var outside = Dir(home, "outside");
            var victim = Put(Path.Combine(outside, "theirs.dll"), "MZ mpfever_native old");
            Link(Path.Combine(game, "winhttp.dll"), victim);
            Link(Path.Combine(game, "mpfever_path.txt"), Path.Combine(outside, "path.txt"));
            GameRuntime.Reset();
            Is(GameInstall.InstallNative(game, ours), null, "winhttp.dll is a link to a file elsewhere");
            Is(File.ReadAllText(victim), "MZ mpfever_native old", "  that file is not written");
            Check(new FileInfo(Path.Combine(game, "winhttp.dll")).LinkTarget == null && File.ReadAllText(Path.Combine(game, "winhttp.dll")) == "MZ mpfever_native new", "  the link is replaced by the module");
            Check(!File.Exists(Path.Combine(outside, "path.txt")), "  nor what mpfever_path.txt leads to");
            File.Delete(Path.Combine(game, "winhttp.dll")); Link(Path.Combine(game, "winhttp.dll"), Path.Combine(outside, "not there.dll"));
            GameInstall.InstallNative(game, ours);
            Check(!File.Exists(Path.Combine(outside, "not there.dll")) && File.Exists(Path.Combine(game, "winhttp.dll")), "  a link to nothing: nothing made there");

            // the mod's copy: a developer's link instead of it, links inside of it
            var src = Dir(home, "mod src"); Put(Path.Combine(src, "mod.json"), "{}");
            var work = Dir(outside, "working copy"); Put(Path.Combine(work, "precious.lua"), "x");
            var dst = Path.Combine(home, "mods", "mpfever_1"); Link(dst, work);
            GameInstall.InstallCopy(src, dst, Path.Combine(home, "mods.install"));
            Check(File.Exists(Path.Combine(work, "precious.lua")) && !File.Exists(Path.Combine(work, "mod.json")) && File.Exists(Path.Combine(dst, "mod.json")), "the mod's folder is a link: the link goes, what it leads to stays");
            Link(Path.Combine(dst, "inner"), work); Link(Path.Combine(dst, "file.lua"), Path.Combine(work, "precious.lua"));
            GameInstall.InstallCopy(src, dst, Path.Combine(home, "mods.install"));
            Check(File.ReadAllText(Path.Combine(work, "precious.lua")) == "x" && !Directory.Exists(Path.Combine(dst, "inner")), "  links inside of the old copy: the same");
            Environment.SetEnvironmentVariable("MPFEVER_SAFEINSTALL", "0");
            Directory.Delete(dst, true); Link(dst, work);
            GameInstall.InstallCopy(src, dst, Path.Combine(home, "mods.install"));
            Environment.SetEnvironmentVariable("MPFEVER_SAFEINSTALL", null);
            Check(File.Exists(Path.Combine(work, "precious.lua")) && !File.Exists(Path.Combine(work, "mod.json")), "  MPFEVER_SAFEINSTALL=0: the same");
        }

        static void ModsScan()
        {
            var lib = Library(Path.Combine(tmp, "mods lib")); Steam(Path.Combine(home, ".steam", "steam"), lib);
            var mods = Path.Combine(GameOf(lib), "mods");
            // (Windows, and Wine for the game, list a folder by name; this system in any order)
            var names = Enumerable.Range(0, 40).Select(i => "copy_" + (char)('a' + (i * 7) % 26) + i).ToList();
            foreach (var n in names) Put(Path.Combine(mods, n, "mod.json"), "{ \"modId\": \"twice_1\" }");
            Put(Path.Combine(mods, "Upper", "Mod.JSON"), "{ \"modId\": \"upper_1\" }");
            Mods.Rescan();
            Is(Mods.Dir("twice_1"), Path.Combine(mods, names.OrderBy(x => x, StringComparer.OrdinalIgnoreCase).First()), "one mod in 40 folders: the first by name, as on Windows");
            Is(Mods.Dir("upper_1"), Path.Combine(mods, "Upper"), "a Mod.JSON is a mod.json");
            Put(Path.Combine(mods, "Upper", "content", "Game_Script", "X.GS.LUA"), "function data() return { updateScript = 1 } end");
            Is(Mods.Kind(Path.Combine(mods, "Upper")), "sim", "  a script X.GS.LUA is one too");
        }

        static void Secrets()
        {
            ProtectedData.KeyFileForTest = Path.Combine(home, "data", "secret.key");
            const UnixFileMode mine = UnixFileMode.UserRead | UnixFileMode.UserWrite;
            var s = SecretStore.Protect("p\u00e4ss=w|d");
            Check(SecretStore.IsProtected(s) && !s.Contains("ss=w") && SecretStore.Unprotect(s) == "p\u00e4ss=w|d", "a secret is written unreadable, and read back");
            Check(File.GetUnixFileMode(ProtectedData.KeyFileForTest) == mine, "  its key: this account's alone (0600)");
            Check(SecretStore.Protect("x") != SecretStore.Protect("x"), "  never twice the same text");
            Is(SecretStore.Unprotect("typed by hand"), "typed by hand", "  a value typed by hand is read as it is");
            var blob = Convert.FromBase64String(s.Substring(SecretStore.Prefix.Length)); blob[blob.Length - 1] ^= 1;
            Is(SecretStore.Unprotect(SecretStore.Prefix + Convert.ToBase64String(blob)), null, "  a changed one is refused");
            // a key file of another length, readable by all (a full disk, a copy): a new one, never written where others can read it
            var key = ProtectedData.KeyFileForTest;
            File.WriteAllBytes(key, new byte[5]); File.SetUnixFileMode(key, mine | UnixFileMode.GroupRead | UnixFileMode.OtherRead);
            using (var watch = File.OpenRead(key))
            {
                var t = SecretStore.Protect("y");
                Check(watch.Length == 5, "  a broken key file: the new key is not written into the file others may have open");
                Check(SecretStore.Unprotect(t) == "y" && File.GetUnixFileMode(key) == mine, "    but into one of its own, 0600");
            }
            var other = Path.Combine(home, "elsewhere"); File.Delete(key); File.CreateSymbolicLink(key, other);
            SecretStore.Protect("z");
            Check(!File.Exists(other), "  a link in the key's place is not followed");
            Is(SecretStore.Unprotect(s), null, "  another key: the old secret is not opened, no error");
            ProtectedData.KeyFileForTest = null;
        }

        static void Texts()
        {
            Is(GameRuntime.DllOverrides(null), "winhttp=n,b", "no list yet");
            Is(GameRuntime.DllOverrides("winhttp=b"), "winhttp=n,b", "another order for winhttp: ours");
            Is(GameRuntime.DllOverrides("dinput8,winhttp,dxgi=n,b;mscoree="), "dinput8,dxgi=n,b;mscoree=;winhttp=n,b", "a group with winhttp in it: the others of the group kept");
            Is(GameRuntime.DllOverrides("*WinHTTP.dll=b; ;d3d9=n"), "d3d9=n;winhttp=n,b", "  *WinHTTP.dll is the same one");
            Is(string.Join("|", GameRuntime.Split("--a \"b c\" d=\"e f\" \"\"  g")), "--a|b c|d=e f||g", "arguments with quotes");
            Is(SteamFriendList.View("3\n76561197960265731\t-\tJ\u00fcrgen;x|y\n76561197960265729\t1\tAnna\n12\t-\tno Steam id\n76561197960265732\t0\t\n"),
                "76561197960265732|0|76561197960265732;76561197960265729|1|Anna;76561197960265731||J\u00fcrgen x y", "steam_friends.txt: the friends for the game's page");
            Is(SteamFriendList.View("0\n") + "/" + SteamFriendList.View("") + "/" + SteamFriendList.View("x"), "none//", "  nobody online, an empty or a broken file");
            var hex = Reporter.GameBuild(null);
            Is(hex, "?", "no game: no build");
            var ms = new MemoryStream();
            Redact.Copy(new MemoryStream(new byte[] { (byte)'M', 0xfc, (byte)'n', (byte)'\n' }), ms);
            Is(Encoding.UTF8.GetString(ms.ToArray()), "M\u00fcn\n", "a log in Windows' old letters (1252) is read for a report");
        }
    }
}
