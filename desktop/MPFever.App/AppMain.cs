using System;
using System.Linq;
using Avalonia;
using Avalonia.Markup.Xaml.Styling;
using Avalonia.Styling;
using Avalonia.Themes.Fluent;
using WF = System.Windows.Forms;

namespace MPFever.App
{
    /// <summary>MPFever on Linux and macOS.</summary>
    public static class AppMain
    {
        const string Help = @"MPFever {0} for Linux and macOS

  MPFever                        the launcher
  MPFever --steam %command%      the game's launch option in Steam (Properties > General): Steam gives MPFever the game's command
  MPFever --join <address>       joins at once
  MPFever --server [--config server.json] [--nogui] [--start headless|display|no]
                                 the dedicated server (docs/LINUX-SERVER.md)
  MPFever --check                what MPFever finds on this computer (game, Steam, Proton, native library), then ends
  MPFever --selftest             the launcher's own tests, without the game
  MPFever --version

Files: settings and logs are next to the program when its folder can be written, else in the user's data folder; MPFEVER_DATADIR sets it.";

        [STAThread]
        public static int Main(string[] args)
        {
            if (args.Contains("--version")) { Console.WriteLine(MainForm.Version); return 0; }
            if (args.Contains("--help") || args.Contains("-h")) { Console.WriteLine(Help, MainForm.Version); return 0; }
            args = SteamCommand.Take(args);
            Pictures.Register();
            if (args.Contains("--check")) return Diagnosis.Run();
            bool nogui = false;
            if (args.Contains("--server") || args.Contains("--config"))
            {
                try { args = ServerCli.Prepare(args, out nogui); }
                catch (ServerCli.ConfigError e) { Console.Error.WriteLine("MPFever: " + e.Message); return 2; }
            }
            var quiet = new[] { "--modscan", "--savecompanies", "--savemods", "--selftest", "--fetch-save" };
            if (args.Any(quiet.Contains)) return MPFever.Program.Main(args);
            bool screen = Shell.IsMac || !string.IsNullOrEmpty(Environment.GetEnvironmentVariable("DISPLAY")) || !string.IsNullOrEmpty(Environment.GetEnvironmentVariable("WAYLAND_DISPLAY"));
            if (!nogui && !screen)
            {
                if (!args.Contains("--server")) { Console.Error.WriteLine("MPFever: no screen here (DISPLAY and WAYLAND_DISPLAY are not set). The dedicated server runs without one: MPFever --server --config server.json"); return 1; }
                nogui = true;
            }
            if (nogui) return ServerCli.Run(args);
            try
            {
                AppBuilder.Configure<App>().UsePlatformDetect().WithInterFont().With(new X11PlatformOptions { WmClass = "MPFever" }).SetupWithoutStarting();
                WF.FormsBackend.Current = new AvaloniaBackend();
            }
            catch (Exception e) { Console.Error.WriteLine("MPFever: the window cannot be shown: " + e.Message); return 1; }
            return MPFever.Program.Main(args);
        }
    }

    sealed class App : Application
    {
        public override void Initialize()
        {
            Name = "MPFever";
            RequestedThemeVariant = ThemeVariant.Dark;
            Styles.Add(new FluentTheme { Palettes = { [ThemeVariant.Dark] = new ColorPaletteResources { Accent = Fonts.Of(Theme.Accent) } } });
            // (the launcher draws the field around a text box itself)
            Resources["TextControlBackgroundFocused"] = Resources["TextControlBackgroundPointerOver"] = Resources["TextControlBackgroundDisabled"] = Avalonia.Media.Brushes.Transparent;
            Resources["TextControlBorderThemeThicknessFocused"] = new Thickness(0);
            Resources["TextControlForegroundFocused"] = Resources["TextControlForegroundPointerOver"] = Fonts.Brush(Theme.Text);
        }
    }
}
