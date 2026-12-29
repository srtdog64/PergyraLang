# Compatibility entry: one shared runner owns the gate on every platform.
param([Parameter(Mandatory=$true)][string]$Seed,[Parameter(Mandatory=$true)][string]$Scratch)
$ErrorActionPreference='Stop'
$Python=Get-Command python3,python -ErrorAction SilentlyContinue | Select-Object -First 1
if(!$Python){throw 'Python is required'}
& $Python.Source (Join-Path $PSScriptRoot 'run-native-seed.py') --seed $Seed --scratch $Scratch --backends c llvm
if($LASTEXITCODE -ne 0){exit $LASTEXITCODE}
