# 사용자 시나리오 — Linux 실시간 파일 행위 분석 기반 악성 활동 탐지 및 대응 서비스 (filedefencer)

| 항목 | 내용 |
|---|---|
| 팀명 | 박원호 (1인 팀) |
| 팀원 (이름/학번) | 박원호 / 2024100529 |
| 제출일 | 2026-12-19 (최종 제출본) |
| 문서 버전 | v2.1 최종 (서비스 형태로 개편, 프로그램명 fileguard → filedefencer, systemd 배포 검증 반영) |

## 1. 프로젝트 개요

filedefencer는 **백그라운드 서비스(데몬)로 상주**하면서 보호 대상으로 등록된 디렉토리와 모든 하위 디렉토리의 파일 생성·수정·삭제·이름 변경 이벤트를 `inotify`로 실시간 수집하는 C 언어 도구이다. 최근 일정 시간(기본 10초) 동안의 쓰기 파일 수, 의심스러운 이름 변경 수, 랜섬 노트 생성 여부를 합산해 0~100점의 위험도를 계산하고, 보조 지표로 파일 내용의 엔트로피를 함께 본다. 위험도가 경고 기준을 넘으면 로그에 경고하고, 위험 기준을 넘으면 의심 파일을 격리 디렉토리로 옮긴다. 격리 내역은 이진 manifest에 기록하여 조회·해제할 수 있고, 서비스가 강제 종료되어도 재시작 시 기록과 실제 파일 상태를 일치시킨다. 이미 암호화된 파일을 되살리는 복구·백업 도구가 아니라 **피해 확산을 막는 탐지·격리 서비스**이다.

### 1.1 서비스 형태로 설계한 이유 (교수 피드백 반영)

초기 버전은 `watch` 명령을 터미널에서 직접 실행하는 포그라운드 프로세스였다. 보안 감시는 사용자가 터미널을 닫거나 로그아웃해도 계속되어야 하므로 이를 **상주 서비스 + 제어 인터페이스**로 재설계했다. 인터페이스는 이미 관리자에게 익숙한 `ufw`, `iptables`, `firewalld`의 사용 방식을 따랐다. 감시 대상 디렉토리를 방화벽 "규칙"처럼 등록·삭제하고, 서비스는 설정 파일에 규칙을 영속 보관하며, `status`로 현재 상태를 본다.

| 방화벽 개념 | ufw / iptables | filedefencer |
|---|---|---|
| 서비스 시작·중지 | `ufw enable/disable`, `systemctl start` | `filedefencer start` / `stop` / `restart` |
| 상태 조회 | `ufw status verbose`, `iptables -L -n` | `filedefencer status [verbose]` |
| 규칙 추가 | `ufw allow <포트/서비스>`, `iptables -A` | `filedefencer add <디렉토리>` |
| 규칙 삭제 | `ufw delete <번호>`, `iptables -D` | `filedefencer delete <번호\|디렉토리>` |
| 기본 정책 | `ufw default deny`, `iptables -P` | `filedefencer mode enforce\|monitor`, `policy warn\|danger\|window <값>` |
| 로깅 수준 | `ufw logging low\|high` | `filedefencer logging low\|high` |
| 설정 다시 읽기 | `ufw reload`, `systemctl reload` | `filedefencer reload` (또는 `SIGHUP`) |
| 로그 보기 | `journalctl`, `/var/log/ufw.log` | `filedefencer log [-n N] [-f]` |
| 설정 영속화 | `/etc/ufw/`, `iptables-save` | `/etc/filedefencer/filedefencer.conf` |
| 차단된 항목 관리 | (해당 없음) | `filedefencer list` / `release <id>` |

핵심 시스템 호출은 `inotify_init1()`, `inotify_add_watch()`, `fork()`·`setsid()`(데몬화), `socket()`·`bind()`·`accept()`(제어 소켓), `fcntl()`(잠금), `rename()`·`renameat2()`, `sigaction()`이다.

핵심 기능은 **서비스 수명주기 관리, 실시간 파일 행위 분석·위험도 판단, 의심 파일 격리**이며 외부 알림 훅은 선택 기능이다.

## 2. 사용자

