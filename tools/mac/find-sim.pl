#!/usr/bin/perl
# Second look into the native Mac build of Transport Fever 3 (Apple silicon), for docs/NATIVE_INTEGRATION.md: the places where the
# Windows module changes how the engine computes, so that a Mac and a Windows game stay the same. It only READS the game's program
# and writes one text file. Perl alone, as macOS has it.
#
#   perl find-sim.pl [TransportFever3] [report.txt]
#
# The report: the build's UUID, how many instructions multiply and add in one step (a PC's build rounds those twice), the machine
# code that looks up a town's street field, and that of the engine's systems named below. Nothing about the player.
use strict; use warnings;
my $home = $ENV{HOME} || '.';
my $game = $ARGV[0] || "$home/Library/Application Support/Steam/steamapps/common/Transport Fever 3/TransportFever3";
my $out  = $ARGV[1] || "$home/Desktop/mpfever-sim.txt";
my $SYSTEMS = qr/PersonMove|SimPerson|SimEntityAt(?:Building|Terminal)|SimEntityNeedsPath|LandVehicleMove|VehicleMove|AnimalMove|StreetField|TownDevelop|TownSystem|EdgeUse/;
my $MAXWORDS = 5000; my $TOTAL = 400000;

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
printf $r "mpfever-sim 1\nuuid %s\nsize %d\nbase %x\ntext %x %x\n", $uuid, -s $game, $base, $text->{addr}, $text->{size};

# the functions' starts
my @fun; { my ($a, $v, $s) = ($base, 0, 0);
    for my $b (unpack('C*', at($fsOff, $fsSize))) { $v |= ($b & 0x7f) << $s; if ($b & 0x80) { $s += 7 } else { last if !$v; $a += $v; push @fun, $a; ($v, $s) = (0, 0) } } }
