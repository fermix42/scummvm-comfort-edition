param([switch]$SnatcherPresentationOnly, [switch]$NoxNativeOnly, [switch]$NoxFocused, [switch]$WithoutNox, [switch]$UnitTests, [switch]$WarningAudit, [switch]$GenerateOnly, [switch]$Clean, [switch]$AnalyzeSnatcher, [string]$VerificationWorkspaceRoot, [switch]$EngineeringVerification)

$ErrorActionPreference = 'Stop'
if ($WithoutNox -and ($NoxNativeOnly -or $NoxFocused -or $UnitTests -or $WarningAudit -or $EngineeringVerification)) { throw 'Use -WithoutNox with the standard Release build.' }
if ($EngineeringVerification -and ($NoxFocused -or $UnitTests -or $SnatcherPresentationOnly)) { throw 'EngineeringVerification selects its own Release solution.' }
$focusedBuild = $NoxFocused -or $EngineeringVerification
# -NoxNativeOnly remains accepted for historical callers. Every Nox build is native.
$buildDirectory = if ($UnitTests) { 'build-tests' } elseif ($EngineeringVerification) { 'build-engineering' } elseif ($NoxFocused) { 'build-nox-focused' } elseif ($WithoutNox) { 'build-scummvm-no-nox' } else { 'build-scummvm' }
$buildLogName = if ($UnitTests) { 'msbuild-tests.log' } elseif ($EngineeringVerification) { 'msbuild-engineering.log' } elseif ($NoxFocused) { 'msbuild-nox-focused.log' } elseif ($WithoutNox) { 'msbuild-release-no-nox.log' } else { 'msbuild-release.log' }

