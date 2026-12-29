# usage: powershell -File reader_windows.ps1 PROGRAM
# Uses the window of tests/projects/ui-access as a screen reader of Windows does, through UI Automation.
param([Parameter(Mandatory)][string]$Program)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$Automation = [System.Windows.Automation.AutomationElement]
$Kind = [System.Windows.Automation.ControlType]
$Inside = [System.Windows.Automation.TreeScope]::Descendants

function Assert($Condition, [string]$Words) {
    if (-not $Condition) { throw "this is not so: $Words" }
}

function Wait([string]$What, [scriptblock]$Done) {
    for ($turn = 0; $turn -lt 400; $turn++) {
        $found = & $Done
        if ($found) { return $found }
        if ($running.HasExited) { throw "the program ended while the test waited: $What" }
        Start-Sleep -Milliseconds 25
    }
    throw "the test waited too long: $What"
}

function Find([string]$Name, $Control) {
    $wanted = [System.Windows.Automation.PropertyCondition]::new($Automation::NameProperty, $Name)
    if ($Control) {
        $control = [System.Windows.Automation.PropertyCondition]::new($Automation::ControlTypeProperty, $Control)
        $wanted = [System.Windows.Automation.AndCondition]::new($wanted, $control)
    }
    $window.FindFirst($Inside, $wanted)
}

function Pattern($Element, [string]$Name) {
    $Element.GetCurrentPattern(("System.Windows.Automation.$Name" -as [type])::Pattern)
}

function Did([string]$Words) {
    $null = Wait "the program says $Words" { Find "Last: $Words" }
}

