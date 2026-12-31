using System;
using System.Formats.Tar;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;

namespace MPFever
{
    /// <summary>The automatic update of this program's own package: another file of the release than Windows', another layout. The
    /// repository asked is the one that built the package (UpdateRepo of the build); one without such a package updates nothing.</summary>
    static class UpdateUnix
    {
        public static readonly string Repo = Assembly.GetExecutingAssembly().GetCustomAttributes<AssemblyMetadataAttribute>()
            .FirstOrDefault(a => a.Key == "UpdateRepo")?.Value is string s && s != "" ? s : "dkdknight/MPFever";

        /// <summary>The release's file for this system, the exact name (scripts/package-release.py).</summary>
        public static string Package => PackageOf(Shell.IsMac, RuntimeInformation.ProcessArchitecture);
        internal static string PackageOf(bool mac, Architecture a)
        {
            var cpu = a == Architecture.Arm64 ? "arm64" : a == Architecture.X64 ? "x64" : a.ToString().ToLowerInvariant();
            return mac ? "MPFever-macOS-" + cpu + ".zip" : "MPFever-Linux-" + cpu + ".tar.gz";
        }

        /// <summary>The folder whose files an update replaces: the program's, or the one that holds MPFever.app.</summary>
        public static string Into => Shell.AppBundle == null ? AppContext.BaseDirectory : Path.GetDirectoryName(Shell.AppBundle);

        /// <summary>Installed by the system (/opt, a .deb) or read-only (an image): updated from there, not by the program.</summary>
        public static bool CanWrite => Shell.Writable(Into);

        /// <summary>The package's files in dst, its one folder left out; for macOS MPFever.app under this program's own name.</summary>
        public static void Unpack(string file, string dst, bool mac)
        {
            Directory.CreateDirectory(dst);
            if (mac) ZipFile.ExtractToDirectory(file, dst);       // (refuses an entry outside dst; keeps the modes of the archive)
            else
                using (var gz = new GZipStream(File.OpenRead(file), CompressionMode.Decompress)) TarFile.ExtractToDirectory(gz, dst, false);
            if (mac)
            {
                var app = Path.Combine(dst, "MPFever.app");
                if (!File.Exists(Path.Combine(app, "Contents", "MacOS", "MPFever"))) throw new IOException("MPFever.app is missing from the update");
                var name = Shell.AppBundle == null ? "MPFever.app" : Path.GetFileName(Shell.AppBundle);
                if (name != "MPFever.app") Directory.Move(app, Path.Combine(dst, name));
                return;
            }
            var top = Path.Combine(dst, "MPFever");
            var bin = Path.Combine(top, "MPFever");
            if (!File.Exists(bin)) throw new IOException("MPFever is missing from the update");
            var aside = dst + ".one";
            Directory.Move(top, aside);
            Directory.Delete(dst, true);
            Directory.Move(aside, dst);
            bin = Path.Combine(dst, "MPFever");
            File.SetUnixFileMode(bin, File.GetUnixFileMode(bin) | UnixFileMode.UserExecute | UnixFileMode.GroupExecute | UnixFileMode.OtherExecute);
        }
    }
}
