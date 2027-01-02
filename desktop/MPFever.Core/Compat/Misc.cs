// Two small classes the .NET Framework has and .NET 10 does not, and the pictures of the server's world.
using System;

namespace System.Security.Cryptography
{
    sealed class SHA256Cng : IDisposable
    {
        public byte[] ComputeHash(byte[] data) => SHA256.HashData(data);
        public void Dispose() { }
    }
}

namespace MPFever
{
    /// <summary>The savegame's picture of a server without a screen. Set by the program (Skia); without it the picture the game
    /// wrote is kept.</summary>
    static class WorldPictures
    {
        /// <summary>Whether a JPEG shows something (not all black).</summary>
        public static Func<byte[], bool> Shows;
        /// <summary>A picture with the server's name and its world: the JPEG's bytes.</summary>
        public static Func<string, string, byte[]> Make;
    }
}
