using System;
using System.Runtime.InteropServices;

namespace MPFever
{
    /// <summary>The launcher's timing on macOS. Two things:
    /// - LinkThread: the thread that reads what the game writes, every 5 ms. macOS lets a usual thread sleep longer than asked: 5 ms
    ///   lasted 17 to 21 ms on GitHub's Macs with Apple silicon and 6 to 16 ms on those with Intel, whatever the thread's class; with
    ///   a time constraint (the class of audio threads) 5.0 to 5.2 ms on both. Not measured on a Mac that is no virtual machine.
    /// - Begin/End: a program whose window is hidden behind the game is slowed down (App Nap); NSProcessInfo's
    ///   beginActivityWithOptions:reason: asks not to be. It does not change the 5 ms above.</summary>
    static class MacActivity
    {
        const string Objc = "/usr/lib/libobjc.A.dylib";
        [DllImport(Objc)] static extern IntPtr objc_getClass(string name);
        [DllImport(Objc)] static extern IntPtr sel_registerName(string name);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern IntPtr Send(IntPtr to, IntPtr what);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern IntPtr SendText(IntPtr to, IntPtr what, [MarshalAs(UnmanagedType.LPUTF8Str)] string text);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern IntPtr SendBegin(IntPtr to, IntPtr what, ulong options, IntPtr reason);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern void SendEnd(IntPtr to, IntPtr what, IntPtr activity);

        [StructLayout(LayoutKind.Sequential)] struct TimeConstraint { public uint Period, Computation, Constraint; public int Preemptible; }
        [StructLayout(LayoutKind.Sequential)] struct Timebase { public uint Numer, Denom; }
        const string System_ = "/usr/lib/libSystem.B.dylib";
        [DllImport(System_)] static extern IntPtr pthread_self();
        [DllImport(System_)] static extern uint pthread_mach_thread_np(IntPtr thread);
        [DllImport(System_)] static extern int mach_timebase_info(out Timebase t);
        [DllImport(System_)] static extern int thread_policy_set(uint thread, int flavor, ref TimeConstraint policy, uint count);

        /// <summary>This thread wakes when it asked to: every 5 ms, for half a millisecond's work, done within 2 (a longer work goes on
        /// as a usual thread's). False: not on a Mac, or macOS refused. MPFEVER_TIMER1MS=0: not asked, as for Windows' timer.</summary>
        public static bool LinkThread()
        {
            if (!OperatingSystem.IsMacOS() || Environment.GetEnvironmentVariable("MPFEVER_TIMER1MS") == "0") return false;
            try
            {
                if (mach_timebase_info(out var b) != 0 || b.Numer == 0) return false;
                uint Ticks(double ms) => (uint)(ms * 1e6 * b.Denom / b.Numer);
                var p = new TimeConstraint { Period = Ticks(5), Computation = Ticks(0.5), Constraint = Ticks(2), Preemptible = 1 };
                int r = thread_policy_set(pthread_mach_thread_np(pthread_self()), 2 /* THREAD_TIME_CONSTRAINT_POLICY */, ref p, 4);
                if (r != 0) Log.W("macOS: time constraint refused (" + r + ")");
                return r == 0;
            }
            catch (Exception e) { Log.W("macOS: time constraint: " + e.Message); return false; }
        }

        // NSActivityUserInitiatedAllowingIdleSystemSleep | NSActivityLatencyCritical (NSProcessInfo.h)
        const ulong Options = 0x00EFFFFFUL | 0xFF00000000UL;
        static IntPtr activity;
        static readonly object gate = new object();

        static IntPtr Info() => Send(objc_getClass("NSProcessInfo"), sel_registerName("processInfo"));

        public static bool Begin()
        {
            lock (gate)
            {
                if (activity != IntPtr.Zero) return true;
                try
                {
                    System.Runtime.InteropServices.NativeLibrary.Load("/System/Library/Frameworks/Foundation.framework/Foundation");
                    var why = SendText(objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"), "multiplayer session of the game");
                    var a = SendBegin(Info(), sel_registerName("beginActivityWithOptions:reason:"), Options, why);
                    activity = a == IntPtr.Zero ? a : Send(a, sel_registerName("retain"));
                }
                catch (Exception e) { Log.W("macOS activity: " + e.Message); }
                return activity != IntPtr.Zero;
            }
        }

        public static void End()
        {
            lock (gate)
            {
                if (activity == IntPtr.Zero) return;
                SendEnd(Info(), sel_registerName("endActivity:"), activity);
                Send(activity, sel_registerName("release"));
                activity = IntPtr.Zero;
            }
        }
    }
}
