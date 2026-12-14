# Read-only preflight using the same validation as theme import/export.
. (Join-Path $PSScriptRoot 'Theme-V1.ps1')
. (Join-Path $PSScriptRoot 'Theme-Package.ps1')
function Get-ThemePortabilityReport([string]$Directory){
    $issues=[Collections.Generic.List[object]]::new();$dependencies=[Collections.Generic.List[string]]::new()
    function Finding($severity,$code,$file,$message){$issues.Add([pscustomobject]@{Severity=$severity;Code=$code;File=$file;Message=$message})}
    $assets=@();$text=''
    try{
        $path=Get-SuitePath $Directory 'theme.rc'
        if([IO.FileInfo]::new($path).Length -gt 65536){throw 'theme.rc exceeds 64 KiB.'}
        $text=[IO.File]::ReadAllText($path)
        $validation=Get-ThemeValidationReport $text $Directory
        foreach($issue in $validation.Issues){Finding Error validation $issue.File $issue.Message}
        try{$assets=@(Read-ThemeResources $Directory)}catch{}
        $manifest=Get-SuitePath $Directory 'theme-package.json'
        if([IO.File]::Exists($manifest) -and [IO.FileInfo]::new($manifest).Length -le 65536){
            $raw=Get-Content -LiteralPath $manifest -Raw|ConvertFrom-Json
            foreach($a in $raw.assets){if([string]$a.path -match '(^[A-Za-z]:|^[/\\]{2}|^file:|%[^%]+%|\$env:|\$\{)'){Finding Error machine-path theme-package.json 'An asset references a local drive, network share or environment variable. Copy it into the package and use a relative path.'}}
        }
        if($text -match '(?m)^ApplicationsStyle\s+Metal\s*$' -and !@($assets|Where-Object role -eq 'start-normal').Count){
            $dependencies.Add('Bundled LiteStep start-button artwork')
            Finding Warning bundled-art theme.rc 'Metal buttons use artwork supplied by the LiteStep distribution. Include all three image states to make this theme self-contained.'
        }
        if($text -match '(?m)^TaskbarButtonFont\s+"([^"]+)"' -and $Matches[1] -ne 'Segoe UI'){$dependencies.Add('Font: '+$Matches[1]);Finding Warning font theme.rc 'The selected font must exist on the destination computer; the package does not install fonts.'}
        if(!@($assets|Where-Object role -eq 'license').Count){Finding Warning license theme-package.json 'No license/provenance document is declared. Record artwork permissions before distributing this theme.'}
        # Extra files are omitted by export, but disclose them so authors do not
        # mistake a successful theme check for validation of arbitrary scripts.
        $declared=@('theme.rc','theme-package.json','preview.png')+@($assets|ForEach-Object path)
        $queue=[Collections.Generic.Queue[string]]::new();$queue.Enqueue('');$count=0
        while($queue.Count){$relative=$queue.Dequeue();$folder=if($relative){Get-SuitePath $Directory $relative}else{[IO.Path]::GetFullPath($Directory)}
            foreach($entry in Get-ChildItem -LiteralPath $folder -Force){
                if(++$count -gt 512){throw 'Directory inventory exceeds 512 entries. Use a dedicated theme folder.'}
                $name=($relative+'/'+$entry.Name).TrimStart('/')
                if($entry.Attributes -band [IO.FileAttributes]::ReparsePoint){Finding Error reparse $name 'Linked files/directories cannot be included in a portable theme.';continue}
                if($entry.PSIsContainer){$queue.Enqueue($name)}elseif($name -cnotin $declared){Finding Warning omitted $name 'Not declared in the resource manifest; it will not be exported.'}
            }
        }
    }catch{Finding Error unreadable theme.rc $_.Exception.Message}
    [pscustomobject]@{Schema=1;Valid=(!@($issues|Where-Object Severity -eq Error).Count);SelfContained=(!@($issues|Where-Object Severity -eq Error).Count -and !$dependencies.Count);Dependencies=$dependencies.ToArray();Issues=$issues.ToArray();Note='Self-contained describes technical resources, not redistribution permission. No theme was applied or modified.'}
}