| 사용자 | 설명 |
|---|---|
| 시스템 관리자 | 서버·공유 디렉토리 보호를 위해 서비스를 설치·시작하고 보호 규칙과 정책을 관리한다. 경고를 확인하고 격리 파일을 조회·해제한다. |
| 일반 사용자·개발자 | 자신의 작업 디렉토리를 규칙으로 등록한다(`FILEDEFENCER_ROOT`로 root 없이 사용 가능). 빌드·압축 해제 같은 정상 작업이 오탐되지 않는지 확인한다. |
| 알림 훅 프로세스 (선택) | DANGER 발생 시 서비스가 실행하는 외부 스크립트. 환경변수로 등급·점수·경로를 받는다. |
| systemd (배포 환경) | 서비스를 부팅 시 기동하고 `Restart=on-failure`로 감독한다. `packaging/filedefencer.service` 유닛 파일을 제공하며 Ubuntu에서 설치·시작·중지까지 검증했다. |

## 3. 시나리오

점수 계산식은 창(window) 안에서 집계한 값으로 계산하며 합이 100을 넘으면 100으로 제한한다. 시간 창은 시스템 시간 변경의 영향을 받지 않도록 `CLOCK_MONOTONIC` 기반의 1초 버킷으로 관리한다. 점수는 규칙별이 아니라 **서비스 전체** 단위이다.

| 항목 | 의미 | 점수 |
|---|---|---|
| mod (M) | 쓰기 완료(`IN_CLOSE_WRITE`)된 서로 다른 파일 수 | min(25, 2×M) |
| ren (R) | 의심스러운 이름 변경 수 (`.locked`·`.enc` 등으로 변경, 또는 기존 이름 뒤에 확장자 덧붙임) | min(25, 3×R) |
| ent (H) | 엔트로피 7.2 bits/byte 이상인 파일 수 (압축·미디어 확장자 제외, 256바이트 미만 제외) | min(30, 3×H) |
| del (D) | 삭제된 파일 수 | min(10, D) |
| note | 랜섬 노트 이름 파일(`*decrypt*`, `*ransom*` 등) 생성 | 10 |
| dirs | 창 안에서 변경이 일어난 서로 다른 디렉토리 3개 이상 | 5 |

등급은 30 미만 NORMAL, 30~59 WARN, 60 이상 DANGER. DANGER에서만 격리한다. 엔트로피는 보조 지표라서 엔트로피 없이도 25+25+10+5 = 65점으로 DANGER에 도달할 수 있다. 정상 대량 작업은 mod(25)+dirs(5) = 30점에서 멈추므로 WARN에 그치는 것이 설계 의도이다.

### SC-01. 서비스 설치·시작과 보호 규칙 등록 (REQ-01, 02, 03, 17)

- **사용자**: 시스템 관리자
- **상황**: 문서 디렉토리를 랜섬웨어로부터 보호하는 서비스를 새로 구성한다.
- **목표**: 서비스를 백그라운드로 띄우고, 보호할 디렉토리를 규칙으로 등록해 재부팅·재시작 후에도 유지되게 한다.

**진행 흐름**

1. 관리자가 `filedefencer start`를 실행한다. 프로그램은 double-fork와 `setsid()`로 제어 터미널에서 분리된 데몬이 되고, 준비가 끝나면 **readiness 파이프**로 부모에게 결과를 알려 `start`가 "시작됨/실패"를 정확히 보고한다.
2. 데몬은 `fcntl(F_SETLK)`로 pid 파일을 잠가 단일 실행을 보장하고, 제어 소켓(권한 0600)과 inotify를 열어 `poll`로 두 fd를 함께 기다린다.
3. `filedefencer add <디렉토리>`는 소켓으로 데몬에 전달되어 즉시 적용되고 설정 파일에 원자적(임시 파일 + `rename`)으로 저장된다. 하위 디렉토리까지 재귀 등록하며, 격리 디렉토리와 겹치거나 다른 파일시스템이거나 이미 등록된 경로는 거부한다.
4. `filedefencer status verbose`로 상태, 정책, 보호 규칙을 확인한다.

**실행 예시**

```bash
$ filedefencer start
filedefencer: 서비스를 시작했습니다 (pid 468, 보호 규칙 0개)
$ filedefencer add /tmp/mdd
보호 규칙 추가: /tmp/mdd (감시 디렉토리 4개)
$ filedefencer status verbose
filedefencer: 실행 중 (pid 468, 가동 0초)
모드:      enforce (위험 시 격리)
현재 등급: NORMAL (점수 0)
정책:      창 10초, WARN 30, DANGER 60
격리:      0건 (이번 실행 중), 격리 디렉토리 /var/lib/filedefencer/quarantine
로깅:      low, 로그 파일 /var/log/filedefencer.log
보호 규칙: 1개
  [1] /tmp/mdd  (감시 디렉토리 4개)
```

