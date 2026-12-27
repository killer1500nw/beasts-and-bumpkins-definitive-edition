#!/bin/bash
# tools/sheets.sh NAME...: those runs' sheets one under the other in work/runs/all.png
cd "$(dirname "$0")/.." || exit 1
export S="$*"
powershell -NoProfile -Command 'Add-Type -AssemblyName System.Drawing; $b=@($env:S.Split(" ") | % { [Drawing.Bitmap]::new("$PWD\work\runs\$_\sheet.png") }); $h=($b | measure Height -Sum).Sum; $o=[Drawing.Bitmap]::new(1440,$h);$g=[Drawing.Graphics]::FromImage($o);$y=0; $b | % { $g.DrawImage($_,0,$y,$_.Width,$_.Height); $y+=$_.Height; $_.Dispose() }; $o.Save("$PWD\work\runs\all.png")'
