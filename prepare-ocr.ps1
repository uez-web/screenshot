$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $python = Join-Path $PWD 'build/offline/python/python.exe'
    if (!(Test-Path -LiteralPath $python)) {
        throw 'Prepare the bundled x64 Python 3.11 runtime in build/offline/python before installing OCR.'
    }
    $assets = (New-Item -ItemType Directory -Force 'build/offline/pp-ocrv6').FullName
    $setup = (New-Item -ItemType Directory -Force 'build/ocr-setup').FullName
    $locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (Test-Path -LiteralPath $locator) {
        $visualStudio = & $locator -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($visualStudio) {
            $redist = Join-Path $visualStudio 'VC/Redist/MSVC'
            $crt = @(Get-ChildItem -LiteralPath $redist -Directory -ErrorAction SilentlyContinue |
                Where-Object Name -match '^\d+\.\d+\.\d+$' |
                Sort-Object { [version]$_.Name } -Descending |
                ForEach-Object { Join-Path $_.FullName 'x64/Microsoft.VC143.CRT' } |
                Where-Object { Test-Path -LiteralPath $_ })
            if ($crt.Count -gt 0) {
                foreach ($name in 'msvcp140.dll', 'msvcp140_1.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') {
                    $source = Get-Item -LiteralPath (Join-Path $crt[0] $name)
                    $destination = Join-Path (Split-Path $python) $name
                    if (!(Test-Path -LiteralPath $destination) -or
                        ([version]$source.VersionInfo.FileVersion -gt
                         [version](Get-Item -LiteralPath $destination).VersionInfo.FileVersion)) {
                        Copy-Item -LiteralPath $source.FullName -Destination $destination
                    }
                }
            }
        }
    }

    function Get-PinnedAsset([string]$Url, [string]$Destination, [string]$Sha256) {
        if ((Test-Path -LiteralPath $Destination) -and (Get-FileHash -LiteralPath $Destination).Hash -eq $Sha256) {
            return
        }
        $download = "$Destination.download-$PID"
        try {
            & curl.exe --fail --location --silent --show-error --retry 2 --max-time 180 --output $download $Url
            if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $download).Hash -ne $Sha256) {
                throw "Download or SHA-256 validation failed for $Destination"
            }
            Move-Item -LiteralPath $download -Destination $Destination -Force
        } finally {
            if (Test-Path -LiteralPath $download) { Remove-Item -LiteralPath $download }
        }
    }

    $packages = @(
        'rapidocr==3.10.0', 'onnxruntime==1.24.4', 'numpy==2.4.6',
        'opencv-python-headless==5.1.0.95', 'Shapely==2.2.0', 'Pillow==13.0.0',
        'PyYAML==6.0.4', 'pyclipper==1.4.0', 'omegaconf==2.4.0', 'six==1.17.0',
        'tqdm==4.70.1', 'requests==2.34.2', 'colorlog==6.12.0', 'colorama==0.4.6',
        'flatbuffers==25.12.19', 'packaging==26.4', 'protobuf==7.36.2', 'sympy==1.14.0',
        'mpmath==1.3.0', 'charset_normalizer==3.5.3', 'idna==3.21',
        'urllib3==2.8.0', 'certifi==2026.11.20'
    )
    $verify = @'
import sys
from importlib.metadata import version

sys.path.insert(0, sys.argv[1])
for spec in sys.argv[2:]:
    name, expected = spec.split('==')
    if version(name) != expected:
        raise RuntimeError(f'{name} must be {expected}')
import cv2
import onnxruntime
from rapidocr import RapidOCR
assert 'CPUExecutionProvider' in onnxruntime.get_available_providers()
'@
    function Test-Runtime([string]$Target) {
        if (!(Test-Path -LiteralPath $Target)) { return $false }
        $models = Join-Path $Target 'rapidocr/models'
        $checksums = @{
            'PP-OCRv6_det_small.onnx' = '090F04ABCD9D9A7498BC4EBF677E4CB9BDCE1FE4197DDB7E529F1EF44E1FF94F'
            'PP-OCRv6_rec_small.onnx' = '6F327246B50388F3C176AE304BD95767EA6DC0C9AE92153EF8CBE210B3C14884'
        }
        foreach ($name in $checksums.Keys) {
            $model = Join-Path $models $name
            if (!(Test-Path -LiteralPath $model) -or (Get-FileHash -LiteralPath $model).Hash -ne $checksums[$name]) {
                return $false
            }
        }
        & $python -B -c $verify $Target @packages 2>&1 | Out-Null
        return $LASTEXITCODE -eq 0
    }
    $runtime = Join-Path $assets 'runtime'
    if (!(Test-Runtime $runtime)) {
        $wheel = Join-Path $setup 'pip-25.2-py3-none-any.whl'
        Get-PinnedAsset 'https://files.pythonhosted.org/packages/b7/3f/945ef7ab14dc4f9d7f40288d2df998d1837ee0888ec3659c813487572faa/pip-25.2-py3-none-any.whl' $wheel `
            '6D67A2B4E7F14D8B31B8B52648866FA717F45A1EB70E83002F4331D07E953717'
        $staged = Join-Path $setup "runtime-staged-$PID"
        $bootstrap = "import runpy,sys;sys.path.insert(0,sys.argv.pop(1));runpy.run_module('pip',run_name='__main__')"
        & $python -B -c $bootstrap $wheel --disable-pip-version-check install --only-binary=:all: --no-compile --target $staged @packages
        if ($LASTEXITCODE -ne 0 -or !(Test-Runtime $staged)) { throw 'The PP-OCRv6 CPU runtime failed validation.' }
        $previous = Join-Path $setup "runtime-previous-$PID"
        if (Test-Path -LiteralPath $runtime) { Move-Item -LiteralPath $runtime -Destination $previous }
        try {
            Move-Item -LiteralPath $staged -Destination $runtime
        } catch {
            if (Test-Path -LiteralPath $previous) { Move-Item -LiteralPath $previous -Destination $runtime }
            throw
        }
    }
    Copy-Item -LiteralPath 'src/ocr_local.py' -Destination 'build/offline/ocr_local.py'
    Write-Output 'PP-OCRv6 Small is ready for offline use.'
} finally {
    Pop-Location
}
