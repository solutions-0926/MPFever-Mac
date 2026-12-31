using System;
using System.Collections.Generic;

// The launcher's Core.cs (shared with the Windows launcher, see MPFeverRelay.csproj) refers to a few members of classes that
// live in Windows-only files (MainForm.cs, Mods.cs). The Linux relay has no game and no window: these are the minimum.
namespace MPFever
{
    static class MainForm
    {
        // Core.cs sends a version in the join of the relay's own self-test clients; the relay itself never reads one (it checks RelayProtocol)
        public const string Version = "selftest";
        internal static string MemNow() => "";
    }

    static class Mods
    {
        public static readonly HashSet<string> MovedOut = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        public static string InstalledDlcs() => "";
        // (0.9.8, #557) the mods a started game found: the relay starts no game
        public static void NoteLaunch() { }
    }

    // used by GameLink (the link to a running game), which the Linux relay never creates
    static class Options
    {
        public static bool Disabled => true;
        public static string ModFile() => "";
        public static string InfoFile() => "";
        public static Dictionary<string, string> NativeEnv() => new Dictionary<string, string>();
        public static Dictionary<string, string> TestDefaults() => new Dictionary<string, string>();
    }

    static class Reporter
    {
        public static int OtherGamesRunning(int exceptPid) => 0;
    }

    // the launcher's folders (Shell.cs): the relay has its own settings
    static class Shell
    {
        public static void Replace(string path, System.Action<string> write) => write(path);
        public static string ProgramDir => AppContext.BaseDirectory;
        public static string DataDir => AppContext.BaseDirectory;
        public static string ProgramForGame => "";
        public static void Replace(string path, Action<string> write) => write(path);
    }

    // which simulation a game has (Sim.cs): the relay starts none, its self-test's players are those of the Windows build
    static class Sim
    {
        public const string Windows = "win-x64";
        public static string Field => "";
        public static string Of(Dictionary<object, object> t) => t != null && t.TryGetValue("sim", out var v) && v is string s && s != "" ? s : Windows;
    }
}
