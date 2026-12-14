function Show-LiteStepAbout($Owner,[string]$RenderPath){
 $about=[LiteStep.Slate.LauncherForm]::new()
 $art=$null
 try{
  $about.Text='About LiteStep'
  $about.StartPosition='CenterParent';$about.FormBorderStyle='FixedDialog'
  $about.MinimizeBox=$false;$about.MaximizeBox=$false;$about.ShowInTaskbar=$false
  $about.SetContentSize(460,244)
  $about.BackColor=$Owner.BackColor;$about.ForeColor=$Owner.ForeColor;$about.Font=$Owner.Font
  $body=$about.Content
  $symbol=[LiteStep.Slate.LauncherForm]::LoadMark(80)
  if($symbol){
   try{$art=$symbol.ToBitmap()}finally{$symbol.Dispose()}
   $logo=[Windows.Forms.PictureBox]::new()
   $logo.SetBounds(22,18,80,80);$logo.Image=$art;$logo.SizeMode='Zoom';$logo.TabStop=$false
   $body.Controls.Add($logo)
  }
  $name=[Windows.Forms.Label]::new()
  $name.SetBounds(118,18,315,45);$name.Text='LiteStep'
  $name.Font=[Drawing.Font]::new('Segoe UI',23,[Drawing.FontStyle]::Bold)
  $body.Controls.Add($name)
  $platform=[Windows.Forms.Label]::new()
  $platform.SetBounds(120,65,310,30);$platform.Text='Windows 11 x64'
  $platform.ForeColor=[Drawing.Color]::FromArgb(196,225,244)
  $body.Controls.Add($platform)
  $description=[Windows.Forms.Label]::new()
  $description.SetBounds(26,110,410,64)
  $description.Text='A modular desktop shell for Windows 11. Customize the taskbar, menu and window frames from the launcher.'
  $body.Controls.Add($description)
  $format=[Windows.Forms.Label]::new()
  $format.SetBounds(26,192,240,30);$format.Text='Desktop theme format v1'
  $format.ForeColor=[Drawing.Color]::FromArgb(232,186,112)
  $body.Controls.Add($format)
  $close=[Windows.Forms.Button]::new()
  $close.SetBounds(310,184,124,38);$close.Text='Close';$close.FlatStyle='Flat'
  $close.BackColor=[Drawing.Color]::FromArgb(44,56,71);$close.Tag=$close.BackColor
  $close.DialogResult='OK';$about.AcceptButton=$close;$about.CancelButton=$close
  $body.Controls.Add($close)
  Initialize-LauncherAccessibility $body
  if($RenderPath){
   $about.CreateControl();$null=$about.Handle;$null=$body.Handle
   foreach($item in $body.Controls){$null=$item.Handle}
   $about.PerformLayout()
   $bitmap=[Drawing.Bitmap]::new($about.Width,$about.Height)
   try{
    $about.DrawToBitmap($bitmap,[Drawing.Rectangle]::new(0,0,$about.Width,$about.Height))
    $bitmap.Save((Join-Path $RenderPath 'About.png'),[Drawing.Imaging.ImageFormat]::Png)
   }finally{$bitmap.Dispose()}
  }else{[void]$about.ShowDialog($Owner)}
 }finally{$about.Dispose();if($art){$art.Dispose()}}
}

