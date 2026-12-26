# Source this file to validate/repair the host tools for this SDK and activate
# the SDK-managed environment in the current PowerShell session. Each new
# terminal needs to run it again; it never writes registry or user environment
# values.
# Usage (from SDK root):
#   . .\tools\imde\env.ps1
# If script execution is blocked by policy, run tools\imde\env.cmd instead.

$Global:_imdePreviousErrorActionPreference = $ErrorActionPreference
$ErrorActionPreference = 'Stop'

$ScriptDir = if ($PSScriptRoot) {
    $PSScriptRoot
} else {
    Split-Path -Parent $MyInvocation.MyCommand.Definition
}
$ProjectRoot = (Resolve-Path "$ScriptDir/../..").Path

function Test-ImdePython {
    param(
        [string] $Executable,
        [string[]] $PrefixArgs = @()
    )

    if ([string]::IsNullOrWhiteSpace($Executable) -or -not (Test-Path -LiteralPath $Executable)) {
        return $false
    }
    try {
        $probeArgs = @($PrefixArgs) + @(
            '-c',
            'import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)'
        )
        & $Executable @probeArgs 2>$null | Out-Null
        return ($LASTEXITCODE -eq 0)
    } catch {
        return $false
    }
}

function Get-ImdeSha256 {
    param([string] $Path)

    if (Get-Command Get-FileHash -ErrorAction SilentlyContinue) {
        return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    $sha = Get-Command certutil.exe -ErrorAction SilentlyContinue
    if (-not $sha) {
        throw 'Neither Get-FileHash nor certutil.exe is available for SHA-256 verification.'
    }
    $output = & $sha.Source -hashfile $Path SHA256
    if ($LASTEXITCODE -ne 0) {
        throw "certutil.exe failed with exit code $LASTEXITCODE"
    }
    $match = [regex]::Match(($output -join "`n"), '[0-9a-fA-F]{64}')
    if (-not $match.Success) {
        throw 'certutil.exe did not return a SHA-256 digest.'
    }
    return $match.Value.ToLowerInvariant()
}

function Test-ImdePythonLayout {
    param(
        [string] $Directory,
        [bool] $WindowsLayout
    )

    $candidate = if ($WindowsLayout) {
        Join-Path $Directory 'python.exe'
    } else {
        Join-Path $Directory 'bin/python3'
    }
    if (Test-ImdePython -Executable $candidate) {
        $Global:_imdePythonArgs = @()
        return $true
    }
    if (-not $WindowsLayout -and (Test-ImdePython -Executable (Join-Path $Directory 'python.exe'))) {
        $Global:_imdePythonArgs = @()
        return $true
    }
    return $false
}

function Install-ImdePythonArchive {
    param(
        [string] $ArchivePath,
        [string] $PythonPath,
        [string] $PythonDir,
        [string] $TarCommand
    )

    $pythonParent = Split-Path -Parent $PythonDir
    $installId = [Guid]::NewGuid().ToString('N')
    $stagingDir = Join-Path $pythonParent ".imde-staging-python-$installId"
    $backupDir = Join-Path $pythonParent ".imde-backup-python-$installId"
    New-Item -ItemType Directory -Force -Path $stagingDir | Out-Null

    try {
        & $TarCommand -xzf $ArchivePath -C $stagingDir --strip-components=1
        if ($LASTEXITCODE -ne 0) {
            throw "tar failed with exit code $LASTEXITCODE"
        }

        $stagedPython = if ($IsWindows -or $env:OS -eq 'Windows_NT') {
            Join-Path $stagingDir 'python.exe'
        } else {
            Join-Path $stagingDir 'bin/python3'
        }
        $windowsLayout = $IsWindows -or $env:OS -eq 'Windows_NT'
        $stagedPythonUsable = Test-ImdePythonLayout `
            -Directory $stagingDir `
            -WindowsLayout $windowsLayout
        if (-not $stagedPythonUsable) {
            throw "Extracted Python is missing or older than 3.10: $stagedPython"
        }

        # Another extraction interrupted before its final rename may leave a
        # directory here without a usable interpreter. Never let that stale
        # directory collide with the atomic replacement.
        if (Test-Path -LiteralPath $PythonDir) {
            Move-Item -LiteralPath $PythonDir -Destination $backupDir -Force
        }
        try {
            Move-Item -LiteralPath $stagingDir -Destination $PythonDir -Force
            if (-not (Test-ImdePythonLayout `
                -Directory $PythonDir `
                -WindowsLayout $windowsLayout)) {
                throw "Installed Python is not usable: $PythonPath"
            }
        } catch {
            if (Test-Path -LiteralPath $PythonDir) {
                Remove-Item -LiteralPath $PythonDir -Recurse -Force -ErrorAction SilentlyContinue
            }
            if ((Test-Path -LiteralPath $backupDir) -and -not (Test-Path -LiteralPath $PythonDir)) {
                Move-Item -LiteralPath $backupDir -Destination $PythonDir -Force
            }
            throw
        }
        if (Test-Path -LiteralPath $backupDir) {
            Remove-Item -LiteralPath $backupDir -Recurse -Force -ErrorAction SilentlyContinue
        }
    } finally {
        if (Test-Path -LiteralPath $stagingDir) {
            Remove-Item -LiteralPath $stagingDir -Recurse -Force -ErrorAction SilentlyContinue
        }
        if ((Test-Path -LiteralPath $backupDir) -and -not (Test-Path -LiteralPath $PythonDir)) {
            Move-Item -LiteralPath $backupDir -Destination $PythonDir -Force -ErrorAction SilentlyContinue
        }
    }
}

function Install-ImdePython {
    param(
        [string] $Platform,
        [string] $BundledPython,
        [string] $BundledPythonDir
    )

    switch ($Platform) {
        'windows' { $archive = 'cpython-3.10.15+20241016-x86_64-pc-windows-msvc-install_only.tar.gz' }
        'linux'   { $archive = 'cpython-3.10.15+20241016-x86_64-unknown-linux-gnu-install_only.tar.gz' }
        'macos'   { $archive = 'cpython-3.10.15+20241016-x86_64-apple-darwin-install_only.tar.gz' }
        'macos-arm64' { $archive = 'cpython-3.10.20+20260510-aarch64-apple-darwin-install_only.tar.gz' }
        default {
            throw "unsupported platform '$Platform'"
        }
    }

    if ($Platform -eq 'windows') {
        $tar = Get-Command tar.exe -ErrorAction SilentlyContinue
        if (-not $tar) {
            throw 'tar.exe not found. Windows 10 1803+ or Windows 11 is required.'
        }
    } else {
        $tar = Get-Command tar -ErrorAction SilentlyContinue
        if (-not $tar) {
            throw 'tar not found.'
        }
    }

    $ftpHost = if ($env:IMDE_FTP_HOST) { $env:IMDE_FTP_HOST } else { 'ftp.ingenic.com.cn' }
    $ftpFallback = if ($env:IMDE_FTP_ADDRESS) { $env:IMDE_FTP_ADDRESS } else { '60.173.195.78' }
    $url = "ftp://ingenic_mcu@$ftpHost/Ingenic-MCU/IMDE/python/$archive"
    $urlFallback = "ftp://ingenic_mcu@$ftpFallback/Ingenic-MCU/IMDE/python/$archive"
    $pythonParent = Split-Path -Parent $BundledPythonDir
    New-Item -ItemType Directory -Force -Path $pythonParent | Out-Null
    $tmpArchive = Join-Path ([IO.Path]::GetTempPath()) "imde-python-$([Guid]::NewGuid().ToString('N'))-$archive"
    $lockPath = Join-Path $pythonParent '.imde-python-install.lock'
    $lockStream = $null

    $oldBundledPython = $Global:_imdePython
    $oldBundledPythonArgs = @($Global:_imdePythonArgs)
    $installedBundledPython = $false
    $lockAcquired = $false
    try {
        $deadline = [DateTime]::UtcNow.AddMinutes(10)
        while (-not $lockStream) {
            try {
                $lockStream = [IO.FileStream]::new(
                    $lockPath,
                    [IO.FileMode]::CreateNew,
                    [IO.FileAccess]::Write,
                    [IO.FileShare]::None
                )
                $lockStream.SetLength(0)
                $bytes = [Text.Encoding]::ASCII.GetBytes("$PID`n")
                $lockStream.Write($bytes, 0, $bytes.Length)
                $lockStream.Flush()
                $lockAcquired = $true
            } catch {
                if ($lockStream) {
                    throw
                }
                if ([DateTime]::UtcNow -ge $deadline) {
                    throw "Timed out waiting for another IMDE Python installation: $lockPath"
                }
                try {
                    $age = [DateTime]::UtcNow - (
                        Get-Item -LiteralPath $lockPath -ErrorAction Stop
                    ).LastWriteTimeUtc
                    if ($age.TotalMinutes -gt 30) {
                        Remove-Item -LiteralPath $lockPath -Force -ErrorAction SilentlyContinue
                        continue
                    }
                } catch {
                    continue
                }
                Start-Sleep -Seconds 2
            }
        }

        # Another session may have completed the same installation while this
        # process was waiting for the lock.
        if (Test-ImdePython -Executable $BundledPython) {
            $Global:_imdePython = $BundledPython
            $Global:_imdePythonArgs = @()
            # The caller sees a successful return while this function's finally
            # block still runs, so the install lock is released.
            return $true
        }

        Write-Host "  Downloading $url ..."
        $ftpUser = if ($env:IMDE_FTP_USERNAME) { $env:IMDE_FTP_USERNAME } else { 'ingenic_mcu' }
        $ftpPassword = if ($env:IMDE_FTP_PASSWORD) {
            $env:IMDE_FTP_PASSWORD
        } else {
            [Text.Encoding]::ASCII.GetString(
                [Convert]::FromBase64String('TWN1' + 'MTIz' + 'QGlu' + 'Z2VuaWM=')
            )
        }

        $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
        if ($curl) {
            # Keep the credential in a temporary config file instead of the process
            # command line. The archive path is deliberately passed with --output:
            # curl treats backslashes in config values as escapes, which truncated
            # Windows paths such as D:\... to D:...
            $curlConfig = [System.IO.Path]::GetTempFileName()
            $curlLog = [System.IO.Path]::GetTempFileName()
            try {
                @(
                    'user = "' + $ftpUser.Replace('"', '\"') + ':' + $ftpPassword.Replace('"', '\"') + '"'
                    'ftp-pasv'
                    'fail'
                    'retry = 3'
                    'retry-delay = 2'
                    'url = "' + $url.Replace('"', '\"') + '"'
                ) | Set-Content -LiteralPath $curlConfig -Encoding ASCII
                & $curl.Source --config $curlConfig --output $tmpArchive --stderr $curlLog
                $curlRc = $LASTEXITCODE
                $curlError = if (Test-Path $curlLog) { Get-Content -Raw -LiteralPath $curlLog } else { '' }
                if ($curlRc -ne 0 -and $curlError -match '(?i)resolve|name or service|getaddrinfo|connection refused|timed out|unreachable') {
                    Write-Host "  FTP host unreachable; retrying via fallback address..."
                    Remove-Item $tmpArchive -Force -ErrorAction SilentlyContinue
                    (Get-Content -LiteralPath $curlConfig) -replace [regex]::Escape($url), $urlFallback |
                        Set-Content -LiteralPath $curlConfig -Encoding ASCII
                    & $curl.Source --config $curlConfig --output $tmpArchive --stderr $curlLog
                    if ($LASTEXITCODE -ne 0) {
                        $curlError = if (Test-Path $curlLog) { Get-Content -Raw -LiteralPath $curlLog } else { '' }
                        throw $curlError.Trim()
                    }
                } elseif ($curlRc -ne 0) {
                    throw $curlError.Trim()
                }
            } finally {
                Remove-Item $curlConfig -Force -ErrorAction SilentlyContinue
                Remove-Item $curlLog -Force -ErrorAction SilentlyContinue
            }
        } else {
            $credential = New-Object System.Net.NetworkCredential($ftpUser, $ftpPassword)
            $client = New-Object System.Net.WebClient
            $client.Credentials = $credential
            try {
                $client.DownloadFile($url, $tmpArchive)
            } catch {
                $message = $_.Exception.ToString()
                if ($message -match '(?i)resolve|name or service|getaddrinfo|connection refused|timed out|unreachable') {
                    Write-Host "  FTP host unreachable; retrying via fallback address..."
                    Remove-Item $tmpArchive -Force -ErrorAction SilentlyContinue
                    $client.DownloadFile($urlFallback, $tmpArchive)
                } else {
                    throw
                }
            } finally {
                $client.Dispose()
            }
        }

        if (-not (Test-Path -LiteralPath $tmpArchive -PathType Leaf)) {
            throw "Python archive was not downloaded: $tmpArchive"
        }
        $archiveSize = (Get-Item -LiteralPath $tmpArchive).Length
        if ($archiveSize -le 0) {
            throw "Python archive is empty: $tmpArchive"
        }
        $expectedSha256 = switch ($Platform) {
            'windows' { 'e48952619796c66ec9719867b87be97edca791c2ef7fbf87d42c417c3331609e' }
            'linux'   { '3db2171e03c1a7acdc599fba583c1b92306d3788b375c9323077367af1e9d9de' }
            'macos'   { '90b46dfb1abd98d45663c7a2a8c45d3047a59391d8586d71b459cec7b75f662b' }
            'macos-arm64' { '22f02aa2458efa28029f91800c3d85a270ae308a2d8450f3f6cef49f56abfa48' }
        }
        $actualSha256 = Get-ImdeSha256 -Path $tmpArchive
        if ($actualSha256 -ne $expectedSha256) {
            throw "Python archive SHA-256 mismatch: expected $expectedSha256, got $actualSha256"
        }

        Write-Host "  Extracting ..."
        Install-ImdePythonArchive -ArchivePath $tmpArchive -PythonPath $BundledPython `
            -PythonDir $BundledPythonDir -TarCommand $tar.Source

        Write-Host "IMDE: Python installed to $BundledPythonDir" -ForegroundColor Green
        $Global:_imdePython = $BundledPython
        $Global:_imdePythonArgs = @()
        $installedBundledPython = $true
    } catch {
        Write-Warning "IMDE: failed to download or extract Python: $_"
        if (-not $installedBundledPython) {
            $Global:_imdePython = $oldBundledPython
            $Global:_imdePythonArgs = $oldBundledPythonArgs
        }
        return $false
    } finally {
        Remove-Item $tmpArchive -Force -ErrorAction SilentlyContinue
        if ($lockStream) {
            try {
                $lockStream.Dispose()
            } catch {
                # Ignore disposal errors during cleanup.
            }
            $lockStream = $null
        }
        if ($lockAcquired) {
            Remove-Item $lockPath -Force -ErrorAction SilentlyContinue
        }
    }
    return $true
}

# Platform detection
if ($IsWindows -or $env:OS -eq 'Windows_NT') {
    $_Platform = 'windows'
} elseif ($IsLinux) {
    $_Platform = 'linux'
} elseif ($IsMacOS) {
    $machine = ''
    try {
        $machine = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString().ToLowerInvariant()
    } catch {
        if ($env:PROCESSOR_ARCHITECTURE) {
            $machine = $env:PROCESSOR_ARCHITECTURE.ToLowerInvariant()
        }
    }
    if ($machine -in @('arm64', 'aarch64')) {
        $_Platform = 'macos-arm64'
    } else {
        $_Platform = 'macos'
    }
} else {
    $_Platform = 'unknown'
}

if ($_Platform -eq 'unknown') {
    Write-Error "error: unsupported platform. Install Python 3.10+ manually."
    throw "Unsupported platform: $_Platform"
}

# Bundled Python
$_BundledPythonDir = Join-Path $ProjectRoot "tools/python/$_Platform"
if ($_Platform -eq 'windows') {
    $_BundledPython = Join-Path $_BundledPythonDir 'python.exe'
} else {
    $_BundledPython = Join-Path $_BundledPythonDir 'bin/python3'
}

# Prefer a usable bundled interpreter; otherwise use any working system
# interpreter before considering a download.
$Global:_imdePython = $null
$Global:_imdePythonArgs = @()
if (Test-ImdePython -Executable $_BundledPython) {
    $Global:_imdePython = $_BundledPython
} else {
    foreach ($candidate in @('python', 'python3')) {
        # Reloading env.ps1 must not resolve the python wrapper installed by a
        # previous activation instead of the real interpreter on PATH.
        $command = Get-Command $candidate -CommandType Application -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if (-not $command) { continue }
        if (Test-ImdePython -Executable $command.Source) {
            $Global:_imdePython = $command.Source
            break
        }
    }
    if (-not $Global:_imdePython) {
        $pyLauncher = Get-Command py -CommandType Application -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($pyLauncher) {
            try {
                $resolvedPython = @(
                    & $pyLauncher.Source -3 -c "import sys; print(sys.executable)" 2>$null
                )
                if ($LASTEXITCODE -eq 0 -and $resolvedPython.Count -gt 0) {
                    $resolvedPath = ([string]$resolvedPython[-1]).Trim()
                    if (Test-ImdePython -Executable $resolvedPath) {
                        $Global:_imdePython = $resolvedPath
                        $Global:_imdePythonArgs = @()
                    }
                }
                if (-not $Global:_imdePython) {
                    & $pyLauncher.Source -3 -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" 2>$null | Out-Null
                    if ($LASTEXITCODE -eq 0) {
                        $Global:_imdePython = $pyLauncher.Source
                        $Global:_imdePythonArgs = @('-3')
                    }
                }
            } catch {
                $Global:_imdePython = $null
            }
        }
    }
}

function Global:python {
    if (-not $Global:_imdePython) {
        throw 'IMDE Python is not initialized. Reload tools/imde/env.ps1.'
    }
    $pythonArgs = @()
    if ($Global:_imdePythonArgs.Count -gt 0) {
        $pythonArgs += $Global:_imdePythonArgs
    }
    $pythonArgs += $args
    & $Global:_imdePython @pythonArgs
    $exitCode = $LASTEXITCODE
    $global:LASTEXITCODE = $exitCode
}

if (-not $Global:_imdePython) {
    Write-Host "IMDE: Python 3.10+ is missing. Downloading and validating the bundled interpreter; continuing automatically..." -ForegroundColor Yellow
    if (-not (Install-ImdePython -Platform $_Platform -BundledPython $_BundledPython -BundledPythonDir $_BundledPythonDir)) {
        throw "Python 3.10+ is missing and bundled Python installation failed"
    }
}

if ($_Platform -eq 'windows') {
    try {
        [Console]::OutputEncoding = [Text.Encoding]::UTF8
        [Console]::InputEncoding = [Text.Encoding]::UTF8
    } catch {
        # Older hosts may not allow changing the console encoding.
    }
    $env:PYTHONUTF8 = '1'
    $env:PYTHONIOENCODING = 'utf-8'
}

function Global:imde {
    $pythonArgs = @()
    if ($Global:_imdePythonArgs.Count -gt 0) {
        $pythonArgs += $Global:_imdePythonArgs
    }
    $pythonArgs += @(
        "$ProjectRoot/tools/imde/imde.py",
        "--project-dir",
        "$ProjectRoot"
    )
    $pythonArgs += $args
    $previousImdePython = $env:IMDE_PYTHON
    try {
        # Child ``imde.cmd`` invocations must use the same verified interpreter
        # as this function, not whichever bare ``python`` happens to be on PATH.
        if ($Global:_imdePythonArgs.Count -eq 0) {
            $env:IMDE_PYTHON = $Global:_imdePython
        } else {
            # A py-launcher fallback needs its `-3` prefix. imde.cmd only
            # accepts an executable path in IMDE_PYTHON, so let its own
            # discovery choose py -3 rather than calling py.exe without -3.
            Remove-Item Env:IMDE_PYTHON -ErrorAction SilentlyContinue
        }
        & $Global:_imdePython @pythonArgs
        $exitCode = $LASTEXITCODE
    } finally {
        if ($null -eq $previousImdePython) {
            Remove-Item Env:IMDE_PYTHON -ErrorAction SilentlyContinue
        } else {
            $env:IMDE_PYTHON = $previousImdePython
        }
    }
    $global:LASTEXITCODE = $exitCode
}

function Global:Clear-ImdeCurrentProcessEnvironment {
    param()

    # Remove only the entries and variables that the previous IMDE activation
    # added to this PowerShell process. Empty PATH segments are preserved, and
    # variables changed by hand after activation keep the user's value.
    $previousPaths = @($Global:__ImdeActivePathEntries)
    if ($previousPaths.Count -gt 0) {
        $previousPathSet = [System.Collections.Generic.HashSet[string]]::new(
            [StringComparer]::OrdinalIgnoreCase
        )
        foreach ($path in $previousPaths) {
            if ($null -ne $path) {
                [void]$previousPathSet.Add(([string]$path).TrimEnd('\'))
            }
        }
        $currentParts = @($env:PATH -split [IO.Path]::PathSeparator)
        $remaining = @(
            $currentParts | Where-Object {
                if ($null -eq $_) { return $true }
                $normalized = $_.TrimEnd('\')
                if ($normalized -eq '') { return $true }
                -not $previousPathSet.Contains($normalized)
            }
        )
        $env:PATH = $remaining -join [IO.Path]::PathSeparator
    }

    if ($Global:__ImdeActiveVariableValues) {
        foreach ($property in $Global:__ImdeActiveVariableValues.PSObject.Properties) {
            $name = [string]$property.Name
            $currentValue = [Environment]::GetEnvironmentVariable($name, 'Process')
            $expectedValue = [string]$property.Value
            if ($currentValue -eq $expectedValue) {
                $previousWasSet = [Environment]::GetEnvironmentVariable(
                    "__IMDE_ACTIVE_ENV_PREV_SET_$name",
                    'Process'
                )
                if ($previousWasSet -eq '1') {
                    $previousValue = [Environment]::GetEnvironmentVariable(
                        "__IMDE_ACTIVE_ENV_PREV_VALUE_$name",
                        'Process'
                    )
                    if ($null -eq $previousValue) { $previousValue = '' }
                    Set-Item -Path ("Env:{0}" -f $name) -Value $previousValue
                } else {
                    Remove-Item -Path ("Env:{0}" -f $name) -ErrorAction SilentlyContinue
                }
            }
            Remove-Item -Path ("Env:__IMDE_ACTIVE_ENV_PREV_SET_$name") -ErrorAction SilentlyContinue
            Remove-Item -Path ("Env:__IMDE_ACTIVE_ENV_PREV_VALUE_$name") -ErrorAction SilentlyContinue
        }
    }

    $Global:__ImdeActivePathEntries = @()
    $Global:__ImdeActiveVariableValues = $null
}

function Global:Update-ImdeCurrentProcessEnvironment {
    param()

    $state = $bootstrapJson.sessionEnvironment
    if (-not $state -or ((-not $state.pathEntries) -and (-not $state.variables))) {
        throw 'IMDE doctor did not return a current-shell environment.'
    }

    Clear-ImdeCurrentProcessEnvironment

    $managedPaths = [System.Collections.Generic.List[string]]::new()
    foreach ($key in @('imde', 'cmake', 'ninja', 'toolchain', 'python')) {
        $value = [string]$state.pathEntries.$key
        if (-not [string]::IsNullOrWhiteSpace($value)) {
            $managedPaths.Add($value.TrimEnd('\'))
        }
    }
    if ($state.pathEntries) {
        foreach ($property in $state.pathEntries.PSObject.Properties) {
            $value = [string]$property.Value
            if (-not [string]::IsNullOrWhiteSpace($value)) {
                $managedPaths.Add($value.TrimEnd('\'))
            }
        }
    }
    $managedPaths = @($managedPaths | Select-Object -Unique)

    $currentParts = @($env:PATH -split [IO.Path]::PathSeparator)
    $managedSet = [System.Collections.Generic.HashSet[string]]::new(
        [StringComparer]::OrdinalIgnoreCase
    )
    foreach ($path in $managedPaths) { [void]$managedSet.Add($path) }
    $remaining = @(
        $currentParts | Where-Object {
            if ($null -eq $_) { return $true }
            $normalized = $_.TrimEnd('\')
            if ($normalized -eq '') { return $true }
            -not $managedSet.Contains($normalized)
        }
    )

    $activeVariableValues = @{}
    $hasVariables = $false
    if ($state.variables) {
        foreach ($property in $state.variables.PSObject.Properties) {
            $name = [string]$property.Name
            $value = [string]$property.Value
            $currentValue = [Environment]::GetEnvironmentVariable($name, 'Process')
            if ($null -ne $currentValue) {
                Set-Item -Path ("Env:__IMDE_ACTIVE_ENV_PREV_SET_$name") -Value '1'
                Set-Item -Path ("Env:__IMDE_ACTIVE_ENV_PREV_VALUE_$name") -Value $currentValue
            } else {
                Set-Item -Path ("Env:__IMDE_ACTIVE_ENV_PREV_SET_$name") -Value '0'
                Set-Item -Path ("Env:__IMDE_ACTIVE_ENV_PREV_VALUE_$name") -Value ''
            }
            Set-Item -Path ("Env:{0}" -f $name) -Value ([string]$value)
            $activeVariableValues[$name] = [string]$value
            $hasVariables = $true
        }
    }
    $Global:__ImdeActivePathEntries = @($managedPaths)
    if ($hasVariables) {
        $activeVariableObject = New-Object psobject
        foreach ($key in ($activeVariableValues.Keys | Sort-Object)) {
            Add-Member -InputObject $activeVariableObject -MemberType NoteProperty -Name $key -Value ([string]$activeVariableValues[$key])
        }
        $Global:__ImdeActiveVariableValues = $activeVariableObject
    } else {
        $Global:__ImdeActiveVariableValues = $null
    }
    $env:PATH = (@($managedPaths) + $remaining) -join [IO.Path]::PathSeparator
}

Clear-ImdeCurrentProcessEnvironment
$ErrorActionPreference = 'Continue'
$doctorOutput = @(imde doctor --json)
$doctorRc = $LASTEXITCODE
$ErrorActionPreference = $Global:_imdePreviousErrorActionPreference
if ($doctorRc -ne 0) {
    Write-Warning "IMDE host validation reported incomplete tools (exit code $doctorRc); activating the usable environment anyway."
}
try {
    $bootstrapJson = ($doctorOutput -join "`n") | ConvertFrom-Json
} catch {
    $ErrorActionPreference = $Global:_imdePreviousErrorActionPreference
    if ($doctorRc -ne 0) {
        throw "IMDE host validation failed with exit code $doctorRc"
    }
    throw "IMDE doctor did not return valid JSON: $_"
}
if (-not $bootstrapJson) {
    $ErrorActionPreference = $Global:_imdePreviousErrorActionPreference
    if ($doctorRc -ne 0) {
        throw "IMDE host validation failed with exit code $doctorRc"
    }
    throw 'IMDE doctor did not return a JSON document.'
}
try {
    Update-ImdeCurrentProcessEnvironment
} finally {
    $ErrorActionPreference = $Global:_imdePreviousErrorActionPreference
}

Remove-Variable -Name _imdePreviousErrorActionPreference -Scope Global -ErrorAction SilentlyContinue

# Show the host validation summary after activation, as the previous env.ps1
# did with a trailing `imde doctor`. The JSON call above only activates the
# environment; this run reports the result to the user.
imde doctor

# --- Tab completion ---
$script:ImdeCompletionBackend = Join-Path $ScriptDir 'completion/imde_complete.py'

function Global:Get-ImdeCompletionPython {
    if ($Global:_imdePython) {
        return $Global:_imdePython
    }
    return $null
}

function Global:Invoke-ImdeCompletionValues {
    param(
        [string] $Kind,
        [string] $Prefix,
        [string] $Source = '',
        [string] $Group = ''
    )

    $python = Get-ImdeCompletionPython
    if (-not $python) { return }

    try {
        $arguments = @($Global:_imdePythonArgs) + @(
            $script:ImdeCompletionBackend,
            'kind',
            $Kind
        )
        if ($Source) {
            $arguments += $Source
            if ($Group) { $arguments += $Group }
            $arguments += $Prefix
        } elseif ($Prefix -or $Kind -eq 'defconfig-source') {
            $arguments += $Prefix
        }
        & $python @arguments 2>$null | ForEach-Object {
            if ($_ -like "$Prefix*") {
                [System.Management.Automation.CompletionResult]::new($_, $_, 'ParameterValue', $_)
            }
        }
    } catch {
        return
    }
}

$script:ImdeCompleter = {
    param($wordToComplete, $commandAst, $cursorPosition)

    $words = @($commandAst.CommandElements | ForEach-Object { $_.Extent.Text })
    if ($words.Count -eq 0) { return }

    $command = $words[0]
    $subcommandIndex = 1

    if ([System.IO.Path]::GetFileName($command) -match '^(python|python3|py)(\.exe)?$') {
        if ($words.Count -lt 2 -or [System.IO.Path]::GetFileName($words[1]) -ne 'imde.py') { return }
        $subcommandIndex = 2
    }

    if ($words.Count -le $subcommandIndex) {
        Invoke-ImdeCompletionValues -Kind 'subcommand' -Prefix $wordToComplete
        return
    }

    if ($words.Count -eq ($subcommandIndex + 1) -and $wordToComplete -ne '') {
        Invoke-ImdeCompletionValues -Kind 'subcommand' -Prefix $wordToComplete
        return
    }

    $subcommand = $words[$subcommandIndex]
    $previous = if ($words.Count -ge 2) { $words[$words.Count - 2] } else { '' }

    switch ($subcommand) {
        'use-defconfig' {
            $argumentCount = $words.Count - ($subcommandIndex + 1)
            if ($argumentCount -eq 0 -or ($argumentCount -eq 1 -and $wordToComplete -ne '')) {
                Invoke-ImdeCompletionValues -Kind 'defconfig-source' -Prefix $wordToComplete
            } else {
                $source = $words[$subcommandIndex + 1]
                if ($source -eq 'test' -and ($argumentCount -eq 1 -or ($argumentCount -eq 2 -and $wordToComplete -ne ''))) {
                    Invoke-ImdeCompletionValues -Kind 'defconfig-group' -Source $source -Prefix $wordToComplete
                } elseif ($source -eq 'test' -and ($argumentCount -eq 2 -or ($argumentCount -eq 3 -and $wordToComplete -ne ''))) {
                    $group = $words[$subcommandIndex + 2]
                    Invoke-ImdeCompletionValues -Kind 'defconfig' -Source $source -Group $group -Prefix $wordToComplete
                } elseif ($source -ne 'test') {
                    Invoke-ImdeCompletionValues -Kind 'defconfig' -Source $source -Prefix $wordToComplete
                }
            }
        }
        'build' {
            if ($previous -eq '--target') {
                Invoke-ImdeCompletionValues -Kind 'target' -Prefix $wordToComplete
            }
        }
        'properties' {
            if ($previous -eq '--prefix') {
                Invoke-ImdeCompletionValues -Kind 'property' -Prefix $wordToComplete
            }
        }
        'edit-spl' {
            $editSplPrevious = if ($wordToComplete -eq '' -and $words.Count -gt ($subcommandIndex + 1)) { $words[-1] } else { $previous }
            if ($editSplPrevious -in @('--input','-i','--output','-o')) {
                [System.Management.Automation.CompletionCompleters]::CompleteFilename($wordToComplete)
            } elseif ($editSplPrevious -notin @('--cpu-freq','--divider','--smp','--ce','--timing','--descriptor','--field')) {
                foreach ($value in @('--input','-i','--output','-o','--cpu-freq','--divider','--smp','--ce','--timing','--descriptor','--field','--force','--json','--help','-h')) {
                    if ($value.StartsWith($wordToComplete)) { $value }
                }
            }
        }
        'fs' {
            $argumentCount = $words.Count - ($subcommandIndex + 1)
            $fsCommand = if ($words.Count -gt ($subcommandIndex + 1)) { $words[$subcommandIndex + 1] } else { '' }
            if ($argumentCount -le 0) {
                foreach ($value in @('build','inspect','list-types')) {
                    if ($value.StartsWith($wordToComplete)) { $value }
                }
            } elseif ($previous -eq '--type') {
                if ($fsCommand -eq 'inspect') {
                    foreach ($value in @('auto','fat','yaffs2')) {
                        if ($value.StartsWith($wordToComplete)) { $value }
                    }
                } else {
                    Invoke-ImdeCompletionValues -Kind 'filesystem-type' -Prefix $wordToComplete
                }
            } elseif ($previous -eq '--page-size') {
                foreach ($value in @('2048','4096','8192','16384')) {
                    if ($value.StartsWith($wordToComplete)) { $value }
                }
            } elseif ($previous -eq '--sector-size') {
                foreach ($value in @('512','1024','2048','4096','8192','16384','32768')) {
                    if ($value.StartsWith($wordToComplete)) { $value }
                }
            } else {
                foreach ($value in @('--type','--source','--output','--size','--sector-size','--cluster-size','--volume-label','--page-size','--follow-symlinks','--force','--json')) {
                    if ($value.StartsWith($wordToComplete)) { $value }
                }
            }
        }
    }
}

Register-ArgumentCompleter -Native -CommandName 'imde','imde.py','python','python3','py' -ScriptBlock $script:ImdeCompleter
