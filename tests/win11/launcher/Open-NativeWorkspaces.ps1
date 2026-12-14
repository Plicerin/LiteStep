#Requires -Version 7.0
param([switch]$CheckOnly,[scriptblock]$OnReady)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -Path (Join-Path $PSScriptRoot 'Native-Workspaces.cs')
. (Join-Path $PSScriptRoot 'Workspace-Profiles.ps1')
. (Join-Path $PSScriptRoot 'Desktop-Session.ps1')
. (Join-Path $PSScriptRoot 'Workspace-Settings.ps1')

function Read-WorkspaceState($Service) {
    $ids=$Service.List()
    $current=$Service.Current
    if($ids -notcontains $current){throw 'Windows is changing desktops. Try again.'}
    [pscustomobject]@{Ids=$ids;Current=$current;Index=[array]::IndexOf($ids,$current)}
}
function Wait-WorkspaceSwitch($Service,[guid]$Target){
    $deadline=[Diagnostics.Stopwatch]::StartNew()
    do{
        if($Service.Current -eq $Target){return}
        Start-Sleep -Milliseconds 40
    }while($deadline.ElapsedMilliseconds -lt 1500)
    throw 'Windows did not confirm the desktop switch.'
}

$service=$null
$panel=$null
$timer=$null
try{
    $service=[LiteStep.Workspaces.NativeDesktops]::new()
    $initial=Read-WorkspaceState $service

    $panel=[Windows.Forms.Form]::new()
    $panel.Text='Workspaces — LiteStep'
    $panel.AutoScaleMode='Dpi'
    $panel.Font=[Drawing.Font]::new('Segoe UI',10)
    $panel.ClientSize=[Drawing.Size]::new(475,300)
    $panel.MinimumSize=[Drawing.Size]::new(380,290)
    $panel.StartPosition='CenterScreen'
    $layout=[Windows.Forms.TableLayoutPanel]::new()
    $layout.Dock='Fill'
    $layout.ColumnCount=1
    $layout.RowCount=3
    $layout.Padding=[Windows.Forms.Padding]::new(14)
    [void]$layout.RowStyles.Add([Windows.Forms.RowStyle]::new('AutoSize'))
    [void]$layout.RowStyles.Add([Windows.Forms.RowStyle]::new('Percent',100))
    [void]$layout.RowStyles.Add([Windows.Forms.RowStyle]::new('AutoSize'))
    $panel.Controls.Add($layout)
    $status=[Windows.Forms.Label]::new()
    $status.AutoSize=$true
    $status.MaximumSize=[Drawing.Size]::new(345,0)
    $status.Padding=[Windows.Forms.Padding]::new(0,0,0,8)
    $layout.Controls.Add($status,0,0)
    $list=[Windows.Forms.ListBox]::new()
    $list.Dock='Fill'
    $list.AccessibleName='Windows desktops'
    $layout.Controls.Add($list,0,1)
    $actions=[Windows.Forms.FlowLayoutPanel]::new()
    $actions.AutoSize=$true
    $actions.Dock='Fill'
    $layout.Controls.Add($actions,0,2)
    $switch=[Windows.Forms.Button]::new()
    $switch.Text='Switch to desktop'
    $switch.AutoSize=$true
    $create=[Windows.Forms.Button]::new()
    $create.Text='New desktop'
    $create.AutoSize=$true
    $customize=[Windows.Forms.Button]::new()
    $customize.Text='Customize this desktop…'
    $customize.AutoSize=$true
    $actions.Controls.AddRange(@($switch,$create,$customize))
    $panel.AcceptButton=$switch
    $ui=@{Signature='';Ids=@();Current=[guid]::Empty;Error=''}
    function Refresh-WorkspaceList {
        $snapshot=Read-WorkspaceState $service
        $previous=$ui.Current
        $sig=($snapshot.Ids -join ',')+'/'+$snapshot.Current
        if($sig -ne $ui.Signature){
            $list.BeginUpdate()
            try{
                $list.Items.Clear()
                for($i=0;$i -lt $snapshot.Ids.Count;$i++){
                    $label='Desktop '+($i+1)
                    if($i -eq $snapshot.Index){$label+='   (current)'}
                    [void]$list.Items.Add($label)
                }
                $list.SelectedIndex=$snapshot.Index
            }finally{$list.EndUpdate()}
            $ui.Ids=$snapshot.Ids
            $ui.Current=$snapshot.Current
            $ui.Signature=$sig
            if($panel.Visible -and $previous -ne [guid]::Empty -and $previous -ne $ui.Current){
                if(!$service.OnCurrentDesktop($panel.Handle)){$service.MoveOwnWindow($panel.Handle,$ui.Current)}
            }
        }
        if(!$ui.Error){$status.Text='Current workspace: Desktop '+($snapshot.Index+1)+' of '+$snapshot.Ids.Count}
    }
    function Invoke-WorkspaceChoice([bool]$New) {
        try{
            $ui.Error=''
            if($New){$target=$service.Create()}
            elseif($list.SelectedIndex -ge 0){$target=$ui.Ids[$list.SelectedIndex]}
            else{return}
            if($service.Current -ne $target){
                $service.SwitchTo($target)
                Wait-WorkspaceSwitch $service $target
            }
            Refresh-WorkspaceList
        }catch{$ui.Error=$_.Exception.GetBaseException().Message;$status.Text=$ui.Error}
    }
    $switch.Add_Click({Invoke-WorkspaceChoice $false})
    $list.Add_DoubleClick({Invoke-WorkspaceChoice $false})
    $customize.Add_Click({
        $index=$list.SelectedIndex
        if($index -lt 0){return}
        $id=$ui.Ids[$index]
        $timer.Stop()
        try{
            if(Show-WorkspaceSettings $panel $PSScriptRoot $id ($index+1) $service){
                $ui.Error='';$status.Text='Settings saved for Desktop '+($index+1)
            }
        }catch{$ui.Error=$_.Exception.GetBaseException().Message;$status.Text=$ui.Error}
        finally{$timer.Start()}
    })
    $create.Add_Click({Invoke-WorkspaceChoice $true})
    $timer=[Windows.Forms.Timer]::new()
    $timer.Interval=1000
    $timer.Add_Tick({try{Refresh-WorkspaceList}catch{$status.Text=$_.Exception.GetBaseException().Message}})
    Refresh-WorkspaceList
    Initialize-WorkspaceDialogTheme $panel $PSScriptRoot
    if($CheckOnly){
        if($OnReady){& $OnReady $panel $list}
        return $initial
    }
    $panel.Add_Shown({$panel.Activate();$timer.Start()})
    [void]$panel.ShowDialog()
}catch{
    if($CheckOnly){throw}
    [void][Windows.Forms.MessageBox]::Show(('Windows workspace service unavailable. '+$_.Exception.GetBaseException().Message),'LiteStep Workspaces','OK','Information')
}finally{
    if($timer){$timer.Dispose()}
    if($panel){$panel.Dispose()}
    if($service){$service.Dispose()}
}
