using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

namespace MPFever
{
    /// <summary>--selftest, the part that only Linux and macOS have: this program's own update.</summary>
    static class CrossSelfTest
    {
        public static bool Run()
        {
            bool ok = true;
            void C(bool c, string what) { Log.W((c ? "ok    " : "FAIL  ") + "package update: " + what); ok &= c; }
            C(UpdateUnix.PackageOf(false, Architecture.X64) == "MPFever-Linux-x64.tar.gz" && UpdateUnix.PackageOf(true, Architecture.Arm64) == "MPFever-macOS-arm64.zip"
                && UpdateUnix.PackageOf(true, Architecture.X64) == "MPFever-macOS-x64.zip", "the packages' names");
            string A(string n) => "{\"name\":\"" + n + "\",\"browser_download_url\":\"https://x/" + n + "\",\"size\":5}";
            string R(string tag, params string[] names) => "{\"tag_name\":\"" + tag + "\",\"draft\":false,\"prerelease\":false,\"assets\":[" + string.Join(",", names.Select(A)) + "]}";
            var all = new[] { "MPFever-1.2.0-relay-win-x64.zip", "MPFever-1.2.0-server.zip", "MPFever-1.2.0.zip", "MPFever-Linux-x64.tar.gz", "MPFever-macOS-arm64.zip", "MPFever-macOS-x64.zip", "MPFever-Windows-x64.zip" };
            var json = "[" + R("1.3.0", "MPFever-1.3.0.zip") + "," + R("1.2.0", all) + "]";
            foreach (var p in new[] { "MPFever-Linux-x64.tar.gz", "MPFever-macOS-arm64.zip", "MPFever-macOS-x64.zip" })
                C(Updater.Newest(json, "1.0.0", false, p) is UpdateInfo u && u.Version == "1.2.0" && u.ZipUrl.EndsWith("/" + p, StringComparison.Ordinal), p + ": the newest release that has it");
            C(Updater.Newest(json, "1.2.0", false, "MPFever-Linux-x64.tar.gz") == null, "nothing newer");
            C(Updater.Newest("[" + R("1.2.0", all) + "]", "1.0.0") is UpdateInfo w && w.ZipUrl.EndsWith("/MPFever-1.2.0.zip", StringComparison.Ordinal), "a Windows launcher still takes its own archive from such a release");

            var test = "[" + R("0.9.18.2", "MPFever-macOS-arm64.zip", "MPFever-Windows-x64.zip").Replace("\"prerelease\":false", "\"prerelease\":true") + "," + R("mac-0.9.17-3", "MPFever-macOS-arm64.dmg") + "]";
            foreach (var p in new[] { "MPFever-macOS-arm64.zip", UpdateSource.WindowsPackage })
                C(Updater.Newest(test, "0.9.18.1", false, p, true) is UpdateInfo t && t.Version == "0.9.18.2" && t.ZipUrl.EndsWith("/" + p, StringComparison.Ordinal), p + ": a test version with a higher revision");
            C(Updater.Newest(test, "0.9.18.2", false, "MPFever-macOS-arm64.zip", true) == null && Updater.Newest(test, "0.9.19.1", false, "MPFever-macOS-arm64.zip", true) == null, "  not the same one, nor an older one");
            C(Updater.Newest(test, "0.9.18.1", false, "MPFever-macOS-arm64.zip") == null, "  left out where pre-releases do not count");

            var arch = Path.GetTempFileName();
            try
            {
                string With(byte[] head) { var b = new byte[64]; head.CopyTo(b, 0); File.WriteAllBytes(arch, b); return GameFiles.ArchOf(arch); }
                var elf = new byte[20]; elf[0] = 0x7f; elf[1] = 0x45; elf[2] = 0x4c; elf[3] = 0x46; elf[18] = 62;
                var x = With(elf); elf[18] = 183;
                C(x == "x64" && With(elf) == "arm64" && With(new byte[] { 0xcf, 0xfa, 0xed, 0xfe, 0x0c, 0, 0, 1 }) == "arm64" && With(new byte[] { 0xcf, 0xfa, 0xed, 0xfe, 7, 0, 0, 1 }) == "x64",
                    "a native game's processor read from the game");
            }
            finally { File.Delete(arch); }

            var home = Path.Combine(Path.GetTempPath(), "mpfever-selftest-bottles-" + Guid.NewGuid().ToString("N"));
            try
            {
                string Put(string file, string text = "x") { var p = Path.Combine(home, file); Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p, text); return p; }
                Put(Bottles.CrossOverBottles + "/Empty/drive_c/windows/x");
                C(!Bottles.GameDirs(home).Any() && Bottles.SteamOf(null, home) == null, "Mac: a bottle without the game: none");
                var c = Bottles.WhiskyBottles + "/B1/drive_c/";
                var steam = Path.GetDirectoryName(Put(c + "Program Files (x86)/Steam/steam.exe"));
                Put(c + "Program Files (x86)/Steam/steamapps/libraryfolders.vdf", "\"libraryfolders\"\n{\n\"0\"\n{\n\"path\" \"C:\\\\Program Files (x86)\\\\Steam\"\n}\n\"1\"\n{\n\"path\" \"C:\\\\Lib\"\n}\n}\n");
                var game = Path.GetDirectoryName(Put(c + "Lib/steamapps/common/Transport Fever 3/TransportFever3.exe"));
                C(Bottles.GameDirs(home).Distinct().SequenceEqual(new[] { game }), "Mac: the Windows game in a second library of a bottle's Steam");
                C(Bottles.SteamOf(null, home) == steam && Bottles.SteamOf(game, home) == steam, "  that bottle's Steam: its savegames and account");
                var lib = Put("My Games/native/libmpfever.so"); Put("My Games/native/mpfever_sigs_unix.txt"); Put("session/x");
                var used = NativeLibrary.Loadable(lib, Path.Combine(home, "session"));
                C(used == Path.Combine(home, "session", "libmpfever.so") && File.Exists(used) && File.Exists(Path.Combine(home, "session", "mpfever_sigs_unix.txt")),
                    "the native library in a folder with a space: loadable");
                var env = new Dictionary<string, string>();
                Bottles.Variables(env, GameRuntime.PrefixAround(game));
                C(env.TryGetValue("WINEMSYNC", out var m) && m == "1", "  Whisky's variables");
            }
            finally { try { Directory.Delete(home, true); } catch { } }

