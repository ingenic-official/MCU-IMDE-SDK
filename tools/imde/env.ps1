# Source this file to add the 'imde' function to the current PowerShell session.
# Usage: . ./tools/imde/env.ps1

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$ProjectRoot = (Resolve-Path "$ScriptDir/../..").Path
$ToolchainEnvPs1 = Join-Path $ProjectRoot 'tools/imde/.toolchain_env.ps1'
$NinjaEnvPs1 = Join-Path $ProjectRoot 'tools/imde/.ninja_env.ps1'
$CmakeEnvPs1 = Join-Path $ProjectRoot 'tools/imde/.cmake_env.ps1'

if (Test-Path $ToolchainEnvPs1) {
    . $ToolchainEnvPs1
}
if (Test-Path $NinjaEnvPs1) {
    . $NinjaEnvPs1
}
if (Test-Path $CmakeEnvPs1) {
    . $CmakeEnvPs1
}

# Platform detection
if ($IsWindows -or $env:OS -eq 'Windows_NT') {
    $_Platform = 'windows'
} elseif ($IsLinux) {
    $_Platform = 'linux'
} elseif ($IsMacOS) {
    $_Platform = 'macos'
} else {
    $_Platform = 'unknown'
}

# Bundled Python
$_BundledPythonDir = Join-Path $ProjectRoot "tools/python/$_Platform"
if ($_Platform -eq 'windows') {
    $_BundledPython = Join-Path $_BundledPythonDir 'python.exe'
} else {
    $_BundledPython = Join-Path $_BundledPythonDir 'bin/python3'
}

