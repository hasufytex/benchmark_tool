# Runs the built benchmark with admin rights, so the REALTIME scenarios
# really get realtime priority. Used by the "Run elevated" task in VS Code.
#
# Windows always starts elevated programs in C:\Windows\System32, so we go
# through cmd to switch to the project folder first. Otherwise
# jitter_results.csv would end up in System32.

param(
    [Parameter(Mandatory)] [string] $Exe
)

# Project folder = one level above scripts\
$projectDir = Split-Path $PSScriptRoot -Parent

Start-Process cmd.exe -Verb RunAs -ArgumentList "/c cd /d `"$projectDir`" && `"$Exe`""
