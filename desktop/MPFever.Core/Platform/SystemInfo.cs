using System;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

namespace MPFever
{
    /// <summary>What a report says of this computer.</summary>
    static class SystemInfo
    {
        public static string Name()
        {
            if (Shell.IsMac) return "macOS " + (Shell.Output("/usr/bin/sw_vers", "-productVersion") ?? Environment.OSVersion.Version.ToString()) + " (" + RuntimeInformation.OSArchitecture + ")";
            string pretty = "Linux";
            foreach (var f in new[] { "/run/host/os-release", "/etc/os-release" })
                try
                {
                    var l = File.ReadAllLines(f).FirstOrDefault(x => x.StartsWith("PRETTY_NAME=", StringComparison.Ordinal));
                    if (l != null) { pretty = l.Substring(12).Trim('"'); break; }
                }
                catch { }
            return pretty + " (kernel " + Environment.OSVersion.Version + ", " + RuntimeInformation.OSArchitecture + ")";
        }
        public static string Cpu()
        {
            string n = null;
            if (Shell.IsMac) n = Shell.Output("/usr/sbin/sysctl", "-n", "machdep.cpu.brand_string");
            else try { n = File.ReadLines("/proc/cpuinfo").FirstOrDefault(l => l.StartsWith("model name", StringComparison.Ordinal))?.Split(new[] { ':' }, 2)[1].Trim(); } catch { }
            return n ?? "?";
        }
        /// <summary>This process's own memory (not shared, not only reserved), in bytes.</summary>
        public static long OwnMemory()
        {
            if (!Shell.IsMac)
                try { return (long)Kb(File.ReadLines("/proc/self/status").First(l => l.StartsWith("RssAnon:", StringComparison.Ordinal))); } catch { }
            using (var p = System.Diagnostics.Process.GetCurrentProcess()) return p.WorkingSet64;
        }
        /// <summary>Gives the memory collected back to the system (this .NET keeps it for itself unless told to).</summary>
        public static void GiveBackMemory() => GC.Collect(GC.MaxGeneration, GCCollectionMode.Aggressive, true, true);

        /// <summary>Free and total memory, in bytes.</summary>
        public static bool Memory(out ulong free, out ulong total)
        {
            free = total = 0;
            try
            {
                if (Shell.IsMac)
                {
                    ulong.TryParse(Shell.Output("/usr/sbin/sysctl", "-n", "hw.memsize"), out total);
                    ulong page = 16384, pages = 0;
                    foreach (var l in (Shell.Output("/usr/bin/vm_stat") ?? "").Split('\n'))
                    {
                        var m = System.Text.RegularExpressions.Regex.Match(l, @"page size of (\d+)");
                        if (m.Success) page = ulong.Parse(m.Groups[1].Value);
                        if (l.StartsWith("Pages free", StringComparison.Ordinal) || l.StartsWith("Pages inactive", StringComparison.Ordinal)) pages += ulong.Parse(l.Split(':')[1].Trim(' ', '.'));
                    }
                    free = pages * page;
                    return total > 0 && pages > 0;
                }
                foreach (var l in File.ReadLines("/proc/meminfo"))
                {
                    if (l.StartsWith("MemTotal:", StringComparison.Ordinal)) total = Kb(l);
                    else if (l.StartsWith("MemAvailable:", StringComparison.Ordinal)) { free = Kb(l); break; }
                }
                return total > 0;
            }
            catch { return false; }
        }
        static ulong Kb(string l) => ulong.Parse(new string(l.Where(char.IsDigit).ToArray())) << 10;
    }
}