# Try bundled python first, then system python, then download
if (Test-Path $_BundledPython) {
    $Global:_imdePython = $_BundledPython
    if ($_Platform -eq 'windows') {
        $env:PATH = "$_BundledPythonDir;$env:PATH"
    } else {
        $env:PATH = "$_BundledPythonDir/bin;$env:PATH"
    }
} else {
    $Global:_imdePython = $null
    foreach ($candidate in @('python', 'python3')) {
        try {
            $versionCheck = & $candidate -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" 2>$null
            if ($LASTEXITCODE -eq 0) {
                $Global:_imdePython = $candidate
                break
            }
        } catch {
            continue
        }
    }

    if (-not $Global:_imdePython) {
        Write-Host "IMDE: Python 3.10+ not found. Downloading bundled Python..." -ForegroundColor Yellow

        # Python package names — sync with imde.json python.packagesByPlatform
        switch ($_Platform) {
            'windows' { $_Archive = 'cpython-3.10.15+20241016-x86_64-pc-windows-msvc-install_only.tar.gz' }
            'linux'   { $_Archive = 'cpython-3.10.15+20241016-x86_64-unknown-linux-gnu-install_only.tar.gz' }
            'macos'   { $_Archive = 'cpython-3.10.15+20241016-x86_64-apple-darwin-install_only.tar.gz' }
            default {
                Write-Error "error: unsupported platform '$_Platform'. Install Python 3.10+ manually."
                return
            }
        }

        $_FtpHost = if ($env:IMDE_FTP_HOST) { $env:IMDE_FTP_HOST } else { 'ftp.ingenic.com.cn' }
        $_FtpFallback = if ($env:IMDE_FTP_ADDRESS) { $env:IMDE_FTP_ADDRESS } else { '60.173.195.78' }
        $_Url = "ftp://ingenic_mcu@$_FtpHost/Ingenic-MCU/IMDE/python/$($_Archive)"
        $_UrlFallback = "ftp://ingenic_mcu@$_FtpFallback/Ingenic-MCU/IMDE/python/$($_Archive)"
        $_TmpArchive = Join-Path $_BundledPythonDir $_Archive
        New-Item -ItemType Directory -Force -Path $_BundledPythonDir | Out-Null

        try {
            Write-Host "  Downloading $_Url ..."
            $ftpUser = if ($env:IMDE_FTP_USERNAME) { $env:IMDE_FTP_USERNAME } else { 'ingenic_mcu' }
            $ftpPassword = if ($env:IMDE_FTP_PASSWORD) { $env:IMDE_FTP_PASSWORD ""
            $credential = New-Object System.Net.NetworkCredential($ftpUser, $ftpPassword)
            $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
            if ($curl) {
                # curl's FTP implementation is substantially faster on Windows than WebClient.
                # Keep the credential in a temporary config file instead of the process command line.
                $_CurlConfig = [System.IO.Path]::GetTempFileName()
                $_CurlLog = [System.IO.Path]::GetTempFileName()
                try {
                    @(
                        'user = "' + $ftpUser.Replace('\"', '\\"') + ':' + $ftpPassword.Replace('\"', '\\"') + '"'
                        'ftp-pasv'
                        'fail'
                        'retry = 3'
                        'retry-delay = 2'
                        'output = "' + $_TmpArchive.Replace('\"', '\\"') + '"'
                        'url = "' + $_Url.Replace('\"', '\\"') + '"'
                    ) | Set-Content -LiteralPath $_CurlConfig -Encoding ASCII
                    & $curl.Source --config $_CurlConfig --stderr $_CurlLog
                    $_CurlRc = $LASTEXITCODE
                    $_CurlError = if (Test-Path $_CurlLog) { Get-Content -Raw -LiteralPath $_CurlLog } else { '' }
                    if ($_CurlRc -ne 0 -and $_CurlError -match '(?i)resolve|name or service|getaddrinfo|connection refused|timed out|unreachable') {
                        Write-Host "  FTP host unreachable; retrying via fallback address..."
                        Remove-Item $_TmpArchive -Force -ErrorAction SilentlyContinue
                        (Get-Content -LiteralPath $_CurlConfig) -replace [regex]::Escape($_Url), $_UrlFallback |
                            Set-Content -LiteralPath $_CurlConfig -Encoding ASCII
                        & $curl.Source --config $_CurlConfig --stderr $_CurlLog
                        if ($LASTEXITCODE -ne 0) {
                            $_CurlError = if (Test-Path $_CurlLog) { Get-Content -Raw -LiteralPath $_CurlLog } else { '' }
                            throw ($_CurlError.Trim())
                        }
                    } elseif ($_CurlRc -ne 0) {
                        throw ($_CurlError.Trim())
                    }
                } finally {
                    Remove-Item $_CurlConfig -Force -ErrorAction SilentlyContinue
                    Remove-Item $_CurlLog -Force -ErrorAction SilentlyContinue
                }
            } else {
                $client = New-Object System.Net.WebClient
                $client.Credentials = $credential
                try {
                    $client.DownloadFile($_Url, $_TmpArchive)
                } catch {
                    $message = $_.Exception.ToString()
                    if ($message -match '(?i)resolve|name or service|getaddrinfo|connection refused|timed out|unreachable') {
                        Write-Host "  FTP host unreachable; retrying via fallback address..."
                        Remove-Item $_TmpArchive -Force -ErrorAction SilentlyContinue
                        $client.DownloadFile($_UrlFallback, $_TmpArchive)
                    } else {
                        throw
                    }
                }
                $client.Dispose()
            }
            Write-Host "  Extracting ..."
            & tar.exe -xzf $_TmpArchive -C $_BundledPythonDir --strip-components=1
            Remove-Item $_TmpArchive -Force
        } catch {
            Write-Error "error: failed to download or extract Python: $_"
            return
        }

        if (-not (Test-Path $_BundledPython)) {
            Write-Error "error: python extraction failed. Check $_BundledPythonDir"
            return
        }

        Write-Host "IMDE: Python installed to $_BundledPythonDir" -ForegroundColor Green
        $Global:_imdePython = $_BundledPython
        if ($_Platform -eq 'windows') {
            $env:PATH = "$_BundledPythonDir;$env:PATH"
        } else {
            $env:PATH = "$_BundledPythonDir/bin;$env:PATH"
        }
    }
}

if (-not $Global:_imdePython) {
    Write-Error "error: python not found and auto-install failed"
    return
}

if ((-not (Test-Path $ToolchainEnvPs1)) -or (-not (Test-Path $NinjaEnvPs1))) {
    Write-Host "IMDE: run " -NoNewline
    Write-Host "imde doctor" -ForegroundColor Green -NoNewline
    Write-Host " to check and set up host tools."
}

function Global:imde {
    & $Global:_imdePython "$ProjectRoot/tools/imde/imde.py" --project-dir "$ProjectRoot" @args
    $exitCode = $LASTEXITCODE
    if (-not $script:_ImdeEnvSourced) {
        if (Test-Path $ToolchainEnvPs1) {
            . $ToolchainEnvPs1
        }
        if (Test-Path $NinjaEnvPs1) {
            . $NinjaEnvPs1
        }
        if (Test-Path $CmakeEnvPs1) {
            . $CmakeEnvPs1
        }
        $script:_ImdeEnvSourced = $true
    }
    if ($exitCode -ne 0) {
        $global:LASTEXITCODE = $exitCode
    }
}

imde doctor

# --- Tab completion ---
$script:ImdeCompletionBackend = Join-Path $ScriptDir 'completion/imde_complete.py'

function Global:Get-ImdeCompletionPython {
    foreach ($candidate in @('python', 'python3', 'py')) {
        $command = Get-Command $candidate -ErrorAction SilentlyContinue
        if ($command) { return $candidate }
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
        $arguments = @($script:ImdeCompletionBackend, 'kind', $Kind)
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
