#!/usr/bin/perl

use strict;

my $timerpath = "$ENV{HOME}/.local/state/statbartimer";
my $time = $ARGV[0] // 1;

if (! -p $timerpath)
{
	die "Could not find statbartimer file or not FIFO";
}

$time =~ /^(?:\d{1,2}:(\d{2})|(\d+))$/ or die "Bad timer format";
if ($1 > 59 or $2 > 5999)
{
	die "Bad timer format";
}

{
	open my $fh, '>', $timerpath or die $!;
	print $fh $time;
}

