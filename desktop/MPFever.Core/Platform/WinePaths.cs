using System;
using System.IO;
using System.Linq;

namespace MPFever
{
    /// <summary>A Wine or Proton prefix: the paths of this system as the Windows game sees them, and back.</summary>
    sealed class WinePrefix
    {
        /// <summary>The folder that holds drive_c and dosdevices (Proton: compatdata/&lt;id&gt;/pfx).</summary>
        public readonly string Dir;
        public WinePrefix(string dir) { Dir = dir; }
        public string DriveC => Path.Combine(Dir, "drive_c");
        public bool Exists => Directory.Exists(DriveC);

        /// <summary>C:\... for what is in the prefix's drive, Z:\... (this system's root) for the rest.</summary>
        public string ToWindows(string path)
        {
            if (string.IsNullOrEmpty(path)) return path;
            var c = DriveC + "/";
            if (path.TrimEnd('/') == DriveC) return "C:\\";
            return path.StartsWith(c, StringComparison.Ordinal) ? "C:\\" + path.Substring(c.Length).Replace('/', '\\') : GameInstall.WinPath(path);
        }

        /// <summary>The file or folder a Windows path names, or null when its drive is unknown here. Windows ignores the case of
        /// names, this system may not: each part is looked for as written first, then whatever its case.</summary>
        public string ToHost(string win)
        {
            if (string.IsNullOrEmpty(win) || win.Length < 2 || win[1] != ':' || !char.IsLetter(win[0])) return null;
            char d = char.ToLowerInvariant(win[0]);
            string root = d == 'c' ? DriveC : null;
            if (root == null)
            {
                var link = Path.Combine(Dir, "dosdevices", d + ":");
                try
                {
                    var t = new DirectoryInfo(link).LinkTarget;
                    if (t != null) root = Path.GetFullPath(t, Path.Combine(Dir, "dosdevices"));
                }
                catch { }
                if (root == null && d == 'z') root = "/";
                if (root == null) return null;
            }
            return Insensitive(root, win.Substring(2).Split(new[] { '\\', '/' }, StringSplitOptions.RemoveEmptyEntries));
        }

        internal static string Insensitive(string root, string[] parts)
        {
            var at = root;
            foreach (var p in parts)
            {
                if (p == "." ) continue;
                if (p == "..") { at = Path.GetDirectoryName(at) ?? "/"; continue; }
                var next = Path.Combine(at, p);
                if (!File.Exists(next) && !Directory.Exists(next))
                    try { next = Directory.Exists(at) ? Directory.GetFileSystemEntries(at).FirstOrDefault(e => string.Equals(Path.GetFileName(e), p, StringComparison.OrdinalIgnoreCase)) ?? next : next; }
                    catch { }
                at = next;
            }
            return at;
        }

        /// <summary>The Windows accounts' folders in the prefix (Proton's is "steamuser").</summary>
        public string UserDir
        {
            get
            {
                var users = Path.Combine(DriveC, "users");
                var steam = Path.Combine(users, "steamuser");
                if (Directory.Exists(steam)) return steam;
                try
                {
                    var own = Path.Combine(users, Environment.UserName);
                    if (Directory.Exists(own)) return own;
                    return Directory.GetDirectories(users).FirstOrDefault(u => !string.Equals(Path.GetFileName(u), "Public", StringComparison.OrdinalIgnoreCase)) ?? own;
                }
                catch { return steam; }
            }
        }
        public string LocalAppData => Path.Combine(UserDir, "AppData", "Local");
        public string Public => Path.Combine(DriveC, "users", "Public");

        /// <summary>Where the launcher and the game meet: in the prefix, so that the game sees it whatever its container shares
        /// with this system (Steam as a flatpak has its own /tmp), and always in ASCII for the game's Lua.</summary>
        public string Sessions => Path.Combine(DriveC, "mpfever", "sessions");
    }
}
