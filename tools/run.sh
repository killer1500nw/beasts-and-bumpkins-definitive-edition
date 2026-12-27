#!/bin/bash
# tools/run.sh NAME ARGS...: a headless run in work/runs/NAME (its own log, saves
# and shots; states shared in work/states), the shots joined into sheet.png.
cd "$(dirname "$0")/.." || exit 1
d=work/runs/$1; shift; mkdir -p "$d"; rm -f "$d"/*.bmp "$d"/sheet.png
a=(); for x in "$@"; do a+=("${x//SHOT/$d}"); done
"${EXE:-build/bumpkins.exe}" --headless --game game --music "${MUSIC:-music}" --saves "$d/saves" --states "${STATES:-work/states}" --skip-intro --watchdog ${WD:-55} "${a[@]}" > "$d/run.log" 2>&1
echo "$d exit $?"
export SHEET="$d"
powershell -NoProfile -Command 'Add-Type -AssemblyName System.Drawing; $f=@(Get-ChildItem "$env:SHEET\*.bmp" | Sort-Object Name); if($f){ $r=[math]::Ceiling($f.Count/3); $o=[Drawing.Bitmap]::new(1440,360*$r);$g=[Drawing.Graphics]::FromImage($o);$g.InterpolationMode="HighQualityBicubic"; $i=0; foreach($n in $f){$b=[Drawing.Bitmap]::new($n.FullName);$w=[int][math]::Min(480,360*$b.Width/$b.Height); $h=[int]($w*$b.Height/$b.Width); $g.DrawImage($b,($i%3)*480,[math]::Floor($i/3)*360,$w,$h);$b.Dispose();$i++}; $o.Save("$PWD\$env:SHEET\sheet.png") }'
