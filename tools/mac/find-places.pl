#!/usr/bin/perl
# Looks for the places MPFever's native module needs in the native Mac build of Transport Fever 3 (Apple silicon), for
# docs/NATIVE_INTEGRATION.md. It only READS the game's program and writes one text file. Perl alone, as macOS has it.
#
#   perl find-places.pl [TransportFever3] [report.txt]
#
# The report: the build's UUID, where some names of the engine are used, the machine code of the functions around the engine's
# command list (its unit: CommandList.cpp) and who calls them. Nothing about the player, their savegames or their account.
use strict; use warnings;
my $home = $ENV{HOME} || '.';
my $game = $ARGV[0] || "$home/Library/Application Support/Steam/steamapps/common/Transport Fever 3/TransportFever3";
my $out  = $ARGV[1] || "$home/Desktop/mpfever-places.txt";
# names looked for; the ones marked 1 pull in the functions near them and their callers
my @names = ([qr/CommandList/, 1], [qr/Apply Command/, 1], [qr/^Replicate$/, 0], [qr/Simulation Thread/, 0], [qr/WorldBuildProposal/, 0],
             [qr/Actions\/[^\0]*\.cpp/, 0], [qr/invalid entity/, 0]);
my $MAXFUN = 160; my $MAXWORDS = 1500; my $NEAR = 24;

