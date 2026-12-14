function Initialize-LauncherFrame([string]$Root) {
 if(-not ('LiteStep.Slate.LauncherForm' -as [type])) {
  $references=@('System.Windows.Forms','System.Windows.Forms.Primitives','System.Drawing.Common','System.Drawing.Primitives','System.ComponentModel.Primitives')
  foreach($name in @('System.Private.Windows.GdiPlus','System.Private.Windows.Core')){if(Test-Path (Join-Path $PSHOME ($name+'.dll'))){$references+=$name}}
  Add-Type -Path (Join-Path $Root 'Launcher-Frame.cs') -ReferencedAssemblies $references
 }
 [LiteStep.Slate.LauncherForm]::Configure((Join-Path $Root 'SlateLauncherFrame.dll'))
}
