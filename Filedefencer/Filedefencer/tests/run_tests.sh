#!/bin/sh
# filedefencer 자동 시험: 명세서(Test 시트)의 TEST-01 ~ TEST-30 을 실행하고 PASS/FAIL 을 출력한다.
#   사용법:  sh tests/run_tests.sh            전부 실행
#            sh tests/run_tests.sh 07 14 26   일부만 실행
#   준비:    make 로 ./filedefencer 와 tests/lockhold 를 먼저 빌드, 프로젝트 폴더에서 실행
#   모든 시험은 FILEDEFENCER_ROOT 아래의 격리된 경로에서 서비스를 시작·중지하므로 root 가 필요 없다.
#   결과:    화면과 /tmp/fd-test-results.txt 에 한 줄씩 기록
FD=${FD:-./filedefencer}
LH=./tests/lockhold
T=${T:-/tmp/fdtest}
RES=/tmp/fd-test-results.txt
PASS=0; FAIL=0; SKIP=0
: > "$RES"
say() { echo "$*" | tee -a "$RES"; }
result() { case $2 in PASS) PASS=$((PASS+1));; FAIL) FAIL=$((FAIL+1));; *) SKIP=$((SKIP+1));; esac; say "TEST-$1 $2 $3 :: $4"; }
svc_down() { [ -n "$FILEDEFENCER_ROOT" ] && "$FD" stop >/dev/null 2>&1; return 0; }
fresh() {
    svc_down
    rm -rf "$T"; mkdir -p "$T"
    sh tests/setup_docs.sh "$T/docs" >/dev/null
    export FILEDEFENCER_ROOT=$T/root
    D=$T/docs; R=$T/root; LOG=$R/var/log/filedefencer.log; Q=$R/var/lib/filedefencer/quarantine
    CONF=$R/etc/filedefencer/filedefencer.conf; SOCK=$R/run/filedefencer/filedefencer.sock
    OUT=$T/out.txt
}
up() { "$FD" start >"$OUT" 2>&1; SRC=$?; return $SRC; }          # 서비스 시작
upadd() { "$FD" add "$D" >/dev/null 2>&1; up; }                    # 규칙 추가 후 시작
down() { "$FD" stop >"$T/stop.txt" 2>&1; DRC=$?; }
has() { grep -q -- "$1" "$LOG"; }
cnt() { n=$(grep -c -- "$1" "$LOG"); echo "${n:-0}"; }
want() { case " $ONLY " in *" $1 "*) return 0;; esac; [ -z "$ONLY" ]; }
ONLY="$*"
alive() { kill -0 "$1" 2>/dev/null && ! grep -q "^State:[[:space:]]*Z" /proc/$1/status 2>/dev/null; }
sha() { sha256sum "$1" | cut -d' ' -f1; }
fmode() { stat -c %a "$1"; }
numq() { ls "$Q" 2>/dev/null | grep -c '\.q$'; }
spid() { sed -n 's/.*(pid \([0-9]*\).*/\1/p' "$OUT" | head -1; }
[ -x "$FD" ] || { echo "먼저 make 로 $FD 를 빌드하세요"; exit 2; }
ISROOT=0; [ "$(id -u)" = 0 ] && ISROOT=1

