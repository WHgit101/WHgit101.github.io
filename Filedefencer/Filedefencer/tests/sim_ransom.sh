#!/bin/sh
# 랜섬웨어 유사 행위 시뮬레이터: sim_ransom.sh <디렉토리> [파일수=20] [간격초=0.2]
# 파일마다 무작위 데이터로 덮어쓰고(암호화 흉내) 0.1초 뒤 .locked 로 이름을 바꾼다.
# 모든 파일을 처리한 뒤 각 디렉토리에 README_DECRYPT.txt 를 만든다. (a, b, c 순서)
dir="${1:?사용법: sim_ransom.sh <디렉토리> [파일수] [간격초]}"
count="${2:-20}"
gap="${3:-0.2}"
n=0
touched=""
for d in a b c; do
    for f in "$dir/$d"/*; do
        [ -f "$f" ] || continue
        case "$f" in *.locked|*README_DECRYPT.txt) continue ;; esac
        [ "$n" -ge "$count" ] && break 2
        head -c 20000 /dev/urandom > "$f"     # 덮어쓰기 + close  -> IN_CLOSE_WRITE
        sleep 0.1                              # 재현성을 위해 쓰기와 이름 변경 사이에 대기
        mv "$f" "$f.locked"                    # 이름 변경          -> IN_MOVED_FROM/TO
        n=$((n + 1))
        case " $touched " in *" $d "*) ;; *) touched="$touched $d" ;; esac
        sleep "$gap"
    done
done
for d in $touched; do
    echo "Your files are encrypted. Contact us to decrypt them." > "$dir/$d/README_DECRYPT.txt"
done
echo "sim_ransom: 파일 $n개 처리, 랜섬 노트 생성 완료"