            var dir = Path.Combine(Path.GetTempPath(), "mpfever-selftest-package-" + Guid.NewGuid().ToString("N"));
            try
            {
                void Put(string f, string text, bool exec = false)
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(f)); File.WriteAllText(f, text);
                    if (exec) File.SetUnixFileMode(f, (UnixFileMode)0x1ed);     // 0755
                }
                bool Exec(string f) => File.Exists(f) && (File.GetUnixFileMode(f) & UnixFileMode.UserExecute) != 0;
                void Pack(string what, string into)
                {
                    using (var p = Process.Start(new ProcessStartInfo("/bin/sh", "-c \"" + what + "\"") { WorkingDirectory = into, UseShellExecute = false })) p.WaitForExit();
                }
                var made = Path.Combine(dir, "made");
                Put(Path.Combine(made, "MPFever", "MPFever"), "new", true);
                Put(Path.Combine(made, "MPFever", "mod", "mpfever_1", "mod.json"), "new");
                Put(Path.Combine(made, "MPFever", "mpfever_settings.txt"), "the package's");
                Pack("tar -czf ../l.tar.gz MPFever", made);
                var app = Path.Combine(dir, "app");
                Put(Path.Combine(app, "MPFever"), "old", true);
                Put(Path.Combine(app, "mod", "mpfever_1", "gone.lua"), "old");
                Put(Path.Combine(app, "mpfever_settings.txt"), "mine");
                var files = Path.Combine(dir, "files");
                UpdateUnix.Unpack(Path.Combine(dir, "l.tar.gz"), files, false);
                Updater.Install(files, app);
                C(File.ReadAllText(Path.Combine(app, "MPFever")) == "new" && Exec(Path.Combine(app, "MPFever")), "Linux: the program replaced, still executable");
                C(File.Exists(Path.Combine(app, "mod", "mpfever_1", "mod.json")) && !File.Exists(Path.Combine(app, "mod", "mpfever_1", "gone.lua")), "  the mod replaced as a whole");
                C(File.ReadAllText(Path.Combine(app, "mpfever_settings.txt")) == "mine", "  the player's settings kept");

                Put(Path.Combine(made, "MPFever.app", "Contents", "MacOS", "MPFever"), "new", true);
                System.IO.Compression.ZipFile.CreateFromDirectory(Path.Combine(made, "MPFever.app"), Path.Combine(dir, "m.zip"), System.IO.Compression.CompressionLevel.Fastest, true);
                var bundle = Path.Combine(dir, "Applications");
                Put(Path.Combine(bundle, "MPFever.app", "Contents", "MacOS", "MPFever"), "old", true);
                Put(Path.Combine(bundle, "Other.app", "x"), "other");
                UpdateUnix.Unpack(Path.Combine(dir, "m.zip"), files + "m", true);
                Updater.Install(files + "m", bundle);
                var exe = Path.Combine(bundle, "MPFever.app", "Contents", "MacOS", "MPFever");
                C(File.ReadAllText(exe) == "new" && Exec(exe) && File.Exists(Path.Combine(bundle, "Other.app", "x")), "macOS: MPFever.app replaced, still executable, the other programs untouched");

                Put(Path.Combine(dir, "bad", "evil.txt"), "x");
                Pack("tar -czPf ../b.tar.gz ../bad/evil.txt", made);
                bool refused = false;
                try { UpdateUnix.Unpack(Path.Combine(dir, "b.tar.gz"), Path.Combine(dir, "in", "files"), false); } catch (IOException) { refused = true; }
                C(refused && !Directory.Exists(Path.Combine(dir, "in", "bad")), "an archive that writes outside its folder: refused");
            }
            catch (Exception e) { C(false, e.ToString()); }
            finally { try { Directory.Delete(dir, true); } catch { } }
            return ok;
        }
    }
}
