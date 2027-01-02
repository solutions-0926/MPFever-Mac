using System.Collections.Generic;

namespace MPFever
{
    /// <summary>Which games compute the same world. The Windows build of Transport Fever 3 (on Windows, or under Wine and Proton: the
    /// same executable) is the reference and says nothing, as every MPFever before; a native Linux or macOS build, compiled with
    /// another C++ library, adds "sim" to its "join" and "welcome". Whether two of them compute the same world is not known: the
    /// Mac's and the Windows build are let together, as a test and with a warning (the session compares the worlds and resynchronises, as
    /// it does between two Windows builds); any others are refused at the door, by the host and by the player, whoever knows the
    /// field. MPFEVER_MIXSIM=0: every two different ones refused.</summary>
    static class Sim
    {
        public const string Windows = "win-x64";
#if MPF_CROSS
        internal static string ForTest;
        public static string Own => ForTest ?? GameRuntime.Current.Sim;
#else
        public static string Own => Windows;
#endif
        public const string Mac = "macos-arm64";
        /// <summary>Whether two games may share a session.</summary>
        public static bool Together(string a, string b) => a == b
            || (((a == Windows && b == Mac) || (a == Mac && b == Windows)) && System.Environment.GetEnvironmentVariable("MPFEVER_MIXSIM") != "0");
        /// <summary>What everybody in such a session should know.</summary>
        public static string MixedText => L.T("Test : Mac et Windows dans la même partie. Personne ne sait encore si les deux jeux calculent le même monde : des resynchronisations sont probables. Ne jouez pas avec une sauvegarde importante.",
            "Test: Mac and Windows in the same session. Nobody knows yet whether both games compute the same world: resynchronisations are likely. Do not play with a savegame that matters to you.");
        /// <summary>The field to add to a message: none for the Windows build.</summary>
        public static string Field => Own == Windows ? "" : ",[\"sim\"]=" + LuaLit.Quote(Own);
        public static string Of(Dictionary<object, object> t) => t != null && t.TryGetValue("sim", out var v) && v is string s && s != "" ? s : Windows;
        public static string Denied => "{[\"reason\"]=\"sim\",[\"sim\"]=" + LuaLit.Quote(Own) + "}";
        /// <summary>A simulation's name for the player.</summary>
        public static string Name(string sim) => sim == Windows ? L.T("la version Windows du jeu", "the Windows version of the game")
            : L.F("la version native du jeu pour {0}", "the native version of the game for {0}", sim);
        public static string Text(string host) => L.F("L'hôte joue avec {0} et vous avec {1} : ces deux versions ne calculent pas le même monde et ne peuvent pas jouer ensemble.",
            "The host plays with {0} and you with {1}: these two do not compute the same world and cannot play together.", Name(host), Name(Own))
#if MPF_CROSS
            + (Shell.IsMac ? "" : " " + L.T("Pour jouer avec Windows, choisissez Proton dans Steam (Propriétés > Compatibilité).", "To play with Windows, choose Proton in Steam (Properties > Compatibility)."))
#endif
            ;
    }
}
