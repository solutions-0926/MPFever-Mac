using System;
using System.IO;
using System.Security.Cryptography;

namespace MPFever
{
    enum DataProtectionScope { CurrentUser }

    /// <summary>The settings' secrets on Linux and macOS, where Windows' DPAPI does not exist: AES-256-GCM with a random key in a
    /// file only this account can read (0600), kept apart from the settings, so that the settings file copied or sent does not
    /// give them away. It does not protect from a program that runs as the same user (nor does DPAPI).</summary>
    static class ProtectedData
    {
        internal static string KeyFileForTest;
        static string KeyFile => KeyFileForTest ?? Path.Combine(Shell.UserDataDir, "secret.key");

        static byte[] Key(bool make)
        {
            var f = KeyFile;
            if (File.Exists(f)) { var k = File.ReadAllBytes(f); if (k.Length == 32) return k; }
            if (!make) throw new CryptographicException("no key");
            Directory.CreateDirectory(Path.GetDirectoryName(f));
            var key = RandomNumberGenerator.GetBytes(32);
            // (always a new file, 0600 from its first byte: one that is there, broken, may be readable by others or be a link.
            // Written beside, then put in place: another MPFever started at the same moment sees a whole key or none)
            File.Delete(f);
            var tmp = f + "." + Guid.NewGuid().ToString("N");
            using (var s = new FileStream(tmp, new FileStreamOptions { Mode = FileMode.CreateNew, Access = FileAccess.Write, UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite })) s.Write(key);
            try { File.Move(tmp, f, false); return key; }
            catch (IOException)
            {
                try { File.Delete(tmp); } catch { }
                var theirs = File.ReadAllBytes(f);
                if (theirs.Length == 32) return theirs;
                throw;
            }
        }

        public static byte[] Protect(byte[] data, byte[] entropy, DataProtectionScope scope)
        {
            var res = new byte[12 + 16 + data.Length];
            RandomNumberGenerator.Fill(res.AsSpan(0, 12));
            using (var a = new AesGcm(Key(true), 16)) a.Encrypt(res.AsSpan(0, 12), data, res.AsSpan(28), res.AsSpan(12, 16), entropy);
            return res;
        }
        public static byte[] Unprotect(byte[] blob, byte[] entropy, DataProtectionScope scope)
        {
            if (blob.Length < 28) throw new CryptographicException("too short");
            var data = new byte[blob.Length - 28];
            using (var a = new AesGcm(Key(false), 16)) a.Decrypt(blob.AsSpan(0, 12), blob.AsSpan(28), blob.AsSpan(12, 16), data, entropy);
            return data;
        }
    }
}
