#!/usr/bin/perl
# Looks for lua_load in the native Mac build of Transport Fever 3 (Apple silicon), for the hook in native/unix/lua_hook.cpp.
# It only READS the game's program and writes one text file (and the clipboard). Perl alone, as macOS has it.
#
#   perl find-lua.pl [TransportFever3] [report.txt] [offset of a place lua_hook.cpp reported, hexadecimal, or 0]
#
# The report: the build's UUID, where Lua's own messages are used and the machine code of those functions, of the ones they call
# and of the ones that call them. Nothing about the player, their savegames or their account.
use strict; use warnings;
my $home = $ENV{HOME} || '.';
my $game = $ARGV[0] || "$home/Library/Application Support/Steam/steamapps/common/Transport Fever 3/TransportFever3";
my $out  = $ARGV[1] || "$home/Desktop/mpfever-lua.txt";
my $place = hex($ARGV[2] // '4bd4ad4');
# Lua's messages; the ones marked 1 belong to the functions that call lua_load or are called by it
my @names = ([qr/^=stdin$/, 1], [qr/^=\(load\)$/, 1], [qr/^attempt to load a %s chunk/, 1], [qr/^(binary|text)$/, 0], [qr/^chunk has too many syntax levels$/, 0],
             [qr/^C stack overflow$/, 0], [qr/^\$?Lua(JIT)?:? ?\d\.\d/, 0], [qr/^\?$/, 0], [qr/^reader function must return a string$/, 1]);
my ($MOST, $LONG) = (90, 260);

open(my $f, '<:raw', $game) or die "cannot read $game: $!\n";
sub at { my ($o, $n) = @_; my $b = ''; seek($f, $o, 0); (read($f, $b, $n) // 0) == $n or die "the file ends too early\n"; $b }
my ($magic, $cpu, undef, undef, $ncmds, $size) = unpack('V6', at(0, 32));
$magic == 0xfeedfacf && $cpu == 0x0100000c or die "not a Mac program for Apple silicon alone\n";
my $lc = at(32, $size);
my ($p, $uuid, @sec, @libs, $fsOff, $fsSize, $base) = (0, '?');
for (1 .. $ncmds) {
    my ($c, $n) = unpack('VV', substr($lc, $p, 8));
    if ($c == 0x1b) { $uuid = unpack('H*', substr($lc, $p + 8, 16)) }
    elsif ($c == 0x26) { ($fsOff, $fsSize) = unpack('VV', substr($lc, $p + 8, 8)) }
    elsif ($c == 0xc) { my $l = unpack('Z*', substr($lc, $p + 24, $n - 24)); $l =~ s|.*/||; push @libs, $l }
    elsif ($c == 0x19) {
        my ($seg, $va) = unpack('Z16Q<', substr($lc, $p + 8, 24));
        $base = $va if $seg eq '__TEXT';
        for my $i (0 .. unpack('V', substr($lc, $p + 64, 4)) - 1) {
            my ($sn, $sg, $a, $z, $o, undef, undef, undef, $fl) = unpack('Z16Z16Q<Q<V5', substr($lc, $p + 72 + 80 * $i, 68));
            push @sec, { name => $sn, addr => $a, size => $z, off => $o, type => $fl & 0xff };
        }
    }
    $p += $n;
}
my ($text) = grep { $_->{name} eq '__text' } @sec;
$text && $fsSize or die "no code, or no list of functions\n";
my ($ta, $tn) = ($text->{addr}, int($text->{size} / 4));
my @fun; { my ($a, $v, $s) = ($base, 0, 0);
    for my $b (unpack('C*', at($fsOff, $fsSize))) { $v |= ($b & 0x7f) << $s; if ($b & 0x80) { $s += 7 } else { last if !$v; $a += $v; push @fun, $a; ($v, $s) = (0, 0) } } }
@fun = grep { $_ >= $ta && $_ < $ta + 4 * $tn } @fun;
sub idx { my $a = shift; return -1 if !@fun || $a < $fun[0]; my ($l, $h) = (0, $#fun); while ($l < $h) { my $m = ($l + $h + 1) >> 1; if ($fun[$m] <= $a) { $l = $m } else { $h = $m - 1 } } $l }
sub start { my $i = idx(shift); $i < 0 ? () : $fun[$i] }
sub words { my ($a, $max) = @_; my $i = idx($a); my $e = $i < $#fun ? $fun[$i + 1] : $ta + 4 * $tn; my $l = ($e - $a) >> 2; $l = $max if $l > $max; unpack('V*', at($text->{off} + $a - $ta, 4 * $l)) }

my (%str, %want);
for my $s (grep { $_->{type} == 2 } @sec) {
    my $d = at($s->{off}, $s->{size});
    while ($d =~ /([^\0]+)\0/g) { my ($t, $a) = ($1, $s->{addr} + $-[1]); next if length $t > 200;
        for my $n (@names) { next unless $t =~ $n->[0]; $str{$a} = substr($t, 0, 100); $want{$a} = $n->[1]; last } }
}
sub far { my $w = shift; my $im = (($w >> 3) & 0x1ffffc) | (($w >> 29) & 3); $im & 0x100000 ? $im - 0x200000 : $im }

# one pass over the code: who names these addresses (adrp + add, adr), who calls them or jumps to them
sub uses {
    my ($t, $calls) = @_; my (%u, %page); $page{$_ >> 12} = 1 for keys %$t; my $STEP = 1 << 20;
    for (my $o = 0; $o < $tn; $o += $STEP) {
        my $k = $tn - $o < $STEP ? $tn - $o : $STEP; my $more = $tn - $o - $k; $more = 16 if $more > 16;
        my @w = unpack('V*', at($text->{off} + 4 * $o, 4 * ($k + $more)));
        my $va = $ta + 4 * $o;
        for my $i (0 .. $k - 1) {
            my $w = $w[$i];
            if (($w & 0x1f000000) == 0x10000000) {
                my $a = $va + 4 * $i;
                if (!($w & 0x80000000)) { my $x = $a + far($w); push @{ $u{$x} }, $a if $t->{$x}; next }
                my $pg = ($a >> 12) + far($w); next unless $page{$pg};
                for my $j ($i + 1 .. $i + 12) { my $x = $w[$j]; last unless defined $x; next unless ($x & 0xffc00000) == 0x91000000 && (($x >> 5) & 31) == ($w & 31);
                    my $y = ($pg << 12) + (($x >> 10) & 0xfff); push @{ $u{$y} }, $a if $t->{$y}; last }
            }
            elsif ($calls && ($w & 0x7c000000) == 0x14000000) { my $im = $w & 0x3ffffff; $im -= 0x4000000 if $im & 0x2000000; my $x = $va + 4 * ($i + $im); push @{ $u{$x} }, $va + 4 * $i if $t->{$x} }
        }
    }
    \%u;
}
print "reading the program, two to three minutes...\n";
my $u = uses(\%str, 0);
my (@take, %why); sub take { my ($a, $w) = @_; return unless defined $a; push @take, $a unless $why{$a}; $why{$a} .= " $w" unless ($why{$a} // '') =~ /(^| )\Q$w\E( |$)/ }
sub callees { my $a = shift; my @w = words($a, 1500); my %s; grep { !$s{$_}++ } map { my $im = $w[$_] & 0x3ffffff; $im -= 0x4000000 if $im & 0x2000000; my $x = $a + 4 * ($_ + $im); $x >= $ta && $x < $ta + 4 * $tn && (start($x) // 0) == $x ? $x : () } grep { ($w[$_] & 0x7c000000) == 0x14000000 } 0 .. $#w }
my $here = $place ? start($base + $place) : undef;
take($here, 'place') if defined $here;
for my $a (sort { $a <=> $b } grep { $want{$_} } keys %str) { take(start($_), 'message') for @{ $u->{$a} || [] } }
my @core = @take;
my $c = uses({ map { $_ => 1 } @core }, 1);
for my $a (@core) { my $n = 0; for (@{ $c->{$a} || [] }) { take(start($_), 'uses') if $n++ < 6 } }
# (f_parser is named by luaD_protectedparser alone, and that one is called by lua_load)
my @near = @take[@core .. $#take];
my $c2 = @near ? uses({ map { $_ => 1 } @near }, 1) : {};
for my $a (@near) { my $n = 0; for (@{ $c2->{$a} || [] }) { take(start($_), 'uses2') if $n++ < 4 } }
for my $a (@core) { take($_, 'called') for callees($a) }
splice(@take, $MOST) if @take > $MOST;
my $d = uses({ map { $_ => 1 } @take }, 1);

open(my $r, '>', $out) or die "cannot write $out: $!\n";
printf $r "mpfever-lua 1\nuuid %s\nsize %d\nbase %x\ntext %x %x\nfunctions %d\nlibraries %s\n", $uuid, -s $game, $base, $ta, 4 * $tn, scalar @fun, join(' ', @libs);
for my $a (sort { $a <=> $b } keys %str) { my @u = @{ $u->{$a} || [] }; printf $r "name %x %s: %d%s\n", $a, $str{$a}, scalar @u, join('', map { sprintf ' %x', $_ } splice(@u, 0, 40)) }
for my $a (sort { $a <=> $b } @take) {
    my @u = @{ $d->{$a} || [] }; my @w = words($a, 100000); my $n = @w; splice(@w, $LONG) if @w > $LONG;
    printf $r "function %x words %d (%s ) used %d%s\n", $a, $n, $why{$a}, scalar @u, join('', map { sprintf ' %x', $_ } splice(@u, 0, 30));
    while (my @l = splice(@w, 0, 16)) { print $r join(' ', map { sprintf '%08x', $_ } @l), "\n" }
}
if ($place && $base + $place - 4 * 120 > $ta && $base + $place + 4 * 200 < $ta + 4 * $tn) {
    printf $r "around %x from %x\n", $base + $place, $base + $place - 4 * 120;
    my @w = unpack('V*', at($text->{off} + $base + $place - 4 * 120 - $ta, 4 * 320));
    while (my @l = splice(@w, 0, 16)) { print $r join(' ', map { sprintf '%08x', $_ } @l), "\n" }
}
print $r "end\n"; close $r or die "cannot write $out: $!\n";
printf "Written: %s (%d KB)\n", $out, (-s $out) / 1024;
if (-x '/usr/bin/pbcopy') { system('/bin/sh', '-c', '/usr/bin/pbcopy < "$1"', 'sh', $out) == 0 and print "Copied: paste it with Cmd+V.\n" }
