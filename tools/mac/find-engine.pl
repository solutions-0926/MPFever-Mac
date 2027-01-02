#!/usr/bin/perl
# Third look into the native Mac build of Transport Fever 3 (Apple silicon), for docs/NATIVE_INTEGRATION.md: where the engine takes
# the number of frames drawn (GameTime.tickCount, another one on every PC) or a list's order into its computations, which the
# Windows module corrects. It only READS the game's program and writes one text file. Perl alone, as macOS has it.
#
#   perl find-engine.pl [TransportFever3] [report.txt]
#   perl find-engine.pl draws                             every function that draws random numbers (the library's generator, 48271),
#                                                         and the ones named below, into mpfever-draws.txt
#   perl find-engine.pl rest                              the functions that shuffle a list (they call the library's 100790770) and what
#                                                         is still missing for the tick epochs, into mpfever-rest.txt
#   perl find-engine.pl forest                            what plants the game's new trees: the functions that name "reforestation" or
#                                                         "forest_mask", the ones given to Lua beside those names, how a person's new
#                                                         destination is chosen, and what they call, into mpfever-forest.txt
#   perl find-engine.pl seeds                             where a number is made with hash_combine (its constant 9e3779b9, alone or with a small
#                                                         number added), a few instructions around each, and the functions behind the
#                                                         callbacks of how persons choose a destination and a way, into mpfever-seeds.txt
#
#   perl find-engine.pl steps                             how the game cuts the simulation into batches of steps and copies its two worlds:
#                                                         the functions of Game.cpp, GameSim.cpp, GameState.cpp and GameTime.cpp, the ones
#                                                         that write the number of steps, and what they call, into mpfever-steps.txt
#
# The report: the build's UUID, which functions belong to which of the engine's units, who calls them, and the machine code of the
# ones looked for. Nothing about the player, their savegames or their account.
use strict; use warnings; no warnings 'portable';
my $home = $ENV{HOME} || '.';
my $draws = @ARGV && $ARGV[0] =~ /^(?:draws|rest|forest|seeds|steps)$/ ? shift @ARGV : ''; my $rest = $draws eq 'rest'; my $steps = $draws eq 'steps';
my @DRAWS = (0x100790770, 0x100d209d4, 0x1025918b0, 0x1025f188c, 0x103a9d284, 0x103a96d64, 0x100cb3300, 0x100cdb474, 0x100a2b23c, 0x100d7c140, 0x100c2d1f0, 0x100c11120, 0x1000663a4, 0x100066260);
@DRAWS = (0x103ace86c, 0x103acef9c, 0x1006aa428, 0x100accb88, 0x100c4a22c, 0x1013aa234, 0x100dd9128,
    0x100cc7d1c, 0x100cc68ec, 0x100cc809c, 0x100cc877c, 0x100cc8b78, 0x100cc90e0, 0x100cc92d0, 0x100ccbbc0) if $rest;   # street_util, who uses TickEpoch, the vehicles at a stop, GameScriptSystem
my $SHUFFLE = 0x100790770;
my $game = $ARGV[0] || "$home/Library/Application Support/Steam/steamapps/common/Transport Fever 3/TransportFever3";
my $out  = $ARGV[1] || "$home/Desktop/mpfever-" . ($draws || 'engine') . ".txt";
my $MAXWORDS = 7000; my $TOTAL = 450000;
# units whose functions are wanted whole
my $UNITS = qr{/(?:SimPersonSystem|sim_person\w*|SimEntity\w*System|PersonMove\w*|LandVehicleMoveSystem|town_\w*|Town\w*|street_exp\w*|\w*[Ss]treet_?[Ff]ield|init_streets\w*|construction_builder_util|EdgeUseManager|edge_use\w*|Engine|EntityManager|engine_util)\.(?:cpp|h)$};
$UNITS = qr{/(?:Game|GameSim|GameState|GameTime)\.cpp$} if $steps;
my @TYPES = qw(GameTime TickEpoch);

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
printf $r "mpfever-engine 1\nuuid %s\nsize %d\nbase %x\ntext %x %x\n", $uuid, -s $game, $base, $text->{addr}, $text->{size};