**결과**: 터미널을 닫아도 서비스가 유지되고, 규칙은 설정 파일에 저장되어 `restart` 후에도 유지된다.

### SC-02. 랜섬웨어 유사 행위 탐지와 의심 파일 격리 (REQ-04~09)

- **사용자**: 시스템 관리자
- **상황**: 어떤 프로세스가 문서를 차례로 덮어써 암호화하고 `.locked`를 붙이며 각 디렉토리에 `README_DECRYPT.txt`를 만든다(`tests/sim_ransom.sh`로 재현).
- **목표**: 피해가 커지기 전에 위험 행위를 탐지하고 의심 파일을 격리한다.

**진행 흐름**

1. 데몬은 `IN_CLOSE_WRITE`마다 파일 앞부분 4KB의 엔트로피를 계산하고, `IN_MOVED_FROM/TO`를 cookie로 짝지어 의심 이름 변경으로 센다. 닫자마자 이름이 바뀌어 파일이 없으면(`ENOENT`) 엔트로피는 반영하지 않고 나머지 지표로 판단한다.
2. 4번째 파일에서 점수 32로 WARN, 이어서 DANGER(score=61)로 전환된다.
3. DANGER에서는 **PENDING 기록(+fsync) → `rename` → 일반 파일만 `chmod 0400` → QUARANTINED** 순서로 격리한다. 이 순서 덕분에 어느 지점에서 죽어도 복구가 가능하다(SC-07).
4. 이후 들어오는 의심 파일과 랜섬 노트도 DANGER가 유지되는 동안 즉시 격리한다. 격리 대상이 심볼릭 링크면 링크 자체를 옮기고(대상 불변), FIFO 등 특수 파일은 건너뛴다.

**실행 예시**

```bash
$ sh tests/sim_ransom.sh /tmp/mdd 20
$ filedefencer status
filedefencer: 실행 중 (pid 468, 가동 8초)
현재 등급: DANGER (점수 95)
격리:      23건 (이번 실행 중)
처리:      이벤트 46건, 최고 점수 95
$ filedefencer log -n 100 | grep -E 'WARN|DANGER|QUAR   id=1 '
[2026-12-15 22:56:23] WARN   score=32 mod=4 ren=4 ent=4 del=0 note=0 dirs=1 | 마지막: /tmp/mdd/a/report4.pdf.locked
[2026-12-15 22:56:24] DANGER score=61 mod=8 ren=7 ent=8 del=0 note=0 dirs=2 | 마지막: /tmp/mdd/b/memo1.docx
[2026-12-15 22:56:24] QUAR   id=1 /tmp/mdd/a/report1.pdf.locked -> /var/lib/filedefencer/quarantine/000001_report1.pdf.locked.q
```

**결과**: 의심 파일 23개(.locked 20 + 랜섬 노트 3)가 격리되어 0400 권한의 `.q` 파일이 되고 manifest에 23건(QUARANTINED)이 기록된다. 서비스는 계속 동작한다.

### SC-03. 격리 파일 조회와 해제 (REQ-10)

- **사용자**: 시스템 관리자
- **상황**: 격리된 파일 하나(id=1)가 정상 작업의 산출물이었다.
- **목표**: 원래 경로와 권한으로 되돌린다. (과거 버전으로 되살리는 기능은 아니다.)

**진행 흐름**: `filedefencer list`가 레코드에 읽기 잠금(`F_RDLCK`)을 걸고 목록을 출력한다. `filedefencer release 1`은 쓰기 잠금(`F_WRLCK`)을 걸고, 상태와 원래 경로 충돌 여부를 `lstat`으로 확인한 뒤 `renameat2(RENAME_NOREPLACE)`로 **덮어쓰기 없이** 복원하고 상태를 RELEASED로 바꾼다. 서비스 실행 여부와 무관하게 동작하며, 서비스가 동시에 격리를 기록하고 있어도 레코드 단위 잠금으로 충돌하지 않는다.

