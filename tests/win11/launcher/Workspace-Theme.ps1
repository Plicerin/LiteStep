# Workspaces uses the compiled Run palette shared by the native SLATE dialogs.
. (Join-Path $PSScriptRoot 'Taskbar-Controls.ps1')

function Get-WorkspaceDialogPalette([string]$Config){
    $text=if([IO.File]::Exists($Config)){[IO.File]::ReadAllText($Config)}else{''}
    $defaults=[ordered]@{
        RunColor='202833';RunTextColor='F1F5FA';RunInputColor='171C24'
        RunButtonColor='222A36';RunHoverColor='354D68';RunAccentColor='294D70'
    }
    $palette=@{}
    foreach($key in $defaults.Keys){
        $raw=Get-TaskbarRCValue $text $key ''
        $rgb=if($raw -match '^(?:#|0x)FF([a-f0-9]{6})$'){$Matches[1]}else{$defaults[$key]}
        $palette[$key]=[Drawing.ColorTranslator]::FromHtml('#'+$rgb)
    }
    $palette.Family=(Get-TaskbarRCValue $text 'RunFont' '"Segoe UI"').Trim('"')
    $size=13
    if(![int]::TryParse((Get-TaskbarRCValue $text 'RunFontSize' '13'),[ref]$size)){$size=13}
    $palette.Size=[Math]::Clamp($size,11,16)
    $palette.Weight=Get-TaskbarRCValue $text 'RunFontWeight' '400'
    return $palette
}

function Set-WorkspaceDialogCaption($Dialog){
    if(!('LiteStepWorkspaceCaption' -as [type])){
        Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class LiteStepWorkspaceCaption {
    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr window,int attribute,ref int value,int size);
    public static void Apply(IntPtr window,int background,int text,int border,bool dark){
        int mode=dark?1:0;
        DwmSetWindowAttribute(window,20,ref mode,4);
        DwmSetWindowAttribute(window,35,ref background,4);
        DwmSetWindowAttribute(window,36,ref text,4);
        DwmSetWindowAttribute(window,34,ref border,4);
    }
}
'@
    }
    $state=$Dialog.Tag
    if($state.HighContrast){
        [LiteStepWorkspaceCaption]::Apply($Dialog.Handle,-1,-1,-1,$false)
    }else{
        $p=$state.Palette
        $bg=$p.RunColor
        [LiteStepWorkspaceCaption]::Apply($Dialog.Handle,[Drawing.ColorTranslator]::ToWin32($bg),
            [Drawing.ColorTranslator]::ToWin32($p.RunTextColor),[Drawing.ColorTranslator]::ToWin32($p.RunButtonColor),
            ([int]$bg.R+[int]$bg.G+[int]$bg.B -lt 384))
    }
}

function Set-WorkspaceControlTheme($Parent,$Form,$Palette,[bool]$SystemColors){
    foreach($control in $Parent.Controls){
        if($control -is [Windows.Forms.Button]){
            if($SystemColors){
                $control.FlatStyle='System'
                $control.UseVisualStyleBackColor=$true
                $control.ForeColor=[Drawing.SystemColors]::ControlText
            }else{
                $control.FlatStyle='Flat'
                $control.UseVisualStyleBackColor=$false
                $control.BackColor=if($control -eq $Form.AcceptButton){$Palette.RunAccentColor}else{$Palette.RunButtonColor}
                $control.ForeColor=$Palette.RunTextColor
                $control.FlatAppearance.BorderColor=$Palette.RunHoverColor
                $control.FlatAppearance.MouseOverBackColor=$Palette.RunHoverColor
                $control.FlatAppearance.MouseDownBackColor=$Palette.RunAccentColor
            }
        }elseif($control -is [Windows.Forms.ListBox] -or $control -is [Windows.Forms.TextBox]){
            $control.BackColor=if($SystemColors){[Drawing.SystemColors]::Window}else{$Palette.RunInputColor}
            $control.ForeColor=if($SystemColors){[Drawing.SystemColors]::WindowText}else{$Palette.RunTextColor}
            $control.BorderStyle='FixedSingle'
            if($control -is [Windows.Forms.ListBox]){
                if(!$control.Tag){
                    $control.Add_DrawItem({param($sender,$e)
                        if($e.Index -lt 0 -or $e.Index -ge $sender.Items.Count){return}
                        $colors=$sender.Tag
                        $selected=($e.State -band [Windows.Forms.DrawItemState]::Selected) -ne 0
                        $bg=if($selected){$colors.RunHoverColor}else{$colors.RunInputColor}
                        $brush=[Drawing.SolidBrush]::new($bg)
                        try{$e.Graphics.FillRectangle($brush,$e.Bounds)}finally{$brush.Dispose()}
                        $bounds=$e.Bounds
                        $padding=[int][Math]::Round(8*$sender.DeviceDpi/96.0)
                        $bounds.Inflate(-$padding,0)
                        $flags=[Windows.Forms.TextFormatFlags]'Left, VerticalCenter, EndEllipsis, SingleLine, NoPrefix'
                        [Windows.Forms.TextRenderer]::DrawText($e.Graphics,[string]$sender.Items[$e.Index],$sender.Font,$bounds,$colors.RunTextColor,$flags)
                        $e.DrawFocusRectangle()
                    })
                }
                $control.Tag=$Palette
                $control.DrawMode=if($SystemColors){'Normal'}else{'OwnerDrawFixed'}
                $control.ItemHeight=[Math]::Max($control.Font.Height+4,[int][Math]::Round(28*$control.DeviceDpi/96.0))
                $control.Invalidate()
            }
        }else{
            $control.BackColor=$Form.BackColor
            $control.ForeColor=$Form.ForeColor
        }
        if($control.HasChildren){Set-WorkspaceControlTheme $control $Form $Palette $SystemColors}
    }
}

