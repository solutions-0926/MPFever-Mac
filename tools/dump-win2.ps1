# The machine code of a few more functions of the Windows game, for docs/NATIVE_INTEGRATION.md: what plants the game's new trees (the
# functions that name "reforestation" or "forest_mask", the ones given to Lua beside those names, and what they call), and where an
# event makes several persons draw numbers one after the other (found by the constants of their start values),
# and how a person's new destination is chosen.
# It only READS the game's program and writes one text file to the desktop. Nothing about the player, their savegames or their account.
param([string]$Game = 'C:\Program Files (x86)\Steam\steamapps\common\Transport Fever 3\TransportFever3.exe', [string]$Out = '')
$ErrorActionPreference = 'Stop'
if (-not $Out) { $Out = Join-Path ([Environment]::GetFolderPath('Desktop')) 'mpfever-win2.txt' }
Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.IO; using System.Text; using System.Text.RegularExpressions;
public static class MPFeverDump2 {
    static byte[] d; static int[] va, sz, of, from, to, head; static int text = -1;
    static int U(int o) { return BitConverter.ToInt32(d, o); }
    static int Off(int rva) { for (int i = 0; i < va.Length; i++) if (rva >= va[i] && rva < va[i] + sz[i]) return rva - va[i] + of[i]; return -1; }
    static int Rva(int off) { for (int i = 0; i < va.Length; i++) if (off >= of[i] && off < of[i] + sz[i]) return off - of[i] + va[i]; return -1; }
    static int Fun(int rva) { int i = Array.BinarySearch(from, rva); if (i < 0) i = ~i - 1; return i < 0 || rva >= to[i] ? -1 : head[i]; }
    static int Start(int rva) { int i = Array.BinarySearch(from, rva); return i >= 0 && head[i] == i ? i : -1; }
    static Dictionary<int, string> why = new Dictionary<int, string>();
    static void Say(int i, string t) { string s; why.TryGetValue(i, out s); if (s == null || s.Length < 300) why[i] = s + " " + t; }
    public static string Run(string game, string output) {
        d = File.ReadAllBytes(game); why.Clear(); text = -1;
        int pe = U(0x3c), n = BitConverter.ToUInt16(d, pe + 6), sec = pe + 24 + BitConverter.ToUInt16(d, pe + 20); long image = BitConverter.ToInt64(d, pe + 48);
        va = new int[n]; sz = new int[n]; of = new int[n];
        for (int i = 0; i < n; i++) { int s = sec + 40 * i; va[i] = U(s + 12); sz[i] = U(s + 16); of[i] = U(s + 20); if (Encoding.ASCII.GetString(d, s, 5) == ".text") text = i; }
        int pd = Off(U(pe + 24 + 112 + 24)), np = U(pe + 24 + 112 + 28) / 12;
        from = new int[np]; to = new int[np]; head = new int[np];
        for (int i = 0; i < np; i++) { from[i] = U(pd + 12 * i); to[i] = U(pd + 12 * i + 4); }
        for (int i = 0; i < np; i++) { int k = i;                   // a function in several pieces: each names the one before
            for (int depth = 0; depth < 32; depth++) { int u = Off(U(pd + 12 * k + 8)); if (u < 0 || (d[u] >> 3 & 4) == 0) break; int c = u + 4 + 2 * ((d[u + 2] + 1) & ~1); int j = Array.BinarySearch(from, U(c)); if (j < 0) break; k = j; }
            head[i] = k; }
        List<int>[] parts = new List<int>[np]; for (int i = 0; i < np; i++) { int h = head[i]; if (parts[h] == null) parts[h] = new List<int>(); parts[h].Add(i); }
        // the names
        Dictionary<int, string> names = new Dictionary<int, string>(); string[] look = { "reforest", "forest_mask", "forestmask" };
        for (int s = 0; s < n; s++) { if (s == text) continue; int e = Math.Min(of[s] + sz[s], d.Length);
            for (int o = of[s]; o < e - 12; o++) { if ((d[o] | 32) != 'r' && (d[o] | 32) != 'f') continue;
                foreach (string w in look) { int k = 0; while (k < w.Length && (d[o + k] >= 'A' && d[o + k] <= 'Z' ? d[o + k] | 32 : d[o + k]) == w[k]) k++; if (k < w.Length) continue;
                    int a = o, b = o; while (a > of[s] && d[a - 1] >= 32 && d[a - 1] < 127) a--; while (b < e && d[b] >= 32 && d[b] < 127) b++;
                    if (b < e && d[b] == 0) names[Rva(a)] = Encoding.ASCII.GetString(d, a, Math.Min(b - a, 120)); } } }
        int[,] num = { { 1, unchecked((int)0xe5cfd11d), unchecked((int)0x0b9fb540) }, { 2, unchecked((int)0xe87106d0), unchecked((int)0xf4956f6d) }, { 5, unchecked((int)0x8cf8ded9), unchecked((int)0x7fad67af) }, { 6, unchecked((int)0x8f9a148c), unchecked((int)0x68a321dc) }, { 8, unchecked((int)0xedb37236), unchecked((int)0xc680e3c6) } };
        int[] calls = new int[np]; List<int> root = new List<int>();
        int t0 = of[text], t1 = Math.Min(t0 + sz[text], d.Length) - 8, toRva = va[text] - of[text];
        for (int o = t0 + 3; o < t1; o++) {
            if (d[o] == 0xE8) { int j = Start(o + toRva + 5 + U(o + 1)); if (j >= 0) calls[j]++; }
            int v = U(o);
            for (int k = 0; k < num.GetLength(0); k++) if (v == num[k, 1] || v == num[k, 2]) { int i = Fun(o + toRva); if (i >= 0) { Say(i, "start-value-" + num[k, 0] + ":" + (o + toRva).ToString("x")); root.Add(i); } }
            if (d[o - 2] == 0x8D && (d[o - 1] & 0xC7) == 5) { int at = o + toRva + 4 + v; string name; if (!names.TryGetValue(at, out name)) continue;
                int i = Fun(o + toRva); if (i < 0) continue; Say(i, "names:" + (o + toRva).ToString("x") + ":" + name); root.Add(i);
                for (int q = Math.Max(t0 + 3, o - 1600); q < Math.Min(t1, o + 1600); q++) { if (d[q - 2] != 0x8D && d[q - 2] != 0x8B || (d[q - 1] & 0xC7) != 5 || Fun(q + toRva) != i) continue;
                    int x = q + toRva + 4 + U(q), j = Start(x); if (j >= 0) { Say(j, "beside:" + (q + toRva).ToString("x")); root.Add(j); continue; }
                    int y = Off(x); if (y < 0 || y >= t0 && y < t1) continue;
                    for (int z = 0; z < 12 && y + 8 * z + 8 <= d.Length; z++) { long p = BitConverter.ToInt64(d, y + 8 * z) - image; if (p <= 0 || p > int.MaxValue) continue; j = Start((int)p); if (j >= 0) { Say(j, "beside:" + (q + toRva).ToString("x")); root.Add(j); } } } } }
        if (U(pe + 8) == 0x6b226566) {                              // build 40464: how a person's new destination is chosen, and what calls it
            foreach (int a in new int[] { 0x52160, 0xd1610, 0x15ce80, 0x1d9d30, 0x24a250, 0x27d020, 0x280740, 0x2e25c0, 0x337510, 0x3492f0, 0x34a2a0, 0x3ec7f0, 0x4022a0, 0x44b3e0, 0xd57380, 0xd58d00, 0xdd0bb0, 0xdf24b0, 0xdf2ed0, 0xdf3ce0, 0xdf40f0, 0xeb4eb0, 0x106ede0, 0x10a2db0, 0x10b4e00, 0x10c72d0, 0x10c7e80, 0x10c82b0, 0x10ccd30, 0x10d0bf0, 0x10d1270, 0x10d6150, 0x10d6900, 0x10d8cb0, 0x10da280, 0x10db810, 0x10dbb70, 0x10e1c40, 0x46c3a70, 0x46ca170, 0x46d95d0, 0x4ffb380 }) { int j = Start(a); if (j >= 0) { Say(j, "persons"); root.Add(j); } }
            for (int o = t0 + 3; o < t1; o++) { bool lea = d[o - 2] == 0x8D && (d[o - 1] & 0xC7) == 5; if (!lea && d[o - 1] != 0xE8) continue;
                int x = o + toRva + 4 + U(o); if (x == 0x10cd5a0 || x == 0x10c9b90 || x == 0xd507e0) { int i = Fun(o + toRva); if (i >= 0) { Say(i, "uses:" + x.ToString("x")); root.Add(i); } } } }
        List<int> around = new List<int>();
        for (int o = t0 + 3; o < t1; o++) if (d[o - 2] == 0x8D && (d[o - 1] & 0xC7) == 5 && names.ContainsKey(o + toRva + 4 + U(o))) around.Add(o);
        int count = 0, left = 0; long total = 0; HashSet<int> done = new HashSet<int>();
        using (StreamWriter w = new StreamWriter(output, false, new ASCIIEncoding())) {
            w.Write("mpfever-win2 1\nsize " + d.Length + "\nstamp " + U(pe + 8).ToString("x") + "\n");
            foreach (KeyValuePair<int, string> k in names) w.Write("text " + k.Key.ToString("x") + " " + k.Value + "\n");
            foreach (int o in around) { int i = Fun(o + toRva), size = 0; if (i < 0) continue; foreach (int p in parts[i]) size += to[p] - from[p]; if (size <= 60000) continue;
                int a = Math.Max(t0, o - 1600), z = Math.Min(t1, o + 1600) - a; w.Write("function a" + (o + toRva).ToString("x") + " size " + z.ToString("x") + " around of:" + from[i].ToString("x") + "\n part " + (a + toRva).ToString("x") + "\n");
                for (int q = 0; q < z; q += 32) w.Write("  " + BitConverter.ToString(d, a + q, Math.Min(32, z - q)).Replace("-", "") + "\n"); }
            List<int> now = root;
            for (int depth = 0; depth < 6; depth++) { List<int> next = new List<int>();
                foreach (int i in now) { if (!done.Add(i)) continue; int size = 0; foreach (int p in parts[i]) size += to[p] - from[p]; string s; why.TryGetValue(i, out s);
                    if (size > 60000 || total + size > 4000000) { left++; w.Write("left " + from[i].ToString("x") + " size " + size.ToString("x") + s + "\n"); continue; }
                    total += size; count++; w.Write("function " + from[i].ToString("x") + " size " + size.ToString("x") + " depth " + depth + " calls " + calls[i] + s + "\n");
                    foreach (int p in parts[i]) { int o = Off(from[p]), z = to[p] - from[p]; w.Write(" part " + from[p].ToString("x") + "\n");
                        for (int q = 0; q < z; q += 32) w.Write("  " + BitConverter.ToString(d, o + q, Math.Min(32, z - q)).Replace("-", "") + "\n");
                        for (int q = o; q < o + z - 5; q++) if (d[q] == 0xE8 || d[q] == 0xE9) { int j = Start(q + toRva + 5 + U(q + 1)); if (j < 0 || done.Contains(j) || calls[j] > 30) continue; if (!why.ContainsKey(j)) Say(j, "from:" + from[i].ToString("x")); next.Add(j); } } }
                now = next; }
            w.Write("end\n");
        }
        return names.Count + " names, " + count + " functions, " + left + " left out";
    }
}
'@
$say = [MPFeverDump2]::Run((Resolve-Path -LiteralPath $Game).ProviderPath, $Out)
"MPFever: $say, written to $Out ($([int]((Get-Item -LiteralPath $Out).Length / 1KB)) KB)"
