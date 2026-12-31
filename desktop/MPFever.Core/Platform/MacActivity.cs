using System;
using System.Runtime.InteropServices;

namespace MPFever
{
    /// <summary>macOS puts the timers of a program together and slows one down whose window is hidden (App Nap): the launcher behind
    /// the game, which reads and writes the session's files every 5 ms. NSProcessInfo's beginActivityWithOptions:reason: tells it that
    /// this program's timing matters while MPFever runs (measured on a virtual Mac without it: 18.8 ms per Thread.Sleep(5)).</summary>
    static class MacActivity
    {
        const string Objc = "/usr/lib/libobjc.A.dylib";
        [DllImport(Objc)] static extern IntPtr objc_getClass(string name);
        [DllImport(Objc)] static extern IntPtr sel_registerName(string name);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern IntPtr Send(IntPtr to, IntPtr what);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern IntPtr SendText(IntPtr to, IntPtr what, [MarshalAs(UnmanagedType.LPUTF8Str)] string text);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern IntPtr SendBegin(IntPtr to, IntPtr what, ulong options, IntPtr reason);
        [DllImport(Objc, EntryPoint = "objc_msgSend")] static extern void SendEnd(IntPtr to, IntPtr what, IntPtr activity);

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