function Show-LiteStepLauncher([string]$Root,[switch]$AutoStart,[string]$RenderPath,[switch]$FramePreview,[scriptblock]$InspectLayout=$null){
 . (Join-Path $PSScriptRoot 'Launcher-Accessibility.ps1')
 . (Join-Path $PSScriptRoot 'Launcher-Readiness-UI.ps1')
 if($FramePreview -and $AutoStart){throw 'Frame preview cannot start the desktop.'}
 $prefs=Read-LauncherPreferences $Root
 if(Test-SuiteFirstRunNeeded $Root){$prefs.Mode='Preview'}
 . "$Root/Launcher-Frame.ps1";Initialize-LauncherFrame $Root
 $form=[LiteStep.Slate.LauncherForm]::new();$form.Text=if($FramePreview){'LiteStep — launcher frame preview'}else{'LiteStep'};$form.StartPosition='CenterScreen';$form.FormBorderStyle='FixedDialog';$form.MaximizeBox=$false
 $form.SetContentSize(680,550);$surface=$form.Content
 $form.BackColor=[Drawing.Color]::FromArgb(32,40,51);$form.ForeColor=[Drawing.Color]::FromArgb(241,245,250);$form.Font=[Drawing.Font]::new('Segoe UI',10)
 function Label($parent,$text,$x,$y,$w,$h){$c=[Windows.Forms.Label]::new();$c.Text=$text;$c.SetBounds($x,$y,$w,$h);$parent.Controls.Add($c);return $c}
 function Button($parent,$text,$x,$y,$w,[scriptblock]$action){$c=[Windows.Forms.Button]::new();$c.Text=$text;$c.SetBounds($x,$y,$w,40);$c.FlatStyle='Flat';$c.BackColor=[Drawing.Color]::FromArgb(44,56,71);$c.Tag=$c.BackColor;$c.ForeColor=$form.ForeColor;$c.Add_EnabledChanged({param($sender,$eventArgs) $sender.BackColor=if($sender.Enabled){[Drawing.Color]$sender.Tag}else{[Drawing.Color]::FromArgb(170,180,193)}});$c.Add_Click($action);$parent.Controls.Add($c);return $c}
 function Problem($error){$help=Get-LauncherErrorHelp ([string]$error);$notice.Text=$help.Summary;[void][Windows.Forms.MessageBox]::Show($form,($help.Summary+"`r`n`r`n"+$help.NextStep+"`r`n`r`nDetails: "+$help.Details),'LiteStep',[Windows.Forms.MessageBoxButtons]::OK,[Windows.Forms.MessageBoxIcon]::Error)}
 function Busy([bool]$value){$tabs.Enabled=-not $value;$form.UseWaitCursor=$value;if($value){$timer.Stop();[Windows.Forms.Application]::DoEvents()}else{$timer.Start()}}
 $title=Label $surface 'Your LiteStep desktop' 24 18 455 40;$title.Font=[Drawing.Font]::new('Segoe UI',18,[Drawing.FontStyle]::Bold)
 $null=Button $surface 'About LiteStep' 498 18 158 {Show-LiteStepAbout $form}
 $status=Label $surface 'Checking desktop status...' 24 65 625 36
 $tabs=[Windows.Forms.TabControl]::new();$tabs.SetBounds(24,109,632,360);$surface.Controls.Add($tabs)
 $pages=@{};foreach($name in @('Desktop','Settings','Modules','Updates','Support')){$page=[Windows.Forms.TabPage]::new($name);$page.BackColor=$form.BackColor;$page.ForeColor=$form.ForeColor;$pages[$name]=$page;[void]$tabs.TabPages.Add($page)}
 $notice=Label $surface '' 24 480 632 36;$notice.AccessibleName='Last action status'
 $null=Label $surface 'Emergency return to Windows: Ctrl+Alt+Shift+F12' 24 521 632 24
 $desktop=$pages.Desktop;$null=Label $desktop 'Start in' 20 23 115 25
 $realMode=[Windows.Forms.RadioButton]::new();$realMode.Text='Full desktop';$realMode.SetBounds(144,18,190,30);$realMode.Checked=$prefs.Mode -eq 'Real';$desktop.Controls.Add($realMode)
 $previewMode=[Windows.Forms.RadioButton]::new();$previewMode.Text='Preview with Explorer';$previewMode.SetBounds(350,18,244,30);$previewMode.Checked=$prefs.Mode -eq 'Preview';$desktop.Controls.Add($previewMode)
 function SelectedMode {if($previewMode.Checked){'Preview'}else{'Real'}}
 $start=Button $desktop 'Start desktop' 20 70 280 {Busy $true;try{Invoke-LauncherDesktop $Root (SelectedMode);$notice.Text='LiteStep is ready.'}catch{Problem $_.Exception.Message}finally{Busy $false}}
 $updateStartLabel={ $start.Text=if($previewMode.Checked){'Start desktop preview'}else{'Start desktop'} }
 $realMode.Add_CheckedChanged($updateStartLabel);$previewMode.Add_CheckedChanged($updateStartLabel);& $updateStartLabel
 $start.BackColor=[Drawing.Color]::FromArgb(41,77,112);$start.Tag=$start.BackColor
 $stop=Button $desktop 'Return to Windows' 314 70 280 {Busy $true;try{Invoke-DesktopSession Stop $Root;$notice.Text='Windows desktop restored.'}catch{Problem $_.Exception.Message}finally{Busy $false}}
 $null=Label $desktop 'Full desktop replaces Explorer for this session. Preview keeps it running.' 20 126 574 44
 $signin=[Windows.Forms.CheckBox]::new();$signin.Text='Start the selected mode when I sign in';$signin.SetBounds(20,185,570,30);$signin.Checked=$prefs.StartAtSignIn;$desktop.Controls.Add($signin)
 $null=Label $desktop 'Hold Shift at sign-in to skip. Closing this launcher keeps LiteStep running.' 20 222 574 40
 $null=Button $desktop 'Save startup choice' 20 273 280 {try{Save-LauncherPreferences $Root (SelectedMode) $signin.Checked;$notice.Text='Startup choice saved.'}catch{Problem $_.Exception.Message}}
 function Readiness($mode){Busy $true;try{$changed=Show-LauncherReadiness $Root $mode $form;if($changed){$saved=Read-LauncherPreferences $Root;$realMode.Checked=$saved.Mode -eq 'Real';$previewMode.Checked=$saved.Mode -eq 'Preview';$signin.Checked=$saved.StartAtSignIn;$savedModules=Get-LauncherModules $Root;foreach($key in $checks.Keys){$checks[$key].Checked=$savedModules[$key]};$savedDecorations=Read-LauncherDecorationPreferences $Root;$decorationMode.SelectedItem=$savedDecorations.Mode;$decorateNotepad.Checked=$savedDecorations.Notepad;$decorateExplorer.Checked=$savedDecorations.Explorer;$notice.Text='Saved choices refreshed. No desktop was started.'}}catch{Problem $_.Exception.Message}finally{Busy $false}}
 $null=Button $desktop 'Setup choices…' 314 273 280 {Readiness 'Setup'}
 $settings=$pages.Settings;$null=Label $settings 'LiteStep appearance and desktop layout' 20 20 574 30
 $null=Button $settings 'Preview / edit theme' 20 60 280 {Busy $true;try{. "$Root/Theme-Author-UI.ps1";$selected=if(Test-Path "$Root/selected-skin.txt"){[IO.File]::ReadAllText("$Root/selected-skin.txt").Trim()}else{'slate (v1)'};$null=Show-ThemeAuthor $Root $selected $form}catch{Problem $_.Exception.Message}finally{Busy $false}}
 $null=Button $settings 'Workspaces' 314 60 280 {Start-Process (Get-Command pwsh.exe).Source -ArgumentList ('-NoProfile -STA -File "'+$Root+'/Open-NativeWorkspaces.ps1"') -WindowStyle Hidden}
 $null=Label $settings 'Windows settings open in the Windows Settings app.' 20 125 574 30
 $null=Button $settings 'Windows Settings' 20 165 280 {Start-Process "$Root/desktop-menu-preview/native-shell-helper.exe" -ArgumentList '--settings' -WindowStyle Hidden}
 $null=Button $settings 'Background' 314 165 280 {Start-Process "$Root/desktop-menu-preview/native-shell-helper.exe" -ArgumentList '--settings-background' -WindowStyle Hidden}
 $null=Button $settings 'Sound' 20 219 280 {Start-Process "$Root/desktop-menu-preview/native-shell-helper.exe" -ArgumentList '--dock sound' -WindowStyle Hidden}
 $null=Button $settings 'Network' 314 219 280 {Start-Process "$Root/desktop-menu-preview/native-shell-helper.exe" -ArgumentList '--dock network' -WindowStyle Hidden}
 $null=Button $settings 'Settings backup / restore…' 20 273 280 {Readiness 'Backup'}
 $null=Button $settings 'Check theme portability…' 314 273 280 {Readiness 'Theme'}
 $modules=$pages.Modules;$choices=Get-LauncherModules $Root;$checks=@{}
 $labels=[ordered]@{Dock='Obsidian SLATE dock (Rainmeter)';GlassMetrics='GlassMetrics system monitor';DesktopIcons='Desktop icons';MediaControls='Applications media controls'}
 $index=0;foreach($key in $labels.Keys){$check=[Windows.Forms.CheckBox]::new();$check.Text=$labels[$key];$check.Checked=$choices[$key];$check.SetBounds((20+294*($index%2)),(8+34*[Math]::Floor($index/2)),280,32);$modules.Controls.Add($check);$checks[$key]=$check;$index++}
 $null=Button $modules 'Apply module choices' 20 82 280 {
  Busy $true;$path=Join-Path $Root 'module-preferences.json';$before=if(Test-Path $path){[IO.File]::ReadAllText($path)}else{$null};$saved=$false
  try{$state=Get-DesktopSession $Root;$resume=if(Test-TraySessionActive $Root){'Real'}elseif($state.Ready){'Preview'}else{''};$values=@{};foreach($key in $checks.Keys){$values[$key]=$checks[$key].Checked};Save-LauncherModules $Root $values;$saved=$true;Start-SlateDock $Root;if($resume){Invoke-LauncherDesktop $Root $resume};$notice.Text='Module choices applied.'}
  catch{$problem=$_.Exception.Message;if($saved){if($null -eq $before){Remove-Item -LiteralPath $path}else{[IO.File]::WriteAllText($path,$before)};try{Start-SlateDock $Root;if($resume){Invoke-LauncherDesktop $Root $resume}}catch{$problem+=' Recovery: '+$_.Exception.Message}};Problem $problem}finally{Busy $false}
 }
 $null=Button $modules 'Install / update dock' 314 82 280 {try{Install-SlateDock $Root}catch{Problem $_.Exception.Message}}
 $null=Label $modules 'Window decorations' 20 143 160 28
 $decorationMode=[Windows.Forms.ComboBox]::new();$decorationMode.DropDownStyle='DropDownList';$decorationMode.BackColor=[Drawing.SystemColors]::Window;$decorationMode.ForeColor=[Drawing.SystemColors]::WindowText;$decorationMode.SetBounds(185,138,135,32);$decorationMode.Items.AddRange(@('Off','SLATE','EMBER','AERO'));$modules.Controls.Add($decorationMode)
 $decorateNotepad=[Windows.Forms.CheckBox]::new();$decorateNotepad.Text='Notepad';$decorateNotepad.SetBounds(342,138,116,32);$modules.Controls.Add($decorateNotepad)
 $decorateExplorer=[Windows.Forms.CheckBox]::new();$decorateExplorer.Text='Explorer';$decorateExplorer.SetBounds(474,138,120,32);$modules.Controls.Add($decorateExplorer)
 try{$decorationPrefs=Read-LauncherDecorationPreferences $Root}catch{$decorationPrefs=@{Mode='Off';Notepad=$true;Explorer=$true};$notice.Text=$_.Exception.Message}
 $decorationMode.SelectedItem=$decorationPrefs.Mode;$decorateNotepad.Checked=$decorationPrefs.Notepad;$decorateExplorer.Checked=$decorationPrefs.Explorer
 $decorationMode.Add_SelectedIndexChanged({$on=$decorationMode.SelectedItem -ne 'Off';$decorateNotepad.Enabled=$on;$decorateExplorer.Enabled=$on})
 $decorateNotepad.Enabled=$decorateExplorer.Enabled=($decorationMode.SelectedItem -ne 'Off')
 $null=Label $modules 'Decorations run in the background. Use Debug decorations to open the controls and troubleshoot a window.' 20 183 574 48
 function SaveDecorationChoices {Save-LauncherDecorationPreferences $Root ([string]$decorationMode.SelectedItem) $decorateNotepad.Checked $decorateExplorer.Checked}
 $null=Button $modules 'Save decoration preferences' 20 241 280 {try{SaveDecorationChoices;$notice.Text='Saved. Restart affected app processes after changing designs or re-enabling decorations.'}catch{Problem $_.Exception.Message}}
 $null=Button $modules 'Debug decorations' 314 241 280 {try{SaveDecorationChoices;$command=Get-LauncherDecorationCommand $Root -Automatic;Start-Process @command -WindowStyle Normal;$notice.Text='Requested the automatic decorations debug panel.'}catch{Problem $_.Exception.Message}}
 $null=Button $modules 'Decoration status (read-only)' 20 285 280 {try{. "$Root/Decoration-Status-UI.ps1";Show-DecorationStatus $Root $form}catch{Problem $_.Exception.Message}}
 $null=Label $modules 'Status explains current windows; it does not apply decorations.' 314 287 280 42
 $updates=$pages.Updates;$updateStatus=Label $updates '' 20 20 574 70
 function RefreshUpdateStatus {
  $validPending=$false
  if(Test-Path "$Root/updates/in-progress.json"){$updateStatus.Text='An interrupted update needs recovery before starting LiteStep.'}
  elseif(Test-Path "$Root/updates/pending.json"){try{$pending=Get-SuitePending $Root;$updateStatus.Text='Ready to install: '+$pending.Release.id;$validPending=$true}catch{$updateStatus.Text='The staged update is invalid. Choose a release package again.'}}
  else{$updateStatus.Text='Choose a LiteStep release ZIP or an extracted release folder.'}
  $install.Enabled=$validPending;$rollback.Enabled=(Test-Path "$Root/updates/rollback.json") -and -not(Test-Path "$Root/updates/in-progress.json");$recover.Enabled=Test-Path "$Root/updates/in-progress.json"
 }
 $null=Button $updates 'Choose release ZIP...' 20 95 280 {$dialog=[Windows.Forms.OpenFileDialog]::new();$dialog.Filter='LiteStep release ZIP|*.zip';try{if($dialog.ShowDialog($form) -eq 'OK'){Busy $true;$id=Stage-SuiteArchive $Root $dialog.FileName;$notice.Text='Package checked: '+$id;RefreshUpdateStatus}}catch{Problem $_.Exception.Message}finally{$dialog.Dispose();Busy $false}}
 $null=Button $updates 'Choose release folder...' 314 95 280 {$dialog=[Windows.Forms.FolderBrowserDialog]::new();try{if($dialog.ShowDialog($form) -eq 'OK'){Busy $true;$id=Stage-SuiteUpdate $Root $dialog.SelectedPath;$notice.Text='Package checked: '+$id;RefreshUpdateStatus}}catch{Problem $_.Exception.Message}finally{$dialog.Dispose();Busy $false}}
 function BeginUpdate($action){try{Start-LauncherUpdateWorker $Root $action $PID;$form.Close()}catch{Problem $_.Exception.Message}}
 $install=Button $updates 'Install checked update' 20 150 280 {BeginUpdate 'Install'}
 $rollback=Button $updates 'Restore previous build' 314 150 280 {BeginUpdate 'Rollback'}
 $recover=Button $updates 'Recover interrupted update' 20 205 280 {BeginUpdate 'Recover'}
 $null=Label $updates 'Installation briefly restarts LiteStep. Settings are preserved and changed files are backed up for rollback.' 20 267 574 48
 $support=$pages.Support;$null=Label $support 'Export a local ZIP with a readable event timeline and recent logs.' 20 20 574 32
 $null=Label $support 'Nothing is uploaded. Recent-app and Run history, screenshots and personal documents are excluded. Review the ZIP before sharing.' 20 62 574 62
 $null=Button $support 'Export diagnostics...' 20 143 280 {
  $dialog=[Windows.Forms.SaveFileDialog]::new();$dialog.Filter='Diagnostics ZIP|*.zip';$dialog.FileName='LiteStep-diagnostics-'+(Get-Date -Format yyyyMMdd-HHmmss)+'.zip'
  try{if($dialog.ShowDialog($form) -eq 'OK'){if(Test-Path $dialog.FileName){throw 'Choose a new filename to keep the existing report.'};$null=Export-LauncherDiagnostics $Root $dialog.FileName;$notice.Text='Diagnostics saved to '+$dialog.FileName}}catch{Problem $_.Exception.Message}finally{$dialog.Dispose()}
 }
 $null=Button $support 'Advanced controls' 20 219 280 {Start-Process (Get-Command pwsh.exe).Source -ArgumentList ('-NoProfile -STA -File "'+$Root+'/LiteStep-Test.ps1"') -WindowStyle Hidden}
 $null=Button $support 'Stability report…' 314 143 280 {Readiness 'Stability'}
 $null=Button $support 'Release checklist…' 314 219 280 {Readiness 'Release'}
 $null=Label $support 'Reports are read-only. Advanced controls contain older preview tools.' 20 270 $(if($FramePreview){280}else{574}) 42
 $timer=[Windows.Forms.Timer]::new();$timer.Interval=2000
 $timer.Add_Tick({try{$state=Get-DesktopSession $Root;$real=Test-TraySessionActive $Root;$blocked=Test-Path "$Root/updates/in-progress.json"
  $status.Text=if($real -and $state.Ready){'Full LiteStep desktop is running.'}elseif($state.Stopped){'Windows desktop is active.'}elseif($state.Ready){'LiteStep preview is running alongside Explorer.'}else{'Desktop transition in progress...'}
  if(Test-Path "$Root/settings-restore-journal.json"){$blocked=$true;$status.Text='Settings recovery needed: open Settings backup / restore.'}
  $start.Enabled=-not $FramePreview -and ($state.Stopped -or $state.Ready) -and -not $blocked;$stop.Enabled=-not $FramePreview -and -not $state.Stopped
 }catch{$status.Text='Status unavailable. Use Return to Windows if needed.'}})
 RefreshUpdateStatus
 if($FramePreview){
  function DisablePreviewActions($control){foreach($child in $control.Controls){if($child -is [Windows.Forms.Button]){$child.Enabled=$false};DisablePreviewActions $child}}
  DisablePreviewActions $surface;$signin.Enabled=$false
  $notice.Text='Launcher layout preview. Desktop, settings and update actions are disabled.'
  $null=Button $support 'Test owned dialog' 314 273 280 {[void][Windows.Forms.MessageBox]::Show($form,'This dialog belongs to the launcher. Closing it returns to the launcher.','LiteStep frame test',[Windows.Forms.MessageBoxButtons]::OK,[Windows.Forms.MessageBoxIcon]::Information)}
 }
 $decorationMode.AccessibleName='Window decoration design';$decorationMode.AccessibleDescription='Off leaves windows native. SLATE, EMBER and AERO use the optional decoration module.'
 $tabs.AccessibleName='Launcher sections';$status.AccessibleName='Desktop status'
 Initialize-LauncherAccessibility $surface
 # No default AcceptButton: Enter must not start a desktop from another tab.
 if($InspectLayout){& $InspectLayout $form}
 $form.Add_Shown({
  if(-not $FramePreview){[void][LiteStepLauncherWindow]::SetProp($form.Handle,'LiteStep.MainLauncher.1',[IntPtr]1)};[void][LiteStepLauncherWindow]::ShowWindow($form.Handle,4)
  if($form.FrameError){$notice.Text=$form.FrameError}
  if($AutoStart){try{$shift=([Windows.Forms.Control]::ModifierKeys -band [Windows.Forms.Keys]::Shift) -ne 0;if(Test-LauncherAutoStart $Root $shift){Busy $true;Invoke-LauncherDesktop $Root $prefs.Mode;$form.Close();return}else{$notice.Text='Automatic start skipped. You can start LiteStep manually.'}}catch{Problem $_.Exception.Message}finally{Busy $false}}
  $result="$Root/updates/result.json";if(Test-Path $result){try{$r=[IO.File]::ReadAllText($result)|ConvertFrom-Json;if(-not $r.success){$notice.Text=$r.message}else{$notice.Text='Last update operation completed successfully.'}}catch{}}
  $timer.Start()
 })
 if($RenderPath){
  [void][IO.Directory]::CreateDirectory($RenderPath);$form.CreateControl();$status.Text=if($FramePreview){'Launcher preview — the running desktop is unchanged.'}else{'Desktop status appears here.'}
  function CreateHandles($control){$null=$control.Handle;foreach($child in $control.Controls){CreateHandles $child}}
  CreateHandles $form
  if($decorationMode.SelectedItem -cne $decorationPrefs.Mode){throw 'Decoration mode did not restore into the launcher selector'}
  if(-not $form.FrameAttached){throw ('Launcher frame did not attach: '+$form.FrameError)}
  if($FramePreview){
   function AssertPreviewActions($control){foreach($child in $control.Controls){if($child -is [Windows.Forms.Button] -and $child.Text -ne 'Test owned dialog' -and $child.Enabled){throw ('Unsafe enabled preview action: '+$child.Text)};AssertPreviewActions $child}}
   AssertPreviewActions $surface
  }
  Show-LiteStepAbout $form $RenderPath
  foreach($page in $tabs.TabPages){$tabs.SelectedTab=$page;$page.CreateControl();$form.PerformLayout();$image=[Drawing.Bitmap]::new($form.Width,$form.Height);try{$form.DrawToBitmap($image,[Drawing.Rectangle]::new(0,0,$form.Width,$form.Height));$image.Save((Join-Path $RenderPath ($page.Text+'.png')),[Drawing.Imaging.ImageFormat]::Png)}finally{$image.Dispose()}}
 }else{[void]$form.ShowDialog()}
 $timer.Stop();$timer.Dispose();$form.Dispose()
}