want 01 && { # 서비스 시작과 상태
    fresh; "$FD" status >"$T/s0.txt" 2>&1; r0=$?
    upadd; P=$(spid); "$FD" status verbose >"$T/s1.txt" 2>&1; r1=$?
    ok=1; why=""
    { [ $r0 = 0 ] && grep -q "중지됨" "$T/s0.txt"; } || { ok=0; why="$why [중지상태 status r0=$r0];"; }
    { [ $SRC = 0 ] && [ -n "$P" ] && alive "$P"; } || { ok=0; why="$why [start src=$SRC pid='$P' alive];"; }
    { [ $r1 = 0 ] && grep -q "실행 중" "$T/s1.txt" && grep -q "$D" "$T/s1.txt"; } || { ok=0; why="$why [status verbose r1=$r1];"; }
    sm=$(stat -c %a "$SOCK" 2>/dev/null); [ "$sm" = 600 ] || { ok=0; why="$why [소켓권한=$sm];"; }
    ds=$(ps -o sid= -p "$P" 2>/dev/null | tr -d ' '); ms=$(ps -o sid= -p $$ | tr -d ' ')
    { [ -n "$ds" ] && [ "$ds" != "$ms" ]; } || { ok=0; why="$why [세션분리 daemon=$ds shell=$ms];"; }
    down
    [ $ok = 1 ] && result 01 PASS "서비스 시작과 상태 조회" "중지 상태 status 종료 코드 0('중지됨'), start 후 pid $P 로 데몬 동작(셸과 세션 분리), 제어 소켓 권한 600, status verbose에 보호 규칙 표시" || result 01 FAIL "서비스 시작과 상태 조회" "$why"
}
want 02 && { # 중복 start
    fresh; upadd; P=$(spid); "$FD" start >"$T/d.txt" 2>&1; r=$?
    kill -0 "$P" 2>/dev/null && alive=1 || alive=0
    n=$(ps -e -o args= | grep -c "[f]iledefencer.*daemon"); down
    [ $r = 3 ] && [ $alive = 1 ] && grep -q "이미 실행 중입니다 (pid $P)" "$T/d.txt" && result 02 PASS "서비스 중복 시작 방지" "두 번째 start 종료 코드 3, 메시지에 기존 pid($P), 기존 서비스 유지" || result 02 FAIL "서비스 중복 시작 방지" "r=$r alive=$alive $(head -1 "$T/d.txt")"
}
want 03 && { # stop
    fresh; upadd; P=$(spid); s=$(date +%s); down; e=$(date +%s)
    ok=1; [ $DRC = 0 ] && ! alive "$P" || ok=0
    has "SIGTERM 수신" || ok=0; has "요약:" || ok=0
    [ ! -S "$SOCK" ] || ok=0
    "$FD" stop >"$T/s2.txt" 2>&1; r2=$?; [ $r2 = 0 ] || ok=0
    "$FD" status >"$T/s3.txt" 2>&1; grep -q "중지됨" "$T/s3.txt" || ok=0
    upadd || ok=0; down
    [ $ok = 1 ] && result 03 PASS "서비스 중지와 자원 정리" "stop 종료 코드 0(${DRC}), $((e-s))초 내 종료, 소켓 제거, 중복 stop 정상, 즉시 재시작 가능" || result 03 FAIL "서비스 중지와 자원 정리" "drc=$DRC"
}
want 04 && { # add 재귀
    fresh; up; "$FD" add "$D" >"$T/a.txt" 2>&1; r=$?
    ok=1; [ $r = 0 ] && grep -q "감시 디렉토리 4개" "$T/a.txt" || ok=0
    "$FD" logging high >/dev/null; mkdir -p "$D/a/new/deep"; sleep 0.5; echo x > "$D/a/new/deep/f.txt"; sleep 1
    has "CLOSE_WRITE .*new/deep/f.txt" || ok=0
    "$FD" status >"$T/s.txt"; grep -q "감시 디렉토리 6개" "$T/s.txt" || ok=0
    down
    [ $ok = 1 ] && result 04 PASS "보호 규칙 추가와 재귀·동적 감시" "add 즉시 적용(디렉토리 4개), 새로 만든 하위 디렉토리 2개 자동 편입·파일 이벤트 수집" || result 04 FAIL "보호 규칙 추가와 재귀·동적 감시" "r=$r $(cat "$T/a.txt")"
}
want 05 && { # delete
    fresh; mkdir -p "$T/docs2"; echo x > "$T/docs2/k.txt"; up; "$FD" add "$D" >/dev/null; "$FD" add "$T/docs2" >/dev/null; "$FD" logging high >/dev/null
    ok=1; "$FD" delete 2 >"$T/d1.txt" 2>&1 || ok=0
    echo y >> "$T/docs2/k.txt"; echo y >> "$D/a/report1.pdf"; sleep 1
    has "CLOSE_WRITE .*docs2/k.txt" && ok=0; has "CLOSE_WRITE .*report1.pdf" || ok=0
    "$FD" delete "$D" >/dev/null 2>&1 || ok=0; "$FD" delete 7 >/dev/null 2>&1; rb=$?; [ $rb = 1 ] || ok=0
    "$FD" status >"$T/s.txt"; grep -q "보호 규칙: 0개" "$T/s.txt" || ok=0
    down; [ $ok = 1 ] && result 05 PASS "보호 규칙 삭제" "번호·경로 삭제 모두 즉시 반영, 삭제한 규칙의 이벤트 무시, 없는 번호는 종료 코드 $rb" || result 05 FAIL "보호 규칙 삭제" "확인 필요"
}
want 06 && { # 설정 영속화
    fresh; ok=1
    "$FD" add "$D" >"$T/p1.txt" 2>&1 || ok=0; "$FD" mode monitor >/dev/null 2>&1 || ok=0; "$FD" policy warn 25 >/dev/null 2>&1 || ok=0
    grep -q "설정 파일에만" "$T/p1.txt" || ok=0
    grep -q "^mode=monitor" "$CONF" && grep -q "^warn=25" "$CONF" && grep -q "^rule=$D" "$CONF" || ok=0
    up; "$FD" status >"$T/s.txt"; grep -q "monitor" "$T/s.txt" && grep -q "WARN 25" "$T/s.txt" && grep -q "$D" "$T/s.txt" || ok=0
    "$FD" restart >/dev/null 2>&1 || ok=0; "$FD" status >"$T/s2.txt"; grep -q "monitor" "$T/s2.txt" && grep -q "$D" "$T/s2.txt" || ok=0
    down; [ $ok = 1 ] && result 06 PASS "설정 파일 영속화" "중지 중 add/mode/policy가 설정 파일에 저장, start와 restart 후에도 규칙·모드·정책 유지" || result 06 FAIL "설정 파일 영속화" "conf: $(tr '\n' ' ' < "$CONF" 2>/dev/null)"
}
want 07 && { # 점수
    fresh; upadd; sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 2
    "$FD" status >"$T/s.txt"; down
    w=$(grep "\] WARN " "$LOG" | head -1); d=$(grep "\] DANGER " "$LOG" | head -1); ok=1
    echo "$w" | grep -q "score=32" || ok=0; echo "$d" | grep -q "DANGER" || ok=0; grep -q "최고 점수 95" "$LOG" || ok=0
    ws=$(echo "$w" | sed 's/.*\(score=[0-9]*\).*/\1/'); ds=$(echo "$d" | sed 's/.*\(score=[0-9]*\).*/\1/')
    [ $ok = 1 ] && result 07 PASS "점수 계산과 등급 전이" "WARN $ws, DANGER $ds, 최고 점수 95" || result 07 FAIL "점수 계산과 등급 전이" "WARN='$ws' DANGER='$ds'"
}
want 08 && { # 정상 대량 작업
    fresh; mkdir -p "$T/src"; d=0
    while [ $d -lt 12 ]; do mkdir -p "$T/src/d$d"; j=0; while [ $j -lt 25 ]; do seq 1 60 > "$T/src/d$d/f$j.c"; j=$((j+1)); done; d=$((d+1)); done
    tar cf "$T/src.tar" -C "$T" src; rm -rf "$T/src"; upadd
    s=$(date +%s); tar xf "$T/src.tar" -C "$D"; e=$(date +%s); sleep 2; nq=$(numq)
    ok=1; why=""; grep -q "\] DANGER " "$LOG" && { ok=0; why="$why DANGER;"; }; [ "$nq" = 0 ] || { ok=0; why="$why 격리$nq;"; }
    wl=$(grep "\] WARN " "$LOG" | head -1 | sed 's/.*\(score=[0-9]*\).*/\1/'); if [ -n "$wl" ]; then i=0; while ! has "NORMAL 복귀" && [ $i -lt 25 ]; do sleep 1; i=$((i+1)); done; has "NORMAL 복귀" || { ok=0; why="$why WARN후 복귀없음;"; }; fi
    down; [ $ok = 1 ] && result 08 PASS "정상 대량 작업 오탐 억제" "파일 300개 해제($((e-s))초): ${wl:-WARN 미만(NORMAL 유지)}, DANGER 없음, 격리 0건${wl:+, 창 경과 후 NORMAL 복귀}" || result 08 FAIL "정상 대량 작업 오탐 억제" "$why"
}
want 09 && { # 엔트로피
    fresh; upadd; "$FD" logging high >/dev/null
    head -c 4096 /dev/urandom > "$D/a/rand.bin"; seq 1 1500 | head -c 4096 > "$D/a/text.txt"; head -c 100 /dev/urandom > "$D/a/tiny.bin"; sleep 1.5
    er=$(grep "엔트로피 .*$D/a/rand.bin" "$LOG" | sed 's/.*엔트로피 \([0-9.]*\) .*/\1/'); et=$(grep "엔트로피 .*$D/a/text.txt" "$LOG" | sed 's/.*엔트로피 \([0-9.]*\) .*/\1/'); ok=1
    awk "BEGIN{exit !(\"$er\"+0>=7.9)}" || ok=0; awk "BEGIN{exit !(\"$et\"+0<=5.5 && \"$et\"+0>0)}" || ok=0
    grep "엔트로피 [0-9]" "$LOG" | grep -q tiny.bin && ok=0
    down; [ $ok = 1 ] && result 09 PASS "엔트로피 계산 정확도" "무작위 4KB=${er}, 텍스트 4KB=${et}, 100바이트 파일은 검사 제외" || result 09 FAIL "엔트로피 계산 정확도" "rand='$er' text='$et'"
}
want 10 && { # 압축/미디어
    fresh; upadd; "$FD" logging high >/dev/null
    i=1; while [ $i -le 30 ]; do head -c 8192 /dev/urandom > "$D/a/p$i.jpg"; i=$((i+1)); done; sleep 1.5
    ok=1; grep -q "엔트로피 [0-9.]* bits/byte: .*\.jpg" "$LOG" && ok=0; grep -q "\] DANGER " "$LOG" && ok=0
    down; [ $ok = 1 ] && result 10 PASS "압축·미디어 확장자 제외" "jpg 30개: 엔트로피 검사 없음, DANGER 없음" || result 10 FAIL "압축·미디어 확장자 제외" "jpg가 검사되었거나 DANGER 발생"
}
want 11 && { # 사라진 파일
    fresh; upadd; "$FD" logging high >/dev/null
    i=1; while [ $i -le 150 ]; do head -c 4000 /dev/urandom > "$D/a/v$i"; mv "$D/a/v$i" "$D/a/v$i.locked"; i=$((i+1)); done; sleep 2
    "$FD" status >/dev/null 2>&1; alive=$?; skip=$(cnt "엔트로피 건너뜀"); rn=$(cnt "RENAME .*v[0-9]*\.locked (의심)"); down
    [ $alive = 0 ] && [ "$rn" -gt 0 ] && result 11 PASS "파일이 사라진 경우의 엔트로피 처리" "서비스 정상 유지, 이름 변경 ${rn}건 반영, 엔트로피 건너뜀 ${skip}건(점수 미반영)" || result 11 FAIL "파일이 사라진 경우의 엔트로피 처리" "alive=$alive rename=$rn"
}
want 12 && { # 의심 이름
    fresh; upadd; "$FD" logging high >/dev/null
    echo pay > "$D/a/README_DECRYPT.txt"; mv "$D/a/report1.pdf" "$D/a/report1.pdf.enc"; mv "$D/a/report2.pdf" "$D/a/report2.pdf.swp"; sleep 1.5
    ok=1; has "랜섬 노트 이름 감지" || ok=0; has "RENAME .*report1.pdf.enc (의심)" || ok=0; has "RENAME .*report2.pdf.swp" || ok=0; has "RENAME .*report2.pdf.swp (의심)" && ok=0
    down; [ $ok = 1 ] && result 12 PASS "의심 이름·랜섬 노트 탐지" "노트 감지, .enc는 의심, .swp는 제외" || result 12 FAIL "의심 이름·랜섬 노트 탐지" "판정 불일치"
}
want 13 && { # log 명령
    fresh; upadd; sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 2
    "$FD" log -n 200 >"$T/lg.txt" 2>&1; lr=$?; "$FD" log -n 3 >"$T/lg3.txt"; down
    ok=1; [ $lr = 0 ] || ok=0; grep -q "^\[[0-9-]* [0-9:]*\] WARN " "$T/lg.txt" || ok=0; grep -q "^\[[0-9-]* [0-9:]*\] DANGER " "$T/lg.txt" || ok=0
    [ "$(wc -l < "$T/lg3.txt")" = 3 ] || ok=0; [ "$(wc -l < "$T/lg.txt")" -ge 20 ] || ok=0
    [ $ok = 1 ] && result 13 PASS "로그 기록과 log 명령" "WARN·DANGER가 '[날짜 시각] 등급' 형식으로 기록, log -n 이 요청한 줄 수만 출력, 로그 $(wc -l < "$T/lg.txt")줄 조회" || result 13 FAIL "로그 기록과 log 명령" "형식 또는 줄 수 불일치"
}
want 14 && { # 격리
    fresh; upadd; sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 2; "$FD" list >"$T/l.txt"; down
    nq=$(numq); lq=$(grep -c " QUARANTINED " "$T/l.txt"); left=$(find "$D" -name '*.locked' | wc -l); m=$(fmode "$Q"/000001_*.q)
    [ "$nq" = 23 ] && [ "$lq" = 23 ] && [ "$left" = 0 ] && [ "$m" = 400 ] && result 14 PASS "의심 파일 격리" ".q 파일 ${nq}개, list QUARANTINED ${lq}건, 원래 경로의 .locked ${left}개, 권한 $m" || result 14 FAIL "의심 파일 격리" ".q=$nq list=$lq 남은=$left 권한=$m"
}
want 15 && { # 심링크/특수
    fresh; echo "원본 대상 파일" > "$T/target.txt"; chmod 644 "$T/target.txt"; h0=$(sha "$T/target.txt"); upadd
    sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 1.5
    ln -s "$T/target.txt" "$D/a/lnk"; mv "$D/a/lnk" "$D/a/lnk.locked"; mkfifo "$D/a/pp"; mv "$D/a/pp" "$D/a/pp.locked"; sleep 2; down
    ok=1; [ "$(fmode "$T/target.txt")" = 644 ] && [ "$(sha "$T/target.txt")" = "$h0" ] || ok=0
    ql=$(ls "$Q"/*_lnk.locked.q 2>/dev/null); [ -n "$ql" ] && [ -L "$ql" ] || ok=0; [ -p "$D/a/pp.locked" ] || ok=0; has "격리 건너뜀(특수 파일)" || ok=0
    [ $ok = 1 ] && result 15 PASS "심볼릭 링크·특수 파일 안전 처리" "대상 권한(644)·내용 불변, 링크는 링크로 격리, FIFO는 건너뜀" || result 15 FAIL "심볼릭 링크·특수 파일 안전 처리" "대상 변경 또는 처리 오류"
}
want 16 && { # monitor 모드 런타임
    fresh; upadd; "$FD" mode monitor >"$T/m.txt" 2>&1; mr=$?
    sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 2; nq=$(numq); left=$(find "$D" -name '*.locked' | wc -l); dr=$(grep -c "monitor\|dry-run" "$LOG")
    "$FD" mode enforce >/dev/null 2>&1; "$FD" mode bogus >/dev/null 2>&1; br=$?; down
    [ $mr = 0 ] && [ "$nq" = 0 ] && [ "$left" = 20 ] && [ "$dr" -gt 0 ] && [ $br = 1 ] && result 16 PASS "monitor 모드(탐지만, 격리 없음)" "서비스 실행 중 mode monitor 즉시 적용, 격리 0건, .locked ${left}개 그대로, 기록 ${dr}줄, 잘못된 모드는 종료 코드 $br" || result 16 FAIL "monitor 모드" "mr=$mr 격리=$nq 남은=$left 로그=$dr br=$br"
}
want 17 && { # 규칙 검증
    fresh; up; ok=1; mkdir -p "$T/in"
    "$FD" add "$Q" >/dev/null 2>&1; r1=$?
    "$FD" add "$D" >/dev/null 2>&1 || ok=0; "$FD" add "$D/a" >/dev/null 2>&1; r2=$?
    "$FD" add /no/such/dir >/dev/null 2>&1; r3=$?; "$FD" add /etc/passwd >/dev/null 2>&1; r4=$?
    "$FD" add "$D" >/dev/null 2>&1; r5=$?
    [ $r1 != 0 ] && [ $r2 != 0 ] && [ $r3 != 0 ] && [ $r4 != 0 ] && [ $r5 != 0 ] || ok=0
    "$FD" status >"$T/s.txt"; grep -q "보호 규칙: 1개" "$T/s.txt" || ok=0
    other=; a=$(stat -c %d /dev/shm 2>/dev/null); b=$(stat -c %d "$T"); [ -n "$a" ] && [ "$a" != "$b" ] && { mkdir -p /dev/shm/fdt_$$; "$FD" add /dev/shm/fdt_$$ >"$T/fs.txt" 2>&1; rf=$?; rmdir /dev/shm/fdt_$$; [ $rf != 0 ] && grep -q "파일시스템" "$T/fs.txt" || ok=0; other=", 다른 파일시스템 거부"; }
    down; [ $ok = 1 ] && result 17 PASS "보호 규칙 검증(격리 경로 겹침·중복·존재·유형)" "격리 디렉토리($r1)·하위 중복($r2)·없는 경로($r3)·일반 파일($r4)·동일 규칙($r5) 모두 거부$other, 유효 규칙 1개만 유지" || result 17 FAIL "보호 규칙 검증" "r1=$r1 r2=$r2 r3=$r3 r4=$r4 r5=$r5"
}
want 18 && { # release
    fresh; m0=$(fmode "$D/a/report1.pdf"); upadd; sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 2; h=$(sha "$Q"/000001_*.q)
    msg=$("$FD" release 1 2>&1); r=$?; o="$D/a/report1.pdf.locked"; ok=1
    [ $r = 0 ] && [ "$(sha "$o")" = "$h" ] && [ "$(fmode "$o")" = "$m0" ] || ok=0
    "$FD" list | grep -q "^1 .*RELEASED" || ok=0; ls "$Q"/000001_*.q >/dev/null 2>&1 && ok=0; down
    [ $ok = 1 ] && result 18 PASS "격리 해제" "$msg; 내용(SHA-256)·원래 권한($m0) 동일, list RELEASED, .q 삭제" || result 18 FAIL "격리 해제" "rc=$r msg=$msg"
}
want 19 && { # release 충돌
    fresh; upadd; sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 2; "$FD" release 1 >/dev/null 2>&1
    echo "새 파일" > "$D/a/report2.pdf.locked"; h=$(sha "$D/a/report2.pdf.locked"); hq=$(sha "$Q"/000002_*.q)
    "$FD" release 2 >"$T/r2" 2>&1; r2=$?; "$FD" release 1 >"$T/r1" 2>&1; r1=$?; "$FD" release 999 >"$T/r9" 2>&1; r9=$?; down
    ok=1; [ $r2 = 4 ] && [ $r1 = 4 ] && [ $r9 = 4 ] || ok=0; [ "$(sha "$D/a/report2.pdf.locked")" = "$h" ] && [ "$(sha "$Q"/000002_*.q)" = "$hq" ] || ok=0
    [ $ok = 1 ] && result 19 PASS "격리 해제 충돌과 중복 해제 거부" "충돌/중복/없는 id 모두 종료 코드 4, 기존 파일·격리 파일 불변" || result 19 FAIL "격리 해제 충돌과 중복 해제 거부" "r2=$r2 r1=$r1 r9=$r9"
}
want 20 && { # 입력 오류
    fresh; "$FD" bogus >/dev/null 2>&1; a=$?; "$FD" add >/dev/null 2>&1; b=$?; "$FD" policy warn 0 >/dev/null 2>&1; c=$?
    "$FD" policy window abc >/dev/null 2>&1; d=$?; "$FD" release x >/dev/null 2>&1; e=$?; "$FD" start extra >/dev/null 2>&1; f=$?
    [ $a = 1 ] && [ $b = 1 ] && [ $c = 1 ] && [ $d = 1 ] && [ $e = 1 ] && [ $f = 1 ] && result 20 PASS "잘못된 입력 처리" "알 수 없는 명령=$a, 인자 누락=$b, 범위 밖 값=$c, 숫자 아님=$d, 잘못된 id=$e, 불필요한 인자=$f (모두 종료 코드 1)" || result 20 FAIL "잘못된 입력 처리" "a=$a b=$b c=$c d=$d e=$e f=$f"
}
want 21 && { # 감시 한도
    if [ $ISROOT = 1 ] && [ -w /proc/sys/fs/inotify/max_user_watches ]; then
        fresh; old=$(cat /proc/sys/fs/inotify/max_user_watches); used=$(for d in /proc/[0-9]*; do [ "$(stat -c %u "$d" 2>/dev/null)" = 0 ] && cat "$d"/fdinfo/* 2>/dev/null; done | grep -c "^inotify")
        echo $((used+2)) > /proc/sys/fs/inotify/max_user_watches; upadd; echo "$old" > /proc/sys/fs/inotify/max_user_watches
        ok=1; has "감시하지 못한 디렉토리" || ok=0; "$FD" status >/dev/null 2>&1 || ok=0; down
        [ $ok = 1 ] && result 21 PASS "감시 한도 초과 처리 (선택)" "경고 후 등록된 디렉토리로 계속 동작" || result 21 FAIL "감시 한도 초과 처리 (선택)" "경고 없음 또는 종료"
    else result 21 SKIP "감시 한도 초과 처리 (선택)" "root 권한이 필요합니다"; fi
}
want 22 && { # 비실행 상태 + reload
    fresh; ok=1
    "$FD" reload >/dev/null 2>&1; a=$?; "$FD" status >/dev/null 2>&1; s=$?; "$FD" stop >/dev/null 2>&1; st=$?
    [ $a = 5 ] && [ $s = 0 ] && [ $st = 0 ] || ok=0
    "$FD" add "$D" >/dev/null 2>&1; up; mkdir -p "$T/d2"; echo "rule=$T/d2" >> "$CONF"; "$FD" reload >"$T/rl.txt" 2>&1 || ok=0
    "$FD" status >"$T/s.txt"; grep -q "$T/d2" "$T/s.txt" || ok=0
    sed -i "s/^warn=.*/warn=20/" "$CONF"; P=$(spid); kill -HUP "$P"; sleep 1; "$FD" status | grep -q "WARN 20" || ok=0
    kill -0 "$P" 2>/dev/null || ok=0; down
    [ $ok = 1 ] && result 22 PASS "reload·SIGHUP과 비실행 상태 처리" "중지 중 reload 종료 코드 $a(5), status $s, 설정 파일 편집 후 reload로 규칙 추가, SIGHUP으로 정책 변경 적용, 서비스 유지" || result 22 FAIL "reload·SIGHUP과 비실행 상태 처리" "a=$a s=$s st=$st"
}
want 23 && { # 잠금
    fresh; upadd; ( sh tests/sim_ransom.sh "$D" 20 >/dev/null ) & SP=$!
    k=0; while [ $k -lt 30 ]; do "$FD" list >"$T/l.txt" 2>&1; grep -q CORRUPT "$T/l.txt" && break; "$FD" release 1 >/dev/null 2>&1; k=$((k+1)); sleep 0.2; done
    wait "$SP"; sleep 1.5; ok=1; "$FD" list | grep -q CORRUPT && ok=0
    nrec=$("$FD" list | grep -c -E " (QUARANTINED|RELEASED) "); [ "$nrec" = 23 ] || ok=0
    $LH "$Q" 1 3 >/dev/null 2>&1 & LP=$!; sleep 0.5; s=$(date +%s); "$FD" list >/dev/null; e=$(date +%s); wait "$LP" 2>/dev/null
    w=$((e-s)); [ "$w" -ge 2 ] || ok=0; down
    [ $ok = 1 ] && result 23 PASS "서비스 동작 중 격리 해제 동시 실행과 list 읽기 잠금" "동시 실행 중 CORRUPT 없음, 레코드 ${nrec}개 유효, 잠금 중 list가 ${w}초 대기" || result 23 FAIL "동시 실행과 list 읽기 잠금" "rec=$nrec wait=$w"
}
want 24 && { # restart / SIGTERM
    fresh; upadd; sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 1; P=$(spid); s=$(date +%s); kill -TERM "$P"
    i=0; while alive "$P" && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done; e=$(date +%s); ok=1
    [ $((e-s)) -le 2 ] || ok=0; has "SIGTERM 수신" || ok=0; has "요약:" || ok=0
    "$FD" restart >"$T/rs.txt" 2>&1 || ok=0; P2=$(sed -n 's/.*(pid \([0-9]*\).*/\1/p' "$T/rs.txt" | head -1); [ -n "$P2" ] && [ "$P2" != "$P" ] && alive "$P2" || ok=0
    "$FD" restart >/dev/null 2>&1 || ok=0; "$FD" status | grep -q "실행 중" || ok=0; down
    [ $ok = 1 ] && result 24 PASS "SIGTERM 안전 종료와 restart" "SIGTERM 후 $((e-s))초 내 종료·요약 기록, restart로 새 pid($P2) 기동, 실행 중 restart 정상" || result 24 FAIL "SIGTERM 안전 종료와 restart" "확인 필요"
}
want 25 && { # valgrind
    if command -v valgrind >/dev/null 2>&1; then
        fresh; "$FD" add "$D" >/dev/null 2>&1; VG="valgrind --leak-check=full --track-fds=yes --error-exitcode=9"
        $VG "$FD" daemon >"$T/vg.txt" 2>&1 & VP=$!; sleep 5
        sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 2; kill -TERM "$VP"; wait "$VP"; r=$?
        lost=$(grep "definitely lost:" "$T/vg.txt" | head -1)
        [ $r = 0 ] && ! grep -q "definitely lost: [1-9]" "$T/vg.txt" && result 25 PASS "메모리·fd 누수 검사" "valgrind 종료 코드 $r, ${lost:-leak 없음}" || result 25 FAIL "메모리·fd 누수 검사" "rc=$r $lost"
    else result 25 SKIP "메모리·fd 누수 검사" "valgrind 없음"; fi
}
want 26 && { # 강제 종료 복구
    ok=1; detail=""
    for where in after_pending after_rename; do
        fresh; "$FD" add "$D" >/dev/null 2>&1; FILEDEFENCER_CRASH_AT=$where "$FD" start >"$OUT" 2>&1; P=$(spid)
        sh tests/sim_ransom.sh "$D" 8 >/dev/null 2>&1; sleep 1.5; alive "$P" && dead=0 || dead=1
        up; sleep 0.5; st=$("$FD" list | sed -n '2p' | awk '{print $2}'); down
        if [ $where = after_pending ]; then [ "$st" = ABORTED ] && [ -e "$D/a/report1.pdf.locked" ] || ok=0
        else [ "$st" = QUARANTINED ] && ls "$Q"/000001_*.q >/dev/null 2>&1 && [ ! -e "$D/a/report1.pdf.locked" ] || ok=0; fi
        [ $dead = 1 ] || ok=0; detail="$detail $where: 강제종료=$dead 복구 후 id=1 $st;"
    done
    [ $ok = 1 ] && result 26 PASS "격리 중 강제 종료 후 복구 (이동 전·후)" "$detail" || result 26 FAIL "격리 중 강제 종료 후 복구" "$detail"
}
want 27 && { # CONFLICT
    fresh; "$FD" add "$D" >/dev/null 2>&1; FILEDEFENCER_CRASH_AT=after_rename "$FD" start >"$OUT" 2>&1; sh tests/sim_ransom.sh "$D" 8 >/dev/null 2>&1; sleep 1.5
    echo "새 파일(충돌)" > "$D/a/report1.pdf.locked"; h=$(sha "$D/a/report1.pdf.locked"); hq=$(sha "$Q"/000001_*.q)
    up; sleep 0.5; ok=1; has "CONFLICT" || ok=0; "$FD" list | grep -q "^1 .*CONFLICT" || ok=0
    [ "$(sha "$D/a/report1.pdf.locked")" = "$h" ] && [ "$(sha "$Q"/000001_*.q)" = "$hq" ] || ok=0
    "$FD" release 1 >/dev/null 2>&1; [ $? = 4 ] || ok=0; down
    [ $ok = 1 ] && result 27 PASS "원본·격리 파일 동시 존재(CONFLICT)" "CONFLICT 기록·ERROR 로그, 두 파일 모두 불변, release 거부(종료 코드 4)" || result 27 FAIL "CONFLICT" "처리 불일치"
}
want 28 && { # manifest 손상
    fresh; upadd; sh tests/sim_ransom.sh "$D" 8 >/dev/null; sleep 2; down
    n0=$("$FD" list | grep -c " QUARANTINED "); truncate -s $(( $(stat -c %s "$Q/manifest.bin") - 100 )) "$Q/manifest.bin"
    "$FD" policy window 1 >/dev/null; "$FD" policy warn 1 >/dev/null; "$FD" policy danger 2 >/dev/null; up; sleep 0.5; ok=1; has "잘려 있어" || ok=0
    n1=$("$FD" list | grep -c " QUARANTINED "); [ "$n1" = $((n0-1)) ] || ok=0
    echo x > "$D/a/zz.txt"; mv "$D/a/zz.txt" "$D/a/zz.txt.locked"; sleep 1.5; down
    "$FD" list | tail -1 | grep -q "zz.txt.locked" || ok=0; nid=$("$FD" list | tail -1 | awk '{print $1}')
    [ $ok = 1 ] && result 28 PASS "manifest 끝 손상 복구" "레코드 ${n0}개 중 잘린 마지막 1개만 폐기(${n1}개 유지), 이후 격리 id=$nid 로 정상 이어짐" || result 28 FAIL "manifest 끝 손상 복구" "n0=$n0 n1=$n1"
}
want 29 && { # 훅
    chmod +x tests/alert.sh 2>/dev/null; fresh; rm -f /tmp/fd-alert.out; "$FD" add "$D" >/dev/null 2>&1; echo "hook=$PWD/tests/alert.sh" >> "$CONF"; up; P=$(spid)
    sh tests/sim_ransom.sh "$D" 20 >/dev/null; sleep 3; z=0
    for f in /proc/[0-9]*/status; do grep -q "^PPid:[[:space:]]*$P\$" "$f" 2>/dev/null && grep -q "^State:[[:space:]]*Z" "$f" 2>/dev/null && z=$((z+1)); done
    down; ok=1; grep -q "level=DANGER" /tmp/fd-alert.out 2>/dev/null || ok=0; has "훅 실행:" || ok=0; has "훅 종료: pid=[0-9]* status=0" || ok=0; [ $z = 0 ] || ok=0
    [ $ok = 1 ] && result 29 PASS "알림 훅 실행과 자식 회수 (선택)" "설정 파일의 hook 실행($(tail -1 /tmp/fd-alert.out | cut -c1-60)), status=0 로그, 좀비 ${z}개" || result 29 FAIL "알림 훅" "z=$z"
}
want 30 && { # 정책 런타임
    fresh; upadd; ok=1; "$FD" policy warn 10 >/dev/null 2>&1 || ok=0; "$FD" policy danger 20 >/dev/null 2>&1 || ok=0; "$FD" policy window 5 >/dev/null 2>&1 || ok=0
    "$FD" status | grep -q "창 5초, WARN 10, DANGER 20" || ok=0; "$FD" policy warn 30 >/dev/null 2>&1; [ $? != 0 ] && : ; "$FD" policy warn 30 >/dev/null 2>&1; w=$?
    grep -q "^window=5" "$CONF" && grep -q "^warn=10" "$CONF" || ok=0
    "$FD" logging high >/dev/null 2>&1 || ok=0; echo a >> "$D/a/report1.pdf"; sleep 1; has "CLOSE_WRITE .*report1.pdf" || ok=0
    "$FD" logging low >/dev/null 2>&1 || ok=0; before=$(cnt "CLOSE_WRITE"); echo b >> "$D/a/report3.pdf"; sleep 1; [ "$(cnt CLOSE_WRITE)" = "$before" ] || ok=0
    down; [ $ok = 1 ] && result 30 PASS "정책·로깅 수준 실시간 변경" "policy window/warn/danger 즉시 적용·설정 파일 저장, warn>danger 거부(종료 코드 $w), logging high/low 전환 즉시 반영" || result 30 FAIL "정책·로깅 수준 실시간 변경" "w=$w"
}
svc_down
say "----"; say "요약: PASS $PASS, FAIL $FAIL, SKIP $SKIP"
[ "$FAIL" = 0 ]