function Update-WorkspaceDialogTheme($Dialog){
    $state=$Dialog.Tag
    $modules=Join-Path $state.Root 'desktop-menu-preview'
    $real=(Get-Command Test-TraySessionActive -ErrorAction SilentlyContinue) -and (Test-TraySessionActive $state.Root)
    $config=Join-Path $modules $(if($real){'tray-session.rc'}else{'step.rc'})
    $hc=[Windows.Forms.SystemInformation]::HighContrast
    $signature=$config+'|'+[IO.File]::GetLastWriteTimeUtc($config).Ticks+'|'+$hc+'|'+$Dialog.DeviceDpi
    if($state.Signature -eq $signature){return}
    $p=Get-WorkspaceDialogPalette $config
    $oldFont=$state.Font
    $style=if($p.Weight -in @('600','700')){[Drawing.FontStyle]::Bold}else{[Drawing.FontStyle]::Regular}
    $font=if($hc){[Drawing.SystemFonts]::MessageBoxFont.Clone()}else{
        [Drawing.Font]::new($p.Family,[single]($p.Size*72/96),$style,[Drawing.GraphicsUnit]::Point)
    }
    $state.Palette=$p
    $state.HighContrast=$hc
    $state.Font=$font
    $Dialog.SuspendLayout()
    try{
        $Dialog.Font=$font
        $Dialog.BackColor=if($hc){[Drawing.SystemColors]::Control}else{$p.RunColor}
        $Dialog.ForeColor=if($hc){[Drawing.SystemColors]::ControlText}else{$p.RunTextColor}
        Set-WorkspaceControlTheme $Dialog $Dialog $p $hc
        Set-WorkspaceDialogCaption $Dialog
        $state.Signature=$signature
    }finally{$Dialog.ResumeLayout($true);if($oldFont){$oldFont.Dispose()}}
}

function Initialize-WorkspaceDialogTheme($Dialog,[string]$Root){
    $themeTimer=[Windows.Forms.Timer]::new()
    $themeTimer.Interval=1500
    $Dialog.ShowIcon=$false
    $Dialog.Tag=@{Root=$Root;Timer=$themeTimer;Font=$null;Palette=$null;Signature='';HighContrast=$false}
    $themeTimer.Tag=$Dialog
    $themeTimer.Add_Tick({param($sender,$eventArgs)
        try{Update-WorkspaceDialogTheme $sender.Tag}catch [IO.IOException]{} # retry an in-progress config write
    })
    $Dialog.Add_Disposed({param($sender,$eventArgs)
        $state=$sender.Tag
        $state.Timer.Dispose()
        if($state.Font){$state.Font.Dispose()}
    })
    Update-WorkspaceDialogTheme $Dialog
    $Dialog.Add_Shown({param($sender,$eventArgs) $sender.Tag.Timer.Start()})
}