$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$buildPython = Join-Path $env:USERPROFILE '.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe'
$workspaceRoot = Split-Path -Parent $repoRoot
if ($VerificationWorkspaceRoot) {
    $workspaceRoot = (Resolve-Path -LiteralPath $VerificationWorkspaceRoot).Path
    if (-not $repoRoot.StartsWith($workspaceRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Verification checkout must be beneath its workspace root.'
    }
}
& $buildPython -B (Join-Path $repoRoot 'devtools/create_macventure/create_macventure.py') --verify
if ($LASTEXITCODE -ne 0) { throw 'MacVenture engine data is stale; regenerate it from the checked-in resource sources.' }

$repoName = Split-Path -Leaf $repoRoot
$localVcpkgInstalled = Join-Path $repoRoot 'vcpkg_installed'

if (-not (Test-Path 'S:\')) {
    cmd /c "subst S: `"$workspaceRoot`""
}

$repoRelativePath = $repoRoot.Substring($workspaceRoot.Length).TrimStart('\')
$substRepoRoot = "S:\$repoRelativePath"
if ($VerificationWorkspaceRoot) {
    $substTool = Join-Path $env:SystemRoot 'System32\subst.exe'
    if (Test-Path 'V:\') {
        $mapping = @(& $substTool) | Where-Object { $_ -match '^V:\\: => ' } | Select-Object -First 1
        $mappedPath = if ($mapping) { [regex]::Match($mapping, '^V:\\: => (.+)$').Groups[1].Value } else { '' }
        if (-not $mappedPath.Equals($repoRoot, [StringComparison]::OrdinalIgnoreCase)) {
            throw 'V: is already used by a different verification checkout.'
        }
    } else {
        & $substTool V: $repoRoot
        if ($LASTEXITCODE -ne 0) { throw 'Cannot create verification drive mapping.' }
    }
    $substRepoRoot = 'V:\'
}
$substVcpkgInstalled = if (Test-Path $localVcpkgInstalled) {
    "$substRepoRoot\vcpkg_installed"
} else {
    'S:\vcpkg_installed'
}

$pathValue = @(
    'C:\Users\aaron\.cache\codex-runtimes\codex-primary-runtime\dependencies\native\powershell',
    'S:\vcpkg\downloads\tools\7zip-24.09-windows',
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64',
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin',
    'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja',
    [Environment]::GetEnvironmentVariable('Path', 'Machine'),
    [Environment]::GetEnvironmentVariable('Path', 'User')
) -join ';'

Get-ChildItem Env: | Where-Object { $_.Name -ceq 'PATH' -or $_.Name -ceq 'Path' } | Remove-Item
$env:Path = $pathValue
$env:VCPKG_ROOT = 'S:\vcpkg'
$env:VCPKG_DEFAULT_TRIPLET = 'x64-windows'
$env:VCPKG_INSTALLED_DIR = $substVcpkgInstalled
$env:VCPKG_OVERLAY_TRIPLETS = "$substRepoRoot\.github\windows-layout-triplets"
$env:VCPKG_OVERLAY_PORTS = "$substRepoRoot\.github\vcpkg-ports"

Set-Location $substRepoRoot
if ($SnatcherPresentationOnly) {
    cmake -S engines/snatcher/tests -B build-snatcher-tests
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    cmake --build build-snatcher-tests --config Release --target disc-tests chd-tests presentation-tests scene-runtime-tests pcm-visual-tests mouse-input-tests scene-snapshot-probe shooting-tests text-entry-tests game-service-tests state-codec-tests fm-player-tests fm-gens-tests -j 2
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    ctest --test-dir build-snatcher-tests -C Release -R '^(disc|presentation|scene-runtime|pcm-visual|mouse-input|shooting|text-entry|game-service|state-codec|fm-player|fm-gens-backend)-contracts$' --output-on-failure
    exit $LASTEXITCODE
}

if ($WarningAudit) {
    & 'C:\Users\aaron\.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe' devtools/ce/prepare_warning_repro.py
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    foreach ($engine in @('sci', 'fool', 'phoenixvr')) {
        & 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe' "build-scummvm\acceptance-warning-$engine.vcxproj" /t:ClCompile /p:Configuration=Release /p:Platform=x64 /p:VcpkgEnabled=false /p:VcpkgEnableManifest=false /p:VcpkgManifestInstall=false /v:minimal "/flp:logfile=$repoRoot\warning-repro-$engine.log;verbosity=normal"
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    exit 0
}
$solutionName = if ($UnitTests) { 'scummvm-tests' } else { 'scummvm' }
if ($UnitTests) {
    $shimDirectory = Join-Path $repoRoot 'build-python-shim'
    New-Item -ItemType Directory -Path $shimDirectory -Force | Out-Null
    Set-Content (Join-Path $shimDirectory 'python3.cmd') '@"C:\Users\aaron\.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe" %*'
    $env:Path = "$shimDirectory;$env:Path"
}

$projectNeedsRefresh = -not (Test-Path "$buildDirectory\$solutionName.sln")
if (-not $projectNeedsRefresh) {
    $projectNeedsRefresh = -not (Get-Content "$buildDirectory\$solutionName.vcxproj" -Raw).Contains('<CharacterSet>Unicode</CharacterSet>')
}
if (-not $projectNeedsRefresh) {
    $globalPropsPath = "$buildDirectory\ScummVM_Globalx64.props"
    $projectNeedsRefresh = -not (Test-Path $globalPropsPath)
    if (-not $projectNeedsRefresh) {
        $globalPropsContent = Get-Content -LiteralPath $globalPropsPath -Raw
        $projectNeedsRefresh = (-not $focusedBuild -and -not $globalPropsContent.Contains('ENABLE_MONKEY4')) -or ($globalPropsContent.Contains('ENABLE_NOX') -eq $WithoutNox.IsPresent) -or (-not $focusedBuild -and -not $globalPropsContent.Contains('ENABLE_PHOENIXVR')) -or (-not $focusedBuild -and -not $globalPropsContent.Contains('ENABLE_GOOKA'))
		$projectNeedsRefresh = $projectNeedsRefresh -or (-not $NoxFocused -and -not $UnitTests -and -not $globalPropsContent.Contains('ENABLE_SNATCHER'))
    }
}
if (-not $projectNeedsRefresh -and (Test-Path "$buildDirectory\scummvm.vcxproj")) {
    $projectContent = Get-Content -LiteralPath "$buildDirectory\scummvm.vcxproj" -Raw
    $projectNeedsRefresh = -not $projectContent.Contains('..\engines\ce_achievements.cpp') -or -not $projectContent.Contains('..\engines\ce_test_cli.cpp')
}
if (-not $projectNeedsRefresh -and (Test-Path "$buildDirectory\cine.vcxproj")) {
    $cineProjectContent = Get-Content -LiteralPath "$buildDirectory\cine.vcxproj" -Raw
    $projectNeedsRefresh = -not $cineProjectContent.Contains('..\engines\cine\achievements.cpp')
}
if (-not $projectNeedsRefresh -and -not $focusedBuild -and -not $UnitTests) {
    $gookaProjectPath = "$buildDirectory\gooka.vcxproj"
    $projectNeedsRefresh = -not (Test-Path $gookaProjectPath)
    if (-not $projectNeedsRefresh) {
        $projectNeedsRefresh = (Get-Item 'engines\gooka\module.mk').LastWriteTimeUtc -gt (Get-Item $gookaProjectPath).LastWriteTimeUtc
    }
}
if (-not $projectNeedsRefresh -and -not $WithoutNox) {
    $noxProjectPath = "$buildDirectory\nox.vcxproj"
    $projectNeedsRefresh = -not (Test-Path $noxProjectPath)
    if (-not $projectNeedsRefresh) {
        $noxProjectContent = Get-Content -LiteralPath $noxProjectPath -Raw
        $projectNeedsRefresh = -not $noxProjectContent.Contains('..\engines\nox\native_engine.cpp') -or $noxProjectContent.Contains('..\engines\nox\runtime.cpp')
    }
}

if ($projectNeedsRefresh -or $UnitTests -or $GenerateOnly) {
    if (-not (Test-Path 'build-create-project')) {
        New-Item -ItemType Directory -Path 'build-create-project' | Out-Null
    }

    cmake -S devtools/create_project/cmake -B build-create-project
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }

    cmake --build build-create-project --config Release -j 2
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }

    if (-not (Test-Path $buildDirectory)) {
        New-Item -ItemType Directory -Path $buildDirectory | Out-Null
    }

    Push-Location $buildDirectory
    try {
        if ($UnitTests) {
            ..\build-create-project\Release\create_project.exe .. --msvc --vcpkg --msvc-version 17 --use-windows-unicode --tests
        } elseif ($EngineeringVerification) {
            ..\build-create-project\Release\create_project.exe .. --msvc --vcpkg --msvc-version 17 --use-windows-unicode --disable-all-engines --enable-gif --enable-engine=snatcher,nox,sci,agi
        } elseif ($NoxFocused) {
            ..\build-create-project\Release\create_project.exe .. --msvc --vcpkg --msvc-version 17 --use-windows-unicode --disable-all-engines --enable-engine=nox
        } elseif ($WithoutNox) {
            ..\build-create-project\Release\create_project.exe .. --msvc --vcpkg --msvc-version 17 --use-windows-unicode --enable-gif --enable-engine=monkey4,gooka,snatcher --disable-engine=nox
        } else {
            ..\build-create-project\Release\create_project.exe .. --msvc --vcpkg --msvc-version 17 --use-windows-unicode --enable-gif --enable-engine=monkey4,nox,gooka,snatcher
        }
        if ($LASTEXITCODE -ne 0) {
            exit $LASTEXITCODE
        }
    } finally {
        Pop-Location
	}
}

$propsFiles = @(
	"$buildDirectory\ScummVM_Globalx86.props",
    "$buildDirectory\ScummVMTests_Globalx86.props",
    "$buildDirectory\ScummVMTests_Globalx64.props",
    "$buildDirectory\ScummVMTests_Globalarm64.props",
	"$buildDirectory\ScummVM_Globalx64.props",
	"$buildDirectory\ScummVM_Globalarm64.props"
)

foreach ($propsFile in $propsFiles) {
	if (Test-Path $propsFile) {
		$propsContent = Get-Content -LiteralPath $propsFile -Raw
		$originalPropsContent = $propsContent
		# Migrate generated projects after retiring the original dependency checkout.
		$propsContent = $propsContent.Replace('S:\scummvm-private-feature-usable-desktop-window-layout\vcpkg_installed', $substVcpkgInstalled)
		$vcpkgIncludePath = "$substVcpkgInstalled\x64-windows\include"
		$vcpkgLibraryPath = "$substVcpkgInstalled\x64-windows\lib"
		$vcpkgLibraries = 'SDL2.lib;SDL2_net.lib;zlib.lib;mad.lib;fribidi.lib;ogg.lib;vorbis.lib;vorbisfile.lib;FLAC.lib;libpng16.lib;mpeg2.lib;theoradec.lib;theora.lib;freetype.lib;jpeg.lib;libfluidsynth-3.lib;libcurl.lib;brotlidec.lib;brotlicommon.lib;bz2.lib;iconv.lib;intl.lib;charset.lib;glib-2.0.lib;gobject-2.0.lib;gmodule-2.0.lib;gthread-2.0.lib;pcre2-8.lib;ffi.lib;OpenAL32.lib;gif.lib;%(AdditionalDependencies)'
		$oldIncludePath = '$(_ZVcpkgCurrentInstalledDir)include\SDL2%(AdditionalIncludeDirectories)'
		$newIncludePath = "$vcpkgIncludePath;$vcpkgIncludePath\SDL2;%(AdditionalIncludeDirectories)"
		$macroIncludePath = '$(_ZVcpkgCurrentInstalledDir)include;$(_ZVcpkgCurrentInstalledDir)include\SDL2%(AdditionalIncludeDirectories)'

		if ($propsContent.Contains($oldIncludePath) -and -not $propsContent.Contains($newIncludePath)) {
			$propsContent = $propsContent.Replace($oldIncludePath, $newIncludePath)
		} elseif ($propsContent.Contains($macroIncludePath) -and -not $propsContent.Contains($newIncludePath)) {
			$propsContent = $propsContent.Replace($macroIncludePath, $newIncludePath)
		}

		if (-not $propsContent.Contains('<AdditionalLibraryDirectories>')) {
			$linkStart = "`t`t<Link>`r`n"
			$linkSettings = "`t`t<Link>`r`n`t`t`t<AdditionalLibraryDirectories>$vcpkgLibraryPath;%(AdditionalLibraryDirectories)</AdditionalLibraryDirectories>`r`n`t`t`t<AdditionalDependencies>$vcpkgLibraries</AdditionalDependencies>`r`n"
			$propsContent = $propsContent.Replace($linkStart, $linkSettings)
		}

		if ($propsContent -cne $originalPropsContent) {
			Set-Content -LiteralPath $propsFile -Value $propsContent -NoNewline
		}
	}
}

if ($GenerateOnly) { exit 0 }

if ($AnalyzeSnatcher) {
    if ($UnitTests -or $NoxFocused -or $WithoutNox) { throw 'AnalyzeSnatcher requires the standard Release configuration.' }
    & 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe' "$buildDirectory\snatcher.vcxproj" /t:Rebuild /p:RunCodeAnalysis=true /p:EnableMicrosoftCodeAnalysis=true /p:Configuration=Release /p:Platform=x64 /p:VcpkgEnabled=false /p:VcpkgEnableManifest=false /p:VcpkgManifestInstall=false /v:normal "/flp:logfile=$repoRoot\msbuild-snatcher-analysis.log;verbosity=detailed"
    $analysisExitCode = $LASTEXITCODE
    & $buildPython -B devtools/ce/check_build_warnings.py --log "$repoRoot\msbuild-snatcher-analysis.log" --profile windows-msvc-x64-release --root $repoRoot --output "$buildDirectory\msbuild-snatcher-analysis.warnings.json"
    if ($analysisExitCode -ne 0) { exit $analysisExitCode }
    exit $LASTEXITCODE
}

$buildTarget = if ($Clean) { '/t:Rebuild' } else { '/t:Build' }
& 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe' "$buildDirectory\$solutionName.sln" $buildTarget /m:1 /p:Configuration=Release /p:Platform=x64 /p:VcpkgEnabled=false /p:VcpkgEnableManifest=false /p:VcpkgManifestInstall=false /p:VcpkgRoot=S:\vcpkg\ /p:VcpkgTriplet=x64-windows /p:VcpkgInstalledDir="$substVcpkgInstalled" /p:PreferredToolArchitecture=x64 /v:normal "/flp:logfile=$repoRoot\$buildLogName;verbosity=detailed"
$buildExitCode = $LASTEXITCODE
& $buildPython -B devtools/ce/check_build_warnings.py --log "$repoRoot\$buildLogName" --profile windows-msvc-x64-release --root $repoRoot --output "$buildDirectory\compiler-warnings.json"
if ($buildExitCode -eq 0 -and $LASTEXITCODE -ne 0) { $buildExitCode = $LASTEXITCODE }

if ($buildExitCode -eq 0) {
	$vcpkgBinPath = "$substVcpkgInstalled\x64-windows\bin"
	$outputPath = "$buildDirectory\Releasex64"

	if (Test-Path $vcpkgBinPath) {
        Get-ChildItem -Path "$vcpkgBinPath\*.dll" | ForEach-Object {
            $runtimeDestination = Join-Path $outputPath $_.Name
            # Keep identical DLLs in place when a local application is using them.
            if ((Test-Path -LiteralPath $runtimeDestination) -and
                ((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -eq
                 (Get-FileHash -LiteralPath $runtimeDestination -Algorithm SHA256).Hash)) { return }
            Copy-Item -LiteralPath $_.FullName -Destination $runtimeDestination -Force
        }
	}
}

if ($UnitTests -and $buildExitCode -eq 0) {
    # The generated upstream post-build ignores test failures; run explicitly.
    Push-Location $buildDirectory
    try {
        & ".\Releasex64\scummvm-tests.exe"
        $buildExitCode = $LASTEXITCODE
    } finally { Pop-Location }
}
if ($UnitTests -and $buildExitCode -eq 0) {
    cmake -S devtools/ce -B build-ce-tests
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    cmake --build build-ce-tests --config Release
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe' --test-dir build-ce-tests -C Release --output-on-failure
    $buildExitCode = $LASTEXITCODE
}
if ($UnitTests -and $buildExitCode -eq 0) {
    cmake -S engines/snatcher/tests -B build-snatcher-tests
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    cmake --build build-snatcher-tests --config Release -j 2
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe' --test-dir build-snatcher-tests -C Release --output-on-failure
    $buildExitCode = $LASTEXITCODE
}
exit $buildExitCode