```bash
$ filedefencer list | head -3
ID  STATE        SIZE   QUARANTINED_AT       ORIGINAL_PATH
1   QUARANTINED  20000  2026-12-15 22:56:24  /tmp/mdd/a/report1.pdf.locked
2   QUARANTINED  20000  2026-12-15 22:56:24  /tmp/mdd/a/report2.pdf.locked
$ filedefencer release 1
격리 해제 완료: /tmp/mdd/a/report1.pdf.locked (mode 0644)
```

**결과**: 내용·권한이 격리 전과 같게 복원되고(시험에서 SHA-256 비교) manifest는 RELEASED, `.q` 파일은 삭제된다.

### SC-04. 정책 운영: mode·policy·logging·reload (REQ-13, 16, 17)

- **사용자**: 시스템 관리자
- **상황**: 신규 서버라 우선 격리 없이 탐지만 하다가, 기준을 조정한 뒤 격리를 켜려 한다.
- **목표**: 서비스를 재시작하지 않고 정책을 바꾼다.

**진행 흐름**: `mode monitor`는 탐지·기록만 하고 격리하지 않는다(방화벽의 로그-온리 정책과 같다). `policy warn|danger|window <값>`은 점수 기준과 시간 창을 바꾸며, warn이 danger보다 크면 거부한다. `logging high`는 모든 파일 이벤트를, `low`는 경고·격리만 기록한다. 설정 파일을 직접 편집했다면 `filedefencer reload`(또는 `kill -HUP`)로 규칙 차이만 적용하고 시간 창이 바뀌면 창을 다시 초기화한다. 격리·로그 경로 변경은 재시작이 필요하다는 경고를 남긴다.

```bash
$ filedefencer mode monitor
$ filedefencer policy window 5
$ filedefencer logging high
$ filedefencer reload
```

**결과**: 변경은 즉시 반영되고 설정 파일에 저장되어 재시작 후에도 유지된다. 서비스가 중지되어 있으면 설정 파일에만 저장되어 다음 `start`에 적용된다.

### SC-05. 정상적인 대량 파일 작업 (오탐 억제) (REQ-05, 06)

- **사용자**: 개발자
- **상황**: 소스 압축 파일(약 300개 텍스트 파일, 디렉토리 12개)을 보호 규칙 디렉토리에 해제한다.
- **목표**: 대량 생성만으로는 DANGER로 오판하지 않는다.

**진행 흐름**: mod가 상한 25에 도달하고 dirs 5점이 더해져 30점(WARN)에서 멈춘다. 엔트로피는 낮고 이름 변경이 없으므로 더 오르지 않고, 창(10초)이 지나면 NORMAL로 복귀한다. 압축·미디어 확장자는 엔트로피 검사에서 제외하며 설정의 `exclude_ext`로 추가할 수 있다.

```bash
$ tar xf src.tar -C /tmp/mdd
$ filedefencer log -n 3
[2026-12-15 22:53:36] WARN   score=30 mod=48 ren=0 ent=0 del=0 note=0 dirs=3 | 마지막: /tmp/mdd/src/d8/f12.c
[2026-12-15 22:53:46] INFO   NORMAL 복귀: score=0
```

**결과**: 격리 0건, WARN 1건과 NORMAL 복귀만 기록된다.

### SC-06. 예외: 잘못된 입력·중복 start·서비스 미실행 (REQ-11, 12)

- **사용자**: 시스템 관리자
- **기대 동작**: 어떤 경우에도 데이터를 건드리지 않고, 원인 메시지와 구분되는 종료 코드로 즉시 끝난다. 실행 중인 서비스는 영향받지 않는다.

| 상황 | 동작 | 종료 코드 |
|---|---|---|
| 알 수 없는 명령, 인자 누락, 범위 밖 값(`policy warn 0`), 숫자가 아닌 값 | 사용법 출력 | 1 |
| 없는 경로·일반 파일·격리 디렉토리와 겹치는 경로·다른 파일시스템을 `add` | 거부(규칙 불변) | 1 또는 2 |
| 서비스가 이미 실행 중인데 `start` | 기존 pid를 알리고 거부 | 3 |
| 이미 해제됐거나 경로 충돌, 없는 id를 `release` | 거부(기존 파일 불변) | 4 |
| 서비스가 중지된 상태에서 `reload` | "start 로 시작하세요" | 5 |