open(my $f, '<:raw', $game) or die "cannot read $game: $!\n";
sub at { my ($o, $n) = @_; my $b = ''; seek($f, $o, 0); (read($f, $b, $n) // 0) == $n or die "the file ends too early\n"; $b }
my ($magic, $cpu, undef, undef, $ncmds, $size) = unpack('V6', at(0, 32));
$magic == 0xfeedfacf && $cpu == 0x0100000c or die "not a Mac program for Apple silicon alone\n";
my $lc = at(32, $size);
my ($p, $uuid, @sec, $fsOff, $fsSize, $base) = (0, '?');
for (1 .. $ncmds) {
    my ($c, $n) = unpack('VV', substr($lc, $p, 8));
    if ($c == 0x1b) { $uuid = unpack('H*', substr($lc, $p + 8, 16)) }
    elsif ($c == 0x26) { ($fsOff, $fsSize) = unpack('VV', substr($lc, $p + 8, 8)) }
    elsif ($c == 0x19) {
        my ($seg, $va) = unpack('Z16Q<', substr($lc, $p + 8, 24));
        $base = $va if $seg eq '__TEXT';
        my $ns = unpack('V', substr($lc, $p + 64, 4));
        for my $i (0 .. $ns - 1) {
            my ($sn, $sg, $a, $z, $o, undef, undef, undef, $fl) = unpack('Z16Z16Q<Q<V5', substr($lc, $p + 72 + 80 * $i, 68));
            push @sec, { name => $sn, seg => $sg, addr => $a, size => $z, off => $o, type => $fl & 0xff };
        }
    }
    $p += $n;
}
my ($text) = grep { $_->{name} eq '__text' } @sec;
$text && $fsSize or die "no code, or no list of functions\n";
open(my $r, '>', $out) or die "cannot write $out: $!\n";
printf $r "mpfever-places 1\nuuid %s\nsize %d\nbase %x\ntext %x %x\n", $uuid, -s $game, $base, $text->{addr}, $text->{size};

# the functions' starts
my @fun; { my ($a, $v, $s) = ($base, 0, 0);
    for my $b (unpack('C*', at($fsOff, $fsSize))) { $v |= ($b & 0x7f) << $s; if ($b & 0x80) { $s += 7 } else { last if !$v; $a += $v; push @fun, $a; ($v, $s) = (0, 0) } } }
@fun = grep { $_ >= $text->{addr} && $_ < $text->{addr} + $text->{size} } @fun;
my $end = $text->{addr} + $text->{size};
printf $r "functions %d\n", scalar @fun;
sub idx { my $a = shift; my ($l, $h) = (0, $#fun); return -1 if !@fun || $a < $fun[0]; while ($l < $h) { my $m = ($l + $h + 1) >> 1; if ($fun[$m] <= $a) { $l = $m } else { $h = $m - 1 } } $l }
sub fend { my $i = shift; $i < $#fun ? $fun[$i + 1] : $end }

# the names
my (%str, %want, %page, @cs);
for my $s (grep { $_->{type} == 2 } @sec) { my $d = at($s->{off}, $s->{size}); push @cs, [$s->{addr}, $d];
    while ($d =~ /([^\0]+)\0/g) { my ($t, $a) = ($1, $s->{addr} + $-[1]);
        for my $n (@names) { next unless $t =~ $n->[0]; $str{$a} = substr($t, 0, 160); $want{$a} = $n->[1]; $page{$a >> 12} = 1; last } } }
printf "%d names, %d functions; reading the code (a minute or so)...\n", scalar keys %str, scalar @fun;

# one pass over the code: uses of the names (adrp + add), every call (bl), Lua's seed
my (@bl, %use, @seed); my $STEP = 1 << 20;
my $n = int($text->{size} / 4);
for (my $o = 0; $o < $n; $o += $STEP) {
    my $k = $n - $o < $STEP ? $n - $o : $STEP; my $more = $n - $o - $k; $more = 16 if $more > 16;
    my @w = unpack('V*', at($text->{off} + 4 * $o, 4 * ($k + $more)));
    my $va = $text->{addr} + 4 * $o;
    for my $i (0 .. $k - 1) {
        my $w = $w[$i];
        if (($w & 0x9f000000) == 0x90000000) {
            my $im = (($w >> 3) & 0x1ffffc) | (($w >> 29) & 3); $im -= 0x200000 if $im & 0x100000;
            my $pg = (($va + 4 * $i) >> 12) + $im; next unless $page{$pg};
            my $rd = $w & 31;
            for my $j ($i + 1 .. $i + 12) { my $x = $w[$j]; last unless defined $x;
                if (($x & 0xffc00000) == 0x91000000 && (($x >> 5) & 31) == $rd) { my $t = ($pg << 12) + (($x >> 10) & 0xfff); push @{ $use{$t} }, $va + 4 * $i if $str{$t}; } }
        }
        elsif (($w & 0x9f000000) == 0x10000000) {      # (adr: what the linker makes of the pair when the name is near)
            my $im = (($w >> 3) & 0x1ffffc) | (($w >> 29) & 3); $im -= 0x200000 if $im & 0x100000;
            my $t = $va + 4 * $i + $im; push @{ $use{$t} }, $va + 4 * $i if $str{$t};
        }
        elsif (($w & 0xfc000000) == 0x94000000) { push @bl, $o + $i, $w & 0x3ffffff }
        elsif ($w == 0x52800401 && $i + 2 < @w && ($w[$i + 1] & 0xfc000000) == 0x94000000 && ($w[$i + 2] & 0xffc003ff) == 0xb9000260) { push @seed, [$va + 4 * $i, @w[$i .. $i + 2]] }
    }
}
printf $r "seed %x %08x %08x %08x\n", @$_ for @seed;
my %core;
for my $at (sort { $a <=> $b } keys %str) {
    my %in = map { my $i = idx($_); $i < 0 ? () : ($i => 1) } @{ $use{$at} || [] };
    printf $r "name %x %s\n  in%s\n", $at, $str{$at}, join('', map { sprintf ' %x', $fun[$_] } sort { $a <=> $b } keys %in);
    if ($want{$at}) { $core{$_} = 1 for keys %in }
}
# the functions near them (one compiled unit lies together), nearest first
my %take = %core;
NEAR: for my $d (1 .. $NEAR) { for my $c (sort { $a <=> $b } keys %core) { for my $i ($c - $d, $c + $d) { last NEAR if keys %take >= $MAXFUN; $take{$i} = 1 if $i >= 0 && $i <= $#fun } } }

# who calls them, and which names each caller uses
my (%calls, %caller); my %start = map { $fun[$_] => 1 } keys %take;
while (my ($o, $im) = splice(@bl, 0, 2)) { $im -= 0x4000000 if $im & 0x2000000; my $t = $text->{addr} + 4 * ($o + $im);
    next unless $start{$t}; my $a = $text->{addr} + 4 * $o; push @{ $calls{$t} }, $a; $caller{idx($a)} = 1 }
sub words { my ($i, $max) = @_; my $l = (fend($i) - $fun[$i]) >> 2; $l = $max if $l > $max; unpack('V*', at($text->{off} + $fun[$i] - $text->{addr}, 4 * $l)) }
for my $i (sort { $a <=> $b } keys %take) {
    my $c = $calls{ $fun[$i] } || []; my @w = words($i, $MAXWORDS);
    printf $r "function %x size %x%s calls %d%s\n", $fun[$i], fend($i) - $fun[$i], $core{$i} ? ' named' : '', scalar @$c, join('', map { sprintf ' %x', $_ } @$c[0 .. ($#$c > 199 ? 199 : $#$c)]);
    while (my @l = splice(@w, 0, 12)) { print $r '  ', join(' ', map { sprintf '%08x', $_ } @l), "\n" }
}
sub text_at { my $a = shift; for my $c (@cs) { my $o = $a - $c->[0]; next if $o < 0 || $o >= length $c->[1]; my $e = index($c->[1], "\0", $o); my $t = substr($c->[1], $o, $e - $o); return $t =~ /^[\x20-\x7e]{4,}$/ ? substr($t, 0, 100) : undef } undef }
my $said = 0;
for my $i (sort { $a <=> $b } keys %caller) {
    last if $said++ >= 400; next if $i < 0;
    my @w = words($i, 6000); my (%seen, @t);
    for my $k (0 .. $#w) { my $w = $w[$k]; next unless ($w & 0x1f000000) == 0x10000000;
        my $im = (($w >> 3) & 0x1ffffc) | (($w >> 29) & 3); $im -= 0x200000 if $im & 0x100000;
        if (!($w & 0x80000000)) { my $t = text_at($fun[$i] + 4 * $k + $im); push @t, $t if defined $t && !$seen{$t}++; next }
        my $pg = (($fun[$i] + 4 * $k) >> 12) + $im;
        for my $j ($k + 1 .. $k + 12) { last if $j > $#w; my $x = $w[$j];
            if (($x & 0xffc00000) == 0x91000000 && (($x >> 5) & 31) == ($w & 31)) { my $t = text_at(($pg << 12) + (($x >> 10) & 0xfff)); push @t, $t if defined $t && !$seen{$t}++; last } } }
    splice(@t, 12) if @t > 12;
    printf $r "caller %x size %x%s\n", $fun[$i], fend($i) - $fun[$i], join('', map { " | $_" } @t);
}
print $r "end\n"; close $r or die "cannot write $out: $!\n";
printf "written: %s (%d KB)\n", $out, (-s $out) / 1024;
