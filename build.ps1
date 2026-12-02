param([string]$Toolchain = $env:LLVM_MINGW_ROOT)
$ErrorActionPreference = 'Stop'
if (-not $Toolchain) { throw '请通过 -Toolchain 指定 llvm-mingw 目录，或设置 LLVM_MINGW_ROOT。' }
$Toolchain = (Resolve-Path -LiteralPath $Toolchain).Path
$root = $PSScriptRoot
$out = Join-Path $root 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$compiler = Join-Path $Toolchain 'bin\x86_64-w64-mingw32-clang++.exe'
& $compiler (Join-Path $root 'src\td.cpp') (Join-Path $root 'tests\td_tests.cpp') `
    -std=c++17 -O2 -Wall -Wextra -I (Join-Path $root 'include') -static `
    -o (Join-Path $out 'td_tests.exe')
if ($LASTEXITCODE) { throw 'td-cpp 编译失败' }
& (Join-Path $out 'td_tests.exe')
if ($LASTEXITCODE) { throw 'td-cpp 测试失败' }