중복 실행 검사는 `fcntl(F_SETLK)` 실패 후 `F_GETLK`로 잠금 보유자 pid를 얻어 보고한다. pid 파일의 존재가 아니라 **잠금**을 기준으로 하므로 비정상 종료 뒤의 낡은 pid 파일에 속지 않는다.

```bash
$ filedefencer start
filedefencer: 이미 실행 중입니다 (pid 468)
$ echo $?
3
$ filedefencer stop && filedefencer reload; echo $?
filedefencer: 서비스가 실행 중이 아닙니다 (start 로 시작하세요)
5
```

### SC-07. 예외: 서비스 강제 종료 후 복구 (REQ-14)

- **상황**: 격리 도중 서비스가 `kill -9`나 전원 문제로 죽는다.
- **목표**: 재시작 후 manifest와 실제 파일 상태가 일치한다.

**진행 흐름**: 시작할 때 모든 레코드를 검사해 상태를 맞춘다. 원본만 있으면 ABORTED(격리 시작 전에 죽음), 격리본만 있으면 QUARANTINED(`rename`은 끝났음), 둘 다 있으면 CONFLICT(어느 쪽도 건드리지 않고 ERROR 로그), 둘 다 없으면 ABORTED로 기록한다. 끝이 잘린 manifest는 마지막 불완전 레코드만 폐기한다. 시험은 `FILEDEFENCER_CRASH_AT=after_pending|after_rename` 환경변수로 두 지점에서 강제 종료시켜 재현한다.

**결과**: 두 지점 모두 각각 ABORTED·QUARANTINED로 복구되고, 충돌은 덮어쓰기 없이 보존된다.

## 4. 시스템 구조

### 4.1 구성

단일 실행 파일 `filedefencer`가 **CLI 클라이언트**와 **데몬**(`filedefencer daemon`) 역할을 겸한다. 클라이언트는 제어 소켓으로 데몬에 명령을 보내고, 서비스가 꺼져 있을 때는 설정 파일을 직접 수정한다.

| 구분 | 경로 (`FILEDEFENCER_ROOT` 지정 시 그 아래로 이동) |
|---|---|
| 설정 파일 | `/etc/filedefencer/filedefencer.conf` |
| 제어 소켓 (0600) | `/run/filedefencer/filedefencer.sock` |
| pid·단일 실행 잠금 | `/run/filedefencer/filedefencer.pid` |
| 로그 | `/var/log/filedefencer.log` |
| 격리 디렉토리·manifest | `/var/lib/filedefencer/quarantine/` |

설정 키: `quarantine`, `log`, `window`, `warn`, `danger`, `mode=enforce|monitor`, `logging=low|high`, `hook`, `exclude_ext`(여러 개), `rule`(여러 개, 최대 32).

**제어 프로토콜**: 요청은 `CMD\targ\n`, 응답은 첫 줄 `OK` 또는 `ERR <종료코드>` 뒤에 본문이며 응답 후 연결을 닫는다. 명령은 PING·STATUS·ADD·DEL·MODE·POLICY·LOGGING·RELOAD이다. 단순한 줄 기반 텍스트라 디버깅이 쉽고 소켓 권한(0600)이 곧 접근 제어가 된다.

### 4.2 모듈 구성

| 모듈 | 역할 |
|---|---|
| cli.c | 명령 해석, 데몬화(double-fork, readiness 파이프), 소켓 요청, 서비스 중지 대기, `log -f` |
| config.c | 설정 파일 읽기·원자적 저장, 규칙 검증·추가·삭제, 정책 값 검증 |
| ctl.c | 제어 소켓 서버, 명령 처리, `status` 본문, reload(규칙 차이 적용) |
| daemon.c | 서비스 시작 절차: 디렉토리·잠금·로그·manifest 복구·신호·inotify·소켓 |
| main.c | `poll`(inotify + 소켓) 메인 루프, SIGHUP 처리, 정리 |
| events.c / watch.c | 이벤트 해석, 재귀·동적 감시, 큐 넘침 대응(규칙 전체 재등록) |
| window.c / score.c | 1초 버킷 시간 창, 점수·등급 전이 |
| entropy.c / pattern.c | 엔트로피, 의심 이름·랜섬 노트 판정 |
| quarantine.c / manifest.c / release.c | 격리, manifest 레코드(1200바이트 고정, magic `FDQD`), 해제 |
| lock.c | 인스턴스 잠금·보유자 조회, 레코드 잠금 |
| signals.c / logger.c / alert.c / util.c | sigaction 플래그, 로그, 알림 훅(fork+execve), 공통 |

