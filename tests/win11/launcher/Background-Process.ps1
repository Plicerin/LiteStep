# Starts a background worker without allocating a console window (not merely hiding it).
# Arguments are already Windows-quoted by the caller; never invoke a command shell.
function Start-SuiteBackgroundProcess([string]$FilePath,[string]$Arguments,[string]$WorkingDirectory='') {
    $info=New-Object Diagnostics.ProcessStartInfo
    $info.FileName=$FilePath
    $info.Arguments=$Arguments
    $info.UseShellExecute=$false
    $info.CreateNoWindow=$true
    $info.WindowStyle=[Diagnostics.ProcessWindowStyle]::Hidden
    if($WorkingDirectory){$info.WorkingDirectory=$WorkingDirectory}
    $process=[Diagnostics.Process]::Start($info)
    # Disposing this wrapper does not terminate the independently running worker.
    try{return $process.Id}finally{$process.Dispose()}
}
