#!/bin/sh
# 시연 3(정상 대량 작업)용 시험 데이터: 텍스트 소스 파일 300개(폴더 12개)가 든 /tmp/src.tar 를 만든다.
#   사용법: sh tests/make_src_tar.sh [출력 tar 경로, 기본 /tmp/src.tar]
OUT=${1:-/tmp/src.tar}
W=$(mktemp -d /tmp/fgsrc.XXXXXX) || exit 1
mkdir "$W/src"
d=0
while [ $d -lt 12 ]; do
    mkdir "$W/src/d$d"
    j=0
    while [ $j -lt 25 ]; do seq 1 60 > "$W/src/d$d/f$j.c"; j=$((j+1)); done
    d=$((d+1))
done
tar cf "$OUT" -C "$W" src
rm -rf "$W"
echo "만들었습니다: $OUT (파일 300개, 폴더 12개)"
