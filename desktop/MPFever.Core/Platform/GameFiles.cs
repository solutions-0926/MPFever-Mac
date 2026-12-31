using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace MPFever
{
    enum GameBuild { None, Windows, Linux, Mac }

    /// <summary>Which build of Transport Fever 3 a folder holds. The Windows one is known by its name; the native ones by what
    /// the file is (ELF, a bundle's Mach-O): their exact names were not seen by MPFever's authors yet, any executable whose name
    /// starts with "TransportFever" (spaces, dashes and case aside) is taken.</summary>
    static class GameFiles
    {
        public const string WindowsExe = "TransportFever3.exe";

        static bool Named(string file) => new string(Path.GetFileName(file).Where(char.IsLetterOrDigit).ToArray()).StartsWith("TransportFever", StringComparison.OrdinalIgnoreCase);

        internal static uint Magic(string file)
        {
            try
            {
                using (var f = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                {
                    int a = f.ReadByte(), b = f.ReadByte(), c = f.ReadByte(), d = f.ReadByte();
                    return d < 0 ? 0 : (uint)(a << 24 | b << 16 | c << 8 | d);
                }
            }
            catch { return 0; }
        }
        static bool IsElf(string f) => Magic(f) == 0x7f454c46;
        static bool IsMachO(string f) { var m = Magic(f); return m == 0xcffaedfe || m == 0xcafebabe || m == 0xcafebabf; }

        /// <summary>The processor a native executable is made for, "x64" or "arm64" (not this program's own: an Intel MPFever runs on
        /// Apple Silicon too). A file for both, or an unknown one: the computer's.</summary>
        internal static string ArchOf(string file)
        {
            try
            {
                var h = new byte[20];
                using (var f = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) f.ReadExactly(h);
                int machine = h[18] | h[19] << 8, cpu = BitConverter.ToInt32(h, 4);
                if (IsElf(file)) { if (machine == 62) return "x64"; if (machine == 183) return "arm64"; }
                else if (Magic(file) == 0xcffaedfe) { if (cpu == 0x01000007) return "x64"; if (cpu == 0x0100000c) return "arm64"; }
            }
            catch { }
            return System.Runtime.InteropServices.RuntimeInformation.OSArchitecture == System.Runtime.InteropServices.Architecture.Arm64 ? "arm64" : "x64";
        }

        /// <summary>The game's executable in a folder (or the bundle itself), or null.</summary>
        public static string Executable(string dir, out GameBuild build)
        {
            build = GameBuild.None;
            try
            {
                if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir)) return null;
                var w = Path.Combine(dir, WindowsExe);
                if (File.Exists(w)) { build = GameBuild.Windows; return w; }
                if (Shell.IsMac)
                {
                    var bundles = dir.EndsWith(".app", StringComparison.OrdinalIgnoreCase) ? new[] { dir } : Directory.GetDirectories(dir, "*.app").Where(Named);
                    foreach (var b in bundles)
                    {
                        if (!Named(b)) continue;
                        var macos = Path.Combine(b, "Contents", "MacOS");
                        var exe = !Directory.Exists(macos) ? null : Directory.GetFiles(macos).Where(IsMachO).OrderByDescending(Named).FirstOrDefault();
                        if (exe != null) { build = GameBuild.Mac; return exe; }
                    }
                    // Steam's Mac copy (build 26129055): the program itself lies in the game's folder, without a bundle
                    var plain = Directory.GetFiles(dir).Where(f => Named(f) && IsMachO(f)).OrderBy(f => f.Length).FirstOrDefault();
                    if (plain != null) { build = GameBuild.Mac; return plain; }
                    return null;
                }
                var elf = Directory.GetFiles(dir).Where(f => Named(f) && IsElf(f)).OrderBy(f => f.Length).FirstOrDefault();
                if (elf != null) { build = GameBuild.Linux; return elf; }
            }
            catch { }
            return null;
        }

        public static GameBuild BuildOf(string dir) { Executable(dir, out var b); return b; }
        public static bool Is(string dir) => BuildOf(dir) != GameBuild.None;

        /// <summary>The folders other than Steam's where a player may have the game: GOG's installers, a bundle.</summary>
        public static IEnumerable<string> OtherDirs()
        {
            if (Shell.IsMac)
            {
                yield return "/Applications/Transport Fever 3.app";
                yield return Path.Combine(Shell.Home, "Applications", "Transport Fever 3.app");
                yield break;
            }
            foreach (var r in new[] { "GOG Games", "Games" })
                foreach (var s in new[] { "", "game" })
                    yield return Path.Combine(Shell.Home, r, "Transport Fever 3", s).TrimEnd('/');
        }
    }
}
