$ErrorActionPreference = 'Stop'

$toolchain = 'D:\Software\ti\ccs2101\ccs\tools\compiler\ti-cgt-armllvm_5.1.1.LTS\bin'
$sdk = 'D:\Software\ti\mspm0_sdk_2_11_00_07\source'
$compiler = Join-Path $toolchain 'tiarmclang.exe'
$sources = @(
    'main.c', 'board.c', 'insect.c', 'media.c', 'view.c', 'display.c',
    'oled_font.c', 'ui_assets.c', 'startup_mspm0g350x_ticlang.c'
)

$arguments = @(
    '-march=thumbv6m', '-mcpu=cortex-m0plus', '-mthumb', '-mfloat-abi=soft',
    '-Os', '-g', '-Wall', '-Wextra', '-Werror', '-D__MSPM0G3507__',
    '-DARM_MATH_CM0', "-I$sdk", "-I$sdk\third_party\CMSIS\Core\Include",
    "-I$sdk\third_party\CMSIS\DSP\Include"
)
$arguments += $sources | ForEach-Object { Join-Path $PSScriptRoot $_ }
$debug = Join-Path $PSScriptRoot 'Debug'
[void][IO.Directory]::CreateDirectory($debug)
$output = Join-Path $debug 'InsectAudio.out'
$arguments += @(
    (Join-Path $PSScriptRoot 'mspm0g3507.cmd'),
    "-l$sdk\ti\driverlib\lib\ticlang\m0p\mspm0g1x0x_g3x0x\driverlib.a",
    "-l$sdk\third_party\CMSIS\DSP\lib\ticlang\m0p\arm_cortexM0l_math.a",
    '-Wl,--rom_model', "-Wl,--map_file=$debug\InsectAudio.map", '-o', $output
)

& $compiler @arguments
if ($LASTEXITCODE -ne 0) {
    throw "TI Arm Clang build failed ($LASTEXITCODE)."
}
Write-Output "Built $output"