@fun = grep { $_ >= $text->{addr} && $_ < $text->{addr} + $text->{size} } @fun;
my $end = $text->{addr} + $text->{size};
printf $r "functions %d\n", scalar @fun;
sub idx { my $a = shift; my ($l, $h) = (0, $#fun); return -1 if !@fun || $a < $fun[0]; while ($l < $h) { my $m = ($l + $h + 1) >> 1; if ($fun[$m] <= $a) { $l = $m } else { $h = $m - 1 } } $l }
sub fend { my $i = shift; $i < $#fun ? $fun[$i + 1] : $end }


# one pass over the code: multiply-add in one step, and the town street field's cell of 50 m
my (%n, %cell); my $STEP = 1 << 20; my $n = int($text->{size} / 4); my %region;
print "reading the code (a minute or so)...\n";
for (my $o = 0; $o < $n; $o += $STEP) {
    my $k = $n - $o < $STEP ? $n - $o : $STEP; my $va = $text->{addr} + 4 * $o; my $i = -1;
    for my $w (unpack('V*', at($text->{off} + 4 * $o, 4 * $k))) {
        $i++;
        if (($w & 0x5e000000) == 0x1e000000 || ($w & 0x9e000000) == 0x0e000000 || ($w & 0xff000000) == 0x1f000000) {
            my $t = $w & 0xff200000;
            if (($w & 0xff000000) == 0x1f000000) { $n{($w & 0xc00000) ? 'fused double' : 'fused single'}++; $region{($va + 4 * $i) >> 20}++ }
            elsif (($w & 0xbf20fc00) == 0x0e20cc00 || ($w & 0xbf80f400) == 0x0f801000 || ($w & 0xbfc0f400) == 0x0fc01000) { $n{'fused vector'}++; $region{($va + 4 * $i) >> 20}++ }
            elsif (($w & 0xff20fc00) == 0x1e200800) { $n{'multiply'}++ }
            elsif (($w & 0xff20ec00) == 0x1e202800) { $n{'add or subtract'}++ }
        }
        elsif (($w & 0xffffffe0) == 0x52a84900) { $cell{idx($va + 4 * $i)} = 1 }       # mov w,#50.0f
    }
}
printf $r "count %s: %d\n", $_, $n{$_} for sort keys %n;
printf $r "fused by MB:%s\n", join('', map { sprintf ' %x:%d', $_, $region{$_} } sort { $a <=> $b } keys %region);

my (%done, $total); $total = 0;
sub words { my ($i, $max) = @_; my $l = (fend($i) - $fun[$i]) >> 2; $l = $max if $l > $max; unpack('V*', at($text->{off} + $fun[$i] - $text->{addr}, 4 * $l)) }
sub dump_fun { my ($i, $why) = @_; return if $i < 0 || $done{$i}++; my @w = words($i, $MAXWORDS);
    printf $r "function %x size %x %s\n", $fun[$i], fend($i) - $fun[$i], $why;
    if (($total += @w) > $TOTAL) { print $r "  (left out: the report is full)\n"; return }
    while (my @l = splice(@w, 0, 12)) { print $r '  ', join(' ', map { sprintf '%08x', $_ } @l), "\n" } }

# the street field: 50 m, rounded down, and a std::map whose keys lie at +1c and +20 of its nodes
my @field;
for my $i (sort { $a <=> $b } grep { $_ >= 0 } keys %cell) {
    my ($floor, $key) = (0, 0);
    for my $w (words($i, 4000)) {
        $floor++ if ($w & 0xfffffc00) == 0x1e300000 || ($w & 0xfffffc00) == 0x1e254000 || ($w & 0xbffffc00) == 0x0e219800 || ($w & 0xbffffc00) == 0x0e21b800;
        $key++ if ($w & 0xfffffc00) == 0xb9401c00 || ($w & 0xffff8000) == 0x29438000 || ($w & 0xffc00c00) == 0xb8400000 && (($w >> 12) & 0x1ff) == 0x1c || ($w & 0xfffffc00) == 0xb9402000;
    }
    printf $r "cell %x size %x floor %d keys %d\n", $fun[$i], fend($i) - $fun[$i], $floor, $key;
    push @field, $i if $floor && $key;
}
dump_fun($_, 'street field?') for @field;
printf "%d functions use cells of 50 m, %d of them look like the street field\n", scalar keys %cell, scalar @field;

# the systems, by the names their types have for C++ (typeinfo), then their tables of virtual functions
my (%name, %info, %table);
for my $s (grep { $_->{seg} eq '__TEXT' && ($_->{name} eq '__const' || $_->{name} eq '__cstring') } @sec) {
    my $d = at($s->{off}, $s->{size});
    while ($d =~ /(?<=\0)([NSt0-9][A-Za-z0-9_]{3,200})\0/g) { my ($t, $a) = ($1, $s->{addr} + $-[1]); $name{$a} = $t if $t =~ $SYSTEMS && $t =~ /^(?:N[A-Z]?)?\d+[A-Za-z_]/ }
}
my @data = map { my $s = $_; [$s->{addr}, [unpack('Q<*', at($s->{off}, $s->{size} & ~7))]] } grep { $_->{seg} =~ /^__DATA/ && $_->{name} eq '__const' } @sec;
sub target { my $t = $_[0] % 68719476736; $t < $base ? $t + $base : $t }          # (the loader's chained pointers: the address in the low 36 bits)
for (@data) { my ($a, $q) = @$_; for my $i (1 .. $#$q) { my $v = $q->[$i] or next; my $t = target($v); $info{$a + 8 * $i - 8} = $name{$t} if $name{$t} } }
for (@data) { my ($a, $q) = @$_; for my $i (1 .. $#$q) { my $v = $q->[$i] or next; next if $q->[$i - 1]; my $who = $info{target($v)} or next;
    my @f; for my $j ($i + 1 .. $i + 60) { my $x = $q->[$j] or last; my $t = target($x); last if $x >> 63 || $t < $text->{addr} || $t >= $end; push @f, $t }
    push @{ $table{$who} }, \@f if @f; } }
printf $r "type %s\n", $_ for sort { $a cmp $b } values %name;
for my $who (sort keys %table) { for my $f (@{ $table{$who} }) { printf $r "table %s:%s\n", $who, join('', map { sprintf ' %x', $_ } @$f) } }
my %times; $times{$_}++ for map { my %s = map { $_ => 1 } map { @$_ } @{ $table{$_} }; keys %s } keys %table;
for my $who (sort keys %table) { next if $who !~ /System/; for my $f (@{ $table{$who} }) { for my $k (0 .. $#$f) { my $i = idx($f->[$k]);
    next if $i < 0 || $times{ $f->[$k] } > 1 || fend($i) - $fun[$i] < 0x100; dump_fun($i, "$who slot $k") } } }
printf "%d systems found\n", scalar keys %table;
print $r "end\n"; close $r or die "cannot write $out: $!\n";
printf "written: %s (%d KB)\n", $out, (-s $out) / 1024;