$running = Start-Process -FilePath $Program -PassThru
try {
    $window = Wait 'the window is there' {
        $running.Refresh()
        if ($running.MainWindowHandle -ne 0) { $Automation::FromHandle($running.MainWindowHandle) }
    }
    $buy = Wait 'its components are there' { Find 'Buy' }
    $roles = [ordered]@{ Buy = 'Button'; Gift = 'Button'; Fast = 'CheckBox'; Share = 'Slider'; Middle = 'RadioButton'
        Days = 'TabItem'; More = 'Button'; Done = 'ProgressBar'; Name = 'Edit' }
    foreach ($name in $roles.Keys) {
        $found = (Find $name).Current.ControlType.ProgrammaticName
        Assert ($found -eq "ControlType.$($roles[$name])") "$name is a $($roles[$name]) and not a $found"
    }

    (Pattern $buy InvokePattern).Invoke()
    Did 'bought'
    (Pattern (Find 'Gift') TogglePattern).Toggle()
    Did 'gift true'
    Assert ((Pattern (Find 'Gift') TogglePattern).Current.ToggleState -eq 'On') 'the switch is on'
    (Pattern (Find 'Large') SelectionItemPattern).Select()
    Did 'size 2'
    Assert ((Pattern (Find 'Large') SelectionItemPattern).Current.IsSelected) 'the last size is chosen'
    Assert (-not (Pattern (Find 'Middle') SelectionItemPattern).Current.IsSelected) 'the other is not'
    $share = Pattern (Find 'Share') RangeValuePattern
    Assert ($share.Current.Minimum -eq 0 -and $share.Current.Maximum -eq 100 -and $share.Current.Value -eq 50) 'the slider is at 50 of 100'
    $share.SetValue(70)
    Did 'share 70'

    # The text of a field, its caret and its words.
    $field = Find 'Name' $Kind::Edit
    $field.SetFocus()
    $null = Wait 'the field has the keyboard' { (Find 'Name' $Kind::Edit).Current.HasKeyboardFocus }
    $value = 'Ada Lovelac' + [char]0xE8
    (Pattern $field ValuePattern).SetValue($value)
    $null = Wait 'the field has the text' { (Pattern $field ValuePattern).Current.Value -eq $value }
    Did "name $value"
    $unit = [System.Windows.Automation.Text.TextUnit]
    $start = [System.Windows.Automation.Text.TextPatternRangeEndpoint]::Start
    $end = [System.Windows.Automation.Text.TextPatternRangeEndpoint]::End
    $text = (Pattern $field TextPattern).DocumentRange
    Assert ($text.GetText(-1) -eq $value) 'the text is that of the field'
    $word = $text.Clone()
    $word.MoveEndpointByRange($end, $word, $start)
    Assert ($word.Move($unit::Character, 5) -eq 5) 'there are five letters to go over'
    $word.ExpandToEnclosingUnit($unit::Word)
    Assert ($word.GetText(-1) -eq $value.Substring(4)) 'the word at the caret is the second'
    $word.Select()
    $null = Wait 'the word is chosen' { (Pattern $field TextPattern).GetSelection()[0].GetText(-1) -eq $value.Substring(4) }
    $lines = (Pattern (Find 'Note' $Kind::Edit) TextPattern).DocumentRange
    $lines.ExpandToEnclosingUnit($unit::Line)
    Assert ($lines.GetText(-1).Trim() -eq 'one two') 'the first line ends where the text goes to the next'

    # What comes and goes, and where the keyboard is.
    (Pattern (Find 'Sales' $Kind::TabItem) SelectionItemPattern).Select()
    Did 'page 1'

    # A list, a table and a tree tell where a row is among all, and only those in sight are there.
    (Pattern (Find 'Files' $Kind::TabItem) SelectionItemPattern).Select()
    Did 'page 2'
    Assert (Find 'Letters' $Kind::List) 'the list is a list'
    (Pattern (Find 'Letter 2' $Kind::ListItem) SelectionItemPattern).Select()
    Did 'letter 2'
    Assert ((Pattern (Find 'Letter 2') SelectionItemPattern).Current.IsSelected) 'the line is chosen'
    $grid = Pattern (Find 'Flights' $Kind::Table) TablePattern
    Assert ($grid.Current.RowCount -eq 1001 -and $grid.Current.ColumnCount -eq 2) 'the table counts all its rows'
    Assert ($grid.GetItem(3, 1).Current.Name -eq 'A2') 'a cell is at its place'
    Assert ($grid.Current.GetColumnHeaders()[1].Current.Name -eq 'Gate') 'a column has its head'
    $cell = Pattern (Find 'A1') TableItemPattern
    Assert ($cell.Current.Row -eq 2 -and $cell.Current.Column -eq 1) 'a cell knows its place'
    Assert ($cell.Current.GetColumnHeaderItems()[0].Current.Name -eq 'Gate') 'a cell knows its head'
    $branch = Pattern (Find 'Source' $Kind::TreeItem) ExpandCollapsePattern
    Assert ($branch.Current.ExpandCollapseState -eq 'Collapsed') 'the branch is closed'
    $branch.Expand()
    Did 'source'
    $null = Wait 'the branch opens' { Find 'Source one' $Kind::TreeItem }
    (Pattern (Find 'More' $Kind::Button) ExpandCollapsePattern).Expand()
    $null = Wait 'the menu opens' { Find 'Paste' }
    $null = Wait 'the menu has the keyboard' { (Find 'Copy').Current.HasKeyboardFocus }
    (Pattern (Find 'Paste') InvokePattern).Invoke()
    Did 'command 1'
    (Pattern (Find 'Ask') InvokePattern).Invoke()
    $null = Wait 'the dialog opens' { Find 'Are you sure?' $Kind::Window }
    Assert (-not (Find 'Buy')) 'what is under a dialog is out of reach'
    (Pattern (Find 'Yes') InvokePattern).Invoke()
    Did 'said yes'
    $place = (Find 'Buy').Current.BoundingRectangle
    $under = $Automation::FromPoint([System.Windows.Point]::new($place.X + 5, $place.Y + 5))
    Assert ($under.Current.Name -eq 'Buy') "the button is at its place, and not $($under.Current.Name)"
    Write-Output 'reader ok'
} finally {
    if (-not $running.HasExited) { $running.Kill() }
}
