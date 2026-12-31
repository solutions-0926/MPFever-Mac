using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace MPFever
{
    /// <summary>The dedicated server from the command line: MPFever --server --config server.json. It is the Windows launcher's
    /// server (the real game runs the world), its settings in JSON, its console on the standard input, SIGTERM and Ctrl+C as its
    /// "exit" command (the world is saved first), an X server of its own when there is none.</summary>
    static class ServerCli
    {
        public sealed class ConfigError : Exception { public ConfigError(string m) : base(m) { } }

        /// <summary>The settings of a server.json: those of mpfever_server.properties under the same names ("max-players" or
        /// "maxPlayers"), and the five of the machine below.</summary>
        public sealed class Settings
        {
            public ServerConfig Server = new ServerConfig();
            public string GameDir, SteamDir, WineBin, WinePrefix, Start = "headless";
        }

        internal static string Kebab(string key)
        {
            var sb = new StringBuilder();
            foreach (char c in key) { if (char.IsUpper(c)) { if (sb.Length > 0) sb.Append('-'); sb.Append(char.ToLowerInvariant(c)); } else sb.Append(c == '_' ? '-' : c); }
            return sb.ToString();
        }

        /// <summary>Reads a server.json; everything wrong in it is told at once (a server that starts with another setting than
        /// the one written is worse than one that does not start).</summary>
        public static Settings Read(string file)
        {
            string text;
            try { text = File.ReadAllText(file, Encoding.UTF8); } catch (Exception e) { throw new ConfigError(file + ": " + e.Message); }
            object root;
            try { root = Json.Parse(text); } catch (Exception e) { throw new ConfigError(file + ": not valid JSON (" + e.Message + ")"); }
            if (!(root is Dictionary<string, object> d)) throw new ConfigError(file + ": an object { ... } is expected");
            var s = new Settings();
            var wrong = new List<string>();
            foreach (var kv in d)
            {
                if (kv.Key.StartsWith("$", StringComparison.Ordinal) || kv.Key.StartsWith("//", StringComparison.Ordinal)) continue;   // (a schema, a comment)
                string v = kv.Value == null ? "" : kv.Value is string str ? str : kv.Value is bool b ? (b ? "true" : "false")
                    : kv.Value is double n ? n.ToString(n == Math.Floor(n) ? "0" : "R", CultureInfo.InvariantCulture) : null;
                if (v == null) { wrong.Add(kv.Key + ": a text, a number, true or false is expected"); continue; }
                switch (Kebab(kv.Key))
                {
                    case "game-dir": s.GameDir = Full(file, v); break;
                    case "steam-dir": s.SteamDir = Full(file, v); break;
                    case "wine-bin": s.WineBin = Full(file, v); break;
                    case "wine-prefix": s.WinePrefix = Full(file, v); break;
                    case "start":
                        if (v != "headless" && v != "display" && v != "no") wrong.Add("start: \"headless\", \"display\" or \"no\", not \"" + v + "\"");
                        s.Start = v; break;
                    case "password-file":
                        try { s.Server.Password = File.ReadAllText(Full(file, v)).Trim(); } catch (Exception e) { wrong.Add("password-file: " + e.Message); }
                        break;
                    default:
                        var key = Kebab(kv.Key);
                        if (!ServerConfig.Known(key)) wrong.Add(kv.Key + ": unknown setting");
                        else if (!s.Server.Set(key, v)) wrong.Add(kv.Key + ": \"" + v + "\" cannot be used");
                        break;
                }
            }
            if (Environment.GetEnvironmentVariable("MPFEVER_SERVER_PASSWORD") is string pw && pw != "") s.Server.Password = pw;
            if (s.Server.World == "") wrong.Add("world: the savegame to host is required");
            if (wrong.Count > 0) throw new ConfigError(file + ":\n  " + string.Join("\n  ", wrong));
            return s;
        }
        static string Full(string file, string p) => p == "" ? null : Path.GetFullPath(p.StartsWith("~/", StringComparison.Ordinal) ? Path.Combine(Shell.Home, p.Substring(2)) : p, Path.GetDirectoryName(Path.GetFullPath(file)));

        static readonly List<string> keep = new List<string>();
        /// <summary>The arguments a new MPFever needs to be this server again (Shell.StartAgain).</summary>
        internal static IEnumerable<string> Keep => keep;

        /// <summary>Takes --config, --nogui and --start; gives the launcher its own arguments.</summary>
        public static string[] Prepare(string[] args, out bool nogui)
        {
            var l = args.ToList();
            nogui = l.Remove("--nogui");
            if (nogui) keep.Add("--nogui");
            string start = Take(l, "--start"), config = Take(l, "--config");
            if (start != null && start != "headless" && start != "display" && start != "no") throw new ConfigError("--start headless|display|no");
            if (!l.Contains("--server")) l.Insert(0, "--server");
            if (config != null)
            {
                config = Path.GetFullPath(config);
                var s = Read(config);
                keep.Add("--config"); keep.Add(config);
                void Env(string k, string v) { if (!string.IsNullOrEmpty(v)) Environment.SetEnvironmentVariable(k, v); }
                Env("MPFEVER_GAMEDIR", s.GameDir); Env("MPFEVER_STEAMPATH", s.SteamDir); Env("MPFEVER_WINEBIN", s.WineBin); Env("MPFEVER_WINEPREFIX", s.WinePrefix);
                start = start ?? s.Start;
                // (the launcher's server reads its own format: written from the JSON at each start, for this user only: it has the password)
                var made = Path.Combine(Shell.DataDir, "server-" + new string(Path.GetFileNameWithoutExtension(config).Where(c => char.IsLetterOrDigit(c) || c == '-' || c == '_').ToArray()) + ".generated.properties");
                using (var f = new FileStream(made, new FileStreamOptions { Mode = FileMode.Create, Access = FileAccess.Write, UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite }))
                    f.Write(Encoding.UTF8.GetBytes("# Written by MPFever from " + config + " at each start: change that file, not this one.\r\n" + s.Server.Text()));
                File.SetUnixFileMode(made, UnixFileMode.UserRead | UnixFileMode.UserWrite);
                ServerConfig.PathOverride = made;
            }
            if (start != null && !l.Contains("--server-start") && !l.Contains("--server-idle"))
            {
                if (start == "no") l.Add("--server-idle"); else { l.Add("--server-start"); l.Add(start); }
            }
            return l.ToArray();
        }

        static string Take(List<string> l, string name)
        {
            int i = l.IndexOf(name);
            if (i < 0) return null;
            if (i + 1 >= l.Count) throw new ConfigError(name + " needs a value");
            var v = l[i + 1]; l.RemoveRange(i, 2);
            return v;
        }

        /// <summary>What prevents this server from starting, with the program's exit code, or null.</summary>
        internal static string Missing(bool starts, out int code)
        {
            code = 0;
            if (!starts) return null;
            var rt = GameRuntime.Current;
            if (rt.Exe == null) { code = 3; return "Transport Fever 3 was not found: install it, or give its folder (\"gameDir\"). A dedicated server runs the real game; to pass on a session another computer hosts, use the relay instead (relay/, docs/RELAY.md)."; }
            if (rt.Problem != null) { code = 4; return rt.Problem; }
            return null;
        }

        /// <summary>The server without a window. Exit codes: 0 stopped as asked, 1 an error, 2 bad settings, 3 no game, 4 the game
        /// cannot be started (Proton, Wine), 5 no X server.</summary>
        public static int Run(string[] args)
        {
            Log.Line += l => { try { Console.WriteLine(l); } catch { } };
            HeadlessBackend.Unanswered = (text, answer) => Log.Warn("(" + answer + ") " + text);
            bool starts = args.Contains("--server-start");
            Log.Init(Path.Combine(Shell.DataDir, "logs"));
            var why = Missing(starts, out int code);
            if (why != null) { Console.Error.WriteLine("MPFever: " + why); return code; }
            Process x = null;
            if (starts && !Shell.IsMac && string.IsNullOrEmpty(Environment.GetEnvironmentVariable("DISPLAY")))
            {
                x = Xvfb(out var disp);
                if (x == null) { Console.Error.WriteLine("MPFever: the game opens a window even when it draws nothing: it needs an X server. Install Xvfb (apt install xvfb), or set DISPLAY."); return 5; }
                Environment.SetEnvironmentVariable("DISPLAY", disp);
                Log.W("Xvfb " + disp + " (pid " + x.Id + ")");
            }
            int asked = 0;
            void Stop(string signal)
            {
                int n = Interlocked.Increment(ref asked);
                Log.W(signal + (n == 1 ? ": the world is saved, then the server stops" : ": still stopping (" + n + ")"));
                Command("exit");
            }
            var regs = new List<PosixSignalRegistration>();
            foreach (var s in new[] { PosixSignal.SIGTERM, PosixSignal.SIGINT, PosixSignal.SIGHUP })
                regs.Add(PosixSignalRegistration.Create(s, c => { c.Cancel = true; Stop(s.ToString()); }));
            if (!Console.IsInputRedirected || Environment.GetEnvironmentVariable("MPFEVER_STDIN") == "1")
                new Thread(() => { string l; while ((l = Console.ReadLine()) != null) if (l.Trim() != "") Command(l.Trim()); }) { IsBackground = true, Name = "Console" }.Start();
            try { return Program.Main(args); }
            finally
            {
                foreach (var r in regs) r.Dispose();
                if (x != null) try { x.Kill(); x.WaitForExit(3000); } catch { }
            }
        }

        /// <summary>A console command, once the server's window (which nobody sees) is there.</summary>
        internal static void Command(string line)
        {
            for (int i = 0; i < 300; i++)
            {
                if ((FormsBackend.Current as HeadlessBackend)?.Main is MainForm m && m.IsHandleCreated)
                {
                    try { m.BeginInvoke((Action)(() => m.ServerCommand(line))); return; } catch { }
                }
                Thread.Sleep(100);
            }
            Log.Warn("the server did not take: " + line);
        }

        /// <summary>An X server without a screen, on a free display number.</summary>
        static Process Xvfb(out string display)
        {
            display = null;
            var bin = Shell.Which("Xvfb");
            if (bin == null) return null;
            var psi = new ProcessStartInfo(bin) { UseShellExecute = false, RedirectStandardOutput = true };
            foreach (var a in new[] { "-displayfd", "1", "-screen", "0", "1024x768x24", "-nolisten", "tcp" }) psi.ArgumentList.Add(a);
            var p = Process.Start(psi);
            var line = p.StandardOutput.ReadLineAsync();
            if (!line.Wait(10000) || string.IsNullOrWhiteSpace(line.Result)) { try { p.Kill(); } catch { } return null; }
            display = ":" + line.Result.Trim();
            return p;
        }
    }

    /// <summary>MPFever --check: what is found here, without starting anything.</summary>
    static class Diagnosis
    {
        public static int Run()
        {
            void Row(string k, object v) => Console.WriteLine((k + ":").PadRight(18) + (v ?? "-"));
            Row("MPFever", MainForm.Version);
            Row("System", SystemInfo.Name());
            Row("Processor", SystemInfo.Cpu());
            Row("Program files", Shell.ProgramDir);
            Row("Settings, logs", Shell.DataDir);
            Row("winhttp.dll", File.Exists(Path.Combine(Shell.ProgramDir, "winhttp.dll")) ? "present" : "missing");
            Row("Native library", File.Exists(NativeLibrary.File_) ? NativeLibrary.File_ : "missing");
            Row("Mod", GameInstall.FindModSource() ?? "missing");
            var steam = GameInstall.SteamPath();
            Row("Steam", steam == null ? "not found" : steam + (SteamUnix.IsFlatpak(steam) ? " (flatpak)" : ""));
            Row("Steam account", GameInstall.ActiveSteamUser() == null ? "-" : "found");
            foreach (var c in GameInstall.AllCopies()) Row("Game", c + " [" + GameInstall.PlatformOf(c) + ", " + GameFiles.BuildOf(c) + "]");
            var rt = GameRuntime.Current;
            if (rt.Exe == null) { Row("Game", "Transport Fever 3 not found"); return 3; }
            Row("Used", rt.GameDir);
            Row("Started with", rt.Kind == "" ? "-" : rt.Kind + ": " + string.Join(" ", new[] { rt.Program }.Concat(rt.Before)));
            if (rt.Prefix != null) Row("Wine prefix", rt.Prefix.Dir + (rt.Prefix.Exists ? "" : " (not made yet)"));
            Row("Plays with", rt.WindowsGame ? "players on Windows, Proton and Wine" : "players with " + rt.Sim + " only");
            if (rt.Problem != null) { Row("Problem", rt.Problem); return 4; }
            return 0;
        }
    }
}
