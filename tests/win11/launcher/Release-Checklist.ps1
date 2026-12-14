# Evidence must be supplied by the release owner. Missing evidence never passes.
function Get-SuiteRuntimeDigest([string]$Root){
    $base=(Resolve-Path -LiteralPath $Root).Path
    $lines=[Collections.Generic.List[string]]::new()
    foreach($file in Get-ChildItem -LiteralPath $base -File -Recurse -Force){
        if($file.Extension -notin @('.exe','.dll','.rmskin')){continue}
        $name=[IO.Path]::GetRelativePath($base,$file.FullName).Replace('\','/')
        $lines.Add("$name "+(Get-FileHash -LiteralPath $file.FullName).Hash)
    }
    if(!$lines.Count){throw 'No candidate binaries found.'}
    $lines.Sort([StringComparer]::Ordinal)
    return [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes(($lines -join [char]10))))
}
function Get-ReleaseAcceptance([string]$Root){
    $result=[ordered]@{Status='Pending';Total=0;Passed=0;Message='Clean-install results unavailable.'}
    if(!$Root){return [pscustomobject]$result}
    try{
        $plan=Join-Path $Root 'CLEAN-INSTALL-TEST.md'
        $csv=Join-Path $Root 'clean-install-results.csv'
        if(![IO.File]::Exists($plan) -or ![IO.File]::Exists($csv)){return [pscustomobject]$result}
        $ids=@([regex]::Matches([IO.File]::ReadAllText($plan),'(?im)^[ \t]*\|[ \t]*(CI-[^|\r\n]*)\|') | ForEach-Object {$_.Groups[1].Value.Trim()})
        $rows=@(Import-Csv -LiteralPath $csv)
        $result.Total=$ids.Count
        if(!$ids.Count -or @($ids | Where-Object {$_ -cnotmatch '^CI-[0-9]{2,}$'}).Count -or
           @($ids | Sort-Object -Unique).Count -ne $ids.Count -or $ids.Count -ne $rows.Count -or
           @(Compare-Object $ids @($rows.Test) -CaseSensitive).Count){throw 'Clean-install plan and results disagree.'}
        foreach($row in $rows){
            if($row.Status -ceq 'Pass'){
                foreach($field in @('Observation','Evidence','Tester')){
                    if([string]::IsNullOrWhiteSpace($row.$field)){throw "Missing $field for $($row.Test)."}
                }
                $result.Passed++
            }elseif($row.Status -cne 'Not run'){$result.Status='Blocked'}
        }
        if($result.Passed -eq $result.Total){$result.Status='Passed'}
        $result.Message="$($result.Passed) of $($result.Total) clean-install cases passed."
    }catch{$result.Status='Blocked';$result.Message=$_.Exception.Message}
    [pscustomobject]$result
}
function Get-SuiteReleaseChecklist([Collections.IDictionary]$Evidence,[string]$Root){
    $licensingIds=@('source','nmodules','dock','glassmetrics','slate','fluent')
    $requirements=@(
        @('package','Package integrity','Package hashes, x64 architecture, module/helper contracts and clean-copy launch tests.'),
        @('recovery','Recovery and rollback','Return to Explorer, failed startup recovery and rollback verified with this exact build.'),
        @('stability','Stability','Recorded observation period, crash evidence reviewed and remaining failures explained.'),
        @('accessibility','Interaction and display','Keyboard navigation, readable focus, DPI, multiple monitors and manual visual checks.'),
        @('theme','Theme portability','Portable theme import/export and missing-resource checks.'),
        @('settings','Setup and settings','First-run review, validated backup, stale-review rejection and rollback tests.'),
        @('fluent','Fluent icons','Pinned source manifest and original MIT license included.'),
        @('source','Corresponding source','Reviewed source package and build mapping for this runtime.'),
        @('nmodules','nModules','Redistribution terms and dependencies reviewed for every bundled version.'),
        @('glassmetrics','GlassMetrics','Explicit redistribution terms recorded for the private owner-provided component.'),
        @('dock','Dock artwork','Author redistribution terms recorded; Rainmeter dependency explained.'),
        @('slate','SLATE artwork','Project/user-provided artwork and custom symbol provenance and distribution terms recorded.'),
        @('documentation','User guide','Supported features, limitations, recovery and optional component instructions reviewed.')
    )
    $inventory=$null;$inventoryError=''
    if($Root){
        $path=Join-Path $Root 'licenses/components.json'
        if([IO.File]::Exists($path)){
            try{$inventory=Get-Content -LiteralPath $path -Raw -ErrorAction Stop | ConvertFrom-Json -AsHashtable -ErrorAction Stop}
            catch{$inventoryError='Cannot read the licensing inventory.'}
        }
    }
    $digest=$null
    $rows=@(foreach($item in $requirements){
        $e=$Evidence[$item[0]];$status='Pending';$reference=''
        if($e){
            if($e -isnot [Collections.IDictionary] -or $e.Status -cnotin @('Passed','Pending','Blocked') -or [string]::IsNullOrWhiteSpace([string]$e.Reference)){throw "Invalid release evidence: $($item[0])"}
            $status=$e.Status;$reference=$e.Reference
            if($status -eq 'Passed' -and $item[0] -in $licensingIds){
                $id=if($item[0] -eq 'source'){'litestep'}else{$item[0]}
                try{
                    $matchesForId=@($inventory.components | Where-Object id -ceq $id)
                    if($matchesForId.Count -ne 1){throw 'Missing or duplicate component record.'}
                    $component=$matchesForId[0]
                    $notice=[string]$component.licenseEvidence
                    if($notice -cnotmatch '^licenses/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+(?:\.[a-zA-Z0-9_-]+)*$' -or ![IO.FileInfo]::new((Join-Path $Root $notice)).Length){throw 'Missing license notice.'}
                    if($id -in @('litestep','nmodules')){
                        if($component.status -cne 'Reviewed'){throw 'Component review remains open.'}
                        if(!$digest){$digest=Get-SuiteRuntimeDigest $Root}
                        if($e.runtimeSha256 -cne $digest){throw 'Review does not match this runtime.'}
                        if($reference -cnotmatch '^licenses/reviews/[a-zA-Z0-9_-]+\.(md|json|txt)$'){throw 'Missing component review record.'}
                        $proof=Join-Path $Root $reference
                        if(![IO.FileInfo]::new($proof).Length -or (Get-FileHash -LiteralPath $proof).Hash -cne $e.reviewSha256){throw 'Component review file is missing or changed.'}
                    }elseif($component.status -cnotin @('Notice-bundled','Owner-terms-recorded','Reviewed')){throw 'Component review remains open.'}
                }catch{$status='Blocked';$reference="Cannot verify $id. "+$_.Exception.Message}
            }
        }
        $group=if($item[0] -in $licensingIds){'Licensing'}else{'Technical'}
        if($inventoryError -and $group -eq 'Licensing'){$status='Blocked';$reference=$inventoryError}
        [pscustomobject]@{Id=$item[0];Group=$group;Area=$item[1];Status=$status;Requirement=$item[2];Evidence=$reference}
    })
    foreach($key in $Evidence.Keys){if($key -cnotin @($rows.Id)){throw "Unknown release evidence category: $key"}}
    $acceptance=Get-ReleaseAcceptance $Root
    $groups=@{}
    foreach($name in @('Technical','Licensing')){
        $subset=@($rows | Where-Object Group -eq $name)
        $pending=@($subset | Where-Object Status -eq Pending | ForEach-Object Id)
        $blocked=@($subset | Where-Object Status -eq Blocked | ForEach-Object Id)
        if($name -eq 'Technical'){
            if($acceptance.Status -eq 'Blocked'){$blocked+='clean-install'}
            if($acceptance.Status -eq 'Pending'){$pending+='clean-install'}
        }
        $status=if($blocked.Count){'Blocked'}elseif($pending.Count){'Pending'}else{'Passed'}
        $groups[$name]=[pscustomobject]@{Status=$status;Pending=$pending;Blocked=$blocked}
    }
    [pscustomobject]@{
        Schema=2;Technical=$groups.Technical;Licensing=$groups.Licensing;CleanInstall=$acceptance
        ReadyForPublicRelease=($groups.Technical.Status -eq 'Passed' -and $groups.Licensing.Status -eq 'Passed')
        Items=$rows;Note='Technical readiness includes clean-install testing. Licensing covers third-party terms and source delivery. Both must pass for public release.'
    }
}
