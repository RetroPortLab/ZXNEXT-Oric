# Next cores: the core's version in the .bit header (shared by every core;
# kept in NextCores\tools_misc\corever, with corever 1.1).
#
# From TBBLUE.FW 1.48 the Next reads an Extra Core's version from the UserID
# in the .bit header and offers a core file on the SD card as an update when
# its version is higher than the one in flash.  The UserID is 8 decimal
# digits, two a group: 0.39 is 00390000 (corever shows it as 0.39.00),
# 0.12.41 is 00124100, 1.10.05.02 is 01100502.  Digits only, never hex
# letters; each group 0 to 99.
#
# Each core keeps its version in one place, the file VERSION in its folder
# (one line, e.g. 0.39).  build.tcl:
#
#   source [file normalize $root/../../tools_misc/corever/make_version.tcl]
#   set ver [nextcore_version $root]      ;# reads and checks VERSION (before synthesis)
#   nextcore_check_fw $fwfiles "NEXTSNES $ver"   ;# the menu firmware carries the same version
#   ...
#   nextcore_set_userid $ver $out         ;# before write_bitstream; writes build/version.txt
#
# build_all then runs check_version.bat on the .bit (corever must show the
# same version) and, after a good release, writes release\last_version.txt,
# which nextcore_version compares the next build with.

proc nextcore_userid {ver} {
	set parts [split $ver .]
	if {[llength $parts] < 2 || [llength $parts] > 4} {
		error "VERSION '$ver': want 2 to 4 numbers with dots, like 0.39 or 0.12.41"
	}
	set hex ""
	foreach p $parts {
		if {![regexp {^[0-9]{1,2}$} $p]} { error "VERSION '$ver': each part is a number 0 to 99" }
		append hex [format %02d [scan $p %d]]
	}
	while {[string length $hex] < 8} { append hex 00 }
	return $hex
}

# the version as corever and the Next show it: the first group without its
# leading zero, the fourth only when not 00
proc nextcore_version_shown {ver} {
	set h [nextcore_userid $ver]
	set s "[scan [string range $h 0 1] %d].[string range $h 2 3].[string range $h 4 5]"
	if {[string range $h 6 7] ne "00"} { append s ".[string range $h 6 7]" }
	return $s
}

proc nextcore_version {root} {
	if {![file exists $root/VERSION]} { error "no VERSION file in $root" }
	set fh [open $root/VERSION r]; set ver [string trim [read $fh]]; close $fh
	set id [nextcore_userid $ver]
	puts "version: $ver (UserID $id, shown as [nextcore_version_shown $ver])"
	# never lower than the last release; the same one is allowed (a rebuild),
	# but two different builds with one version can't be ordered by the Next
	if {[file exists $root/release/last_version.txt]} {
		set fh [open $root/release/last_version.txt r]; set last [string trim [read $fh]]; close $fh
		if {[catch {nextcore_userid $last} lid]} { set lid 00000000 }
		if {[scan $id %d] < [scan $lid %d]} {
			error "VERSION $ver is lower than the last release ($last): raise it"
		} elseif {$id eq $lid} {
			puts "WARNING: version $ver is the last release's: raise VERSION if the source changed"
		}
	}
	return $ver
}

# the firmware's hex files ($readmemh, one little-endian 32-bit word a line)
# must hold the version string ("NEXTSNES 0.39"): a firmware built from
# another VERSION stops the build
proc nextcore_check_fw {files want} {
	set bytes ""
	foreach f [lsort $files] {
		set fh [open $f r]
		foreach w [split [read $fh] "\n"] {
			set w [string trim $w]
			if {$w eq ""} continue
			scan $w %x v
			append bytes [binary format i $v]
		}
		close $fh
	}
	set i [string first $want $bytes]
	set next [string index $bytes [expr {$i + [string length $want]}]]
	if {$i < 0 || [string is digit $next] || $next eq "."} {
		error "the firmware (fw/hex) is not '$want': rebuild it (cd fw; make) after changing VERSION"
	}
	puts "firmware: $want"
}

proc nextcore_set_userid {ver out} {
	set id [nextcore_userid $ver]
	set_property BITSTREAM.CONFIG.USERID 0x$id [current_design]
	set fh [open $out/version.txt w]; puts $fh [nextcore_version_shown $ver]; close $fh
	puts "UserID 0x$id"
}
