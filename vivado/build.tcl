# NEXTOric Vivado build (non-project mode)
#
#   Vivado Tcl Shell:   cd C:/RetroPortLab/NextCores/NEXTOric/nextoric/vivado
#                       source build.tcl
#   Command Prompt:     vivado -mode batch -source build.tcl
#
# Output: build/nextoric.bit.  Needs Vivado 2020.2 or newer (the free
# edition covers the XC7A35T).  The menu firmware comes ready-built
# (fw/hex/fw_?.hex); a newer fw/build/fw_?.hex from your own build is used
# instead.

set start_dir [pwd]
catch {close_design -quiet}
catch {close_project -quiet}
set part xc7a35tcsg324-2
set root [file normalize [file dirname [info script]]/..]
set out  [file normalize [file dirname [info script]]/build]
set name nextoric
puts "NEXTOric: Oric build"
file mkdir $out

# ---- (0.7) the version: one line in ../VERSION, and from there into the
# .bit header (the UserID, which TBBLUE.FW 1.48 reads to offer updates), the
# core.cfg name and the release; the firmware must carry the same one.  The
# shared Tcl is in NextCores/tools_misc/corever; a clone of this repository
# alone uses its own copy, tools/make_version.tcl.
set mvtcl [file normalize $root/../../tools_misc/corever/make_version.tcl]
if {![file exists $mvtcl]} { set mvtcl $root/tools/make_version.tcl }
source $mvtcl
set fwver [nextcore_version $root]

# ---- the Next's cores screen shows the name in core.cfg: keep the version
# on the end of it
set cfgfile $root/sdcard/machines/oric/core.cfg
set fh [open $cfgfile r]; fconfigure $fh -translation binary; set cfgtxt [read $fh]; close $fh
if {[regexp -line {^name=([^\r\n]*)} $cfgtxt -> corename]} {
	regsub {\s+[0-9]+(\.[0-9]+)+\s*$} $corename "" corename
	regsub -line {^name=[^\r\n]*} $cfgtxt "name=$corename $fwver" newtxt
	if {$newtxt ne $cfgtxt} {
		set fh [open $cfgfile w]; fconfigure $fh -translation binary; puts -nonewline $fh $newtxt; close $fh
	}
	puts "core.cfg: name=$corename $fwver"
}

# ---- sources: MiSTer's Oric (rtl/, its 6502 in rtl/T65)
set rtl $root/rtl
read_vhdl [list \
	$rtl/T65/T65_Pack.vhd $rtl/T65/T65_MCode.vhd $rtl/T65/T65_ALU.vhd $rtl/T65/T65.vhd \
	$rtl/m6522.vhd $rtl/ula.vhd $rtl/microdisc.vhd $rtl/pravetz8d_fdc.vhd \
	$rtl/rom/MICRODIS.vhd $rtl/rom/PRAVETZ8D_FDC.vhd \
	$rtl/apple2_disk/dpram.vhd $rtl/apple2_disk/disk_ii_rom.vhd $rtl/apple2_disk/drive_ii.vhd $rtl/apple2_disk/disk_ii.vhd \
	$rtl/oricatmos.vhd ]
read_verilog -sv [list \
	$rtl/psg.v $rtl/spram.v $rtl/cassette.v $rtl/cas_sig_gen.v $rtl/snap_loader.v $rtl/snap_ss.v \
	$rtl/savestate_hotkeys.v $rtl/cload_patch_rom.v $rtl/tap_segment_loader.v $rtl/tap_byte_streamer.v \
	$rtl/tap_autorun_keys.v $rtl/wd1793.sv $rtl/keyboard.sv $rtl/joystick.sv $rtl/apple2_disk/floppy_track.sv ]

# ---- the Next side
read_verilog -sv [list $root/next/oricnext_core.v]
# (plain Verilog, as in NEXTSNES and NEXTMacPlus, whose builds these
# Next-side files come from)
read_verilog [list \
	$root/next/oricnext_top.v \
	$root/next/clocks_oric.v \
	$root/next/video_oric.v \
	$root/next/next_io.v \
	$root/next/host_soc.v \
	$root/next/picorv32.v \
	$root/next/osd.v ]
read_verilog -sv [glob $root/next/hdmi/*.sv]

# the firmware: 14 block RAMs of 1K words, fw_a.hex ... (the newer of a
# local fw/build and the committed fw/hex copy)
set fwdir $root/fw/hex
if {[file exists $root/fw/build/fw_a.hex] && [file mtime $root/fw/build/fw_a.hex] > [file mtime $fwdir/fw_a.hex]} {
	set fwdir $root/fw/build
}
puts "firmware: $fwdir/fw_*.hex"
# (0.7) the firmware must say the same version
nextcore_check_fw [glob $fwdir/fw_?.hex] "NEXTOric $fwver"
set mems [list]
foreach f [glob $fwdir/fw_?.hex] { file copy -force $f $out/; lappend mems $out/[file tail $f] }
read_mem $mems

read_xdc $root/vivado/nextoric_ks3.xdc

cd $out

# ---- synthesis
synth_design -top oricnext_top -part $part -flatten_hierarchy rebuilt -directive Default -include_dirs [list $rtl]
write_checkpoint -force $out/post_synth.dcp
report_utilization -file $out/utilization_synth.rpt
# (per module too, so a design that won't place can still be read)
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_synth_hier.rpt

# ---- implementation
opt_design
place_design
phys_opt_design
route_design
write_checkpoint -force $out/post_route.dcp
report_utilization    -file $out/utilization.rpt
report_utilization -hierarchical -hierarchical_depth 4 -file $out/utilization_hier.rpt
report_timing_summary -file $out/timing.rpt -max_paths 20
report_drc            -file $out/drc.rpt

set wns [get_property SLACK [get_timing_paths -max_paths 1 -nworst 1 -setup]]
puts "NEXTOric: worst setup slack $wns ns"
if {$wns < 0} { puts "WARNING: timing not met, see build/timing.rpt" }

# ---- bitstream (0.7: the version in the header's UserID; build/version.txt
# for build_all's check)
set_property BITSTREAM.GENERAL.COMPRESS TRUE [current_design]
nextcore_set_userid $fwver $out
write_bitstream -force $out/$name.bit
puts "NEXTOric: wrote $out/$name.bit"
close_design -quiet

cd $start_dir
