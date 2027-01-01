namespace MPFever
{
    /// <summary>Where this MPFever's updates come from, in one place. The versions that play with a native Mac game are published by
    /// this repository; the original's Windows package does not have that part, so the Windows launcher asks here too (the original's
    /// version would take it out again). To move the updates to the original MPFever later: one last release here with Repo =
    /// "dkdknight/MPFever", Prereleases = false and Revision = 0 (the Linux and macOS packages: UPDATE_REPO in scripts/lib.sh).</summary>
    static class UpdateSource
    {
        public const string Repo = "solutions-0926/MPFever-Mac";
        /// <summary>Test versions are published as pre-releases and are offered as updates too.</summary>
        public const bool Prereleases = true;
        /// <summary>The build of this port within one MPFever version: 0.9.18, revision 2 is published as 0.9.18.2. One more for each
        /// release; from 1 again with a new MPFever version. The players' versions are compared without it, as before.</summary>
        public const int Revision = 4;
        public static string Current => MainForm.Version + (Revision > 0 ? "." + Revision : "");
        /// <summary>The players' archive by its exact name: the release holds the Mac's .zip files as well.</summary>
        public const string WindowsPackage = "MPFever-Windows-x64.zip";
    }
}
