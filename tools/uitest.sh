#!/bin/zsh
# uitest.sh steps.ps1 : runs the steps on the PC's desktop, brings the pictures back
S=${0:a:h}; O="-o BatchMode=yes"; scp -q -o BatchMode=yes $S/uitest.ps1 pc:K:/bloodsekai/build/ui.ps1; scp -q -o BatchMode=yes $1 pc:K:/bloodsekai/build/steps.ps1
ssh -o BatchMode=yes pc 'del /q K:\bloodsekai\build\end.txt 2>nul & schtasks /create /tn BloodsekaiTry /sc once /st 00:00 /it /f /tr "powershell -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File K:\bloodsekai\build\ui.ps1" >nul 2>&1 & schtasks /run /tn BloodsekaiTry >nul'
for i in {1..40}; do sleep 1; r=$(ssh -o BatchMode=yes pc 'type K:\bloodsekai\build\end.txt 2>nul'); [[ "$r" == *clos* ]] && break; done
echo "$r"; ssh -o BatchMode=yes pc 'schtasks /delete /tn BloodsekaiTry /f >nul & type K:\bloodsekai\build\look.log' | uniq -c | tail -${2:-25}; P=$S/../build/pics; rm -rf $P; mkdir -p $P; scp -q -o BatchMode=yes 'pc:K:/bloodsekai/build/*.png' $P/; ls $P
