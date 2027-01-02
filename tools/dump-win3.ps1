# The machine code of a few functions of the Windows game, for docs/NATIVE_INTEGRATION.md: where an animal looks for its next place
# (1176d70: in which order it draws the two numbers), and how a person weighs the travel times (the functions that hold the constants of
# those weights). It only READS the game's program and writes one text file to the desktop: nothing about the player or their account.
param([string]$Game = 'C:\Program Files (x86)\Steam\steamapps\common\Transport Fever 3\TransportFever3.exe', [string]$Out = '')
$ErrorActionPreference = 'Stop'
if (-not $Out) { $Out = Join-Path ([Environment]::GetFolderPath('Desktop')) 'mpfever-win3.txt' }
$name = 'MPFeverDump' + [Guid]::NewGuid().ToString('N')
Add-Type -TypeDefinition (@'
using System; using System.Collections.Generic; using System.IO; using System.Text;
public static class NAME {
    static byte[] d; static int[] va, sz, of;
    static int U(int o) { return BitConverter.ToInt32(d, o); }
    static int Off(int rva) { for (int i = 0; i < va.Length; i++) if (rva >= va[i] && rva < va[i] + sz[i]) return rva - va[i] + of[i]; return -1; }
    public static string Run(string game, string output) {
        using (FileStream f = new FileStream(game, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) { d = new byte[f.Length]; int at = 0; while (at < d.Length) { int n1 = f.Read(d, at, d.Length - at); if (n1 <= 0) break; at += n1; } }
        int pe = U(0x3c), n = BitConverter.ToUInt16(d, pe + 6), sec = pe + 24 + BitConverter.ToUInt16(d, pe + 20), text = 0;
        va = new int[n]; sz = new int[n]; of = new int[n];
        for (int i = 0; i < n; i++) { int s = sec + 40 * i; va[i] = U(s + 12); sz[i] = U(s + 16); of[i] = U(s + 20); if (Encoding.ASCII.GetString(d, s, 5) == ".text") text = i; }
        int pd = Off(U(pe + 24 + 112 + 24)), np = U(pe + 24 + 112 + 28) / 12;
        int[] from = new int[np], to = new int[np], head = new int[np];
        for (int i = 0; i < np; i++) { from[i] = U(pd + 12 * i); to[i] = U(pd + 12 * i + 4); }
        List<int>[] parts = new List<int>[np];
        for (int i = 0; i < np; i++) { int k = i;                   // a function in several pieces: each names the one before
            for (int depth = 0; depth < 32; depth++) { int u = Off(U(pd + 12 * k + 8)); if (u < 0 || (d[u] >> 3 & 4) == 0) break; int c = u + 4 + 2 * ((d[u + 2] + 1) & ~1); int j = Array.BinarySearch(from, U(c)); if (j < 0) break; k = j; }
            head[i] = k; if (parts[k] == null) parts[k] = new List<int>(); parts[k].Add(i); }
        ulong gold = 0x9e3779b9, prime = 0x100000001b3, tens = 0x346dc5d63886594b;
        Dictionary<ulong, string> look = new Dictionary<ulong, string>();
        foreach (uint v in new uint[] { 436436, 12364532 }) { ulong h = 0xcbf29ce484222325; for (int i = 0; i < 4; i++) h = unchecked((h ^ (v >> 8 * i & 255)) * prime); look[h] = "hash:" + v; look[unchecked(h + gold)] = "sum:" + v; }
        SortedDictionary<int, string> found = new SortedDictionary<int, string>(); HashSet<int> hashes = new HashSet<int>(), tenths = new HashSet<int>();
        int t0 = of[text], t1 = Math.Min(t0 + sz[text], d.Length) - 8, toRva = va[text] - of[text];
        Func<int, int> fun = delegate(int rva) { int i = Array.BinarySearch(from, rva); if (i < 0) i = ~i - 1; return i < 0 || rva >= to[i] ? -1 : head[i]; };
        for (int o = t0 + 2; o < t1; o++) { if ((d[o - 1] & 0xf8) != 0xb8 || (d[o - 2] & 0xf8) != 0x48) continue;      // mov r64,imm64
            ulong v = BitConverter.ToUInt64(d, o); string s; int i;
            if (v == prime) { i = fun(o + toRva); if (i >= 0) hashes.Add(i); } else if (v == tens) { i = fun(o + toRva); if (i >= 0) tenths.Add(i); }
            else if (look.TryGetValue(v, out s)) { i = fun(o + toRva); if (i < 0) continue; string was; found.TryGetValue(i, out was); found[i] = was + " " + s + ":" + (o + toRva).ToString("x"); } }
        foreach (int i in tenths) if (hashes.Contains(i) && !found.ContainsKey(i)) found[i] = " weight";
        foreach (int a in new int[] { 0x1176d70, 0x1176bf0 }) { int i = fun(a); if (i >= 0 && !found.ContainsKey(i)) found[i] = " asked"; }
        int count = 0, left = 0;
        using (StreamWriter w = new StreamWriter(output, false, new ASCIIEncoding())) {
            w.Write("mpfever-win3 1\nsize " + d.Length + "\nstamp " + U(pe + 8).ToString("x") + "\n");
            foreach (KeyValuePair<int, string> k in found) { int size = 0; foreach (int p in parts[k.Key]) size += to[p] - from[p];
                w.Write((size > 60000 ? "left " : "function ") + from[k.Key].ToString("x") + " size " + size.ToString("x") + k.Value + "\n"); if (size > 60000) { left++; continue; }
                count++;
                foreach (int p in parts[k.Key]) { int o = Off(from[p]), z = to[p] - from[p]; w.Write(" part " + from[p].ToString("x") + "\n"); for (int q = 0; q < z; q += 32) w.Write("  " + BitConverter.ToString(d, o + q, Math.Min(32, z - q)).Replace("-", "") + "\n"); } }
            w.Write("end\n");
        }
        return count + " functions, " + left + " left out";
    }
}
'@).Replace('NAME', $name)
$say = ([type]$name)::Run((Resolve-Path -LiteralPath $Game).ProviderPath, $Out)
"MPFever: $say, written to $Out ($([int]((Get-Item -LiteralPath $Out).Length / 1KB)) KB)"
