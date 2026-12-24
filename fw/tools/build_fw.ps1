# NEXTOric firmware build for Windows, with the compilers Vivado 2026.2 brings:
# clang (tps\win64\clangd-*) to compile, the RISC-V GCC's ld to link.
#   powershell -ExecutionPolicy Bypass -File fw\tools\build_fw.ps1 [-Install]
# -Install copies fw_?.hex to fw\hex (the copies that are committed).
param([string]$Fw = (Split-Path $PSScriptRoot), [string]$Out = '', [switch]$Install,
      [string]$Amd = 'D:\AMDDesignTools\2026.2')
$ErrorActionPreference = 'Stop'
if (-not $Out) { $Out = Join-Path $Fw 'build' }
$clang = (Get-ChildItem "$Amd\tps\win64\clangd-*\bin\clang.exe" | Select-Object -Last 1).FullName
$bin   = "$Amd\gnu\riscv\nt\bin"
$python = (Get-ChildItem "$Amd\tps\win64\python-*\python.exe" | Select-Object -Last 1).FullName
$T = '--target=riscv32-unknown-elf', '-march=rv32ic_zmmul', '-mabi=ilp32'
$C = $T + @('-Oz','-ffreestanding','-fno-common','-fno-strict-aliasing','-ffunction-sections','-fdata-sections',
  '-Wall','-Wno-unused-function','-Wno-initializer-overrides','-Wno-empty-body','-I.','-Ifatfs','-Iinclude')
New-Item -ItemType Directory -Force "$Out\fatfs" | Out-Null
$Out = (Resolve-Path $Out).Path
# (as the Makefile: the version comes from ../VERSION)
$ver = [IO.File]::ReadAllText((Join-Path (Split-Path $Fw) 'VERSION')).Trim()
[IO.File]::WriteAllText("$Out\version.h", "#define CORE_VERSION `"$ver`"`n")
$C += "-I$Out"
Push-Location $Fw
try {
	$objs = @()
	foreach ($s in 'main','disks','tape','lib','sd','osd','input','fatfs/ff','fatfs/ffunicode') {
		$o = "$Out\$($s.Replace('/','\')).o"
		[string[]]$x = @(); if ($s -eq 'lib') { $x = @('-Os') }
		& $clang @C @x -c "$s.c" -o $o
		if ($LASTEXITCODE) { throw "$s.c" }
		$objs += $o
	}
	& $clang @T -c start.S -o "$Out\start.o"
	if ($LASTEXITCODE) { throw 'start.S' }
	& "$bin\riscv64-unknown-elf-ld.exe" -m elf32lriscv -T link.ld --gc-sections --no-warn-rwx-segments -Map "$Out\fw.map" -o "$Out\fw.elf" @objs "$Out\start.o"
	if ($LASTEXITCODE) { throw 'link' }
	$sym = & "$bin\riscv64-unknown-elf-nm.exe" "$Out\fw.elf"
	$end = [Convert]::ToInt32((($sym | Select-String ' __bss_end$').Line -split ' ')[0], 16)
	$top = [Convert]::ToInt32((($sym | Select-String ' __stack_top$').Line -split ' ')[0], 16)
	"stack room: $($top - $end) bytes (1408 needed)"
	if ($top - $end -lt 1408) { throw 'firmware too big' }
	& "$bin\riscv64-unknown-elf-objcopy.exe" -O binary "$Out\fw.elf" "$Out\fw.bin"
	$words = $top / 4
	& $python tools/bin2hex.py "$Out\fw.bin" "$Out\fw.hex" $words
	if ($LASTEXITCODE) { throw 'bin2hex' }
	$w = [IO.File]::ReadAllLines("$Out\fw.hex")
	for ($i = 0; $i -lt $words / 1024; $i++) {
		$name = "fw_$([char](97 + $i)).hex"
		[IO.File]::WriteAllText("$Out\$name", (($w[($i * 1024)..($i * 1024 + 1023)]) -join "`n") + "`n")
		if ($Install) { Copy-Item "$Out\$name" "hex\$name" -Force }
	}
	"firmware: $((Get-Item "$Out\fw.bin").Length) bytes of $top"
} finally { Pop-Location }
