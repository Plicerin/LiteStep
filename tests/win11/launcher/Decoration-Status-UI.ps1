function Show-DecorationStatus([string]$Root,$Owner=$null,[string]$FixtureReport='', [scriptblock]$OnReady=$null){
    Add-Type -AssemblyName System.Windows.Forms,System.Drawing
    $form=[Windows.Forms.Form]::new();$form.Text='LiteStep — decoration status';$form.ClientSize=[Drawing.Size]::new(960,550);$form.MinimumSize=[Drawing.Size]::new(820,540);$form.StartPosition='CenterParent'
    $form.Font=[Drawing.Font]::new('Segoe UI',10);$form.BackColor=[Drawing.ColorTranslator]::FromHtml('#202833');$form.ForeColor=[Drawing.ColorTranslator]::FromHtml('#F1F5FA')
    $heading=[Windows.Forms.Label]::new();$heading.Text='Window decorations — read-only status';$heading.Font=[Drawing.Font]::new('Segoe UI',16,[Drawing.FontStyle]::Bold);$heading.SetBounds(20,16,920,35);$heading.Anchor='Top,Left,Right';$form.Controls.Add($heading)
    $summary=[Windows.Forms.Label]::new();$summary.Text='Reading saved settings and controller status…';$summary.SetBounds(20,58,920,54);$summary.Anchor='Top,Left,Right';$form.Controls.Add($summary)
    $list=[Windows.Forms.ListView]::new();$list.Name='DecorationStatusRows';$list.SetBounds(20,120,920,230);$list.Anchor='Top,Bottom,Left,Right';$list.View='Details';$list.FullRowSelect=$true;$list.MultiSelect=$false;$list.HideSelection=$false;$list.BackColor=[Drawing.ColorTranslator]::FromHtml('#171D25');$list.ForeColor=$form.ForeColor
    foreach($column in @(@('Application',135),@('PID',65),@('Status',160),@('Design',75),@('Explanation',460))){[void]$list.Columns.Add($column[0],$column[1])};$form.Controls.Add($list)
    $detail=[Windows.Forms.TextBox]::new();$detail.Name='DecorationStatusDetail';$detail.Multiline=$true;$detail.ReadOnly=$true;$detail.ScrollBars='Vertical';$detail.SetBounds(20,362,920,76);$detail.Anchor='Bottom,Left,Right';$detail.BackColor=$form.BackColor;$detail.ForeColor=$form.ForeColor;$form.Controls.Add($detail)
    $all=[Windows.Forms.CheckBox]::new();$all.Text='Include other applications';$all.SetBounds(20,449,300,28);$all.Anchor='Bottom,Left';$form.Controls.Add($all)
    $foot=[Windows.Forms.Label]::new();$foot.SetBounds(20,492,550,42);$foot.Anchor='Bottom,Left,Right';$form.Controls.Add($foot)
    function Button($name,$text,$x){$b=[Windows.Forms.Button]::new();$b.Name=$name;$b.Text=$text;$b.SetBounds($x,489,115,36);$b.Anchor='Bottom,Right';$b.FlatStyle='Flat';$b.BackColor=[Drawing.ColorTranslator]::FromHtml('#2B4D6E');$b.ForeColor=$form.ForeColor;$form.Controls.Add($b);return $b}
    $refresh=Button 'RefreshStatus' 'Refresh' 575;$save=Button 'SaveStatus' 'Save report…' 700;$close=Button 'CloseStatus' 'Close' 825
    $form.CancelButton=$close;$close.Add_Click({$form.Close()})
    $state=@{Data=$null;Worker=$null;Path=$null;Started=[DateTime]::MinValue;Error=$null}
    $timer=[Windows.Forms.Timer]::new();$timer.Interval=100
    function ReleaseWorker {
        $timer.Stop()
        if($state.Worker){try{if(!$state.Worker.HasExited){$state.Worker.Kill();[void]$state.Worker.WaitForExit(1000)}}catch{}finally{$state.Worker.Dispose();$state.Worker=$null}}
        if($state.Path){try{[IO.File]::Delete($state.Path)}catch{};$state.Path=$null}
    }
    function FillRows {
        $list.BeginUpdate();$list.Items.Clear()
        if($state.Data){foreach($row in $state.Data.Rows){
            if(!$all.Checked -and !$row.Supported -and $row.Status -ne 'Unknown'){continue}
            $item=[Windows.Forms.ListViewItem]::new([string]$row.Application)
            foreach($value in @($row.ProcessId,$row.Status,$row.Design,$row.Reason)){[void]$item.SubItems.Add([string]$value)}
            $item.Tag=$row;[void]$list.Items.Add($item)
        }}
        $list.EndUpdate()
        if($state.Data){
            $p=$state.Data.SavedPreferences
            $settings=if($p){"Saved: $($p.Mode) | Notepad: $($p.Notepad) | Explorer: $($p.Explorer)"}else{'Saved preferences unavailable'}
            $summary.Text=$settings+"`r`n"+$state.Data.ControllerNote
            $detail.Text=if(!$list.Items.Count){'No matching visible windows were found. Open an application yourself, then Refresh, or include other applications.'}else{$state.Data.Note}
            $stamp=([DateTime]$state.Data.CapturedUtc).ToLocalTime().ToString('t')
            $foot.Text="$($list.Items.Count) windows shown · Checked $stamp`r`nViewing this report does not apply or remove decorations."
        }else{$summary.Text=$state.Error;$detail.Text='No current results. Refresh to try again.';$foot.Text='Applications and decoration settings are unchanged.'}
        $save.Enabled=$null -ne $state.Data
    }
    function StartScan {
        ReleaseWorker;$state.Data=$null;$state.Error=$null;$list.Items.Clear();$save.Enabled=$false;$refresh.Enabled=$false
        $summary.Text='Checking window metadata and the existing controller…';$detail.Text='This check does not start the controller, apply a design or change saved preferences.';$foot.Text='Reading…'
        try{
            $state.Path=Join-Path ([IO.Path]::GetTempPath()) ('LiteStep-decoration-report-'+[guid]::NewGuid().ToString('N')+'.json')
            $info=[Diagnostics.ProcessStartInfo]::new((Get-Command pwsh.exe).Source);$info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.WindowStyle='Hidden';$info.WorkingDirectory=$PSScriptRoot
            foreach($arg in @('-NoProfile','-File',(Join-Path $PSScriptRoot 'Decoration-Status-Worker.ps1'),'-Root',[IO.Path]::GetFullPath($Root),'-OutputPath',$state.Path)){[void]$info.ArgumentList.Add($arg)}
            $state.Worker=[Diagnostics.Process]::Start($info);$state.Started=[DateTime]::UtcNow;$timer.Start()
        }catch{$state.Error='Status check could not start: '+$_.Exception.Message;ReleaseWorker;$refresh.Enabled=$true;FillRows}
    }
    $timer.Add_Tick({
        if(!$state.Worker){return}
        if(!$state.Worker.HasExited -and ([DateTime]::UtcNow-$state.Started).TotalSeconds -lt 15){return}
        try{
            if(!$state.Worker.HasExited){throw 'Status check timed out. No current result is assumed.'}
            if($state.Worker.ExitCode -ne 0){throw 'Status check failed. No current result is assumed.'}
            if(![IO.File]::Exists($state.Path) -or [IO.FileInfo]::new($state.Path).Length -gt 2MB){throw 'Status report is missing or too large.'}
            $state.Data=[IO.File]::ReadAllText($state.Path)|ConvertFrom-Json
            if($state.Data.Schema -ne 2){$state.Data=$null;throw 'Unsupported status report.'}
        }catch{$state.Error=$_.Exception.Message;$state.Data=$null}
        finally{ReleaseWorker;$refresh.Enabled=$true;FillRows}
    })
    $refresh.Add_Click({StartScan});$all.Add_CheckedChanged({FillRows})
    $list.Add_SelectedIndexChanged({if($list.SelectedItems.Count){$r=$list.SelectedItems[0].Tag;$detail.Text=$r.Reason+"`r`nNext: "+$r.NextStep+"`r`nEvidence: "+$r.Evidence+" · Window: "+$r.Window}})
    $save.Add_Click({
        if(!$state.Data){return}
        $dialog=[Windows.Forms.SaveFileDialog]::new();$dialog.Filter='JSON report (*.json)|*.json';$dialog.FileName='LiteStep-decoration-status.json'
        try{if($dialog.ShowDialog($form) -eq 'OK'){[IO.File]::WriteAllText($dialog.FileName,($state.Data|ConvertTo-Json -Depth 8));$foot.Text='Report saved. No document titles or file contents included.'}}
        catch{[void][Windows.Forms.MessageBox]::Show($form,$_.Exception.Message,'Could not save report')}
        finally{$dialog.Dispose()}
    })
    $form.Add_FormClosing({ReleaseWorker})
    try{
        if($FixtureReport){$state.Data=[IO.File]::ReadAllText($FixtureReport)|ConvertFrom-Json;$refresh.Enabled=$false;FillRows}
        else{$form.Add_Shown({StartScan})}
        if($OnReady){if(!$FixtureReport){throw 'Off-screen UI checks require a fixture report.'};& $OnReady $form $list $all $detail $refresh $save}
        elseif($Owner){[void]$form.ShowDialog($Owner)}else{[void]$form.ShowDialog()}
    }finally{ReleaseWorker;$timer.Dispose();$form.Dispose()}
}
