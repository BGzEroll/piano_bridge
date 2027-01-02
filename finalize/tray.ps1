$dir=$PWD.Path
$proc=Get-Process -Id ([int](Get-Content "$dir\own.txt"))
if($proc.Path -ne "$dir\PianoBridge.exe"){throw 'wrong process'}
Add-Type -Name Tr -Namespace PB -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("user32.dll")]public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr h);
[System.Runtime.InteropServices.DllImport("user32.dll")]public static extern bool SetCursorPos(int x,int y);
[System.Runtime.InteropServices.DllImport("user32.dll")]public static extern void mouse_event(uint flags,int x,int y,uint data,UIntPtr more);
[System.Runtime.InteropServices.DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
"@
[void][PB.Tr]::SetThreadDpiAwarenessContext(-4)
Add-Type -AssemblyName System.Windows.Forms
$before=[System.Windows.Forms.Cursor]::Position
Add-Type -AssemblyName UIAutomationClient
$root=[System.Windows.Automation.AutomationElement]::RootElement
$cond=[System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty,[int]$proc.Id)
$items=$root.FindAll([System.Windows.Automation.TreeScope]::Children,$cond)
foreach($item in $items){
 if($item.Current.ClassName -eq '#32768'){
   $opts=$item.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition)
   for($i=0;$i -lt $opts.Count;$i++){
    $ctrl=$opts.Item($i)

    if ($ctrl.Current.Name -eq '退出'){$rect=$ctrl.Current.BoundingRectangle
    $x=[int]($rect.Left+$rect.Width/2);$y=[int]($rect.Top+$rect.Height/2)
    [PB.Tr]::SetCursorPos($x,$y);Start-Sleep -Milliseconds 120
    $under=[System.Windows.Automation.AutomationElement]::FromPoint([System.Windows.Point]::new($x,$y))
    if ($under.Current.ProcessId -eq $proc.Id -and $under.Current.Name -eq '退出') {[PB.Tr]::mouse_event(2,0,0,0,[UIntPtr]::Zero);Start-Sleep -Milliseconds 50;[PB.Tr]::mouse_event(4,0,0,0,[UIntPtr]::Zero)}
    [System.Windows.Forms.Cursor]::Position=$before}
   }
 }
}
"tray_exit=$($proc.WaitForExit(2500))"|Tee-Object -Append data\gui.txt
