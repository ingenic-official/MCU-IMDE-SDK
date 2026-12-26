# PowerShell argument completion for IMDE.
# Usage: . "$PWD/tools/imde/completion/imde.ps1"

$script:ImdeCompletionBackend = Join-Path $PSScriptRoot 'imde_complete.py'

function Get-ImdeCompletionPython {
    foreach ($candidate in @('python', 'python3', 'py')) {
        $command = Get-Command $candidate -ErrorAction SilentlyContinue
        if ($command) { return $candidate }
    }
    return $null
}

function Invoke-ImdeCompletionValues {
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

$imdeCompleter = {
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
            } elseif ($editSplPrevious -notin @('--divider','--smp','--ce','--timing','--descriptor','--field')) {
                foreach ($value in @('--input','-i','--output','-o','--divider','--smp','--ce','--timing','--descriptor','--field','--force','--json','--help','-h')) {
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

Register-ArgumentCompleter -Native -CommandName 'imde','imde.py','python','python3','py' -ScriptBlock $imdeCompleter