### 4.3 서비스 상태

중지(inactive) → `start` → 실행 중(NORMAL ↔ WARN ↔ DANGER) → `stop`/SIGTERM → 중지. 등급은 서비스 내부 상태이고 서비스 수명주기와 구분된다.

### 4.4 종료 코드

0 정상 · 1 사용법 오류 · 2 실행 오류 · 3 이미 실행 중 · 4 격리 해제 불가 · 5 서비스가 실행 중이 아님. `status`는 중지 상태에서도 0을 반환한다(조회 명령이기 때문).

### 4.5 배포

`make install`은 `/usr/local/sbin`에 설치하고 systemd 유닛(`Type=simple`, `ExecStart=filedefencer daemon`, `ExecReload=filedefencer reload`, `Restart=on-failure`)과 예시 설정을 배치한 뒤 `daemon-reload`까지 수행한다. 이전 설치가 남긴 drop-in은 `.bak`으로 치워 충돌을 막는다.

**검증 (Ubuntu 26.04, systemd 환경)**: `sudo make install` → `systemctl start filedefencer` → `filedefencer add` → `status verbose` → `systemctl stop filedefencer`의 전체 흐름이 정상 동작함을 확인했다. 이 과정에서 두 가지를 발견해 반영했다.

| 발견한 문제 | 원인 | 조치 |
|---|---|---|
| 시작 실패 `status=226/NAMESPACE` | 유닛의 샌드박스 옵션(`ProtectSystem`, `ReadWritePaths`)이 아직 없는 경로를 참조 | 유닛에서 샌드박스 옵션 제거. 보호 대상은 사용자가 임의로 지정하는 경로라 샌드박스가 오히려 보호 기능을 막기 때문. 필요한 디렉토리는 데몬이 직접 생성 |
| `add /tmp/sd` 거부 | 격리는 `rename`으로 이동하므로 보호 대상과 격리 디렉토리가 같은 파일시스템이어야 하는데 Ubuntu의 `/tmp`는 별도 파일시스템 | 설계 의도대로의 동작. 오류 메시지에 장치 번호와 해결 방법(`/var/tmp/sd` 사용 또는 `quarantine=` 변경)을 출력하도록 개선 |

## 5. UML

### 5.1 유스케이스

![유스케이스 다이어그램](images/usecase.png)

### 5.2 시퀀스 — 보호 규칙 추가 (`add`)

![시퀀스 다이어그램 — 보호 규칙 추가](images/sequence_add.png)

### 5.3 시퀀스 — 탐지와 격리

![시퀀스 다이어그램 — 탐지와 격리](images/sequence_detect.png)

### 5.4 서비스·등급 상태

![서비스·등급 상태 다이어그램](images/state.png)

### 5.5 컴포넌트

![컴포넌트 다이어그램](images/architecture.png)

## 6. 구현 역할

1인 프로젝트이므로 설계, 구현(C 약 3,300줄), 시험, 문서를 모두 박원호가 담당한다.

## 7. 시험 요약

자동 시험 30개(TEST-01~30)를 `sh tests/run_tests.sh`로 실행한다. 모든 시험은 `FILEDEFENCER_ROOT` 아래의 격리된 경로에서 서비스를 시작·중지하며 root가 필요 없다. 점수 계산, 오탐 억제, 격리·해제, 동시 접근, 강제 종료 복구, 서비스 수명주기, 규칙·정책 변경과 reload를 포함하며 **21번(감시 한도 초과, 선택)을 제외한 29개를 통과**했다. 21번은 선택 시험으로 이번 제출에서 제외한다. 결과는 명세서 Test 시트에 기록했다.

## 8. 한계와 향후 과제

- 이미 암호화된 파일의 내용 복구는 범위 밖이다(탐지·격리 중심).
- 탐지는 파일 이벤트 휴리스틱이므로 프로세스 단위 차단(fanotify 권한 이벤트)은 향후 과제이다.
- 점수는 서비스 전체 단위이며 규칙별 정책 분리는 향후 과제이다.
- 보호 대상은 격리 디렉토리와 같은 파일시스템이어야 한다(`rename` 기반 격리). 다른 파일시스템은 `quarantine=` 설정으로 해결하며, 파일시스템 간 복사 격리는 향후 과제이다.
