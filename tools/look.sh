#!/bin/bash
# tools/look.sh FILE:x,y,w,h:SCALE...: those pieces of runs' shots, under one another, in work/look.png
cd "$(dirname "$0")/.." || exit 1
export S="$*"
powershell -NoProfile -Command 'Add-Type -AssemblyName System.Drawing; $p=@($env:S.Split(" ") | % { $a=$_.Split(":"); $r=[int[]]$a[1].Split(","); [pscustomobject]@{f="$PWD\work\runs\"+$a[0];r=$r;z=[double]$a[2]} }); $w=($p | % {$_.r[2]*$_.z} | measure -Max).Maximum; $h=($p | % {$_.r[3]*$_.z+6} | measure -Sum).Sum; $o=[Drawing.Bitmap]::new([int]$w,[int]$h);$g=[Drawing.Graphics]::FromImage($o);$g.InterpolationMode="NearestNeighbor";$g.PixelOffsetMode="Half";$y=0; $p | % { $b=[Drawing.Bitmap]::new($_.f); $g.DrawImage($b,[Drawing.Rectangle]::new(0,$y,$_.r[2]*$_.z,$_.r[3]*$_.z),$_.r[0],$_.r[1],$_.r[2],$_.r[3],"Pixel"); $y+=$_.r[3]*$_.z+6; $b.Dispose() }; $o.Save("$PWD\work\look.png")'
