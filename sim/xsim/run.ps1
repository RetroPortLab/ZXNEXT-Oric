# NEXTOric xsim bench: one run, its output in <Out>\<Name>.txt.
#   run.ps1 -Out <folder> -Name disk1 -Plus 'cfg=1','frames=300','disk=sed3'
param([Parameter(Mandatory)][string]$Out, [Parameter(Mandatory)][string]$Name, [string[]]$Plus, [string]$Amd = 'D:\AMDDesignTools\2026.2')
Push-Location $Out
try {
	# (by file: the .bat would split the options at their =)
	[IO.File]::WriteAllLines("$Out\$Name.f", [string[]]((@($Plus) + "out=$Name.ppm" | ForEach-Object { "--testplusarg `"$_`"" }) + '--runall' + '--nolog' + "--wdb $Name.wdb"))
	cmd /c "`"$Amd\Vivado\bin\xsim.bat`" tb -f $Name.f > $Name.txt 2>&1"
} finally { Pop-Location }