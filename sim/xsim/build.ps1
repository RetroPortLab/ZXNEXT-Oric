# NEXTOric xsim bench: compiles the core with Vivado's simulator.
#   build.ps1 -Out <folder> [-Amd D:\AMDDesignTools\2026.2]
param([Parameter(Mandatory)][string]$Out, [string]$Amd = 'D:\AMDDesignTools\2026.2')
$r = (Resolve-Path "$PSScriptRoot\..\..").Path; $bin = "$Amd\Vivado\bin"; $rtl = "$r\rtl"
Push-Location $Out
try {
	& "$bin\xvhdl.bat" --nolog --2008 @('T65\T65_Pack','T65\T65_MCode','T65\T65_ALU','T65\T65','m6522','ula','microdisc','rom\MICRODIS','rom\PRAVETZ8D_FDC','apple2_disk\dpram','apple2_disk\disk_ii_rom','apple2_disk\drive_ii','apple2_disk\disk_ii','pravetz8d_fdc','oricatmos' | ForEach-Object { "$rtl\$_.vhd" })
	if ($LASTEXITCODE) { throw 'xvhdl' }
	& "$bin\xvlog.bat" --nolog -relax -sv -i $rtl @('psg.v','spram.v','cassette.v','cas_sig_gen.v','snap_loader.v','snap_ss.v','savestate_hotkeys.v','cload_patch_rom.v','tap_segment_loader.v','tap_byte_streamer.v','tap_autorun_keys.v','wd1793.sv','keyboard.sv','joystick.sv','apple2_disk\floppy_track.sv' | ForEach-Object { "$rtl\$_" }) "$r\next\oricnext_core.v" "$r\next\next_io.v" "$PSScriptRoot\host_stub.sv" "$PSScriptRoot\tb.sv"
	if ($LASTEXITCODE) { throw 'xvlog' }
	& "$bin\xelab.bat" --nolog -relax -O3 -mt 4 -timescale 1ns/1ps tb -s tb
	if ($LASTEXITCODE) { throw 'xelab' }
} finally { Pop-Location }