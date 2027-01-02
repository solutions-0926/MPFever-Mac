using System;
using System.Diagnostics;
using System.IO;

namespace MPFever
{
    /// <summary>What MPFever asks of the system around it: its folders, its own program, a page or a folder opened. This file is the
    /// Windows side (the very calls the launcher always made); desktop/MPFever.Core/Platform/Shell.Unix.cs is Linux's and macOS's.</summary>
    static partial class Shell
    {
#if !MPF_CROSS
        /// <summary>MPFever's program files (winhttp.dll, mod\).</summary>
        public static string ProgramDir => AppDomain.CurrentDomain.BaseDirectory;
        /// <summary>What MPFever writes: settings, logs, reports, the server's files.</summary>
        public static string DataDir => AppDomain.CurrentDomain.BaseDirectory;
        /// <summary>The characters no file name has, on any PC of a session: Windows' own list, on every system (names travel).</summary>
        public static readonly char[] BadNameChars = Path.GetInvalidFileNameChars();
        /// <summary>The program that starts MPFever.</summary>
        public static string ProgramFile => Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "MPFever.exe");
        /// <summary>The program's path as written for the game (mpfever_path.txt: an invitation starts MPFever with it).</summary>
        public static string ProgramForGame => System.Reflection.Assembly.GetExecutingAssembly().Location;
        /// <summary>Writes a file of the game's folder (on Linux and macOS: a new file put in its place).</summary>
        public static void Replace(string path, Action<string> write) => write(path);
        /// <summary>A new MPFever with these arguments (this one then closes).</summary>
        public static void StartAgain(string args, string workDir)
            => Process.Start(new ProcessStartInfo(ProgramFile, args) { UseShellExecute = false, WorkingDirectory = workDir });
        /// <summary>A web page, in the browser.</summary>
        public static void OpenUrl(string url) => Process.Start(url);
        public static void OpenLink(string url) => Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
        public static void OpenFolder(string dir) => Process.Start("explorer.exe", "\"" + dir + "\"");
        public static void ShowFile(string file) => Process.Start("explorer.exe", "/select,\"" + file + "\"");
        public static void EditText(string file) => Process.Start("notepad.exe", "\"" + file + "\"");
#endif
    }
}
