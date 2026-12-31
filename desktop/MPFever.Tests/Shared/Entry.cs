using System;

namespace MPFever.Tests
{
    /// <summary>What both programs can do: the one of Linux and macOS (.NET 10) and the Windows one (.NET Framework, Mono).</summary>
    static class Shared
    {
        public static int bad;
        public static void Check(bool ok, string what)
        {
            if (!ok) bad++;
            Console.WriteLine((ok ? "ok    " : "FAIL  ") + what);
        }

        public static int Run(string[] a)
        {
            if (Environment.GetEnvironmentVariable("MPFEVER_TESTLOG") == "1") Log.Line += l => Console.Error.WriteLine(l);
            switch (a[0])
            {
                case "facts": Facts.Print(a[1]); return 0;
                case "delta-make": Facts.DeltaMake(a[1]); return 0;
                case "delta-apply": return Facts.DeltaApply(a[1], a[2]);
                case "host": return LinkTest.Host(a[1], a[2]);
                case "join": return LinkTest.Join(int.Parse(a[1]), a[2]);
            }
            Console.Error.WriteLine("unknown: " + a[0]);
            return 2;
        }
#if !NET
        static int Main(string[] a) => Run(a);
#endif
    }
}