# the functions' starts
my @fun; { my ($a, $v, $s) = ($base, 0, 0);
    for my $b (unpack('C*', at($fsOff, $fsSize))) { $v |= ($b & 0x7f) << $s; if ($b & 0x80) { $s += 7 } else { last if !$v; $a += $v; push @fun, $a; ($v, $s) = (0, 0) } } }
@fun = grep { $_ >= $text->{addr} && $_ < $text->{addr} + $text->{size} } @fun;
my $end = $text->{addr} + $text->{size};
printf $r "functions %d\n", scalar @fun;
sub idx { my $a = shift; my ($l, $h) = (0, $#fun); return -1 if !@fun || $a < $fun[0]; while ($l < $h) { my $m = ($l + $h + 1) >> 1; if ($fun[$m] <= $a) { $l = $m } else { $h = $m - 1 } } $l }
sub fend { my $i = shift; $i < $#fun ? $fun[$i + 1] : $end }



if ($draws eq 'seeds') {
    my ($n, $m, %done) = (0, 0); my $total = int($text->{size} / 4); my $STEP = 1 << 20; print "reading the code (a minute or so)...\n";
    for (my $o = 0; $o < $total; $o += $STEP) { my $k = $total - $o < $STEP ? $total - $o : $STEP; my $d = at($text->{off} + 4 * $o, 4 * $k);
        my @w = unpack('V*', $d);
        for my $i (0 .. $k - 2) { my $w = $w[$i]; next unless ($w & 0xffe00000) == 0x52800000; my $rd = $w & 31; my $v;        # movz wN,#low ; movk wN,#high,lsl#16
            for my $j ($i + 1 .. ($i + 6 > $k - 1 ? $k - 1 : $i + 6)) { next unless ($w[$j] & 0xffe0001f) == (0x72a00000 | $rd); $v = (($w[$j] >> 5) & 0xffff) << 16 | (($w >> 5) & 0xffff); last }
            next unless defined $v && $v >= 0x9e3779b9 && $v < 0x9f3779b9; my $a = $text->{addr} + 4 * ($o + $i); my $f = idx($a); next if $f < 0;
            my $from = $a - 64 < $fun[$f] ? $fun[$f] : $a - 64; my $z = (($a + 160 > fend($f) ? fend($f) : $a + 160) - $from) >> 2;
            printf $r "seed %x in %x size %x value %x from %x\n  %s\n", $a, $fun[$f], fend($f) - $fun[$f], $v, $from, join(' ', map { sprintf '%08x', $_ } unpack('V*', at($text->{off} + $from - $text->{addr}, 4 * $z))); $n++ } }
    my @now; my $isfun = sub { my $i = idx($_[0]); $i >= 0 && $fun[$i] == $_[0] ? $i : -1 };
    if ($uuid eq '70a1052008dc3f2ab339c17d98fe7661') { for my $t (0x105683810, 0x105683b90, 0x105683c78, 0x105683dd0, 0x105683e28, 0x105683ea8, 0x105683fd0) {
        my ($s) = grep { $_->{seg} =~ /^__DATA/ && $_->{type} != 1 && $t >= $_->{addr} && $t + 72 <= $_->{addr} + $_->{size} } @sec; next unless $s && $s->{off};
        for (unpack('Q<9', at($s->{off} + $t - $s->{addr}, 72))) { my $v = $_ % 68719476736; $v += $base if $v < $base; my $i = $isfun->($v); push @now, [$i, sprintf 'table:%x', $t] if $i >= 0 } } }
    for my $depth (0 .. 2) { my @next;
        for (@now) { my ($i, $why) = @$_; next if $done{$i}++; my $z = fend($i) - $fun[$i]; next if $z > 60000 || $m > 400; $m++; my @w = unpack('V*', at($text->{off} + $fun[$i] - $text->{addr}, $z));
            printf $r "function %x size %x depth %d %s\n", $fun[$i], $z, $depth, $why;
            for my $k (0 .. $#w) { my $op = $w[$k] & 0xfc000000; next unless $op == 0x94000000 || $op == 0x14000000; my $im = $w[$k] & 0x3ffffff; $im -= 0x4000000 if $im & 0x2000000;
                my $j = $isfun->($fun[$i] + 4 * ($k + $im)); push @next, [$j, sprintf 'from:%x', $fun[$i]] if $j >= 0 && $j != $i }
            while (my @l = splice(@w, 0, 12)) { print $r '  ', join(' ', map { sprintf '%08x', $_ } @l), "\n" } }
        @now = @next }
    print $r "end\n"; close $r or die "cannot write $out: $!\n";
    printf "%d places, %d functions written: %s (%d KB)\n", $n, $m, $out, (-s $out) / 1024; exit 0;
}
if ($draws eq 'forest') {
    my (%text, %root, %n, %why); print "reading the code (a minute or so)...\n";
    for my $s (grep { $_->{seg} eq '__TEXT' && $_->{name} =~ /^__(?:cstring|const)$/ } @sec) { my $d = at($s->{off}, $s->{size});
        while ($d =~ /([\x20-\x7e]*(?:reforest|forest_?mask)[\x20-\x7e]*)\0/gi) { $text{ $s->{addr} + $-[1] } = $1 } }
    printf $r "text %x %s\n", $_, $text{$_} for sort { $a <=> $b } keys %text;
    my $isfun = sub { my $i = idx($_[0]); $i >= 0 && $fun[$i] == $_[0] ? $i : -1 };
    my $addr = sub { my ($w, $x, $va) = @_; my $im = (($w >> 3) & 0x1ffffc) | (($w >> 29) & 3); $im -= 0x200000 if $im & 0x100000;      # adr, or adrp with its add
        return $va + $im if !($w & 0x80000000); my $pg = (($va >> 12) + $im) << 12;
        for my $y (@$x) { next unless defined $y && (($y >> 5) & 31) == ($w & 31); return $pg + (($y >> 10) & 0xfff) if ($y & 0xffc00000) == 0x91000000;
            return $pg + 8 * (($y >> 10) & 0xfff) if $_[3] && ($y & 0xffc00000) == 0xf9400000 } undef };
    my %page; $page{$_ >> 12} = 1 for keys %text; my $n = int($text->{size} / 4); my $STEP = 1 << 20; my @ref;
    for (my $o = 0; $o < $n; $o += $STEP) {
        my $k = $n - $o < $STEP ? $n - $o : $STEP; my $more = $n - $o - $k; $more = 16 if $more > 16;
        my @w = unpack('V*', at($text->{off} + 4 * $o, 4 * ($k + $more))); my $va = $text->{addr} + 4 * $o;
        for my $i (0 .. $k - 1) { my $w = $w[$i];
            if (($w & 0xfc000000) == 0x94000000) { my $im = $w & 0x3ffffff; $im -= 0x4000000 if $im & 0x2000000; $n{ $va + 4 * ($i + $im) }++; next }
            next unless ($w & 0x1f000000) == 0x10000000;
            if ($w & 0x80000000) { my $im = (($w >> 3) & 0x1ffffc) | (($w >> 29) & 3); $im -= 0x200000 if $im & 0x100000; next unless $page{ (($va + 4 * $i) >> 12) + $im } }
            my $t = $addr->($w, [@w[$i + 1 .. $i + 12]], $va + 4 * $i); push @ref, $va + 4 * $i, $t if defined $t && $text{$t}; }
    }
    my $say = sub { my ($i, $t) = @_; $why{$i} = defined $why{$i} ? "$why{$i} $t" : $t if length($why{$i} // '') < 200 };
    for (my $q = 0; $q < @ref; $q += 2) { my ($a, $t) = @ref[$q, $q + 1]; my $i = idx($a); $root{$i} = 1; $say->($i, sprintf 'names:%x:%s', $a, $text{$t});
        my $f = $a - 1600 < $fun[$i] ? $fun[$i] : $a - 1600; my $z = (($a + 1600 > fend($i) ? fend($i) : $a + 1600) - $f) >> 2; my @w = unpack('V*', at($text->{off} + $f - $text->{addr}, 4 * $z));
        if (fend($i) - $fun[$i] > 60000) { printf $r "function %x size %x around %x\n", $f, 4 * $z, $a; my @l = @w; while (my @m = splice(@l, 0, 12)) { print $r '  ', join(' ', map { sprintf '%08x', $_ } @m), "\n" } }
        for my $k (0 .. $#w) { next unless ($w[$k] & 0x1f000000) == 0x10000000; my $to = $addr->($w[$k], [@w[$k + 1 .. ($k + 12 > $#w ? $#w : $k + 12)]], $f + 4 * $k, 1); next unless defined $to;
            my @to = ($to); my ($s) = grep { $_->{seg} =~ /^__DATA/ && $_->{type} != 1 && $to >= $_->{addr} && $to + 96 <= $_->{addr} + $_->{size} } @sec;
            push @to, map { my $v = $_ % 68719476736; $v < $base ? $v + $base : $v } unpack('Q<12', at($s->{off} + $to - $s->{addr}, 96)) if $s && $s->{off};
            for (@to) { my $j = $isfun->($_); if ($j >= 0) { $root{$j} = 1; $say->($j, sprintf 'beside:%x', $f + 4 * $k) } } } }
    for (0x100a87518, 0x100b0a030, 0x100b090e0, 0x100b08888, 0x100b07f40, 0x100b08fa8, 0x100b0a620, 0x100d75b48, 0x100d62774, 0x100d3b244, 0x100d7b0ec, 0x100d7f248, 0x100d7f3f0, 0x100d81940, 0x100d6c164, 0x1005a29a0, 0x10029ba5c, 0x10029bbe0, 0x10029bd68, 0x1009fdd28, 0x10065ed70, 0x100b0d894) {                                                  # how a person's new destination and the way there are chosen (build 40464)
        next if $uuid ne '70a1052008dc3f2ab339c17d98fe7661'; my $j = $isfun->($_); if ($j >= 0) { $root{$j} = 1; $say->($j, 'persons') } }
    my ($total, $count, $left, %done) = (0, 0, 0); my @now = sort { $a <=> $b } keys %root;
    for my $depth (0 .. 5) { my @next;
        for my $i (@now) { next if $done{$i}++; my $z = fend($i) - $fun[$i]; my $c = $n{ $fun[$i] } || 0;
            if ($z > 60000 || $total + $z > 3000000) { $left++; printf $r "left %x size %x %s\n", $fun[$i], $z, $why{$i} // ''; next }
            $total += $z; $count++; my @w = unpack('V*', at($text->{off} + $fun[$i] - $text->{addr}, $z));
            printf $r "function %x size %x depth %d calls %d %s\n", $fun[$i], $z, $depth, $c, $why{$i} // '';
            for my $k (0 .. $#w) { my $w = $w[$k]; my $op = $w & 0xfc000000; next unless $op == 0x94000000 || $op == 0x14000000; my $im = $w & 0x3ffffff; $im -= 0x4000000 if $im & 0x2000000;
                my $j = $isfun->($fun[$i] + 4 * ($k + $im)); next if $j < 0 || $j == $i || $done{$j} || ($n{ $fun[$j] } || 0) > 30; $say->($j, sprintf 'from:%x', $fun[$i]) if !defined $why{$j}; push @next, $j }
            while (my @l = splice(@w, 0, 12)) { print $r '  ', join(' ', map { sprintf '%08x', $_ } @l), "\n" } }
        my %s; @now = grep { !$s{$_}++ } @next }
    print $r "end\n"; close $r or die "cannot write $out: $!\n";
    printf "%d names, %d functions written, %d left out: %s (%d KB)\n", scalar keys %text, $count, $left, $out, (-s $out) / 1024; exit 0;
}
if ($draws && !$steps) {
    my (%done, $n); print "reading the code (a minute or so)...\n";
    my $put = sub { my ($i, $why) = @_; return if $i < 0 || $done{$i}++; my $z = fend($i) - $fun[$i]; printf $r "function %x size %x %s\n", $fun[$i], $z, $why; $n++;
        if ($z > ($rest ? 200000 : 80000)) { print $r "  (left out)\n"; return }
        my @w = unpack('V*', at($text->{off} + $fun[$i] - $text->{addr}, $z)); while (my @l = splice(@w, 0, 12)) { print $r '  ', join(' ', map { sprintf '%08x', $_ } @l), "\n" } };
    $put->(idx($_), 'named') for @DRAWS;
    for (my $o = 0; $o < $text->{size}; $o += 1 << 22) {
        my $z = $text->{size} - $o; $z = 1 << 22 if $z > 1 << 22; my $d = at($text->{off} + $o, $z);      # movz wN,#48271
        if ($rest) {
            my $k = -1; for my $w (unpack('V*', $d)) { $k++; next unless ($w & 0xfc000000) == 0x94000000; my $im = $w & 0x3ffffff; $im -= 0x4000000 if $im & 0x2000000;
                $put->(idx($text->{addr} + $o + 4 * $k), 'shuffles') if $text->{addr} + $o + 4 * ($k + $im) == $SHUFFLE }
            next;
        }
        while ($d =~ /[\xe0-\xff]\x91\x97\x52/g) { $put->(idx($text->{addr} + $o + $-[0]), 'draws') unless $-[0] & 3 }
    }
    print $r "end\n"; close $r or die "cannot write $out: $!\n";
    printf "%d functions written: %s (%d KB)\n", $n, $out, (-s $out) / 1024; exit 0;
}
sub text_at { my $a = shift; for my $c (@{ $_[0] }) { my $o = $a - $c->[0]; next if $o < 0 || $o >= length $c->[1]; my $e = index($c->[1], "\0", $o); return substr($c->[1], $o, $e - $o) } undef }
my (@cs, %unit, %info, %tname);
for my $s (grep { $_->{seg} eq '__TEXT' && ($_->{name} eq '__cstring' || $_->{name} eq '__const') } @sec) {
    my $d = at($s->{off}, $s->{size}); push @cs, [$s->{addr}, $d] if $s->{name} eq '__cstring';
    if ($s->{name} eq '__cstring') { while ($d =~ /([^\0]+)\0/g) { my ($t, $a) = ($1, $s->{addr} + $-[1]); $unit{$a} = $1 if $t =~ m{/src/(.+\.(?:cpp|h|hpp|inl))$} } }
    for my $t (@TYPES) { my $n = "N3ecs9component" . length($t) . $t . "E\0"; my $p = index("\0$d", "\0$n") - 1; $tname{ $s->{addr} + $p + 1 } = $t if $p >= -1 }
}
for my $s (grep { $_->{seg} =~ /^__DATA/ && ($_->{name} eq '__const' || $_->{name} eq '__data') } @sec) {
    my $i = -1; for my $v (unpack('Q<*', at($s->{off}, $s->{size} & ~7))) { $i++; next unless $v; my $t = $v % 68719476736; $t += $base if $t < $base; $info{ $s->{addr} + 8 * $i - 8 } = $tname{$t} if $tname{$t} }
}
printf $r "typeinfo %x %s\n", $_, $info{$_} for sort { $a <=> $b } keys %info;

# one pass: every call, every use of a unit's name or of a type
my (@bl, %in, %typed); my %page; $page{$_ >> 12} = 1 for keys %unit, keys %info;
my $STEP = 1 << 20; my $n = int($text->{size} / 4);
print "reading the code (a minute or so)...\n";
for (my $o = 0; $o < $n; $o += $STEP) {
    my $k = $n - $o < $STEP ? $n - $o : $STEP; my $more = $n - $o - $k; $more = 16 if $more > 16;
    my @w = unpack('V*', at($text->{off} + 4 * $o, 4 * ($k + $more))); my $va = $text->{addr} + 4 * $o;
    for my $i (0 .. $k - 1) { my $w = $w[$i];
        if (($w & 0xfc000000) == 0x94000000) { my $im = $w & 0x3ffffff; $im -= 0x4000000 if $im & 0x2000000; push @bl, $o + $i, $o + $i + $im; next }
        next unless ($w & 0x1f000000) == 0x10000000;
        my $im = (($w >> 3) & 0x1ffffc) | (($w >> 29) & 3); $im -= 0x200000 if $im & 0x100000; my $t;
        if (!($w & 0x80000000)) { $t = $va + 4 * $i + $im }
        else { my $pg = (($va + 4 * $i) >> 12) + $im; next unless $page{$pg};
            for my $j ($i + 1 .. $i + 12) { my $x = $w[$j]; last unless defined $x; if (($x & 0xffc00000) == 0x91000000 && (($x >> 5) & 31) == ($w & 31)) { $t = ($pg << 12) + (($x >> 10) & 0xfff); last } } }
        next unless defined $t;
        $in{ idx($va + 4 * $i) }{ $unit{$t} } = 1 if $unit{$t};
        push @{ $typed{ $info{$t} } }, $va + 4 * $i if $info{$t};
    }
}
my %file; for my $i (keys %in) { push @{ $file{$_} }, $i for keys %{ $in{$i} } }
printf $r "unit %s:%s\n", $_, join('', map { sprintf ' %x', $fun[$_] } sort { $a <=> $b } @{ $file{$_} }) for grep { !m{/UI/|^Lib/|/Gui/}i } sort keys %file;

my (%want, %done); my $total = 0;
sub words { my ($i, $max) = @_; my $l = (fend($i) - $fun[$i]) >> 2; $l = $max if $l > $max; unpack('V*', at($text->{off} + $fun[$i] - $text->{addr}, 4 * $l)) }
# reads of GameTime: the component's address (72 bytes each), then its number at +3c (frames) or +40 (steps)
for my $a (@{ $typed{GameTime} || [] }) { my $i = idx($a); my @w = words($i, 60000); my $k = ($a - $fun[$i]) >> 2; my $say = '';
    for my $j ($k .. $k + 110) { my $w = $w[$j]; last unless defined $w; $say .= sprintf ' %x:%s', $fun[$i] + 4 * $j, (($w >> 22 & 1) ? 'read' : 'write') . sprintf('+%x', (($w >> 10) & 0xfff) * 4) if ($w & 0xff800000) == 0xb9000000 && ((($w >> 10) & 0xfff) == 15 || (($w >> 10) & 0xfff) == 16) }
    printf $r "gametime %x in %x%s\n", $a, $fun[$i], $say; $want{$i} = 'tickCount' if $say =~ ($steps ? qr/write\+40/ : qr/\+3c/) }
printf $r "tickepoch %x in %x\n", $_, $fun[idx($_)] for @{ $typed{TickEpoch} || [] };
my @first = sort { $a <=> $b } keys %want;
my @field;
if (!$steps && $uuid eq '70a1052008dc3f2ab339c17d98fe7661') {             # places known from the second look
    push @field, map { idx($_) } (0x104288eac, 0x100b3a194, 0x100b3a5f0, 0x100d1e660, 0x100d4525c, 0x100765818, 0x100cb3424);
    push @first, grep { $fun[$_] >= 0x1042c5000 && $fun[$_] < 0x1042d2000 } 0 .. $#fun;
}
my %seen = map { $fun[$_] => 1 } @first, @field; my (%calls);
my @units = map { @{ $file{$_} } } grep { $_ =~ $UNITS || "/$_" =~ $UNITS } sort keys %file;
$seen{ $fun[$_] } = 1 for @units;
for (my $q = 0; $q < @bl; $q += 2) { my $t = $text->{addr} + 4 * $bl[$q + 1]; push @{ $calls{$t} }, $text->{addr} + 4 * $bl[$q] if $seen{$t} }
my @callers = map { map { idx($_) } @{ $calls{ $fun[$_] } || [] } } grep { $fun[$_] == 0x104288eac } @field;
sub dump_fun { my $i = shift; return if $i < 0 || $done{$i}++; my @w = words($i, $MAXWORDS); my $c = $calls{ $fun[$i] } || [];
    printf $r "function %x size %x%s calls %d%s\n", $fun[$i], fend($i) - $fun[$i], join('', map { " $_" } sort keys %{ $in{$i} || {} }), scalar @$c, join('', map { sprintf ' %x', $_ } @$c[0 .. ($#$c > 60 ? 60 : $#$c)]);
    if (($total += @w) > $TOTAL) { $total -= @w; print $r "  (left out: the report is full)\n"; return }
    while (my @l = splice(@w, 0, 12)) { print $r '  ', join(' ', map { sprintf '%08x', $_ } @l), "\n" } }
dump_fun($_) for @first, @field, @callers, @units;
if ($steps) {                                                  # what these call, where few others do
    my (%n, %to); for (my $q = 0; $q < @bl; $q += 2) { $n{ $bl[$q + 1] }++ }
    for (my $q = 0; $q < @bl; $q += 2) { my $i = idx($text->{addr} + 4 * $bl[$q]); next unless $done{$i} && $n{ $bl[$q + 1] } <= 12; my $t = $text->{addr} + 4 * $bl[$q + 1]; my $j = idx($t); $to{$j} = 1 if $j >= 0 && $fun[$j] == $t && fend($j) - $t <= 20000 }
    dump_fun($_) for sort { $a <=> $b } keys %to }
printf "%d functions written\n", scalar keys %done;
print $r "end\n"; close $r or die "cannot write $out: $!\n";
printf "written: %s (%d KB)\n", $out, (-s $out) / 1024;
