using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

namespace MPFever
{
    /// <summary>Linux and macOS: MPFever's folders and the desktop's own commands (xdg-open, open).</summary>
    static partial class Shell
    {
        static readonly bool mac = RuntimeInformation.IsOSPlatform(OSPlatform.OSX);
        /// <summary>(tests) macOS' paths looked at on Linux.</summary>
        internal static bool? MacForTest;
        public static bool IsMac => MacForTest ?? mac;
        public static readonly bool IsArm64 = RuntimeInformation.OSArchitecture == Architecture.Arm64;
        public static string Home => Environment.GetEnvironmentVariable("HOME") is string h && h != "" ? h : Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);

        /// <summary>The characters no file name has, on any PC of a session: Windows' list (here only / and NUL are refused, but
        /// names come from and go to players on Windows).</summary>
        public static readonly char[] BadNameChars = System.Linq.Enumerable.Range(0, 32).Select(i => (char)i).Concat("\"<>|:*?\\/").ToArray();

        static string appBundle;
        /// <summary>The .app this program is in (macOS), or null.</summary>
        public static string AppBundle
        {
            get
            {
                if (appBundle != null) return appBundle == "" ? null : appBundle;
                appBundle = "";
                for (var d = new DirectoryInfo(AppContext.BaseDirectory.TrimEnd('/')); d != null; d = d.Parent)
                    if (d.Name.EndsWith(".app", StringComparison.OrdinalIgnoreCase) && Directory.Exists(Path.Combine(d.FullName, "Contents"))) { appBundle = d.FullName; break; }
                return AppBundle;
            }
        }

        /// <summary>winhttp.dll, mod/, native/: next to the program, or in the bundle's Resources (macOS).</summary>
        public static string ProgramDir
        {
            get
            {
                var res = AppBundle == null ? null : Path.Combine(AppBundle, "Contents", "Resources");
                return res != null && Directory.Exists(Path.Combine(res, "mod")) ? res : AppContext.BaseDirectory;
            }
        }

        static string dataDir;
        /// <summary>Settings, logs, reports: next to the program when MPFever was unpacked into a folder of the player's (as on
        /// Windows), else the user's own data folder (a bundle, /opt, a read-only image). MPFEVER_DATADIR: that folder.</summary>
        public static string DataDir
        {
            get
            {
                if (dataDir != null) return dataDir;
                var d = Environment.GetEnvironmentVariable("MPFEVER_DATADIR");
                if (string.IsNullOrEmpty(d)) d = AppBundle == null && Writable(AppContext.BaseDirectory) ? AppContext.BaseDirectory : UserDataDir;
                Directory.CreateDirectory(d);
                return dataDir = d;
            }
        }

        internal static string UserDataDir
        {
            get
            {
                if (IsMac) return Path.Combine(Home, "Library", "Application Support", "MPFever");
                var x = Environment.GetEnvironmentVariable("XDG_DATA_HOME");
                return Path.Combine(!string.IsNullOrEmpty(x) && Path.IsPathRooted(x) ? x : Path.Combine(Home, ".local", "share"), "MPFever");
            }
        }

        internal static bool Writable(string dir)
        {
            try { var f = Path.Combine(dir, ".write_test_" + Environment.ProcessId); File.WriteAllText(f, ""); File.Delete(f); return true; }
            catch { return false; }
        }

        public static string ProgramFile => Environment.ProcessPath ?? Path.Combine(AppContext.BaseDirectory, "MPFever");

        /// <summary>Written for the Windows game, which starts it through Wine (an invitation accepted in the game).</summary>
        public static string ProgramForGame => GameRuntime.Current.Prefix?.ToWindows(ProgramFile) ?? ProgramFile;

        /// <summary>Writes a file of the game's folder beside it, then puts it in its place: a link there (another tool's, a
        /// developer's) is replaced, what it leads to is not written; and a running game keeps the module it has mapped (written
        /// into, that one would crash: nothing locks a file in use here).</summary>
        public static void Replace(string path, Action<string> write)
        {
            var tmp = path + ".mpfever-new";
            File.Delete(tmp);
            try { write(tmp); File.Move(tmp, path, true); }
            catch { try { File.Delete(tmp); } catch { } throw; }
        }

        public static void StartAgain(string args, string workDir)
        {
            var psi = new ProcessStartInfo(ProgramFile) { UseShellExecute = false, WorkingDirectory = workDir };
            foreach (var a in GameRuntime.Split(args)) psi.ArgumentList.Add(a);
            foreach (var a in ServerCli.Keep) psi.ArgumentList.Add(a);
            // (started by Steam: the new one gets the game's command too)
            if (SteamCommand.Given) { psi.ArgumentList.Add("--steam"); foreach (var a in SteamCommand.All) psi.ArgumentList.Add(a); }
            Process.Start(psi)?.Dispose();
        }

        public static void OpenLink(string url) => OpenUrl(url);
        public static void OpenUrl(string url)
        {
            // (steam:// links and web pages only: nothing else ever comes here)
            if (!Uri.TryCreate(url, UriKind.Absolute, out var u) || (u.Scheme != "https" && u.Scheme != "http" && u.Scheme != "steam")) throw new ArgumentException("not a page: " + url);
            Start(url);
        }
        public static void OpenFolder(string dir) => Start(dir);
        public static void ShowFile(string file)
        {
            if (IsMac) Start("-R", file); else Start(Path.GetDirectoryName(file));
        }
        public static void EditText(string file)
        {
            if (IsMac) Start("-t", file); else Start(file);
        }

        static void Start(params string[] args)
        {
            var psi = new ProcessStartInfo(IsMac ? "/usr/bin/open" : "xdg-open") { UseShellExecute = false };
            foreach (var a in args) psi.ArgumentList.Add(a);
            // (started by Steam: its runtime's libraries and overlay are not for the browser)
            psi.Environment.Remove("LD_PRELOAD");
            if (psi.Environment.TryGetValue("SYSTEM_LD_LIBRARY_PATH", out var sys)) psi.Environment["LD_LIBRARY_PATH"] = sys;
            try { Process.Start(psi)?.Dispose(); }
            catch (System.ComponentModel.Win32Exception e) { throw new IOException(psi.FileName + ": " + e.Message + " (" + args[args.Length - 1] + ")"); }
        }

        /// <summary>The first line(s) a command prints, or null.</summary>
        internal static string Output(string file, params string[] args)
        {
            try
            {
                var psi = new ProcessStartInfo(file) { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true };
                foreach (var a in args) psi.ArgumentList.Add(a);
                using (var p = Process.Start(psi))
                {
                    p.ErrorDataReceived += (s, e) => { };
                    p.BeginErrorReadLine();
                    var t = p.StandardOutput.ReadToEndAsync();
                    if (!p.WaitForExit(5000)) { try { p.Kill(true); } catch { } return null; }
                    return p.ExitCode == 0 ? t.Result.Trim() : null;
                }
            }
            catch { return null; }
        }

        /// <summary>A program in the PATH, or null.</summary>
        internal static string Which(string name)
        {
            foreach (var d in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(':'))
                if (d != "" && File.Exists(Path.Combine(d, name))) return Path.Combine(d, name);
            return null;
        }
    }
}
