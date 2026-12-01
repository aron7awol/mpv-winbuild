[CmdletBinding()]
param([Parameter(Mandatory)][string]$BuildDirectory, [Parameter(Mandatory)][string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = [IO.Path]::GetFullPath($BuildDirectory)
New-Item -ItemType Directory -Force -Path $root,$OutputDirectory | Out-Null
$archive = Join-Path $root 'opencv-4.7.0.tar.gz'
if (!(Test-Path -LiteralPath $archive)) {
    Invoke-WebRequest 'https://codeload.github.com/opencv/opencv/tar.gz/refs/tags/4.7.0' -OutFile $archive
}
if ((Get-FileHash -LiteralPath $archive).Hash -ne '8DF0079CDBE179748A18D44731AF62A245A45EBF5085223DC03133954C662973') {
    throw 'OpenCV source archive hash mismatch'
}
$source = Join-Path $root 'opencv-4.7.0'
tar -xf $archive -C $root
$cv = Join-Path $root 'opencv-build'
cmake -S $source -B $cv -G 'Visual Studio 17 2022' -A x64 '-DBUILD_LIST=core,imgproc,video' -DBUILD_SHARED_LIBS=OFF -DBUILD_WITH_STATIC_CRT=ON -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_opencv_apps=OFF -DBUILD_JAVA=OFF -DWITH_IPP=OFF -DWITH_ITT=OFF -DWITH_OPENCL=OFF -DWITH_PROTOBUF=OFF -DWITH_ADE=OFF -DWITH_FFMPEG=OFF -DWITH_MSMF=OFF -DWITH_LAPACK=OFF -DBUILD_ZLIB=ON -DCPU_DISPATCH= -DCPU_BASELINE=SSE3
cmake --build $cv --config Release --target opencv_video --parallel 4
$helper = Join-Path $root 'motion-flow-build'
cmake -S $PSScriptRoot -B $helper -G 'Visual Studio 17 2022' -A x64 "-DOpenCV_DIR=$cv" -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build $helper --config Release --parallel 4
Copy-Item -LiteralPath (Join-Path $helper 'Release/mpv-ht-motion-flow.dll') -Destination $OutputDirectory
$notices = Join-Path $OutputDirectory 'motion-flow-licenses'
New-Item -ItemType Directory -Force -Path $notices | Out-Null
Copy-Item -LiteralPath (Join-Path $source 'LICENSE') -Destination (Join-Path $notices 'OpenCV.txt')
Copy-Item -LiteralPath (Join-Path $source '3rdparty/zlib/LICENSE') -Destination (Join-Path $notices 'zlib.txt')
