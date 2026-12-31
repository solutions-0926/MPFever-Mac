using System;
using System.IO;
using System.Linq;

namespace MPFever.Tests
{
    static class Program
    {
        static int Main(string[] a)
        {
            if (a.Length == 0) { Console.Error.WriteLine("MPFever.Tests platform | facts <mods folder> | host | join | launcher <arguments of MPFever>"); return 2; }
            // (nothing of this account is read or written: settings, logs and Steam are in a folder of the test)
            if (string.IsNullOrEmpty(Environment.GetEnvironmentVariable("MPFEVER_DATADIR")))
            {
                var d = Path.Combine(Path.GetTempPath(), "mpfever-tests-data-" + Environment.ProcessId);
                Environment.SetEnvironmentVariable("MPFEVER_DATADIR", d);
                AppDomain.CurrentDomain.ProcessExit += (s, e) => { try { Directory.Delete(d, true); } catch { } };
            }
            if (a[0] == "platform") return PlatformTests.Run();
            // the launcher as a player has it, its window never shown (HeadlessBackend), its log here
            if (a[0] == "launcher")
            {
                Log.Line += l => { try { Console.WriteLine(l); } catch { } };
                return MPFever.Program.Main(SteamCommand.Take(a.Skip(1).ToArray()));
            }
            return Shared.Run(a);
        }
    }
}
